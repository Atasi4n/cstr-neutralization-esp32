#pragma once
// Máquina de estados del reactor. Es el único objeto que mueve los actuadores.
#include <cstdint>

#include "core/Commands.h"
#include "core/FaultFlags.h"
#include "core/Interfaces.h"
#include "core/ProcessCalculator.h"
#include "core/Recipe.h"
#include "core/SafetyMonitor.h"

// Manual es la prueba de componentes.
enum class State : uint8_t { Idle, Running, Paused, Stopped, Fault, Calibrating, Manual };
const char* stateName(State s);

// Motivo del rechazo del último comando.
enum class Reject : uint8_t { None, WrongState, InvalidRecipe, FaultActive, InvalidArgs, ConfigFailed };
const char* rejectName(Reject r);

struct ControllerConfig {
  float reactorVolumeL;
  uint32_t tailMs;      // Tiempo de registro tras detenerse o fallar.
};

class ReactorController {
public:
  struct Actuators {
    PumpActuator& pumpA;
    PumpActuator& pumpB;
    SwitchActuator& stirrer;
    ValveActuator& outletValve;  // Abierta solo en marcha.
  };

  ReactorController(CommandSource& queue, SafetyMonitor& safety, const Actuators& act,
                    ControllerConfig cfg, ConfigHandler* config = nullptr);

  void begin(uint32_t nowMs);   // Todo apagado, en espera.
  void update(uint32_t nowMs);

  State state() const { return state_; }
  const Recipe& recipe() const { return recipe_; }
  uint32_t pumpedMs() const { return pumpedMs_; }
  uint32_t remainingMs() const;
  FaultFlags activeFaults() const { return active_; }    // Fallas detectadas.
  FaultFlags blockingFaults() const;                     // Fallas que impiden operar.
  bool testMode() const { return testMode_; }
  FaultFlags latchedFaults() const { return latched_; }  // Fallas que llevaron al estado de falla.
  Reject lastReject() const { return lastReject_; }
  RecipeError lastRecipeError() const { return lastRecipeError_; }
  uint32_t runId() const { return runId_; }   // Cambia al iniciar una corrida.
  bool loggingActive(uint32_t nowMs) const;
  PumpFlows pumpFlows() const;                // Caudales calibrados.

  // Calibración en curso.
  uint8_t calibrationTarget() const { return cal_.target; }
  float calibrationSeconds() const { return cal_.seconds; }
  uint32_t calibrationRemainingMs(uint32_t nowMs) const;

  // Tiempo hasta el apagado automático de la prueba de componentes.
  uint32_t manualRemainingMs(uint32_t nowMs) const;

private:
  void handle(const Command& cmd, uint32_t nowMs);
  void transitionTo(State next, uint32_t nowMs);
  void onEnter(State s, uint32_t nowMs);
  void onExit(State s, uint32_t nowMs);
  PumpActuator* pumpById(uint8_t id) const;
  void revalidateRecipe();

  void applyManual(uint8_t mask, bool on);
  bool anyActuatorOn() const;
  void pumpsOn();   // Enciende las bombas y abre la válvula.
  void pumpsOff();  // Apaga las bombas y cierra la válvula.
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
  uint32_t endedAtMs_ = 0;  // Momento en que se detuvo o falló.
  uint32_t runId_ = 0;
  CalArgs cal_{};
  uint32_t calStartMs_ = 0;
  bool testMode_ = false;  // Se apaga al reiniciar.
  uint32_t manualLastMs_ = 0;  // Último comando ManualSet.
};
