#pragma once
// Comandos que el panel web empuja a la cola (no hay botones físicos en el montaje real).
// Nadie fuera de ReactorController mueve actuadores.
#include <cstdint>

#include "core/Recipe.h"

enum class CommandType : uint8_t {
  Start,         // Idle -> Running, Paused -> Running
  PauseStop,     // Running -> Paused, Paused -> Stopped, Calibrating/Manual -> Idle (abortar)
  Reset,         // Stopped/Fault -> Idle (operador vació y rellenó)
  SetRecipe,     // solo en Idle
  CalibratePump, // Idle -> Calibrating: una bomba encendida durante cal.seconds
  SetTestMode,   // solo en Idle. cal.value != 0: modo prueba (corre sin vigilar el pH)
  ManualSet,     // prueba de componentes (Idle/Manual): cal.target = máscara de relés
                 // (kRelayPumpA|B|Stirrer|Valve), cal.value != 0 enciende, 0 apaga

  // Configuración (solo en Idle). El controlador las reenvía a su ConfigHandler.
  PumpCalSet,    // cal.target, cal.seconds, cal.value = mL recogidos -> caudal de la bomba
  PumpCalClear,  // cal.target: olvidar el caudal (queda sin calibrar)
  PhCalCapture,  // cal.value = pH del buffer
  PhCalSave,
  PhCalClear,
};

// Relés para ManualSet (máscara en CalArgs::target).
constexpr uint8_t kRelayPumpA = 1u << 0;
constexpr uint8_t kRelayPumpB = 1u << 1;
constexpr uint8_t kRelayStirrer = 1u << 2;
constexpr uint8_t kRelayValve = 1u << 3;
constexpr uint8_t kRelayAll = kRelayPumpA | kRelayPumpB | kRelayStirrer | kRelayValve;

// Argumentos de calibración/configuración.
struct CalArgs {
  uint8_t target = 0;  // PumpId (0 A, 1 B)
  float seconds = 0.0f;
  float value = 0.0f;
};

// Tipo trivialmente copiable: viaja por valor en un xQueue de FreeRTOS.
struct Command {
  CommandType type = CommandType::Start;
  Recipe recipe{};  // solo con SetRecipe
  CalArgs cal{};    // calibración / configuración

  static Command of(CommandType t) {
    Command c;
    c.type = t;
    return c;
  }
  static Command setRecipe(const Recipe& r) {
    Command c;
    c.type = CommandType::SetRecipe;
    c.recipe = r;
    return c;
  }
  static Command withCal(CommandType t, const CalArgs& a) {
    Command c;
    c.type = t;
    c.cal = a;
    return c;
  }

  bool isConfig() const { return type >= CommandType::PumpCalSet; }
};

class CommandSource {
public:
  virtual bool pop(Command& out) = 0;  // no bloquea
  virtual ~CommandSource() = default;
};

class CommandSink {
public:
  virtual bool push(const Command& cmd) = 0;  // no bloquea; false si la cola está llena
  virtual ~CommandSink() = default;
};

// Aplica comandos de configuración (NVS, calibraciones). Lo implementa ReactorApp y se
// ejecuta en el loop principal, dentro de ReactorController::update().
class ConfigHandler {
public:
  virtual bool applyConfig(const Command& cmd) = 0;  // false = rechazado
  virtual ~ConfigHandler() = default;
};
