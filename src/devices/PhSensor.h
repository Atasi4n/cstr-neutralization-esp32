#pragma once
// Sonda de pH analógica: lee el voltaje del módulo, lo filtra y lo convierte a pH.
#include <cmath>

#include "devices/CalibratedPhProbe.h"
#include "hal/AnalogIn.h"
#include "util/MedianFilter.h"

class PhSensor : public CalibratedPhProbe {
public:
  PhSensor(AnalogIn& adc, float dividerFactor, const TemperatureProbes& temps,
           const PhCalibration& cal)
      : adc_(adc), factor_(dividerFactor), temps_(temps), cal_(cal) {}

  bool begin() override {
    adc_.begin();
    return true;
  }

  void update(uint32_t nowMs) override {
    now_ = nowMs;
    const float pinV = adc_.readVolts();
    // Un voltaje cercano a 0 indica que no hay señal.
    if (pinV < kMinPinVolts) return;
    filter_.push(pinV * factor_);
    volts_ = filter_.median();
    lastOkMs_ = nowMs;
    haveReading_ = true;
  }

  bool healthy() const override {
    if (!fresh() || !cal_.valid()) return false;
    const float p = ph();
    return std::isfinite(p) && p >= 0.0f && p <= 14.0f;
  }

  float ph() const override {
    float t = temps_.tempC(TempRole::Reactor);
    if (!std::isfinite(t)) t = 25.0f;
    return haveReading_ ? cal_.phFor(volts_, t) : NAN;
  }

  float volts() const override { return fresh() ? volts_ : NAN; }
  void setCalibration(const PhCalibration& cal) override { cal_ = cal; }
  const PhCalibration& calibration() const override { return cal_; }

private:
  static constexpr uint32_t kFreshMs = 2000;
  static constexpr float kMinPinVolts = 0.05f;

  bool fresh() const { return haveReading_ && now_ - lastOkMs_ <= kFreshMs; }

  AnalogIn& adc_;
  float factor_;
  const TemperatureProbes& temps_;
  PhCalibration cal_;
  MedianFilter<float, 9> filter_;
  float volts_ = 0.0f;
  uint32_t lastOkMs_ = 0;
  uint32_t now_ = 0;
  bool haveReading_ = false;
};
