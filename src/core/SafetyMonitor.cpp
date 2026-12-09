#include "core/SafetyMonitor.h"

SafetyMonitor::SafetyMonitor(const PhProbe& ph, const PumpActuator& pumpA,
                             const PumpActuator& pumpB, SafetyConfig cfg)
    : ph_(ph), pumpA_(pumpA), pumpB_(pumpB), cfg_(cfg) {}

void SafetyMonitor::begin(uint32_t nowMs) { lastPhOkMs_ = nowMs; }

float SafetyMonitor::effluentL() const {
  return pumpA_.dispensedLiters() + pumpB_.dispensedLiters();
}

FaultFlags SafetyMonitor::evaluate(uint32_t nowMs) {
  FaultFlags f;

  // Sin calibración no hay pH aunque el módulo entregue voltaje: es otra falla (y otro remedio).
  // El contador de "sin lectura" arranca recién cuando hay calibración.
  if (!ph_.calibrated()) {
    f.set(Fault::PhNotCalibrated);
    lastPhOkMs_ = nowMs;
  } else if (ph_.healthy()) {
    lastPhOkMs_ = nowMs;
  } else if (nowMs - lastPhOkMs_ > cfg_.staleMs) {
    f.set(Fault::PhStale);
  }

  if (bottleCapacityL_ > 0.0f && effluentL() >= cfg_.effluentFraction * bottleCapacityL_)
    f.set(Fault::EffluentFull);

  return f;
}
