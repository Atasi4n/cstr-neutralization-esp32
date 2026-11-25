#pragma once
// Receta de una corrida: relación tiempo/caudal calculada previamente.
#include <cstdint>

struct Recipe {
  float pumpFlowLpm = 0.25f;       // caudal POR bomba (A y B iguales)
  uint32_t durationS = 1800;       // tiempo de BOMBEO (las pausas no cuentan)
  float citricM = 0.05f;           // [ácido cítrico] en la alimentación A
  float bicarbonateM = 0.15f;      // [NaHCO3] en la alimentación B
  float bottleCapacityL = 19.0f;   // capacidad del botellón de efluente
  float sweepAirLpm = 0.0f;        // aire de barrido (0 = sin barrido)

  uint32_t durationMs() const { return durationS * 1000UL; }

  bool operator==(const Recipe& o) const {
    return pumpFlowLpm == o.pumpFlowLpm && durationS == o.durationS && citricM == o.citricM &&
           bicarbonateM == o.bicarbonateM && bottleCapacityL == o.bottleCapacityL &&
           sweepAirLpm == o.sweepAirLpm;
  }
  bool operator!=(const Recipe& o) const { return !(*this == o); }
};
