// Cálculo del caudal a partir de una medición.

#include "devices/PumpCalibration.h"

#include <cmath>

float PumpCalibration::lpmFromCollected(float milliliters, float seconds) {
  if (!(seconds > 0.0f) || !(milliliters > 0.0f) || !std::isfinite(milliliters) ||
      !std::isfinite(seconds))
    return 0.0f;
  return (milliliters / 1000.0f) / (seconds / 60.0f);
}

bool PumpCalibration::fromCollected(float milliliters, float seconds, PumpCalibration& out) {
  const float lpm = lpmFromCollected(milliliters, seconds);
  if (!(lpm > 0.0f)) return false;
  out = PumpCalibration(lpm);
  return true;
}
