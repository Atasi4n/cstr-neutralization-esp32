#pragma once
// Decodificación de la trama del DHT11 a partir de los instantes de sus flancos de BAJADA
// (capturados por interrupción). Sin Arduino: se prueba en env:native.
//
// Protocolo, después de que el ESP32 suelta la línea:
//   respuesta: 80 us bajo + 80 us alto
//   cada bit:  50 us bajo + 26-28 us alto ("0") o 70 us alto ("1")
//   fin:       50 us bajo y suelta
// Flancos de bajada: e0 = respuesta, e1..e40 = inicio de cada bit, e41 = fin.
// Bit i = duración e(i+2) − e(i+1): ~78 us -> 0, ~120 us -> 1.
// Trama: [HR entera, HR décima, T entera, T décima (bit 7 = negativa), suma de verificación].
#include <cstddef>
#include <cstdint>

namespace dht11 {

constexpr size_t kEdges = 42;
constexpr uint32_t kBitMinUs = 55;
constexpr uint32_t kBitThresholdUs = 98;
constexpr uint32_t kBitMaxUs = 180;

// false si faltan flancos o algún bit tiene duración imposible.
inline bool bytesFromEdges(const uint32_t* edgesUs, size_t n, uint8_t out[5]) {
  if (n < kEdges) return false;
  for (int k = 0; k < 5; ++k) out[k] = 0;
  for (size_t i = 0; i < 40; ++i) {
    const uint32_t d = edgesUs[i + 2] - edgesUs[i + 1];
    if (d < kBitMinUs || d > kBitMaxUs) return false;
    if (d > kBitThresholdUs) out[i / 8] |= static_cast<uint8_t>(0x80u >> (i % 8));
  }
  return true;
}

// false si la suma no coincide o la lectura está fuera de rango.
inline bool parse(const uint8_t b[5], float& tempC, float& humidityPct) {
  const uint8_t sum = static_cast<uint8_t>(b[0] + b[1] + b[2] + b[3]);
  if (sum != b[4]) return false;
  if (b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0) return false;  // línea pegada en bajo
  humidityPct = b[0] + (b[1] & 0x7F) * 0.1f;
  float t = b[2] + (b[3] & 0x7F) * 0.1f;
  if (b[3] & 0x80) t = -t;
  if (t < -20.0f || t > 60.0f || humidityPct > 100.0f) return false;
  tempC = t;
  return true;
}

}  // namespace dht11
