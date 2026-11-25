#include "core/SweepEstimator.h"

#include "config/Constants.h"

bool SweepEstimator::computeRate(float& rateMlMin) const {
  if (!sensor_.healthy()) return false;
  float x = sensor_.concentrationPct() / 100.0f;
  if (x < 0.0f) x = 0.0f;
  if (x > constants::kMaxCo2Fraction) x = constants::kMaxCo2Fraction;
  const float airMlMin = air_.flowLpm() * 1000.0f;
  rateMlMin = airMlMin * x / (1.0f - x);
  return true;
}
