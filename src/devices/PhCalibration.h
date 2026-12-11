#pragma once
// Calibración de pH de 2 o 3 puntos con compensación de temperatura.
#include <cstddef>

struct PhPoint {
  float volts;  // Salida del módulo.
  float ph;     // Valor del buffer.
};

class PhCalibration {
public:
  // Requiere 2 o 3 puntos con pH distintos.
  bool fit(const PhPoint* points, size_t n, float calTempC);

  float phFor(float volts, float tempC) const;

  bool valid() const { return valid_; }
  float slopeVoltsPerPh() const { return m_; }  // Pendiente a la temperatura de calibración.
  float offsetVolts() const { return c_; }
  float calTempC() const { return calTempC_; }

  // Restaura una calibración guardada.
  void set(float slope, float offset, float calTempC);

private:
  float m_ = 0.0f;
  float c_ = 0.0f;
  float calTempC_ = 25.0f;
  bool valid_ = false;
};
