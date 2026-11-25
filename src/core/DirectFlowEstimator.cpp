#include "core/DirectFlowEstimator.h"

bool DirectFlowEstimator::computeRate(float& rateMlMin) const {
  if (!flow_.healthy()) return false;
  float fraction = 1.0f;
  if (purity_ != nullptr) {
    if (!purity_->healthy()) return false;
    fraction = purity_->concentrationPct() / 100.0f;
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
  }
  rateMlMin = flow_.flowMlMin() * fraction;
  return true;
}
