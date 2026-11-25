#pragma once
// Evalúa las condiciones de seguridad y devuelve las fallas ACTIVAS en este instante.
// No mueve actuadores: eso lo decide ReactorController.
#include <cstdint>

#include "core/FaultFlags.h"
#include "core/Interfaces.h"

struct SafetyConfig {
  uint32_t staleMs;          // tiempo máximo sin lectura válida de pH / CO2
  float effluentFraction;    // fracción del botellón que dispara EffluentFull
};

class SafetyMonitor {
public:
  // co2 es opcional (nullptr mientras no haya sensor de CO2 decidido).
  // railPresent.active() == true cuando hay 12 V en el riel de actuadores.
  SafetyMonitor(const BinaryInput& highLevel, const BinaryInput& railPresent, const Sensor& ph,
                const Sensor* co2, const FlowActuator& pumpA, const FlowActuator& pumpB,
                SafetyConfig cfg);

  void begin(uint32_t nowMs);  // arranca los contadores de "sin lectura"
  FaultFlags evaluate(uint32_t nowMs);

  void setBottleCapacityL(float liters) { bottleCapacityL_ = liters; }
  float effluentL() const;

private:
  const BinaryInput& highLevel_;
  const BinaryInput& railPresent_;
  const Sensor& ph_;
  const Sensor* co2_;
  const FlowActuator& pumpA_;
  const FlowActuator& pumpB_;
  SafetyConfig cfg_;
  float bottleCapacityL_ = 0.0f;
  uint32_t lastPhOkMs_ = 0;
  uint32_t lastCo2OkMs_ = 0;
};
