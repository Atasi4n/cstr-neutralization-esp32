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
                  ReactorController::Actuators{pumpA_, pumpB_, stirrer_,
                                                  features::kCo2 ? &airPump_ : nullptr},
                  ControllerConfig{kReactorVolumeL, kStirrerPower, kStoppedTailMs}, this) {}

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
  if (fsOk_) logger_.begin();
  else Serial.println("[reactor] ERROR: LittleFS no monta");

#ifndef SIMULATION
  Wire.begin(pins::kI2cSda, pins::kI2cScl);
  if (!adc_.begin(Wire)) Serial.println("[reactor] ERROR: ADS1115 no responde");
#if REACTOR_TEMPERATURE
  if (!tempArray_.begin()) Serial.println("[reactor] AVISO: no hay sondas DS18B20");
  Serial.printf("[reactor] sondas de temperatura: %u\n", tempArray_.probeCount());
#endif
  highLevel_.begin();
  rail_.begin();
#endif
  ph_.begin();
  temps_.begin();
  if (co2Sensor_ != nullptr) co2Sensor_->begin();

  loadSettings();  // después de descubrir las sondas (asignación por dirección)

  controls_.begin();
  controller_.begin(millis());
  publishSnapshot();

  if (!web_.begin(secrets::kApSsid, secrets::kApPassword))
    Serial.println("[reactor] ERROR: no se pudo crear el AP");
  else
    Serial.printf("[reactor] AP \"%s\" en http://%s\n", secrets::kApSsid,
                  WiFi.softAPIP().toString().c_str());
}

void ReactorApp::loadSettings() {
  for (uint8_t id = 0; id < CalibrationBook::kPumps; ++id) {
    PumpCalibration cal = defaultPumpCal();
    pumpSaved_[id] = settings_.loadPump(static_cast<PumpId>(id), cal);
    if (pumpSaved_[id]) pumpById(id)->setCalibration(cal);
  }

  PhCalibration phCal;
  phSaved_ = settings_.loadPh(phCal);
  if (phSaved_) ph_.setCalibration(phCal);

#if !defined(SIMULATION) && REACTOR_TEMPERATURE
  for (uint8_t role = 0; role < kTempRoleCount; ++role) {
    uint8_t addr[8];
    if (settings_.loadTempRole(role, addr) &&
        !tempArray_.assign(static_cast<TempRole>(role), addr))
      Serial.printf("[reactor] AVISO: la sonda del rol %u no esta en el bus\n", role);
  }
#endif

  // La receta guardada entra por la cola como cualquier otra: el controlador la valida.
  Recipe r;
  if (settings_.loadRecipe(r)) queue_.push(Command::setRecipe(r));
  lastRecipe_ = controller_.recipe();
}

Pump* ReactorApp::pumpById(uint8_t id) {
  switch (id) {
    case 0: return &pumpA_;
    case 1: return &pumpB_;
    case 2: return &airPump_;
  }
  return nullptr;
}

bool ReactorApp::applyConfig(const Command& cmd) {
  const CalArgs& a = cmd.cal;
  calDirty_ = true;
  switch (cmd.type) {
    case CommandType::PumpCalPoint:
      return calBook_.addPumpPoint(a.target, a.duty, a.seconds, a.value);

    case CommandType::PumpCalSave: {
      Pump* p = pumpById(a.target);
      if (p == nullptr) return false;
      PumpCalibration cal = p->calibration();
      if (!calBook_.fitPump(a.target, a.duty, cal)) return false;
      p->setCalibration(cal);
      settings_.savePump(static_cast<PumpId>(a.target), cal);
      pumpSaved_[a.target] = true;
      calBook_.clearPump(a.target);
      Serial.printf("[reactor] bomba %s: flow = %.4f*duty %+.4f, min %.2f\n",
                    panel_json::pumpName(a.target), cal.a(), cal.b(), cal.minDuty());
      return true;
    }

    case CommandType::PumpCalClear:
      if (a.target >= CalibrationBook::kPumps) return false;
      calBook_.clearPump(a.target);
      return true;

    case CommandType::PhCalCapture: {
      const float v = ph_.volts();
      if (!std::isfinite(v)) return false;  // sin lectura de la sonda
      return calBook_.addPhPoint(a.value, v, temps_.tempC(TempRole::Reactor));
    }

    case CommandType::PhCalSave: {
      PhCalibration cal;
      if (!calBook_.fitPh(cal)) return false;
      ph_.setCalibration(cal);
      settings_.savePh(cal);
      phSaved_ = true;
      calBook_.clearPh();
      Serial.printf("[reactor] pH: %.4f V/pH, offset %.4f V a %.1f C\n", cal.slopeVoltsPerPh(),
                    cal.offsetVolts(), cal.calTempC());
      return true;
    }

    case CommandType::PhCalClear:
      calBook_.clearPh();
      return true;

    case CommandType::TempAssign:
#if defined(SIMULATION) || !REACTOR_TEMPERATURE
      return false;  // sin temperatura, o sondas simuladas sin dirección
#else
      if (a.target >= kTempRoleCount) return false;
      if (!tempArray_.assign(static_cast<TempRole>(a.target), a.address)) return false;
      settings_.saveTempRole(a.target, a.address);
      return true;
#endif

    default:
      return false;
  }
}

void ReactorApp::update() {
  const uint32_t now = millis();
  if (controlTimer_.due(now)) {
    controls_.update(now);
    controller_.update(now);
  }
  if (sensorTimer_.due(now)) updateSensors(now);
  if (sampleTimer_.due(now)) everySecond(now);
  if (calTimer_.due(now) || calDirty_) broadcastCalibration();
  sendHistoryToNewClients();
}

void ReactorApp::updateSensors(uint32_t nowMs) {
  pumpA_.update(nowMs);
  pumpB_.update(nowMs);
  airPump_.update(nowMs);
#ifdef SIMULATION
  sim_.update(nowMs);
#else
#if REACTOR_TEMPERATURE
  tempArray_.update(nowMs);
#endif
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

void ReactorApp::publishSnapshot() {
  web_.setSnapshot(controller_.recipe(), controller_.flowLimits(), logger_.currentPath());
}

void ReactorApp::everySecond(uint32_t nowMs) {
  // Corrida nueva: CSV nuevo y acumulado de CO2 a cero.
  if (controller_.runId() != lastRunId_) {
    lastRunId_ = controller_.runId();
    runNumber_ = settings_.nextRunNumber();
    if (co2Estimator_ != nullptr) co2Estimator_->reset();
    if (fsOk_) logger_.startRun(runNumber_);
  }

  const Sample s = buildSample(nowMs);
  const bool logging = controller_.loggingActive(nowMs);
  if (logging) logger_.append(s, nowMs);
  if (wasLogging_ && !logging) logger_.endRun();
  wasLogging_ = logging;

  // Receta aceptada por el controlador -> persistir.
  if (controller_.recipe() != lastRecipe_) {
    lastRecipe_ = controller_.recipe();
    settings_.saveRecipe(lastRecipe_);
#ifdef SIMULATION
    sim_.setFeeds(lastRecipe_.citricM, lastRecipe_.bicarbonateM);
#endif
  }
  publishSnapshot();  // receta, límites de caudal (cambian al calibrar) y ruta del CSV

  const State st = controller_.state();
  if (st != lastState_) {
    Serial.printf("[reactor] estado: %s -> %s (fallas 0x%02x)\n", stateName(lastState_),
                  stateName(st), controller_.latchedFaults().bits);
#ifdef SIMULATION
    // El operador vació y rellenó (no aplica al terminar una calibración de bomba).
    if (st == State::Idle && lastState_ != State::Calibrating) sim_.reset();
#endif
    lastState_ = st;
  }

  StatusView v{};
  v.runId = controller_.runId();
  v.runNumber = runNumber_;
  v.state = st;
  v.pumpedMs = controller_.pumpedMs();
  v.remainingMs = controller_.remainingMs();
  v.logging = logging;
  v.active = controller_.activeFaults();
  v.latched = controller_.latchedFaults();
  v.reject = controller_.lastReject();
  v.recipeError = controller_.lastRecipeError();
  v.co2Available = co2Estimator_ != nullptr;
  v.temperature = features::kTemperature;
  v.pumpsCalibrated = pumpSaved_[0] && pumpSaved_[1];
  v.phCalibrated = ph_.calibration().valid();
  v.phVolts = ph_.volts();
  v.limits = controller_.flowLimits();
  v.calPump = controller_.calibrationTarget();
  v.calDuty = controller_.calibrationDuty();
  v.calRemainingMs = controller_.calibrationRemainingMs(nowMs);
#ifdef SIMULATION
  v.simulation = true;
  v.railVolts = NAN;
  v.simFaults = sim_.faults();
  v.simBuffer = sim_.probeBuffer();
#else
  v.simulation = false;
  v.railVolts = rail_.volts();
  v.simFaults = 0;
  v.simBuffer = NAN;
#endif
  v.sample = s;
  web_.broadcast(json_, panel_json::status(json_, sizeof json_, v));
  web_.maintenance();
}

void ReactorApp::broadcastCalibration(int32_t clientId) {
  calDirty_ = false;
  CalView v{};
  v.book = &calBook_;
  for (uint8_t id = 0; id < CalibrationBook::kPumps; ++id) {
    v.pumps[id] = pumpById(id)->calibration();
    v.pumpSaved[id] = pumpSaved_[id];
  }
  v.airPresent = features::kCo2;  // la bomba de aire solo existe para el barrido de CO2
  v.ph = ph_.calibration();
  v.phSaved = phSaved_;

  ProbeView probes[4] = {};
  size_t n = 0;
#if !defined(SIMULATION) && REACTOR_TEMPERATURE
  for (uint8_t i = 0; i < tempArray_.probeCount() && n < 4; ++i, ++n) {
    memcpy(probes[n].address, tempArray_.address(i), 8);
    probes[n].tempC = tempArray_.probeTempC(i);
    probes[n].role = tempArray_.roleOf(i);
  }
#endif
  v.probes = probes;
  v.probeCount = n;

  const size_t len = panel_json::calibration(json_, sizeof json_, v);
  if (clientId < 0) web_.broadcast(json_, len);
  else web_.sendTo(static_cast<uint32_t>(clientId), json_, len);
}

void ReactorApp::sendHistoryToNewClients() {
  uint32_t client;
  if (!web_.takeNewClient(client)) return;
  broadcastCalibration(static_cast<int32_t>(client));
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
