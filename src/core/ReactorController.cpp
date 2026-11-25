#include "core/ReactorController.h"

const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "idle";
    case State::Running: return "running";
    case State::Paused: return "paused";
    case State::Stopped: return "stopped";
    case State::Fault: return "fault";
  }
  return "?";
}

const char* rejectName(Reject r) {
  switch (r) {
    case Reject::None: return "ok";
    case Reject::WrongState: return "no permitido en este estado";
    case Reject::InvalidRecipe: return "receta invalida";
    case Reject::FaultActive: return "falla activa";
  }
  return "?";
}

ReactorController::ReactorController(CommandSource& queue, SafetyMonitor& safety,
                                     const Actuators& act, ControllerConfig cfg)
    : queue_(queue), safety_(safety), act_(act), cfg_(cfg) {}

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

void ReactorController::update(uint32_t nowMs) {
  // 1) Seguridad. En Idle todo está apagado: las fallas solo bloquean el inicio.
  active_ = safety_.evaluate(nowMs);
  if (active_.any()) {
    if (state_ == State::Fault) {
      latched_.merge(active_);
    } else if (state_ != State::Idle) {
      latched_ = active_;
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
  if (state_ == State::Stopped && auxActive_ && nowMs - endedAtMs_ >= cfg_.tailMs) auxOff();

  lastMs_ = nowMs;
}

void ReactorController::handle(const Command& cmd, uint32_t nowMs) {
  lastReject_ = Reject::None;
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
        lastRecipeError_ = ProcessCalculator::validate(recipe_, cfg_.reactorVolumeL);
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
      lastRecipeError_ = ProcessCalculator::validate(cmd.recipe, cfg_.reactorVolumeL);
      if (lastRecipeError_ != RecipeError::None) {
        lastReject_ = Reject::InvalidRecipe;
        return;
      }
      recipe_ = cmd.recipe;
      safety_.setBottleCapacityL(recipe_.bottleCapacityL);
      return;
  }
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
  }
}

void ReactorController::onExit(State, uint32_t) {}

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
    case State::Idle: return false;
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
