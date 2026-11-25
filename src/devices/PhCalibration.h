#pragma once
// Calibración de pH de 2–3 puntos (buffers 4/7/10) con compensación de temperatura.
// Modelo: a la temperatura de calibración V = m·pH + c (ajuste lineal). La pendiente de
// Nernst escala con la temperatura absoluta; se asume punto isopotencial en pH 7:
//   m(T) = m · T_K / Tcal_K,   pH = 7 + (V − V7) / m(T)
// Matemática pura (sin Arduino).
#include <cstddef>

struct PhPoint {
  float volts;  // salida del módulo leída por el ADS1115
  float ph;     // valor del buffer
};

class PhCalibration {
public:
  // Requiere 2 o 3 puntos con pH distintos (al menos 1 unidad de separación).
  bool fit(const PhPoint* points, size_t n, float calTempC);

  float phFor(float volts, float tempC) const;

  bool valid() const { return valid_; }
  float slopeVoltsPerPh() const { return m_; }  // a calTempC
  float offsetVolts() const { return c_; }
  float calTempC() const { return calTempC_; }

  // Para restaurar desde NVS.
  void set(float slope, float offset, float calTempC);

private:
  float m_ = 0.0f;
  float c_ = 0.0f;
  float calTempC_ = 25.0f;
  bool valid_ = false;
};
