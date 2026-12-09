#pragma once
// Modelo CSTR para desarrollar sin hardware (env:sim). Lee el caudal de las bombas
// (encendidas o no, con su caudal calibrado) y expone sensores simulados de pH y temperatura.
// Solo entra líquido al reactor con la válvula de salida abierta (Running): al calibrar, la
// bomba descarga en una probeta.
// Sin Arduino: también compila en env:native.
//
// Modelo (mezcla perfecta, reacción instantánea):
//   da/dt = (Q_A·C_A − Q·a)/V      db/dt = (Q_B·C_B − Q·b)/V        (a, b: especies totales)
//   exceso ácido e = 3a − b  ->  pH ≈ 6.3 − 3.9·tanh(e/0.01) (ácido) | 6.3 + 1.9·tanh(−e/0.01)
// La sonda de pH simulada entrega el VOLTAJE del módulo (ideal: 2.5 V en pH 7, −0.18 V/pH a 25 °C,
// pendiente de Nernst ∝ T) y aplica una PhCalibration, igual que la real.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>

#include "core/Interfaces.h"
#include "devices/CalibratedPhProbe.h"
#include "sim/SimFaults.h"

class SimulatedReactor : public SimFaultControl {
public:
  struct Params {
    float reactorVolumeL = 2.5f;
    float feedCitricM = 0.05f;
    float feedBicarbonateM = 0.15f;
    float ambientC = 25.0f;
  };

  // Módulo de pH ideal (lo que una calibración perfecta recuperaría).
  static constexpr float kModuleVoltsAtPh7 = 2.5f;
  static constexpr float kModuleSlopeVPerPh = -0.18f;  // a 25 °C

  SimulatedReactor(const PumpActuator& pumpA, const PumpActuator& pumpB,
                   const ValveActuator& valve, Params p);
  SimulatedReactor(const PumpActuator& pumpA, const PumpActuator& pumpB, const ValveActuator& valve)
      : SimulatedReactor(pumpA, pumpB, valve, Params{}) {}

  void setFeeds(float citricM, float bicarbonateM) {
    p_.feedCitricM = citricM;
    p_.feedBicarbonateM = bicarbonateM;
  }
  void reset();  // agua destilada recién cargada
  void update(uint32_t nowMs);

  CalibratedPhProbe& ph() { return ph_; }
  TemperatureProbes& temps() { return temps_; }

  // SimFaultControl
  void setFault(SimFault f, bool on) override;
  uint8_t faults() const override { return faults_.load(); }
  void setProbeBuffer(float ph) override { buffer_.store(ph); }
  float probeBuffer() const override { return buffer_.load(); }

  // Valor "verdadero" del modelo (diagnóstico).
  float truePh() const { return phTrue_; }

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
      // Como el hardware real: un solo DHT11 (reactor); sin sondas en las alimentaciones.
      return role == TempRole::Reactor ? r_.tReactor_ : NAN;
    }
    SimulatedReactor& r_;
  };

  const PumpActuator& pumpA_;
  const PumpActuator& pumpB_;
  const ValveActuator& valve_;
  Params p_;

  SimPh ph_{*this};
  SimTemps temps_{*this};
  std::atomic<uint8_t> faults_{0};
  std::atomic<float> buffer_{std::numeric_limits<float>::quiet_NaN()};

  float a_ = 0, b_ = 0;
  float phTrue_ = 5.8f, voltsRead_ = 2.5f;
  float tReactor_ = 25.0f;
  uint32_t lastMs_ = 0;
  bool haveLast_ = false;
  uint32_t rng_ = 0x12345678u;
};
