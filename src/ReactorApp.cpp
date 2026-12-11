#include "ReactorApp.h"

#include <WiFi.h>

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "comm/PanelJson.h"
#include "config/Network.h"

using namespace constants;

namespace {
const Sample& loggerAt(const void* ctx, size_t i) {
  return static_cast<const DataLogger*>(ctx)->at(i);
}
}  // namespace

PumpCalibration ReactorApp::defaultPumpCal() {
#ifdef SIMULATION
  return PumpCalibration(0.25f);  // para usar el panel sin calibrar primero
#else
  return PumpCalibration{};  // sin calibrar: el inicio queda bloqueado hasta medir el caudal
#endif
}

ReactorApp::ReactorApp()
    : safety_(ph_, pumpA_, pumpB_, SafetyConfig{kSensorStaleMs, kEffluentFaultFraction}),
      controller_(queue_, safety_,
                  ReactorController::Actuators{pumpA_, pumpB_, stirrer_, outletValve_},
                  ControllerConfig{kReactorVolumeL, kStoppedTailMs}, this) {}

void ReactorApp::begin() {
  // 1) Relés sueltos ANTES que cualquier otra cosa.
  pumpA_.begin();
  pumpB_.begin();
  stirrer_.begin();
  outletValve_.begin();  // cerrada

  Serial.begin(115200);
  Serial.println();
  Serial.printf("[reactor] pinout de reles: %s\n", pins::kRelayPinoutName);
#ifdef SIMULATION
  Serial.println("[reactor] arranque (SIMULACION)");
#else
  Serial.println("[reactor] arranque");
#endif

  queue_.begin();
  fsOk_ = LittleFS.begin(/*formatOnFail=*/true);
  if (fsOk_) logger_.begin();
  else Serial.println("[reactor] ERROR: LittleFS no monta");

  ph_.begin();
  if (!temps_.begin()) Serial.println("[reactor] ERROR: no se pudo iniciar el sensor de temperatura");

  loadSettings();

  controller_.begin(millis());
  publishSnapshot();

  if (!web_.begin(secrets::kApSsid, secrets::kApPassword))
    Serial.println("[reactor] ERROR: no se pudo crear el AP");
  else
    Serial.printf("[reactor] AP \"%s\" en http://%s\n", secrets::kApSsid,
                  WiFi.softAPIP().toString().c_str());
  Serial.println("[reactor] consola serie: escribir 'ayuda'");
}

void ReactorApp::loadSettings() {
  for (uint8_t id = 0; id < kPumpCount; ++id) {
    PumpCalibration cal;
    pumpSaved_[id] = settings_.loadPump(static_cast<PumpId>(id), cal);
    if (pumpSaved_[id]) pumpById(id)->setCalibration(cal);
  }

  PhCalibration phCal;
  phSaved_ = settings_.loadPh(phCal);
  if (phSaved_) ph_.setCalibration(phCal);

  // La receta guardada entra por la cola como cualquier otra: el controlador la valida.
  Recipe r;
  if (settings_.loadRecipe(r)) queue_.push(Command::setRecipe(r));
  lastRecipe_ = controller_.recipe();
}

Pump* ReactorApp::pumpById(uint8_t id) {
  switch (id) {
    case 0: return &pumpA_;
    case 1: return &pumpB_;
  }
  return nullptr;
}

bool ReactorApp::applyConfig(const Command& cmd) {
  const CalArgs& a = cmd.cal;
  calDirty_ = true;
  switch (cmd.type) {
    case CommandType::PumpCalSet: {
      Pump* p = pumpById(a.target);
      PumpCalibration cal;
      if (p == nullptr || !PumpCalibration::fromCollected(a.value, a.seconds, cal)) return false;
      p->setCalibration(cal);
      settings_.savePump(static_cast<PumpId>(a.target), cal);
      pumpSaved_[a.target] = true;
      Serial.printf("[reactor] bomba %s: %.0f mL en %.0f s = %.3f L/min\n",
                    panel_json::pumpName(a.target), a.value, a.seconds, cal.flowLpm());
      return true;
    }

    case CommandType::PumpCalClear: {
      Pump* p = pumpById(a.target);
      if (p == nullptr) return false;
      p->setCalibration(defaultPumpCal());
      settings_.clearPump(static_cast<PumpId>(a.target));
      pumpSaved_[a.target] = false;
      return true;
    }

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

    default:
      return false;
  }
}

void ReactorApp::update() {
  const uint32_t now = millis();
  if (controlTimer_.due(now)) controller_.update(now);
  if (sensorTimer_.due(now)) updateSensors(now);
  if (sampleTimer_.due(now)) everySecond(now);
  if (calTimer_.due(now) || calDirty_) broadcastCalibration();
  sendHistoryToNewClients();
  serviceConsole();
}

// ── Consola serie de diagnóstico ─────────────────────────────
// Los comandos van por la MISMA cola que el panel: el controlador decide (y puede rechazar).
void ReactorApp::printHelp() {
  Serial.println("[consola] comandos: st | inicio | pausa | reset | prueba 1|0 | bomba a|b <s> |"
                 " rele a|b|ag|va|todos 1|0 | ayuda");
}

void ReactorApp::printStatus() {
  // Nivel REAL de cada pin de relé (open-drain: 0 = activado; suelto = lo que fije el módulo).
  const int pa = digitalRead(pins::kRelayPumpA), pb = digitalRead(pins::kRelayPumpB);
  const int ps = digitalRead(pins::kRelayStirrer), pv = digitalRead(pins::kRelayValve);
  const FaultFlags f = controller_.activeFaults();
  Serial.printf("[st] estado=%s prueba=%d fallas=0x%02x bloquean=0x%02x rechazo='%s' receta='%s'\n",
                stateName(controller_.state()), controller_.testMode() ? 1 : 0, f.bits,
                controller_.blockingFaults().bits, rejectName(controller_.lastReject()),
                recipeErrorName(controller_.lastRecipeError()));
  Serial.printf("[st] reles: A=%d(pin %d) B=%d(pin %d) agitador=%d(pin %d) valvula=%d(pin %d)\n",
                pumpA_.running() ? 1 : 0, pa, pumpB_.running() ? 1 : 0, pb, stirrer_.isOn() ? 1 : 0,
                ps, outletValve_.isOpen() ? 1 : 0, pv);
  Serial.printf("[st] caudal calibrado A=%.3f B=%.3f L/min | bombeado %.0f s, efluente %.2f L\n",
                pumpA_.ratedFlowLpm(), pumpB_.ratedFlowLpm(), controller_.pumpedMs() / 1000.0f,
                pumpA_.dispensedLiters() + pumpB_.dispensedLiters());
  Serial.printf("[st] pH: modulo=%.3f V calibrado=%d pH=%.2f | T=%.1f C\n", ph_.volts(),
                ph_.calibrated() ? 1 : 0, ph_.healthy() ? ph_.ph() : NAN,
                temps_.tempC(TempRole::Reactor));
#if !defined(SIMULATION) && REACTOR_TEMPERATURE
  Serial.printf("[st] DHT11: errores de lectura=%lu\n", static_cast<unsigned long>(dht_.errorCount()));
#endif
}

void ReactorApp::serviceConsole() {
  if (!console_.poll()) return;
  const char* l = console_.line();
  Serial.printf("> %s\n", l);
  if (std::strcmp(l, "st") == 0) {
    printStatus();
  } else if (std::strcmp(l, "inicio") == 0) {
    queue_.push(Command::of(CommandType::Start));
  } else if (std::strcmp(l, "pausa") == 0) {
    queue_.push(Command::of(CommandType::PauseStop));
  } else if (std::strcmp(l, "reset") == 0) {
    queue_.push(Command::of(CommandType::Reset));
  } else if (std::strncmp(l, "prueba ", 7) == 0) {
    CalArgs a;
    a.value = l[7] == '1' ? 1.0f : 0.0f;
    queue_.push(Command::withCal(CommandType::SetTestMode, a));
  } else if (std::strncmp(l, "rele ", 5) == 0) {
    // rele <a|b|ag|va|todos> <1|0>  (prueba de componentes)
    const char* arg = l + 5;
    uint8_t mask = 0;
    if (std::strncmp(arg, "todos ", 6) == 0) mask = kRelayAll;
    else if (std::strncmp(arg, "ag ", 3) == 0) mask = kRelayStirrer;
    else if (std::strncmp(arg, "va ", 3) == 0) mask = kRelayValve;
    else if (std::strncmp(arg, "a ", 2) == 0) mask = kRelayPumpA;
    else if (std::strncmp(arg, "b ", 2) == 0) mask = kRelayPumpB;
    const char* sp = std::strrchr(arg, ' ');
    if (mask == 0 || sp == nullptr) {
      printHelp();
      return;
    }
    CalArgs a;
    a.target = mask;
    a.value = sp[1] == '1' ? 1.0f : 0.0f;
    queue_.push(Command::withCal(CommandType::ManualSet, a));
  } else if (std::strncmp(l, "bomba ", 6) == 0 && (l[6] == 'a' || l[6] == 'b')) {
    CalArgs a;
    a.target = l[6] == 'a' ? 0 : 1;
    a.seconds = static_cast<float>(std::atof(l + 7));
    queue_.push(Command::withCal(CommandType::CalibratePump, a));
  } else {
    printHelp();
  }
}

void ReactorApp::updateSensors(uint32_t nowMs) {
  pumpA_.update(nowMs);
  pumpB_.update(nowMs);
#ifdef SIMULATION
  sim_.update(nowMs);
#else
#if REACTOR_TEMPERATURE
  dht_.update(nowMs);
#endif
  phSensor_.update(nowMs);
#endif
}

Sample ReactorApp::buildSample(uint32_t nowMs) const {
  Sample s{};
  s.tMs = nowMs;
  s.pumpedMs = controller_.pumpedMs();
  s.ph = ph_.healthy() ? ph_.ph() : NAN;
  s.tReactorC = temps_.tempC(TempRole::Reactor);
  s.tFeedAC = temps_.tempC(TempRole::FeedA);
  s.tFeedBC = temps_.tempC(TempRole::FeedB);
  s.flowALpm = pumpA_.flowLpm();
  s.flowBLpm = pumpB_.flowLpm();
  s.state = static_cast<uint8_t>(controller_.state());
  s.faults = controller_.activeFaults().bits;
  return s;
}

void ReactorApp::publishSnapshot() {
  web_.setSnapshot(controller_.recipe(), controller_.pumpFlows(), logger_.currentPath());
}

void ReactorApp::everySecond(uint32_t nowMs) {
  // Corrida nueva: CSV nuevo.
  if (controller_.runId() != lastRunId_) {
    lastRunId_ = controller_.runId();
    runNumber_ = settings_.nextRunNumber();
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
  publishSnapshot();  // receta, caudales calibrados y ruta del CSV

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
  v.active = controller_.blockingFaults();
  v.testMode = controller_.testMode();
  v.latched = controller_.latchedFaults();
  v.reject = controller_.lastReject();
  v.recipeError = controller_.lastRecipeError();
  v.temperature = features::kTemperature;
  v.valveOpen = outletValve_.isOpen();
  v.stirrerOn = stirrer_.isOn();
  v.pumpAOn = pumpA_.running();
  v.pumpBOn = pumpB_.running();
  v.manualRemainingMs = controller_.manualRemainingMs(nowMs);
  v.pumpsCalibrated = pumpA_.calibration().valid() && pumpB_.calibration().valid() &&
                      pumpSaved_[0] && pumpSaved_[1];
  v.phCalibrated = ph_.calibration().valid();
  v.phVolts = ph_.volts();
  v.calPump = controller_.calibrationTarget();
  v.calSeconds = controller_.calibrationSeconds();
  v.calRemainingMs = controller_.calibrationRemainingMs(nowMs);
#ifdef SIMULATION
  v.simulation = true;
  v.simFaults = sim_.faults();
  v.simBuffer = sim_.probeBuffer();
#else
  v.simulation = false;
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
  for (uint8_t id = 0; id < kPumpCount; ++id) {
    v.pumps[id] = pumpById(id)->calibration();
    v.pumpSaved[id] = pumpSaved_[id];
  }
  v.ph = ph_.calibration();
  v.phSaved = phSaved_;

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
