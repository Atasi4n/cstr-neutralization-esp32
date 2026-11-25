#include "core/Co2Estimator.h"

void Co2EstimatorBase::update(uint32_t nowMs) {
  const uint32_t dtMs = haveLast_ ? nowMs - lastMs_ : 0;
  lastMs_ = nowMs;
  haveLast_ = true;

  float r = 0.0f;
  valid_ = computeRate(r);
  if (!valid_ || r < 0.0f) r = 0.0f;
  rate_ = r;
  cumulative_ += rate_ * (static_cast<float>(dtMs) / 60000.0f);
}
