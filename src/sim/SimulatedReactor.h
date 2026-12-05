#pragma once
// Modelo CSTR para desarrollar sin hardware (env:sim). Lee los caudales comandados de las
// bombas y expone sensores simulados de pH, temperatura y CO2 (%Vol en el espacio de cabeza).
// Sin Arduino: también compila en env:native.
//
// Modelo (mezcla perfecta, reacción instantánea):
//   da/dt = (Q_A·C_A − Q·a)/V      db/dt = (Q_B·C_B − Q·b)/V        (a, b: especies totales)
//   exceso ácido e = 3a − b  ->  pH ≈ 6.3 − 3.9·tanh(e/0.01) (ácido) | 6.3 + 1.9·tanh(−e/0.01)
//   CO2 generado = min(3·Q_A·C_A, Q_B·C_B); disuelto con sobresaturación que se libera con
//   constante k (mayor con agitación); espacio de cabeza barrido con aire.
// La sonda de pH simulada entrega VOLTAJE (módulo ideal: 2.5 V en pH 7, −0.18 V/pH a 25 °C,
// pendiente de Nernst ∝ T) y aplica una PhCalibration, igual que la real.
#include <atomic>
#include <cstdint>
#include <limits>

#include "core/Interfaces.h"
#include "devices/CalibratedPhProbe.h"
#include "sim/SimFaults.h"

class SimulatedReactor : public SimFaultControl {
public:
  struct Params {
    float reactorVolumeL = 2.5f;
    float headspaceL = 1.5f;
    float feedCitricM = 0.05f;
    float feedBicarbonateM = 0.15f;
    float co2SaturationMolL = 0.03f;
    float releaseRatePerMin = 2.0f;  // con agitación a potencia 1
    float sensorLagS = 30.0f;        // respuesta del NDIR + línea de gas
    float ambientC = 25.0f;
  };

  // Módulo de pH ideal (lo que una calibración perfecta recuperaría).
  static constexpr float kModuleVoltsAtPh7 = 2.5f;
  static constexpr float kModuleSlopeVPerPh = -0.18f;  // a 25 °C

  SimulatedReactor(const FlowActuator& pumpA, const FlowActuator& pumpB,
                   const PowerActuator& stirrer, const FlowActuator* airPump, Params p);
  SimulatedReactor(const FlowActuator& pumpA, const FlowActuator& pumpB,
                   const PowerActuator& stirrer, const FlowActuator* airPump)
      : SimulatedReactor(pumpA, pumpB, stirrer, airPump, Params{}) {}

  void setFeeds(float citricM, float bicarbonateM) {
    p_.feedCitricM = citricM;
    p_.feedBicarbonateM = bicarbonateM;
  }
  void reset();  // agua destilada recién cargada
  void update(uint32_t nowMs);

  CalibratedPhProbe& ph() { return ph_; }
  TemperatureProbes& temps() { return temps_; }
  GasSensor& co2() { return co2_; }
  BinaryInput& highLevel() { return level_; }
  BinaryInput& railPresent() { return rail_; }

  // SimFaultControl
  void setFault(SimFault f, bool on) override;
  uint8_t faults() const override { return faults_.load(); }
  void setProbeBuffer(float ph) override { buffer_.store(ph); }
  float probeBuffer() const override { return buffer_.load(); }

  // Valores "verdaderos" del modelo (diagnóstico).
  float truePh() const { return phTrue_; }
  float headspaceCo2Fraction() const { return x_; }
  float releaseMlMin() const { return releaseMlMin_; }

  // Calibración que recupera exactamente el módulo ideal.
  static PhCalibration idealCalibration();

private:
  float noise(float amplitude);  // uniforme en [−amplitude, amplitude]
  float computePh() const;
  bool has(SimFault f) const { return (faults_.load() & static_cast<uint8_t>(f)) != 0; }

  struct SimPh : CalibratedPhProbe {
    explicit SimPh(SimulatedReactor& r) : r_(r) {}
    bool begin() override { return true; }
    void update(uint32_t) override {}
    bool healthy() const override;
    float ph() const override;
    float volts() const override;
    void setCalibration(const PhCalibration& cal) override { cal_ = cal; }
    const PhCalibration& calibration() const override { return cal_; }
    SimulatedReactor& r_;
    PhCalibration cal_;
  };
  struct SimTemps : TemperatureProbes {
    explicit SimTemps(SimulatedReactor& r) : r_(r) {}
    bool begin() override { return true; }
    void update(uint32_t) override {}
    bool healthy() const override { return true; }
    float tempC(TempRole role) const override {
      return role == TempRole::Reactor ? r_.tReactor_ : r_.tFeed_;
    }
    SimulatedReactor& r_;
  };
  struct SimCo2 : GasSensor {
    explicit SimCo2(SimulatedReactor& r) : r_(r) {}
    bool begin() override { return true; }
    void update(uint32_t) override {}
    bool healthy() const override { return true; }
    float concentrationPct() const override { return r_.co2Read_ * 100.0f; }
    SimulatedReactor& r_;
  };
  struct SimInput : BinaryInput {
    SimInput(SimulatedReactor& r, SimFault f, bool activeWhenFault)
        : r_(r), f_(f), activeWhenFault_(activeWhenFault) {}
    bool active() const override { return r_.has(f_) == activeWhenFault_; }
    SimulatedReactor& r_;
    SimFault f_;
    bool activeWhenFault_;
  };

  const FlowActuator& pumpA_;
  const FlowActuator& pumpB_;
  const PowerActuator& stirrer_;
  const FlowActuator* air_;
  Params p_;

  SimPh ph_{*this};
  SimTemps temps_{*this};
  SimCo2 co2_{*this};
  SimInput level_{*this, SimFault::HighLevel, true};
  SimInput rail_{*this, SimFault::RailLost, false};
  std::atomic<uint8_t> faults_{0};
  std::atomic<float> buffer_{std::numeric_limits<float>::quiet_NaN()};

  float a_ = 0, b_ = 0, dissolved_ = 0, x_ = 0;
  float phTrue_ = 5.8f, voltsRead_ = 2.5f;
  float co2Read_ = 0, releaseMlMin_ = 0;
  float tReactor_ = 25.0f, tFeed_ = 25.0f;
  uint32_t lastMs_ = 0;
  bool haveLast_ = false;
  uint32_t rng_ = 0x12345678u;
};
