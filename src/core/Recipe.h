#pragma once
// Parámetros de una corrida: tiempo de bombeo, concentraciones y botellón.
#include <cstdint>

struct Recipe {
  uint32_t durationS = 1800;       // Tiempo de bombeo.
  float citricM = 0.05f;           // Ácido cítrico en la alimentación A.
  float bicarbonateM = 0.15f;      // NaHCO3 en la alimentación B.
  float bottleCapacityL = 19.0f;   // Capacidad del botellón de efluente.

  uint32_t durationMs() const { return durationS * 1000UL; }

  bool operator==(const Recipe& o) const {
    return durationS == o.durationS && citricM == o.citricM && bicarbonateM == o.bicarbonateM &&
           bottleCapacityL == o.bottleCapacityL;
  }
  bool operator!=(const Recipe& o) const { return !(*this == o); }
};
