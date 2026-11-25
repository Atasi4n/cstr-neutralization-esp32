#pragma once
// Calibración de una bomba: recta flow = a·duty + b, con duty mínimo de arranque.
// Matemática pura (sin Arduino): se prueba en env:native.
// Procedimiento: correr la bomba a un duty 60 s, el usuario ingresa los mL recogidos.
#include <cstddef>

struct CalibrationPoint {
  float duty;  // 0..1
  float lpm;   // caudal medido
};

class PumpCalibration {
public:
  PumpCalibration() = default;
  PumpCalibration(float a, float b, float minDuty) : a_(a), b_(b), minDuty_(minDuty) {}

  // Duty necesario para un caudal. 0 si lpm <= 0. Satura en [minDuty, 1].
  float dutyFor(float lpm) const;
  float flowFor(float duty) const;  // 0 por debajo del duty mínimo
  float maxFlowLpm() const { return flowFor(1.0f); }

  // Ajuste por mínimos cuadrados. Requiere >= 2 puntos con duty distinto y pendiente > 0.
  // Si falla, no modifica la calibración actual y devuelve false.
  bool fit(const CalibrationPoint* points, size_t n);

  // mL recogidos en `seconds` -> L/min
  static float lpmFromCollected(float milliliters, float seconds);

  bool valid() const { return a_ > 0.0f; }
  float a() const { return a_; }
  float b() const { return b_; }
  float minDuty() const { return minDuty_; }
  void setMinDuty(float d) { minDuty_ = d; }

private:
  float a_ = 0.0f;
  float b_ = 0.0f;
  float minDuty_ = 0.0f;
};
