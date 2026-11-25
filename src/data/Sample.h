#pragma once
// Muestra compacta de 1 Hz para el panel, el buffer circular y el CSV.
// NAN = sin lectura válida.
#include <cstdint>

struct Sample {
  uint32_t tMs;          // millis() al armar la muestra
  uint32_t pumpedMs;     // tiempo de bombeo de la corrida
  float ph;
  float tReactorC;
  float tFeedAC;
  float tFeedBC;
  float co2Pct;
  float co2RateMlMin;
  float co2CumulativeMl;
  float flowALpm;
  float flowBLpm;
  uint8_t state;         // State
  uint16_t faults;       // FaultFlags::bits
};
