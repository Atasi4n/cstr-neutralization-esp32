#include "core/ReactorController.h"

#include "config/Constants.h"

const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "idle";
    case State::Running: return "running";
    case State::Paused: return "paused";
    case State::Stopped: return "stopped";
    case State::Fault: return "fault";
    case State::Calibrating: return "calibrating";
    case State::Manual: return "manual";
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
  revalidateRecipe();
}

PumpFlows ReactorController::pumpFlows() const {
  PumpFlows f;
  f.aLpm = act_.pumpA.ratedFlowLpm();
  f.bLpm = act_.pumpB.ratedFlowLpm();
  return f;
}

void ReactorController::revalidateRecipe() {
  lastRecipeError_ = ProcessCalculator::validate(recipe_, pumpFlows(), cfg_.reactorVolumeL);
}

FaultFlags ReactorController::blockingFaults() const {
  FaultFlags f = active_;
  if (testMode_) f.bits &= static_cast<uint16_t>(~kPhFaultBits);
  return f;
}

void ReactorController::update(uint32_t nowMs) {
  // 1) Seguridad. En Idle todo está apagado: las fallas solo bloquean el inicio.
  //    Calibrando o probando componentes no importan (no hay corrida; el pH puede no estar
  //    calibrado). En modo prueba se ignoran las fallas de pH.
  active_ = safety_.evaluate(nowMs);
  const FaultFlags blocking = blockingFaults();
  if (blocking.any() && state_ != State::Calibrating && state_ != State::Manual) {
    if (state_ == State::Fault) {
      latched_.merge(blocking);
    } else if (state_ != State::Idle) {
      latched_ = blocking;
      transitionTo(State::Fault, nowMs);
    }
  }

  // 2) Comandos del panel web.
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
  if (state_ == State::Manual && manualRemainingMs(nowMs) == 0) transitionTo(State::Idle, nowMs);
  if (state_ == State::Stopped && act_.stirrer.isOn() && nowMs - endedAtMs_ >= cfg_.tailMs)
    act_.stirrer.off();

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
    // Un caudal nuevo cambia el efluente previsto: revalidar la receta vigente.
    revalidateRecipe();
    return;
  }

  switch (cmd.type) {
    case CommandType::Start:
      if (state_ != State::Idle && state_ != State::Paused) {
        lastReject_ = Reject::WrongState;
        return;
      }
      if (blockingFaults().any()) {
        lastReject_ = Reject::FaultActive;
        return;
      }
      if (state_ == State::Idle) {
        revalidateRecipe();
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
      else if (state_ == State::Calibrating || state_ == State::Manual)
        transitionTo(State::Idle, nowMs);  // abortar: todo apagado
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
        FaultFlags blocking = blockingFaults();
        blocking.bits &= static_cast<uint16_t>(~static_cast<uint16_t>(Fault::EffluentFull));
        if (blocking.any()) {
          lastReject_ = Reject::FaultActive;
          return;
        }
      }
      transitionTo(State::Idle, nowMs);
      return;

    case CommandType::SetRecipe: {
      if (state_ != State::Idle) {
        lastReject_ = Reject::WrongState;
        return;
      }
      const RecipeError e = ProcessCalculator::validate(cmd.recipe, pumpFlows(), cfg_.reactorVolumeL);
      // Sin bombas calibradas la receta se acepta igual (se puede preparar antes de calibrar);
      // el inicio queda bloqueado hasta calibrarlas.
      if (e != RecipeError::None && e != RecipeError::PumpNotCalibrated) {
        lastRecipeError_ = e;
        lastReject_ = Reject::InvalidRecipe;
        return;
      }
      recipe_ = cmd.recipe;
      lastRecipeError_ = e;
      safety_.setBottleCapacityL(recipe_.bottleCapacityL);
      return;
    }

    case CommandType::SetTestMode:
      if (state_ != State::Idle) {
        lastReject_ = Reject::WrongState;
        return;
      }
      testMode_ = cmd.cal.value != 0.0f;
      return;

    case CommandType::ManualSet: {
      if (state_ != State::Idle && state_ != State::Manual) {
        lastReject_ = Reject::WrongState;
        return;
      }
      const uint8_t mask = cmd.cal.target;
      if (mask == 0 || (mask & ~kRelayAll) != 0) {
        lastReject_ = Reject::InvalidArgs;
        return;
      }
      const bool on = cmd.cal.value != 0.0f;
      if (state_ == State::Idle) {
        if (!on) return;  // ya está todo apagado
        transitionTo(State::Manual, nowMs);
      }
      applyManual(mask, on);
      manualLastMs_ = nowMs;
      if (!anyActuatorOn()) transitionTo(State::Idle, nowMs);  // todo apagado: fin de la prueba
      return;
    }

    case CommandType::CalibratePump:
      if (state_ != State::Idle) {
        lastReject_ = Reject::WrongState;
        return;
      }
      if (pumpById(cmd.cal.target) == nullptr || !(cmd.cal.seconds >= 1.0f) ||
          cmd.cal.seconds > constants::kMaxCalibrationS) {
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

PumpActuator* ReactorController::pumpById(uint8_t id) const {
  switch (id) {
    case 0: return &act_.pumpA;
    case 1: return &act_.pumpB;
  }
  return nullptr;
}

uint32_t ReactorController::manualRemainingMs(uint32_t nowMs) const {
  if (state_ != State::Manual) return 0;
  const uint32_t elapsed = nowMs - manualLastMs_;
  return elapsed >= constants::kManualTimeoutMs ? 0 : constants::kManualTimeoutMs - elapsed;
}

// Prueba de componentes: cada relé por separado, sin las reglas de la corrida (la válvula no
// acompaña a las bombas). Sirve para revisar el cableado y la alimentación de cada carga.
void ReactorController::applyManual(uint8_t mask, bool on) {
  if (mask & kRelayPumpA) on ? act_.pumpA.start() : act_.pumpA.stop();
  if (mask & kRelayPumpB) on ? act_.pumpB.start() : act_.pumpB.stop();
  if (mask & kRelayStirrer) on ? act_.stirrer.on() : act_.stirrer.off();
  if (mask & kRelayValve) on ? act_.outletValve.open() : act_.outletValve.close();
}

bool ReactorController::anyActuatorOn() const {
  return act_.pumpA.running() || act_.pumpB.running() || act_.stirrer.isOn() ||
         act_.outletValve.isOpen();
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
      act_.stirrer.on();
      pumpsOn();
      break;
    case State::Paused:
      pumpsOff();  // agitador y registro siguen
      break;
    case State::Stopped:
      pumpsOff();  // el agitador sigue tailMs mientras se registra la cola
      endedAtMs_ = nowMs;
      break;
    case State::Fault:
      allOff();
      endedAtMs_ = nowMs;
      break;
    case State::Calibrating:
      allOff();  // válvula cerrada: se recoge en probeta, no en el reactor
      calStartMs_ = nowMs;
      pumpById(cal_.target)->start();
      break;
    case State::Manual:
      allOff();  // se parte de todo apagado; ManualSet enciende lo pedido
      manualLastMs_ = nowMs;
      break;
  }
}

void ReactorController::onExit(State s, uint32_t) {
  if (s == State::Calibrating || s == State::Manual) allOff();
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
    case State::Calibrating:
    case State::Manual: return false;
  }
  return false;
}

// La válvula de salida acompaña a las bombas: abierta solo mientras entra líquido
// (Running). En pausa, fin, falla, Idle y calibración queda cerrada y el nivel se conserva.
// El caudal de salida lo fija la llave de paso manual en serie.
void ReactorController::pumpsOn() {
  act_.outletValve.open();
  act_.pumpA.start();
  act_.pumpB.start();
}

void ReactorController::pumpsOff() {
  act_.pumpA.stop();
  act_.pumpB.stop();
  act_.outletValve.close();
}

void ReactorController::allOff() {
  pumpsOff();
  act_.stirrer.off();
}

void ReactorController::resetTotals() {
  act_.pumpA.resetTotal();
  act_.pumpB.resetTotal();
}
