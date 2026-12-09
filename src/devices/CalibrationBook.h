#pragma once
// Puntos de calibración de pH tomados desde el panel (en RAM hasta "Guardar"):
// (pH del buffer, voltaje, temperatura) -> PhCalibration a la temperatura media.
// Las bombas no necesitan puntos: su calibración simple es una sola medición (PumpCalibration).
// Matemática pura (sin Arduino): se prueba en env:native.
#include <cstddef>
#include <cstdint>

#include "devices/PhCalibration.h"

struct PhCalPoint {
  float ph;
  float volts;
  float tempC;
};

class CalibrationBook {
public:
  static constexpr size_t kMaxPhPoints = 3;

  // Si ya hay un punto a menos de 0.5 unidades de pH, lo reemplaza (recaptura del mismo buffer).
  bool addPhPoint(float ph, float volts, float tempC);
  void clearPh() { phCount_ = 0; }
  bool fitPh(PhCalibration& out) const;
  size_t phPointCount() const { return phCount_; }
  const PhCalPoint& phPoint(size_t i) const { return ph_[i]; }

private:
  PhCalPoint ph_[kMaxPhPoints] = {};
  size_t phCount_ = 0;
};
