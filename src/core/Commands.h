#pragma once
// Comandos que la web y los botones físicos empujan a la MISMA cola.
// Nadie fuera de ReactorController mueve actuadores.
#include <cstdint>

#include "core/Recipe.h"

enum class CommandType : uint8_t {
  Start,      // Idle -> Running, Paused -> Running
  PauseStop,  // Running -> Paused, Paused -> Stopped
  Reset,      // Stopped/Fault -> Idle (operador vació y rellenó)
  SetRecipe,  // solo en Idle
};

// Tipo trivialmente copiable: viaja por valor en un xQueue de FreeRTOS.
struct Command {
  CommandType type = CommandType::Start;
  Recipe recipe{};  // solo con SetRecipe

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
