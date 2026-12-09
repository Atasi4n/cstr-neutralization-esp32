#pragma once
// Evalúa las condiciones de seguridad y devuelve las fallas ACTIVAS en este instante.
// No mueve actuadores: eso lo decide ReactorController.
// Sin flotador, sin detección de 12 V y sin sensor de CO2 (montaje real): solo pH y botellón.
#include <cstdint>

#include "core/FaultFlags.h"
#include "core/Interfaces.h"

struct SafetyConfig {
  uint32_t staleMs;          // tiempo máximo sin lectura válida de pH
  float effluentFraction;    // fracción del botellón que dispara EffluentFull
};

class SafetyMonitor {
public:
  SafetyMonitor(const PhProbe& ph, const PumpActuator& pumpA, const PumpActuator& pumpB,
                SafetyConfig cfg);

  void begin(uint32_t nowMs);  // arranca el contador de "sin lectura"
  FaultFlags evaluate(uint32_t nowMs);

  void setBottleCapacityL(float liters) { bottleCapacityL_ = liters; }
  float effluentL() const;

private:
  const PhProbe& ph_;
  const PumpActuator& pumpA_;
  const PumpActuator& pumpB_;
  SafetyConfig cfg_;
  float bottleCapacityL_ = 0.0f;
  uint32_t lastPhOkMs_ = 0;
};
