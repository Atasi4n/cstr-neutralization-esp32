// Ajuste lineal y conversión de voltaje a pH.

#include "devices/PhCalibration.h"

#include <cmath>

namespace {
constexpr float kKelvin = 273.15f;
constexpr float kMinSlopeVPerPh = 0.005f;  // Una pendiente menor indica una sonda defectuosa.
}  // namespace

bool PhCalibration::fit(const PhPoint* points, size_t n, float calTempC) {
  if (points == nullptr || n < 2 || n > 3) return false;
  float minPh = points[0].ph, maxPh = points[0].ph;
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (size_t i = 0; i < n; ++i) {
    const double x = points[i].ph, y = points[i].volts;
    sx += x;
    sy += y;
    sxx += x * x;
    sxy += x * y;
    if (points[i].ph < minPh) minPh = points[i].ph;
    if (points[i].ph > maxPh) maxPh = points[i].ph;
  }
  if (maxPh - minPh < 1.0f) return false;
  const double denom = n * sxx - sx * sx;
  if (std::fabs(denom) < 1e-9) return false;
  const double m = (n * sxy - sx * sy) / denom;
  const double c = (sy - m * sx) / n;
  if (std::fabs(m) < kMinSlopeVPerPh) return false;
  set(static_cast<float>(m), static_cast<float>(c), calTempC);
  return true;
}

void PhCalibration::set(float slope, float offset, float calTempC) {
  m_ = slope;
  c_ = offset;
  calTempC_ = calTempC;
  valid_ = std::fabs(m_) >= kMinSlopeVPerPh;
}

float PhCalibration::phFor(float volts, float tempC) const {
  if (!valid_) return NAN;
  const float v7 = m_ * 7.0f + c_;
  const float mT = m_ * (tempC + kKelvin) / (calTempC_ + kKelvin);
  return 7.0f + (volts - v7) / mT;
}
