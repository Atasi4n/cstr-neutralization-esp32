#pragma once
// Detecta las fallas de seguridad: pH y llenado del botellón.
#include <cstdint>

#include "core/FaultFlags.h"
#include "core/Interfaces.h"

struct SafetyConfig {
  uint32_t staleMs;          // Tiempo máximo sin lectura de pH.
  float effluentFraction;    // Fracción del botellón considerada llena.
};

class SafetyMonitor {
public:
  SafetyMonitor(const PhProbe& ph, const PumpActuator& pumpA, const PumpActuator& pumpB,
                SafetyConfig cfg);

  void begin(uint32_t nowMs);  // Reinicia el contador sin lectura.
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
