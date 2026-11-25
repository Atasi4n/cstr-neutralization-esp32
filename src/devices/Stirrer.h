#pragma once
// Agitador (magnético o hélice) con potencia relativa por PWM.
#include "core/Interfaces.h"
#include "hal/PwmOutput.h"

class Stirrer : public PowerActuator {
public:
  explicit Stirrer(PwmOutput& pwm) : pwm_(pwm) {}

  bool begin() {
    const bool ok = pwm_.begin();
    stop();
    return ok;
  }

  void setPower(float fraction) override { pwm_.write(fraction); }
  void stop() override { pwm_.write(0.0f); }
  float power() const override { return pwm_.fraction(); }

private:
  PwmOutput& pwm_;
};
