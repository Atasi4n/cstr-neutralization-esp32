#include "devices/PumpCalibration.h"

#include <cmath>

float PumpCalibration::dutyFor(float lpm) const {
  if (!(lpm > 0.0f) || !valid()) return 0.0f;
  float duty = (lpm - b_) / a_;
  if (duty < minDuty_) duty = minDuty_;
  if (duty > 1.0f) duty = 1.0f;
  return duty;
}

float PumpCalibration::flowFor(float duty) const {
  if (!valid() || duty <= 0.0f || duty < minDuty_) return 0.0f;
  if (duty > 1.0f) duty = 1.0f;
  const float f = a_ * duty + b_;
  return f > 0.0f ? f : 0.0f;
}

bool PumpCalibration::fit(const CalibrationPoint* points, size_t n) {
  if (points == nullptr || n < 2) return false;
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (size_t i = 0; i < n; ++i) {
    sx += points[i].duty;
    sy += points[i].lpm;
    sxx += static_cast<double>(points[i].duty) * points[i].duty;
    sxy += static_cast<double>(points[i].duty) * points[i].lpm;
  }
  const double denom = n * sxx - sx * sx;
  if (std::fabs(denom) < 1e-9) return false;  // todos con el mismo duty
  const double a = (n * sxy - sx * sy) / denom;
  const double b = (sy - a * sx) / n;
  if (!(a > 0.0)) return false;
  a_ = static_cast<float>(a);
  b_ = static_cast<float>(b);
  return true;
}

float PumpCalibration::lpmFromCollected(float milliliters, float seconds) {
  if (!(seconds > 0.0f)) return 0.0f;
  return (milliliters / 1000.0f) / (seconds / 60.0f);
}
