#include "core/ReactorController.h"

namespace {
// Fallas que importan aunque no haya corrida: el hardware no está en condiciones de mover nada.
FaultFlags hardwareFaults(FaultFlags f) {
  FaultFlags h;
  if (f.has(Fault::HighLevel)) h.set(Fault::HighLevel);
  if (f.has(Fault::RailLost)) h.set(Fault::RailLost);
  return h;
}
}  // namespace

const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "idle";
    case State::Running: return "running";
    case State::Paused: return "paused";
    case State::Stopped: return "stopped";
    case State::Fault: return "fault";
    case State::Calibrating: return "calibrating";
  }
  return "?";
}

const char* rejectName(Reject r) {
  switch (r) {
    case Reject::None: return "ok";
    case Reject::WrongState: return "no permitido en este estado";
    case Reject::InvalidRecipe: return "receta invalida";
    case Reject::FaultActive: return "falla activa";
    case Reject::InvalidArgs: return "parametros invalidos";
    case Reject::ConfigFailed: return "no se pudo aplicar la configuracion";
  }
  return "?";
}

ReactorController::ReactorController(CommandSource& queue, SafetyMonitor& safety,
                                     const Actuators& act, ControllerConfig cfg,
                                     ConfigHandler* config)
    : queue_(queue), safety_(safety), act_(act), cfg_(cfg), config_(config) {}

void ReactorController::begin(uint32_t nowMs) {
  allOff();
  resetTotals();
  state_ = State::Idle;
  pumpedMs_ = 0;
  lastMs_ = nowMs;
  active_.clear();
  latched_.clear();
  safety_.setBottleCapacityL(recipe_.bottleCapacityL);
  safety_.begin(nowMs);
}

FlowLimits ReactorController::flowLimits() const {
  FlowLimits l;
  const float a = act_.pumpA.maxFlowLpm();
  const float b = act_.pumpB.maxFlowLpm();
  l.maxPumpLpm = a < b ? a : b;
  l.maxAirLpm = act_.airPump != nullptr ? act_.airPump->maxFlowLpm() : 0.0f;
  return l;
}

void ReactorController::update(uint32_t nowMs) {
  // 1) Seguridad. En Idle todo está apagado: las fallas solo bloquean el inicio.
  //    Calibrando solo importan las fallas de hardware (el pH puede no estar calibrado aún).
  active_ = safety_.evaluate(nowMs);
  const FaultFlags relevant = state_ == State::Calibrating ? hardwareFaults(active_) : active_;
  if (relevant.any()) {
    if (state_ == State::Fault) {
      latched_.merge(active_);
    } else if (state_ != State::Idle) {
      latched_ = relevant;
      transitionTo(State::Fault, nowMs);
    }
  }

  // 2) Comandos (de la web y de los botones, misma cola).
  Command cmd;
  while (queue_.pop(cmd)) handle(cmd, nowMs);

  // 3) Lógica del estado.
  if (state_ == State::Running) {
    pumpedMs_ += nowMs - lastMs_;
    if (pumpedMs_ >= recipe_.durationMs()) {
      pumpedMs_ = recipe_.durationMs();
      transitionTo(State::Stopped, nowMs);
    }
  }
  if (state_ == State::Calibrating && calibrationRemainingMs(nowMs) == 0)
    transitionTo(State::Idle, nowMs);
  if (state_ == State::Stopped && auxActive_ && nowMs - endedAtMs_ >= cfg_.tailMs) auxOff();

  lastMs_ = nowMs;
}

void ReactorController::handle(const Command& cmd, uint32_t nowMs) {
  lastReject_ = Reject::None;

  if (cmd.isConfig()) {
    if (state_ != State::Idle) {
      lastReject_ = Reject::WrongState;
      return;
    }
    if (config_ == nullptr || !config_->applyConfig(cmd)) {
      lastReject_ = Reject::ConfigFailed;
      return;
    }
    // Una calibración nueva puede cambiar el caudal máximo: revalidar la receta vigente.
    lastRecipeError_ = ProcessCalculator::validate(recipe_, cfg_.reactorVolumeL, flowLimits());
    return;
  }

  switch (cmd.type) {
    case CommandType::Start:
      if (state_ != State::Idle && state_ != State::Paused) {
        lastReject_ = Reject::WrongState;
        return;
      }
      if (active_.any()) {
        lastReject_ = Reject::FaultActive;
        return;
      }
      if (state_ == State::Idle) {
        lastRecipeError_ = ProcessCalculator::validate(recipe_, cfg_.reactorVolumeL, flowLimits());
        if (lastRecipeError_ != RecipeError::None) {
          lastReject_ = Reject::InvalidRecipe;
          return;
        }
      }
      transitionTo(State::Running, nowMs);
      return;

    case CommandType::PauseStop:
      if (state_ == State::Running) transitionTo(State::Paused, nowMs);
      else if (state_ == State::Paused) transitionTo(State::Stopped, nowMs);
      else if (state_ == State::Calibrating) transitionTo(State::Idle, nowMs);  // abortar
      else lastReject_ = Reject::WrongState;
      return;

    case CommandType::Reset:
      if (state_ != State::Stopped && state_ != State::Fault) {
        lastReject_ = Reject::WrongState;
        return;
      }
      {
        // Reset = el operador confirmó que vació el botellón: EffluentFull se
        // resuelve justamente al volver a Idle (se ponen a cero los totales).
        FaultFlags blocking = active_;
        blocking.bits &= static_cast<uint16_t>(~static_cast<uint16_t>(Fault::EffluentFull));
        if (blocking.any()) {
          lastReject_ = Reject::FaultActive;
          return;
        }
      }
      transitionTo(State::Idle, nowMs);
      return;

    case CommandType::SetRecipe:
      if (state_ != State::Idle) {
        lastReject_ = Reject::WrongState;
        return;
      }
      lastRecipeError_ = ProcessCalculator::validate(cmd.recipe, cfg_.reactorVolumeL, flowLimits());
      if (lastRecipeError_ != RecipeError::None) {
        lastReject_ = Reject::InvalidRecipe;
        return;
      }
      recipe_ = cmd.recipe;
      safety_.setBottleCapacityL(recipe_.bottleCapacityL);
      return;

    case CommandType::CalibratePump:
      if (state_ != State::Idle) {
        lastReject_ = Reject::WrongState;
        return;
      }
      if (hardwareFaults(active_).any()) {
        lastReject_ = Reject::FaultActive;
        return;
      }
      if (pumpById(cmd.cal.target) == nullptr || !(cmd.cal.duty > 0.0f) || cmd.cal.duty > 1.0f ||
          !(cmd.cal.seconds >= 1.0f) || cmd.cal.seconds > kMaxCalibrationS) {
        lastReject_ = Reject::InvalidArgs;
        return;
      }
      cal_ = cmd.cal;
      transitionTo(State::Calibrating, nowMs);
      return;

    default:
      lastReject_ = Reject::InvalidArgs;
      return;
  }
}

FlowActuator* ReactorController::pumpById(uint8_t id) const {
  switch (id) {
    case 0: return &act_.pumpA;
    case 1: return &act_.pumpB;
    case 2: return act_.airPump;
  }
  return nullptr;
}

uint32_t ReactorController::calibrationRemainingMs(uint32_t nowMs) const {
  if (state_ != State::Calibrating) return 0;
  const uint32_t total = static_cast<uint32_t>(cal_.seconds * 1000.0f);
  const uint32_t elapsed = nowMs - calStartMs_;
  return elapsed >= total ? 0 : total - elapsed;
}

void ReactorController::transitionTo(State next, uint32_t nowMs) {
  if (next == state_) return;
  const State prev = state_;
  onExit(prev, nowMs);
  state_ = next;
  // Corrida nueva solo desde Idle (reanudar desde Paused conserva el cronómetro).
  if (next == State::Running && prev == State::Idle) {
    pumpedMs_ = 0;
    resetTotals();
    ++runId_;
  }
  onEnter(next, nowMs);
}

void ReactorController::onEnter(State s, uint32_t nowMs) {
  switch (s) {
    case State::Idle:
      allOff();
      resetTotals();  // el operador confirmó vaciado y rellenado
      pumpedMs_ = 0;
      latched_.clear();
      break;
    case State::Running:
      lastMs_ = nowMs;  // las pausas no suman tiempo de bombeo
      auxOn();
      pumpsOn();
      break;
    case State::Paused:
      pumpsOff();  // agitador, aire y registro siguen
      break;
    case State::Stopped:
      pumpsOff();  // agitador y aire siguen tailMs para capturar la cola de CO2
      endedAtMs_ = nowMs;
      break;
    case State::Fault:
      allOff();
      endedAtMs_ = nowMs;
      break;
    case State::Calibrating:
      allOff();
      calStartMs_ = nowMs;
      pumpById(cal_.target)->setRawDuty(cal_.duty);
      break;
  }
}

void ReactorController::onExit(State s, uint32_t) {
  if (s == State::Calibrating) allOff();
}

uint32_t ReactorController::remainingMs() const {
  const uint32_t total = recipe_.durationMs();
  return pumpedMs_ >= total ? 0 : total - pumpedMs_;
}

bool ReactorController::loggingActive(uint32_t nowMs) const {
  switch (state_) {
    case State::Running:
    case State::Paused: return true;
    case State::Stopped:
    case State::Fault: return nowMs - endedAtMs_ < cfg_.tailMs;
    case State::Idle:
    case State::Calibrating: return false;
  }
  return false;
}

void ReactorController::pumpsOn() {
  act_.pumpA.setFlowLpm(recipe_.pumpFlowLpm);
  act_.pumpB.setFlowLpm(recipe_.pumpFlowLpm);
}

void ReactorController::pumpsOff() {
  act_.pumpA.stop();
  act_.pumpB.stop();
}

void ReactorController::auxOn() {
  act_.stirrer.setPower(cfg_.stirrerPower);
  if (act_.airPump != nullptr) {
    if (recipe_.sweepAirLpm > 0.0f) act_.airPump->setFlowLpm(recipe_.sweepAirLpm);
    else act_.airPump->stop();
  }
  auxActive_ = true;
}

void ReactorController::auxOff() {
  act_.stirrer.stop();
  if (act_.airPump != nullptr) act_.airPump->stop();
  auxActive_ = false;
}

void ReactorController::allOff() {
  pumpsOff();
  auxOff();
}

void ReactorController::resetTotals() {
  act_.pumpA.resetTotal();
  act_.pumpB.resetTotal();
  if (act_.airPump != nullptr) act_.airPump->resetTotal();
}
