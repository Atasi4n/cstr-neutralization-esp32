#pragma once
// Puntos de calibración tomados desde el panel (en RAM hasta "Guardar").
//  - Bombas: (duty, L/min) a partir de mL recogidos en N segundos -> PumpCalibration.
//  - pH: (pH del buffer, voltaje, temperatura) -> PhCalibration a la temperatura media.
// Matemática pura (sin Arduino): se prueba en env:native.
#include <cstddef>
#include <cstdint>

#include "devices/PhCalibration.h"
#include "devices/PumpCalibration.h"

struct PhCalPoint {
  float ph;
  float volts;
  float tempC;
};

class CalibrationBook {
public:
  static constexpr uint8_t kPumps = 3;  // A, B, aire
  static constexpr size_t kMaxPumpPoints = 8;
  static constexpr size_t kMaxPhPoints = 3;

  // ── Bombas ──
  bool addPumpPoint(uint8_t pump, float duty, float seconds, float milliliters);
  void clearPump(uint8_t pump);
  // Ajusta con los puntos tomados; minDuty = duty mínimo de arranque medido por el usuario.
  bool fitPump(uint8_t pump, float minDuty, PumpCalibration& out) const;
  size_t pumpPointCount(uint8_t pump) const { return pump < kPumps ? pumpCount_[pump] : 0; }
  const CalibrationPoint& pumpPoint(uint8_t pump, size_t i) const { return pump_[pump][i]; }

  // ── pH ──
  // Si ya hay un punto a menos de 0.5 unidades de pH, lo reemplaza (recaptura del mismo buffer).
  bool addPhPoint(float ph, float volts, float tempC);
  void clearPh() { phCount_ = 0; }
  bool fitPh(PhCalibration& out) const;
  size_t phPointCount() const { return phCount_; }
  const PhCalPoint& phPoint(size_t i) const { return ph_[i]; }

private:
  CalibrationPoint pump_[kPumps][kMaxPumpPoints] = {};
  size_t pumpCount_[kPumps] = {};
  PhCalPoint ph_[kMaxPhPoints] = {};
  size_t phCount_ = 0;
};
