#pragma once
// Bitmask de fallas de seguridad.
// Bits libres: 0 (era el flotador), 2 (CO2 sin lectura) y 3 (sin 12 V), quitados en el montaje
// real. No se renumera para que la columna `faults` de los CSV viejos signifique lo mismo.
#include <cstdint>

enum class Fault : uint16_t {
  PhStale = 1u << 1,         // pH calibrado pero sin lectura válida > N s
  EffluentFull = 1u << 4,    // efluente >= 90 % de la capacidad del botellón
  PhNotCalibrated = 1u << 5, // la sonda de pH no tiene calibración guardada
};

// Fallas que el modo prueba ignora (correr sin pH para probar bombas, válvula y agitador).
constexpr uint16_t kPhFaultBits =
    static_cast<uint16_t>(Fault::PhStale) | static_cast<uint16_t>(Fault::PhNotCalibrated);

struct FaultFlags {
  uint16_t bits = 0;

  bool any() const { return bits != 0; }
  bool has(Fault f) const { return (bits & static_cast<uint16_t>(f)) != 0; }
  void set(Fault f) { bits |= static_cast<uint16_t>(f); }
  void merge(FaultFlags o) { bits |= o.bits; }
  void clear() { bits = 0; }
  bool operator==(const FaultFlags& o) const { return bits == o.bits; }
  bool operator!=(const FaultFlags& o) const { return bits != o.bits; }
};

inline const char* faultName(Fault f) {
  switch (f) {
    case Fault::PhStale: return "pH sin lectura";
    case Fault::EffluentFull: return "botellon lleno";
    case Fault::PhNotCalibrated: return "pH sin calibrar";
  }
  return "?";
}
