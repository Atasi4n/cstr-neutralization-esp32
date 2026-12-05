#include "core/ProcessCalculator.h"

#include <cmath>

#include "config/Constants.h"

using namespace constants;

const char* recipeErrorName(RecipeError e) {
  switch (e) {
    case RecipeError::None: return "ok";
    case RecipeError::InvalidFlow: return "caudal invalido";
    case RecipeError::InvalidDuration: return "duracion invalida";
    case RecipeError::InvalidConcentration: return "concentracion invalida";
    case RecipeError::InvalidCapacity: return "capacidad de botellon invalida";
    case RecipeError::InvalidAirFlow: return "caudal de aire invalido";
    case RecipeError::ExceedsBottle: return "el efluente supera la capacidad del botellon";
    case RecipeError::FlowAboveMax: return "caudal mayor al maximo de la bomba";
    case RecipeError::AirAboveMax: return "caudal de aire mayor al maximo de la bomba de aire";
  }
  return "?";
}

float ProcessCalculator::molarVolumeL(float tempC, float pressureAtm) {
  return kGasConstantLatm * (tempC + kKelvinOffset) / pressureAtm;
}

float ProcessCalculator::residenceTimeMin(float reactorVolumeL, float pumpFlowLpm) {
  const float total = 2.0f * pumpFlowLpm;
  return total > 0.0f ? reactorVolumeL / total : INFINITY;
}

float ProcessCalculator::approachFraction(float elapsedMin, float tauMin) {
  if (elapsedMin <= 0.0f || !(tauMin > 0.0f)) return 0.0f;
  return 1.0f - std::exp(-elapsedMin / tauMin);
}

ProcessPlan ProcessCalculator::plan(const Recipe& r, float reactorVolumeL, float gasTempC,
                                    float pressureAtm) {
  ProcessPlan p{};
  const float vm = molarVolumeL(gasTempC, pressureAtm);

  p.totalFlowLpm = 2.0f * r.pumpFlowLpm;
  p.residenceTimeMin = residenceTimeMin(reactorVolumeL, r.pumpFlowLpm);
  p.steadyStateMin = 3.0f * p.residenceTimeMin;
  p.durationMin = static_cast<float>(r.durationS) / 60.0f;
  p.residenceTimesInRun = p.residenceTimeMin > 0.0f ? p.durationMin / p.residenceTimeMin : 0.0f;

  p.feedAL = r.pumpFlowLpm * p.durationMin;
  p.feedBL = p.feedAL;
  p.effluentL = p.feedAL + p.feedBL;
  p.citricGrams = r.citricM * kMolarMassCitricAnhydrous * p.feedAL;
  p.bicarbonateGrams = r.bicarbonateM * kMolarMassBicarbonate * p.feedBL;

  // Reactivo limitante, en "equivalentes de CO2" por litro de alimentación.
  const float limitingPerFeedL = std::fmin(kCo2PerCitric * r.citricM, r.bicarbonateM);
  p.co2PerLiterEffluentMol = limitingPerFeedL / 2.0f;  // dilución 1:1 en el reactor
  p.co2RateMolMin = p.totalFlowLpm * p.co2PerLiterEffluentMol;
  p.co2RateMlMin = p.co2RateMolMin * vm * 1000.0f;

  // Todo lo alimentado reacciona (dentro del reactor o ya en el efluente).
  p.co2TotalMol = r.pumpFlowLpm * p.durationMin * limitingPerFeedL;
  p.co2TotalMl = p.co2TotalMol * vm * 1000.0f;

  // Lo que se lleva disuelto el efluente (más lo que queda en el reactor) no llega a la fase gas.
  const float dissolvedMol =
      std::fmin(kCo2DissolvedMolPerL, p.co2PerLiterEffluentMol) * (p.effluentL + reactorVolumeL);
  const float releasableMol = std::fmax(0.0f, p.co2TotalMol - dissolvedMol);
  p.co2ReleasableMl = releasableMol * vm * 1000.0f;
  return p;
}

RecipeError ProcessCalculator::validate(const Recipe& r, float reactorVolumeL,
                                        const FlowLimits& limits) {
  if (!(r.pumpFlowLpm > 0.0f) || !std::isfinite(r.pumpFlowLpm)) return RecipeError::InvalidFlow;
  if (r.durationS == 0 || r.durationS > kMaxRunDurationS) return RecipeError::InvalidDuration;
  if (!(r.citricM >= 0.0f) || !(r.bicarbonateM >= 0.0f) || !std::isfinite(r.citricM) ||
      !std::isfinite(r.bicarbonateM))
    return RecipeError::InvalidConcentration;
  if (!(r.bottleCapacityL > 0.0f) || !std::isfinite(r.bottleCapacityL))
    return RecipeError::InvalidCapacity;
  if (!(r.sweepAirLpm >= 0.0f) || !std::isfinite(r.sweepAirLpm)) return RecipeError::InvalidAirFlow;

  const ProcessPlan p = plan(r, reactorVolumeL);
  if (p.effluentL > kEffluentFaultFraction * r.bottleCapacityL) return RecipeError::ExceedsBottle;
  if (r.pumpFlowLpm > limits.maxPumpLpm) return RecipeError::FlowAboveMax;
  if (r.sweepAirLpm > 0.0f && r.sweepAirLpm > limits.maxAirLpm) return RecipeError::AirAboveMax;
  return RecipeError::None;
}
