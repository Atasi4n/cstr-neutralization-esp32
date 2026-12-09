#pragma once
// Interfaces base entre dominio y dispositivos (inversión de dependencias).
// El dominio solo conoce estas abstracciones; cambiar de modelo de sensor o actuador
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

// Sonda de pH ya calibrada y compensada en temperatura.
class PhProbe : public Sensor {
public:
  virtual float ph() const = 0;            // NAN sin lectura válida
  virtual bool calibrated() const = 0;     // sin calibración no hay pH aunque haya voltaje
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

// ── Actuadores ───────────────────────────────────────────────
// Bomba todo/nada (relé) con caudal fijo medido a mano (calibración simple).
class PumpActuator {
public:
  virtual void start() = 0;
  virtual void stop() = 0;
  virtual bool running() const = 0;
  virtual float flowLpm() const = 0;          // caudal actual: el calibrado si está encendida, 0 si no
  virtual float ratedFlowLpm() const = 0;     // caudal calibrado (0 = sin calibrar)
  virtual float dispensedLiters() const = 0;  // integral del caudal desde resetTotal()
  virtual void resetTotal() = 0;
  virtual ~PumpActuator() = default;
};

// Válvula todo/nada (solenoide de salida por relé). Cerrada = estado seguro.
class ValveActuator {
public:
  virtual void open() = 0;
  virtual void close() = 0;
  virtual bool isOpen() const = 0;
  virtual ~ValveActuator() = default;
};

// Actuador todo/nada genérico (agitador).
class SwitchActuator {
public:
  virtual void on() = 0;
  virtual void off() = 0;
  virtual bool isOn() const = 0;
  virtual ~SwitchActuator() = default;
};
