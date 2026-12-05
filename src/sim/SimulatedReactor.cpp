#include "sim/SimulatedReactor.h"

#include <cmath>

#include "core/ProcessCalculator.h"

SimulatedReactor::SimulatedReactor(const FlowActuator& pumpA, const FlowActuator& pumpB,
                                   const PowerActuator& stirrer, const FlowActuator* airPump,
                                   Params p)
    : pumpA_(pumpA), pumpB_(pumpB), stirrer_(stirrer), air_(airPump), p_(p) {
  ph_.cal_ = idealCalibration();
  reset();
}

namespace {
constexpr float kKelvin = 273.15f;

// Voltaje del módulo ideal: Nernst ∝ T, isopotencial en pH 7.
float moduleVolts(float ph, float tempC) {
  const float slope = SimulatedReactor::kModuleSlopeVPerPh * (tempC + kKelvin) / (25.0f + kKelvin);
  return SimulatedReactor::kModuleVoltsAtPh7 + slope * (ph - 7.0f);
}
}  // namespace

PhCalibration SimulatedReactor::idealCalibration() {
  PhCalibration c;
  // V = m·pH + c  con m = −0.18, V(7) = 2.5  ->  c = 2.5 + 0.18·7
  c.set(kModuleSlopeVPerPh, kModuleVoltsAtPh7 - kModuleSlopeVPerPh * 7.0f, 25.0f);
  return c;
}

void SimulatedReactor::setFault(SimFault f, bool on) {
  const uint8_t bit = static_cast<uint8_t>(f);
  if (on) faults_.fetch_or(bit);
  else faults_.fetch_and(static_cast<uint8_t>(~bit));
}

bool SimulatedReactor::SimPh::healthy() const {
  const float p = ph();
  return std::isfinite(p) && p >= 0.0f && p <= 14.0f;
}

float SimulatedReactor::SimPh::volts() const {
  return r_.has(SimFault::PhDead) ? NAN : r_.voltsRead_;
}

float SimulatedReactor::SimPh::ph() const {
  const float v = volts();
  if (!std::isfinite(v) || !cal_.valid()) return NAN;
  return cal_.phFor(v, r_.tReactor_);
}

void SimulatedReactor::reset() {
  a_ = b_ = dissolved_ = x_ = 0.0f;
  phTrue_ = computePh();
  voltsRead_ = moduleVolts(phTrue_, p_.ambientC);
  co2Read_ = releaseMlMin_ = 0.0f;
  tReactor_ = tFeed_ = p_.ambientC;
}

float SimulatedReactor::noise(float amplitude) {
  rng_ = rng_ * 1664525u + 1013904223u;  // LCG
  const float u = static_cast<float>(rng_ >> 8) / static_cast<float>(1u << 24);  // [0,1)
  return (2.0f * u - 1.0f) * amplitude;
}

float SimulatedReactor::computePh() const {
  const float e = 3.0f * a_ - b_;
  const float model = e >= 0.0f ? 6.3f - 3.9f * std::tanh(e / 0.01f)
                                : 6.3f + 1.9f * std::tanh(-e / 0.01f);
  // Casi agua destilada: ~5.8 (CO2 del aire), mezcla suave hacia el modelo.
  float w = (a_ + b_) / 0.005f;
  if (w > 1.0f) w = 1.0f;
  return 5.8f * (1.0f - w) + model * w;
}

void SimulatedReactor::update(uint32_t nowMs) {
  if (!haveLast_) {
    lastMs_ = nowMs;
    haveLast_ = true;
    return;
  }
  float dtMin = static_cast<float>(nowMs - lastMs_) / 60000.0f;
  lastMs_ = nowMs;
  if (dtMin <= 0.0f) return;
  if (dtMin > 0.05f) dtMin = 0.05f;  // estabilidad numérica si el loop se trabó

  const float V = p_.reactorVolumeL;
  const float qA = pumpA_.flowLpm();
  const float qB = pumpB_.flowLpm();
  const float q = qA + qB;  // rebose: sale lo que entra

  a_ += (qA * p_.feedCitricM - q * a_) / V * dtMin;
  b_ += (qB * p_.feedBicarbonateM - q * b_) / V * dtMin;

  // CO2: generación -> disuelto -> liberación a la fase gas.
  const float genMolMin = std::fmin(3.0f * qA * p_.feedCitricM, qB * p_.feedBicarbonateM);
  const float k = p_.releaseRatePerMin * (0.3f + stirrer_.power());
  const float excess = dissolved_ - p_.co2SaturationMolL;
  const float releaseMolMin = excess > 0.0f ? k * excess * V : 0.0f;
  dissolved_ += (genMolMin / V - q * dissolved_ / V - releaseMolMin / V) * dtMin;
  if (dissolved_ < 0.0f) dissolved_ = 0.0f;

  const float vm = ProcessCalculator::molarVolumeL(tReactor_, 1.0f);
  const float releaseLMin = releaseMolMin * vm;
  releaseMlMin_ = releaseLMin * 1000.0f;

  // Espacio de cabeza: entra CO2 liberado (+ aire), sale la mezcla.
  const float airLMin = air_ != nullptr ? air_->flowLpm() : 0.0f;
  x_ += (releaseLMin - x_ * (airLMin + releaseLMin)) / p_.headspaceL * dtMin;
  if (x_ < 0.0f) x_ = 0.0f;
  if (x_ > 1.0f) x_ = 1.0f;

  // Sensor: retraso de primer orden + ruido.
  const float alpha = dtMin * 60.0f / (p_.sensorLagS + dtMin * 60.0f);
  co2Read_ += alpha * (x_ - co2Read_);
  co2Read_ = std::fmax(0.0f, co2Read_ + noise(0.0005f));

  phTrue_ = computePh();
  const float buffer = buffer_.load();
  const float probePh = std::isfinite(buffer) ? buffer : phTrue_;
  voltsRead_ = moduleVolts(probePh + noise(0.01f), tReactor_);

  // Efecto térmico mínimo (~−0.2 °C en estado estable).
  const float target = p_.ambientC - 0.2f * (q > 0.0f ? 1.0f : 0.0f);
  tReactor_ += (target - tReactor_) * (dtMin / 3.0f);
  tFeed_ = p_.ambientC;
}
