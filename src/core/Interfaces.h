#pragma once
// Abstracciones de sensores y actuadores que usa la lógica del proceso.
#include <cmath>
#include <cstdint>

// ── Sensores ─────────────────────────────────────────────────
class Sensor {
public:
  virtual bool begin() = 0;
  virtual void update(uint32_t nowMs) = 0;  // No bloquea.
  virtual bool healthy() const = 0;         // Lectura reciente y en rango.
  virtual ~Sensor() = default;
};

// Sonda de pH calibrada y compensada en temperatura.
class PhProbe : public Sensor {
public:
  virtual float ph() const = 0;            // NAN sin lectura válida.
  virtual bool calibrated() const = 0;     // Tiene calibración.
};

// Sondas de temperatura del sistema.
enum class TempRole : uint8_t { Reactor = 0, FeedA = 1, FeedB = 2 };
constexpr uint8_t kTempRoleCount = 3;

class TemperatureProbes : public Sensor {
public:
  virtual float tempC(TempRole role) const = 0;  // NAN si la sonda no existe o falló.
  // healthy indica que la sonda del reactor tiene lectura reciente.
};

// Implementación para cuando no se mide temperatura.
class NoTemperatureProbes : public TemperatureProbes {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return true; }
  float tempC(TempRole) const override { return NAN; }
};

// ── Actuadores ───────────────────────────────────────────────
// Bomba de caudal fijo.
class PumpActuator {
public:
  virtual void start() = 0;
  virtual void stop() = 0;
  virtual bool running() const = 0;
  virtual float flowLpm() const = 0;          // Caudal actual.
  virtual float ratedFlowLpm() const = 0;     // Caudal calibrado, 0 si no está calibrada.
  virtual float dispensedLiters() const = 0;  // Volumen bombeado desde resetTotal.
  virtual void resetTotal() = 0;
  virtual ~PumpActuator() = default;
};

// Válvula de salida.
class ValveActuator {
public:
  virtual void open() = 0;
  virtual void close() = 0;
  virtual bool isOpen() const = 0;
  virtual ~ValveActuator() = default;
};

// Actuador de encendido y apagado.
class SwitchActuator {
public:
  virtual void on() = 0;
  virtual void off() = 0;
  virtual bool isOn() const = 0;
  virtual ~SwitchActuator() = default;
};
