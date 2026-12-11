// Implementación de los cálculos del proceso.

#include "core/ProcessCalculator.h"

#include <cmath>

#include "config/Constants.h"

using namespace constants;

const char* recipeErrorName(RecipeError e) {
  switch (e) {
    case RecipeError::None: return "ok";
    case RecipeError::PumpNotCalibrated: return "bombas sin calibrar";
    case RecipeError::InvalidDuration: return "duracion invalida";
    case RecipeError::InvalidConcentration: return "concentracion invalida";
    case RecipeError::InvalidCapacity: return "capacidad de botellon invalida";
    case RecipeError::ExceedsBottle: return "el efluente supera la capacidad del botellon";
  }
  return "?";
}

float ProcessCalculator::residenceTimeMin(float reactorVolumeL, float totalFlowLpm) {
  return totalFlowLpm > 0.0f ? reactorVolumeL / totalFlowLpm : INFINITY;
}

float ProcessCalculator::approachFraction(float elapsedMin, float tauMin) {
  if (elapsedMin <= 0.0f || !(tauMin > 0.0f)) return 0.0f;
  return 1.0f - std::exp(-elapsedMin / tauMin);
}

ProcessPlan ProcessCalculator::plan(const Recipe& r, const PumpFlows& flows,
                                    float reactorVolumeL) {
  ProcessPlan p{};
  p.flowALpm = flows.aLpm > 0.0f ? flows.aLpm : 0.0f;
  p.flowBLpm = flows.bLpm > 0.0f ? flows.bLpm : 0.0f;
  p.totalFlowLpm = p.flowALpm + p.flowBLpm;
  p.residenceTimeMin = residenceTimeMin(reactorVolumeL, p.totalFlowLpm);
  p.steadyStateMin = 3.0f * p.residenceTimeMin;
  p.durationMin = static_cast<float>(r.durationS) / 60.0f;
  p.residenceTimesInRun =
      std::isfinite(p.residenceTimeMin) && p.residenceTimeMin > 0.0f
          ? p.durationMin / p.residenceTimeMin
          : 0.0f;

  p.feedAL = p.flowALpm * p.durationMin;
  p.feedBL = p.flowBLpm * p.durationMin;
  p.effluentL = p.feedAL + p.feedBL;
  p.citricGrams = r.citricM * kMolarMassCitricAnhydrous * p.feedAL;
  p.bicarbonateGrams = r.bicarbonateM * kMolarMassBicarbonate * p.feedBL;

  const float acidEq = kBicarbonatePerCitric * r.citricM * p.flowALpm;  // mol/min de NaHCO3 necesarios.
  const float baseIn = r.bicarbonateM * p.flowBLpm;                     // mol/min de NaHCO3 que entran.
  p.stoichRatio = acidEq > 0.0f ? baseIn / acidEq : NAN;

  const float mean = 0.5f * p.totalFlowLpm;
  p.flowImbalance = mean > 0.0f ? std::fabs(p.flowALpm - p.flowBLpm) / mean : 0.0f;
  return p;
}

RecipeError ProcessCalculator::validate(const Recipe& r, const PumpFlows& flows,
                                        float reactorVolumeL) {
  // Primero se validan los campos de la receta.
  if (r.durationS == 0 || r.durationS > kMaxRunDurationS) return RecipeError::InvalidDuration;
  if (!(r.citricM >= 0.0f) || !(r.bicarbonateM >= 0.0f) || !std::isfinite(r.citricM) ||
      !std::isfinite(r.bicarbonateM))
    return RecipeError::InvalidConcentration;
  if (!(r.bottleCapacityL > 0.0f) || !std::isfinite(r.bottleCapacityL))
    return RecipeError::InvalidCapacity;
  if (!(flows.aLpm > 0.0f) || !(flows.bLpm > 0.0f) || !std::isfinite(flows.aLpm) ||
      !std::isfinite(flows.bLpm))
    return RecipeError::PumpNotCalibrated;

  const ProcessPlan p = plan(r, flows, reactorVolumeL);
  if (p.effluentL > kEffluentFaultFraction * r.bottleCapacityL) return RecipeError::ExceedsBottle;
  return RecipeError::None;
}
