// Implementación de la captura de puntos de calibración.

#include "devices/CalibrationBook.h"

#include <cmath>

bool CalibrationBook::addPhPoint(float ph, float volts, float tempC) {
  if (!std::isfinite(ph) || ph < 0.0f || ph > 14.0f || !std::isfinite(volts)) return false;
  if (!std::isfinite(tempC)) tempC = 25.0f;
  for (size_t i = 0; i < phCount_; ++i) {
    if (std::fabs(ph_[i].ph - ph) < 0.5f) {
      ph_[i] = {ph, volts, tempC};
      return true;
    }
  }
  if (phCount_ == kMaxPhPoints) return false;
  ph_[phCount_++] = {ph, volts, tempC};
  return true;
}

bool CalibrationBook::fitPh(PhCalibration& out) const {
  if (phCount_ < 2) return false;
  PhPoint pts[kMaxPhPoints];
  float tSum = 0.0f;
  for (size_t i = 0; i < phCount_; ++i) {
    pts[i] = {ph_[i].volts, ph_[i].ph};
    tSum += ph_[i].tempC;
  }
  PhCalibration cal;
  if (!cal.fit(pts, phCount_, tSum / static_cast<float>(phCount_))) return false;
  out = cal;
  return true;
}
