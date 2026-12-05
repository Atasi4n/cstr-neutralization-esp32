#pragma once
// Única fuente de verdad del proceso y ÚNICO objeto que mueve actuadores.
// Orden en cada update(): 1) seguridad -> 2) comandos de la cola -> 3) lógica del estado.
#include <cstdint>

#include "core/Commands.h"
#include "core/FaultFlags.h"
#include "core/Interfaces.h"
#include "core/ProcessCalculator.h"
#include "core/Recipe.h"
#include "core/SafetyMonitor.h"

enum class State : uint8_t { Idle, Running, Paused, Stopped, Fault, Calibrating };
const char* stateName(State s);

// Por qué se rechazó el último comando (para mostrar en el panel).
enum class Reject : uint8_t { None, WrongState, InvalidRecipe, FaultActive, InvalidArgs, ConfigFailed };
const char* rejectName(Reject r);

struct ControllerConfig {
  float reactorVolumeL;
  float stirrerPower;   // 0..1
  uint32_t tailMs;      // tras Stopped/Fault: seguir registrando (y en Stopped, agitar + aire)
};

class ReactorController {
public:
  struct Actuators {
    FlowActuator& pumpA;
    FlowActuator& pumpB;
    PowerActuator& stirrer;
    FlowActuator* airPump;  // nullptr si no hay barrido
  };

  static constexpr uint32_t kMaxCalibrationS = 600;

  ReactorController(CommandSource& queue, SafetyMonitor& safety, const Actuators& act,
                    ControllerConfig cfg, ConfigHandler* config = nullptr);

  void begin(uint32_t nowMs);   // todo apagado, estado Idle
  void update(uint32_t nowMs);

  State state() const { return state_; }
  const Recipe& recipe() const { return recipe_; }
  uint32_t pumpedMs() const { return pumpedMs_; }
  uint32_t remainingMs() const;
  FaultFlags activeFaults() const { return active_; }    // evaluación más reciente
  FaultFlags latchedFaults() const { return latched_; }  // las que causaron / ocurrieron en Fault
  Reject lastReject() const { return lastReject_; }
  RecipeError lastRecipeError() const { return lastRecipeError_; }
  uint32_t runId() const { return runId_; }   // cambia al iniciar una corrida nueva
  bool loggingActive(uint32_t nowMs) const;
  FlowLimits flowLimits() const;

  // Calibración en curso (estado Calibrating).
  uint8_t calibrationTarget() const { return cal_.target; }
  float calibrationDuty() const { return cal_.duty; }
  uint32_t calibrationRemainingMs(uint32_t nowMs) const;

private:
  void handle(const Command& cmd, uint32_t nowMs);
  void transitionTo(State next, uint32_t nowMs);
  void onEnter(State s, uint32_t nowMs);
  void onExit(State s, uint32_t nowMs);
  FlowActuator* pumpById(uint8_t id) const;

  void pumpsOn();
  void pumpsOff();
  void auxOn();   // agitador + aire de barrido
  void auxOff();
  void allOff();
  void resetTotals();

  CommandSource& queue_;
  SafetyMonitor& safety_;
  Actuators act_;
  ControllerConfig cfg_;
  ConfigHandler* config_;

  State state_ = State::Idle;
  Recipe recipe_{};
  FaultFlags active_{};
  FaultFlags latched_{};
  Reject lastReject_ = Reject::None;
  RecipeError lastRecipeError_ = RecipeError::None;
  uint32_t pumpedMs_ = 0;
  uint32_t lastMs_ = 0;
  uint32_t endedAtMs_ = 0;  // entrada a Stopped / Fault
  uint32_t runId_ = 0;
  bool auxActive_ = false;
  CalArgs cal_{};
  uint32_t calStartMs_ = 0;
};
