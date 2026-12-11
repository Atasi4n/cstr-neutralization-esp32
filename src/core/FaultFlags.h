#pragma once
// Fallas de seguridad representadas como máscara de bits.
#include <cstdint>

enum class Fault : uint16_t {
  PhStale = 1u << 1,         // pH sin lectura válida.
  EffluentFull = 1u << 4,    // Botellón de efluente lleno.
  PhNotCalibrated = 1u << 5, // Sonda de pH sin calibración.
};

// Fallas que el modo prueba ignora.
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
