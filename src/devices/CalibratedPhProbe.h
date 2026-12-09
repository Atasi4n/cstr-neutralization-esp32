#pragma once
// Sonda de pH que expone su voltaje crudo y acepta una calibración (real o simulada).
#include "core/Interfaces.h"
#include "devices/PhCalibration.h"

class CalibratedPhProbe : public PhProbe {
public:
  virtual float volts() const = 0;  // salida filtrada del módulo (NAN sin lectura)
  virtual void setCalibration(const PhCalibration& cal) = 0;
  virtual const PhCalibration& calibration() const = 0;
  bool calibrated() const override { return calibration().valid(); }
};
