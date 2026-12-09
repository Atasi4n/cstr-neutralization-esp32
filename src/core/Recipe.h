#pragma once
// Receta de una corrida. Las bombas son de velocidad fija: su caudal sale de la calibración
// (medido a mano), no de la receta. La receta fija el TIEMPO de bombeo y las concentraciones.
#include <cstdint>

struct Recipe {
  uint32_t durationS = 1800;       // tiempo de BOMBEO (las pausas no cuentan)
  float citricM = 0.05f;           // [ácido cítrico] en la alimentación A
  float bicarbonateM = 0.15f;      // [NaHCO3] en la alimentación B
  float bottleCapacityL = 19.0f;   // capacidad del botellón de efluente

  uint32_t durationMs() const { return durationS * 1000UL; }

  bool operator==(const Recipe& o) const {
    return durationS == o.durationS && citricM == o.citricM && bicarbonateM == o.bicarbonateM &&
           bottleCapacityL == o.bottleCapacityL;
  }
  bool operator!=(const Recipe& o) const { return !(*this == o); }
};
