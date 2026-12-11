#pragma once
// Muestra periódica del proceso para el panel y el CSV. NAN indica sin lectura.
#include <cstdint>

struct Sample {
  uint32_t tMs;          // Momento de la muestra.
  uint32_t pumpedMs;     // Tiempo de bombeo.
  float ph;
  float tReactorC;
  float tFeedAC;
  float tFeedBC;
  float flowALpm;
  float flowBLpm;
  uint8_t state;         // State
  uint16_t faults;       // FaultFlags::bits
};
