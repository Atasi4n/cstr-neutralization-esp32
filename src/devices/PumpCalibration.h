#pragma once
// Calibración de una bomba: su caudal en L/min.

class PumpCalibration {
public:
  PumpCalibration() = default;
  explicit PumpCalibration(float flowLpm) : flowLpm_(flowLpm > 0.0f ? flowLpm : 0.0f) {}

  float flowLpm() const { return flowLpm_; }
  bool valid() const { return flowLpm_ > 0.0f; }

  // Convierte mL recogidos en un tiempo a L/min. 0 si los datos no son válidos.
  static float lpmFromCollected(float milliliters, float seconds);

  // Crea la calibración a partir de una medición. Devuelve false si no es válida.
  static bool fromCollected(float milliliters, float seconds, PumpCalibration& out);

private:
  float flowLpm_ = 0.0f;
};
