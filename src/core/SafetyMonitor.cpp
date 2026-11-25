#include "core/SafetyMonitor.h"

SafetyMonitor::SafetyMonitor(const BinaryInput& highLevel, const BinaryInput& railPresent,
                             const Sensor& ph, const Sensor* co2, const FlowActuator& pumpA,
                             const FlowActuator& pumpB, SafetyConfig cfg)
    : highLevel_(highLevel),
      railPresent_(railPresent),
      ph_(ph),
      co2_(co2),
      pumpA_(pumpA),
      pumpB_(pumpB),
      cfg_(cfg) {}

void SafetyMonitor::begin(uint32_t nowMs) {
  lastPhOkMs_ = nowMs;
  lastCo2OkMs_ = nowMs;
}

float SafetyMonitor::effluentL() const {
  return pumpA_.dispensedLiters() + pumpB_.dispensedLiters();
}

FaultFlags SafetyMonitor::evaluate(uint32_t nowMs) {
  FaultFlags f;

  if (highLevel_.active()) f.set(Fault::HighLevel);
  if (!railPresent_.active()) f.set(Fault::RailLost);

  if (ph_.healthy()) lastPhOkMs_ = nowMs;
  else if (nowMs - lastPhOkMs_ > cfg_.staleMs) f.set(Fault::PhStale);

  if (co2_ != nullptr) {
    if (co2_->healthy()) lastCo2OkMs_ = nowMs;
    else if (nowMs - lastCo2OkMs_ > cfg_.staleMs) f.set(Fault::Co2Stale);
  }

  if (bottleCapacityL_ > 0.0f && effluentL() >= cfg_.effluentFraction * bottleCapacityL_)
    f.set(Fault::EffluentFull);

  return f;
}
