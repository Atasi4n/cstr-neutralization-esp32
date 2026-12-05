#pragma once
// Interfaces base entre dominio y dispositivos (inversión de dependencias).
// El dominio solo conoce estas abstracciones; cambiar de modelo de sensor o bomba
// es agregar una implementación en devices/ y cambiar una línea en ReactorApp.
#include <cmath>
#include <cstdint>

// ── Sensores ─────────────────────────────────────────────────
class Sensor {
public:
  virtual bool begin() = 0;
  virtual void update(uint32_t nowMs) = 0;  // NUNCA bloquea
  virtual bool healthy() const = 0;         // lectura reciente y en rango
  virtual ~Sensor() = default;
};

// Sensor de concentración de gas (NDIR en %Vol).
class GasSensor : public Sensor {
public:
  virtual float concentrationPct() const = 0;
};

// Sensor de flujo de gas (arquitectura B, flujo directo).
class GasFlowSensor : public Sensor {
public:
  virtual float flowMlMin() const = 0;
};

// Sonda de pH ya calibrada y compensada en temperatura.
class PhProbe : public Sensor {
public:
  virtual float ph() const = 0;  // NAN sin lectura válida
};

// Sondas de temperatura del sistema.
enum class TempRole : uint8_t { Reactor = 0, FeedA = 1, FeedB = 2 };
constexpr uint8_t kTempRoleCount = 3;

class TemperatureProbes : public Sensor {
public:
  virtual float tempC(TempRole role) const = 0;  // NAN si la sonda no existe o falló
  // healthy() == la sonda del REACTOR tiene lectura reciente
};

// Sin medición de temperatura: siempre NAN (el pH usa 25 °C de referencia).
class NoTemperatureProbes : public TemperatureProbes {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return true; }
  float tempC(TempRole) const override { return NAN; }
};

// Entrada binaria ya filtrada (antirrebote) en términos de dominio.
class BinaryInput {
public:
  virtual bool active() const = 0;
  virtual ~BinaryInput() = default;
};

// ── Actuadores ───────────────────────────────────────────────
// Actuador con caudal en unidades físicas (bombas de líquido y de aire).
class FlowActuator {
public:
  virtual void setFlowLpm(float lpm) = 0;
  virtual void stop() = 0;
  virtual float flowLpm() const = 0;          // caudal comandado actual
  virtual float dispensedLiters() const = 0;  // integral del caudal desde resetTotal()
  virtual void resetTotal() = 0;
  virtual void setRawDuty(float duty) = 0;    // solo para calibrar (sin pasar por la calibración)
  virtual float maxFlowLpm() const = 0;       // según la calibración actual
  virtual ~FlowActuator() = default;
};

// Actuador de potencia relativa (agitador).
class PowerActuator {
public:
  virtual void setPower(float fraction) = 0;  // 0..1
  virtual void stop() = 0;
  virtual float power() const = 0;
  virtual ~PowerActuator() = default;
};
