#pragma once
// Comandos que la interfaz envía al controlador del reactor.
#include <cstdint>

#include "core/Recipe.h"

enum class CommandType : uint8_t {
  Start,         // Inicia o reanuda.
  PauseStop,     // Pausa, detiene o aborta.
  Reset,         // Vuelve a espera tras vaciar y rellenar.
  SetRecipe,     // Solo en espera.
  CalibratePump, // Enciende una bomba durante cal.seconds.
  SetTestMode,   // cal.value distinto de 0 activa el modo prueba.
  ManualSet,     // Prueba de componentes: cal.target es la máscara de relés,
                 // cal.value enciende o apaga.

  // Configuración, solo en espera.
  PumpCalSet,    // Guarda el caudal: cal.value son los mL recogidos.
  PumpCalClear,  // Borra el caudal de una bomba.
  PhCalCapture,  // cal.value es el pH del buffer.
  PhCalSave,
  PhCalClear,
};

// Máscara de relés para ManualSet.
constexpr uint8_t kRelayPumpA = 1u << 0;
constexpr uint8_t kRelayPumpB = 1u << 1;
constexpr uint8_t kRelayStirrer = 1u << 2;
constexpr uint8_t kRelayValve = 1u << 3;
constexpr uint8_t kRelayAll = kRelayPumpA | kRelayPumpB | kRelayStirrer | kRelayValve;

// Argumentos de calibración y configuración.
struct CalArgs {
  uint8_t target = 0;  // Bomba: 0 es A, 1 es B.
  float seconds = 0.0f;
  float value = 0.0f;
};

// Orden que viaja por la cola.
struct Command {
  CommandType type = CommandType::Start;
  Recipe recipe{};  // Solo con SetRecipe.
  CalArgs cal{};    // Calibración y configuración.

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
  virtual bool pop(Command& out) = 0;  // No bloquea.
  virtual ~CommandSource() = default;
};

class CommandSink {
public:
  virtual bool push(const Command& cmd) = 0;  // No bloquea. Devuelve false si la cola está llena.
  virtual ~CommandSink() = default;
};

// Aplica los comandos de configuración.
class ConfigHandler {
public:
  virtual bool applyConfig(const Command& cmd) = 0;  // Devuelve false si se rechaza.
  virtual ~ConfigHandler() = default;
};
