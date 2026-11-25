#include "ReactorApp.h"

#include <WiFi.h>
#include <Wire.h>

#include <cmath>

#include "comm/PanelJson.h"
#include "config/Network.h"

using namespace constants;

namespace {
const Sample& loggerAt(const void* ctx, size_t i) {
  return static_cast<const DataLogger*>(ctx)->at(i);
}
}  // namespace

PumpCalibration ReactorApp::defaultPumpCal() {
  return PumpCalibration(kDefaultPumpLpmPerDuty, 0.0f, kDefaultPumpMinDuty);
}

ReactorApp::ReactorApp()
    : safety_(highLevel_, rail_, ph_, co2Sensor_, pumpA_, pumpB_,
              SafetyConfig{kSensorStaleMs, kEffluentFaultFraction}),
      controller_(queue_, safety_,
                  ReactorController::Actuators{pumpA_, pumpB_, stirrer_, &airPump_},
                  ControllerConfig{kReactorVolumeL, kStirrerPower, kStoppedTailMs}) {}

void ReactorApp::begin() {
  // 1) Actuadores apagados ANTES que cualquier otra cosa.
  pumpA_.begin();
  pumpB_.begin();
  airPump_.begin();
  stirrer_.begin();

  Serial.begin(115200);
  Serial.println();
#ifdef SIMULATION
  Serial.println("[reactor] arranque (SIMULACION)");
#else
  Serial.println("[reactor] arranque");
#endif

  queue_.begin();
  fsOk_ = LittleFS.begin(/*formatOnFail=*/true);
  if (!fsOk_) Serial.println("[reactor] ERROR: LittleFS no monta");

  loadSettings();

#ifndef SIMULATION
  Wire.begin(pins::kI2cSda, pins::kI2cScl);
  if (!adc_.begin(Wire)) Serial.println("[reactor] ERROR: ADS1115 no responde");
  if (!tempArray_.begin()) Serial.println("[reactor] AVISO: no hay sondas DS18B20");
  Serial.printf("[reactor] sondas de temperatura: %u\n", tempArray_.probeCount());
  phSensor_.begin();
  highLevel_.begin();
  rail_.begin();
#endif
  ph_.begin();
  temps_.begin();
  if (co2Sensor_ != nullptr) co2Sensor_->begin();

  controls_.begin();
  controller_.begin(millis());

  if (!web_.begin(secrets::kApSsid, secrets::kApPassword))
    Serial.println("[reactor] ERROR: no se pudo crear el AP");
  else
    Serial.printf("[reactor] AP \"%s\" en http://%s\n", secrets::kApSsid,
                  WiFi.softAPIP().toString().c_str());
}

void ReactorApp::loadSettings() {
  PumpCalibration cal = defaultPumpCal();
  bool a = settings_.loadPump(PumpId::A, cal);
  if (a) pumpA_.setCalibration(cal);
  cal = defaultPumpCal();
  bool b = settings_.loadPump(PumpId::B, cal);
  if (b) pumpB_.setCalibration(cal);
  cal = defaultPumpCal();
  if (settings_.loadPump(PumpId::Air, cal)) airPump_.setCalibration(cal);
  pumpsCalibrated_ = a && b;

#ifndef SIMULATION
  PhCalibration phCal;
  if (settings_.loadPh(phCal)) phSensor_.setCalibration(phCal);
#endif

  // La receta guardada entra por la cola como cualquier otra: el controlador la valida.
  Recipe r;
  if (settings_.loadRecipe(r)) queue_.push(Command::setRecipe(r));
  lastRecipe_ = controller_.recipe();
  web_.setRecipe(lastRecipe_);
}

void ReactorApp::update() {
  const uint32_t now = millis();
  if (controlTimer_.due(now)) {
    controls_.update(now);
    controller_.update(now);
  }
  if (sensorTimer_.due(now)) updateSensors(now);
  if (sampleTimer_.due(now)) everySecond(now);
  sendHistoryToNewClients();
}

void ReactorApp::updateSensors(uint32_t nowMs) {
  pumpA_.update(nowMs);
  pumpB_.update(nowMs);
  airPump_.update(nowMs);
#ifdef SIMULATION
  sim_.update(nowMs);
#else
  tempArray_.update(nowMs);
  phSensor_.update(nowMs);
  highLevel_.update(nowMs);
  rail_.update(nowMs);
#endif
  if (co2Sensor_ != nullptr) co2Sensor_->update(nowMs);
  if (co2Estimator_ != nullptr) co2Estimator_->update(nowMs);
}

Sample ReactorApp::buildSample(uint32_t nowMs) const {
  Sample s{};
  s.tMs = nowMs;
  s.pumpedMs = controller_.pumpedMs();
  s.ph = ph_.healthy() ? ph_.ph() : NAN;
  s.tReactorC = temps_.tempC(TempRole::Reactor);
  s.tFeedAC = temps_.tempC(TempRole::FeedA);
  s.tFeedBC = temps_.tempC(TempRole::FeedB);
  s.co2Pct = (co2Sensor_ != nullptr && co2Sensor_->healthy()) ? co2Sensor_->concentrationPct() : NAN;
  if (co2Estimator_ != nullptr) {
    s.co2RateMlMin = co2Estimator_->valid() ? co2Estimator_->rateMlMin() : NAN;
    s.co2CumulativeMl = co2Estimator_->cumulativeMl();
  } else {
    s.co2RateMlMin = NAN;
    s.co2CumulativeMl = NAN;
  }
  s.flowALpm = pumpA_.flowLpm();
  s.flowBLpm = pumpB_.flowLpm();
  s.state = static_cast<uint8_t>(controller_.state());
  s.faults = controller_.activeFaults().bits;
  return s;
}

void ReactorApp::everySecond(uint32_t nowMs) {
  // Corrida nueva: CSV nuevo y acumulado de CO2 a cero.
  if (controller_.runId() != lastRunId_) {
    lastRunId_ = controller_.runId();
    if (co2Estimator_ != nullptr) co2Estimator_->reset();
    if (fsOk_) logger_.startRun(lastRunId_);
  }

  const Sample s = buildSample(nowMs);
  const bool logging = controller_.loggingActive(nowMs);
  if (logging) logger_.append(s, nowMs);
  if (wasLogging_ && !logging) logger_.endRun();
  wasLogging_ = logging;

  // Receta aceptada por el controlador -> persistir y publicar.
  if (controller_.recipe() != lastRecipe_) {
    lastRecipe_ = controller_.recipe();
    settings_.saveRecipe(lastRecipe_);
    web_.setRecipe(lastRecipe_);
#ifdef SIMULATION
    sim_.setFeeds(lastRecipe_.citricM, lastRecipe_.bicarbonateM);
#endif
  }

  const State st = controller_.state();
  if (st != lastState_) {
    Serial.printf("[reactor] estado: %s -> %s (fallas 0x%02x)\n", stateName(lastState_),
                  stateName(st), controller_.latchedFaults().bits);
#ifdef SIMULATION
    if (st == State::Idle) sim_.reset();  // el operador vació y rellenó
#endif
    lastState_ = st;
  }

  StatusView v{};
  v.runId = controller_.runId();
  v.state = st;
  v.pumpedMs = controller_.pumpedMs();
  v.remainingMs = controller_.remainingMs();
  v.logging = logging;
  v.active = controller_.activeFaults();
  v.latched = controller_.latchedFaults();
  v.reject = controller_.lastReject();
  v.recipeError = controller_.lastRecipeError();
  v.co2Available = co2Estimator_ != nullptr;
  v.pumpsCalibrated = pumpsCalibrated_;
#ifdef SIMULATION
  v.simulation = true;
  v.phCalibrated = true;
  v.phVolts = NAN;
  v.railVolts = NAN;
#else
  v.simulation = false;
  v.phCalibrated = phSensor_.calibration().valid();
  v.phVolts = phSensor_.volts();
  v.railVolts = rail_.volts();
#endif
  v.sample = s;
  web_.broadcast(json_, panel_json::status(json_, sizeof json_, v));
  web_.maintenance();
}

void ReactorApp::sendHistoryToNewClients() {
  uint32_t client;
  if (!web_.takeNewClient(client)) return;
  const size_t total = logger_.size();
  if (total == 0) {
    web_.sendTo(client, json_,
                panel_json::historyChunk(json_, sizeof json_, lastRunId_, loggerAt, &logger_, 0, 0,
                                         true));
    return;
  }
  for (size_t first = 0; first < total; first += kHistoryChunk) {
    const size_t n = (total - first < kHistoryChunk) ? total - first : kHistoryChunk;
    const bool final = first + n >= total;
    web_.sendTo(client, json_,
                panel_json::historyChunk(json_, sizeof json_, lastRunId_, loggerAt, &logger_, first,
                                         n, final));
  }
}
