#pragma once
// Bitmask de fallas de seguridad.
#include <cstdint>

enum class Fault : uint16_t {
  HighLevel = 1u << 0,     // flotador de nivel alto (o cable roto: cableado NC)
  PhStale = 1u << 1,       // pH sin lectura válida > N s
  Co2Stale = 1u << 2,      // CO2 sin lectura válida > N s
  RailLost = 1u << 3,      // caída del riel de 12 V de actuadores
  EffluentFull = 1u << 4,  // efluente >= 90 % de la capacidad del botellón
};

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
    case Fault::HighLevel: return "nivel alto";
    case Fault::PhStale: return "pH sin lectura";
    case Fault::Co2Stale: return "CO2 sin lectura";
    case Fault::RailLost: return "sin 12 V";
    case Fault::EffluentFull: return "botellon lleno";
  }
  return "?";
}
