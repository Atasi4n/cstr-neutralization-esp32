#pragma once
// Bomba de caudal (líquido o aire) sobre PWM + PumpCalibration.
// Integra el caudal estimado para obtener los litros dispensados.
#include "core/Interfaces.h"
#include "devices/PumpCalibration.h"
#include "hal/PwmOutput.h"

class Pump : public FlowActuator {
public:
  Pump(PwmOutput& pwm, const PumpCalibration& cal) : pwm_(pwm), cal_(cal) {}

  bool begin() {
    const bool ok = pwm_.begin();
    stop();
    return ok;
  }

  // Llamar periódicamente (cada ~100 ms) para integrar el volumen.
  void update(uint32_t nowMs) {
    if (haveLast_) liters_ += flow_ * (static_cast<float>(nowMs - lastMs_) / 60000.0f);
    lastMs_ = nowMs;
    haveLast_ = true;
  }

  void setFlowLpm(float lpm) override {
    const float duty = cal_.dutyFor(lpm);
    pwm_.write(duty);
    flow_ = cal_.flowFor(duty);  // caudal real estimado (puede saturar)
  }

  void stop() override {
    pwm_.write(0.0f);
    flow_ = 0.0f;
  }

  float flowLpm() const override { return flow_; }
  float dispensedLiters() const override { return liters_; }
  void resetTotal() override { liters_ = 0.0f; }

  void setRawDuty(float duty) override {
    pwm_.write(duty);
    flow_ = cal_.flowFor(pwm_.fraction());  // estimación con la calibración vigente
  }
  float maxFlowLpm() const override { return cal_.maxFlowLpm(); }

  void setCalibration(const PumpCalibration& cal) { cal_ = cal; }
  const PumpCalibration& calibration() const { return cal_; }
  float duty() const { return pwm_.fraction(); }

private:
  PwmOutput& pwm_;
  PumpCalibration cal_;
  float flow_ = 0.0f;
  float liters_ = 0.0f;
  uint32_t lastMs_ = 0;
  bool haveLast_ = false;
};
