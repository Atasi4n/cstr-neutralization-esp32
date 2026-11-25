#pragma once
// Arquitectura B: sensor de flujo de gas en la salida (+ NDIR 0–100 % opcional para pureza).
// No altera el pH. Al inicio mide aire mientras se purga el espacio de cabeza: el sensor de
// pureza corrige ese transitorio.
#include "core/Co2Estimator.h"
#include "core/Interfaces.h"

class DirectFlowEstimator : public Co2EstimatorBase {
public:
  explicit DirectFlowEstimator(const GasFlowSensor& flow, const GasSensor* purity = nullptr)
      : flow_(flow), purity_(purity) {}

protected:
  bool computeRate(float& rateMlMin) const override;

private:
  const GasFlowSensor& flow_;
  const GasSensor* purity_;
};
