#pragma once
// Comandos que la web y los botones físicos empujan a la MISMA cola.
// Nadie fuera de ReactorController mueve actuadores.
#include <cstdint>

#include "core/Recipe.h"

enum class CommandType : uint8_t {
  Start,         // Idle -> Running, Paused -> Running
  PauseStop,     // Running -> Paused, Paused -> Stopped, Calibrating -> Idle (abortar)
  Reset,         // Stopped/Fault -> Idle (operador vació y rellenó)
  SetRecipe,     // solo en Idle
  CalibratePump, // Idle -> Calibrating: una bomba a duty fijo durante cal.seconds

  // Configuración (solo en Idle). El controlador las reenvía a su ConfigHandler.
  PumpCalPoint,  // cal.target, cal.duty, cal.seconds, cal.value = mL recogidos
  PumpCalSave,   // cal.target, cal.duty = duty mínimo de arranque
  PumpCalClear,  // cal.target
  PhCalCapture,  // cal.value = pH del buffer
  PhCalSave,
  PhCalClear,
  TempAssign,    // cal.target = TempRole, cal.address = dirección OneWire
};

// Argumentos de calibración/configuración.
struct CalArgs {
  uint8_t target = 0;  // PumpId (0 A, 1 B, 2 aire) o TempRole
  float duty = 0.0f;
  float seconds = 0.0f;
  float value = 0.0f;
  uint8_t address[8] = {};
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

  bool isConfig() const { return type >= CommandType::PumpCalPoint; }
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
