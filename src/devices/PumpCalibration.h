#pragma once
// Calibración simple de una bomba de velocidad fija (relé): su caudal en L/min.
// Se obtiene corriendo la bomba N segundos y midiendo los mL recogidos (desde el panel o a mano).
// Matemática pura (sin Arduino): se prueba en env:native.

class PumpCalibration {
public:
  PumpCalibration() = default;
  explicit PumpCalibration(float flowLpm) : flowLpm_(flowLpm > 0.0f ? flowLpm : 0.0f) {}

  float flowLpm() const { return flowLpm_; }
  bool valid() const { return flowLpm_ > 0.0f; }

  // mL recogidos en `seconds` -> L/min. 0 si los datos no son válidos.
  static float lpmFromCollected(float milliliters, float seconds);

  // Calibración a partir de una medición. false (y `out` intacto) si los datos no son válidos.
  static bool fromCollected(float milliliters, float seconds, PumpCalibration& out);

private:
  float flowLpm_ = 0.0f;
};
