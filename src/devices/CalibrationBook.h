#pragma once
// Reúne los puntos de calibración de pH antes de guardarlos.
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

  // Un punto del mismo buffer reemplaza al anterior.
  bool addPhPoint(float ph, float volts, float tempC);
  void clearPh() { phCount_ = 0; }
  bool fitPh(PhCalibration& out) const;
  size_t phPointCount() const { return phCount_; }
  const PhCalPoint& phPoint(size_t i) const { return ph_[i]; }

private:
  PhCalPoint ph_[kMaxPhPoints] = {};
  size_t phCount_ = 0;
};
