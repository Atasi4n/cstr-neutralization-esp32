#include "devices/CalibrationBook.h"

#include <cmath>

bool CalibrationBook::addPumpPoint(uint8_t pump, float duty, float seconds, float milliliters) {
  if (pump >= kPumps || !(duty > 0.0f) || duty > 1.0f || !(seconds > 0.0f) ||
      !(milliliters >= 0.0f) || !std::isfinite(milliliters))
    return false;
  const CalibrationPoint p{duty, PumpCalibration::lpmFromCollected(milliliters, seconds)};
  size_t& n = pumpCount_[pump];
  if (n == kMaxPumpPoints) {  // descarta el más viejo
    for (size_t i = 1; i < n; ++i) pump_[pump][i - 1] = pump_[pump][i];
    --n;
  }
  pump_[pump][n++] = p;
  return true;
}

void CalibrationBook::clearPump(uint8_t pump) {
  if (pump < kPumps) pumpCount_[pump] = 0;
}

bool CalibrationBook::fitPump(uint8_t pump, float minDuty, PumpCalibration& out) const {
  if (pump >= kPumps || !(minDuty >= 0.0f) || minDuty >= 1.0f) return false;
  PumpCalibration cal = out;
  if (!cal.fit(pump_[pump], pumpCount_[pump])) return false;
  cal.setMinDuty(minDuty);
  out = cal;
  return true;
}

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
