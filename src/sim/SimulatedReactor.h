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
#include <cstdint>

#include "core/Interfaces.h"

class SimulatedReactor {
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

  PhProbe& ph() { return ph_; }
  TemperatureProbes& temps() { return temps_; }
  GasSensor& co2() { return co2_; }

  // Valores "verdaderos" del modelo (diagnóstico).
  float truePh() const { return phTrue_; }
  float headspaceCo2Fraction() const { return x_; }
  float releaseMlMin() const { return releaseMlMin_; }

private:
  float noise(float amplitude);  // uniforme en [−amplitude, amplitude]
  float computePh() const;

  struct SimPh : PhProbe {
    explicit SimPh(SimulatedReactor& r) : r_(r) {}
    bool begin() override { return true; }
    void update(uint32_t) override {}
    bool healthy() const override { return true; }
    float ph() const override { return r_.phRead_; }
    SimulatedReactor& r_;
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

  const FlowActuator& pumpA_;
  const FlowActuator& pumpB_;
  const PowerActuator& stirrer_;
  const FlowActuator* air_;
  Params p_;

  SimPh ph_{*this};
  SimTemps temps_{*this};
  SimCo2 co2_{*this};

  float a_ = 0, b_ = 0, dissolved_ = 0, x_ = 0;
  float phTrue_ = 5.8f, phRead_ = 5.8f;
  float co2Read_ = 0, releaseMlMin_ = 0;
  float tReactor_ = 25.0f, tFeed_ = 25.0f;
  uint32_t lastMs_ = 0;
  bool haveLast_ = false;
  uint32_t rng_ = 0x12345678u;
};
