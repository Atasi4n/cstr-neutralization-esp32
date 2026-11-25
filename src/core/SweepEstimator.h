#pragma once
// Arquitectura A: barrido del espacio de cabeza con aire de caudal conocido + NDIR en %.
//   Q_CO2 = Q_aire · x / (1 − x)
// Contra: arrastra CO2 disuelto y sube el pH.
#include "core/Co2Estimator.h"
#include "core/Interfaces.h"

class SweepEstimator : public Co2EstimatorBase {
public:
  SweepEstimator(const GasSensor& sensor, const FlowActuator& airPump)
      : sensor_(sensor), air_(airPump) {}

protected:
  bool computeRate(float& rateMlMin) const override;

private:
  const GasSensor& sensor_;
  const FlowActuator& air_;
};
