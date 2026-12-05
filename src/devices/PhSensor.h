#pragma once
// Sonda de pH: ADS1115 -> mediana (picos por burbujas) -> PhCalibration -> compensación de
// temperatura con la sonda del reactor (25 °C si no hay lectura).
#include <cmath>

#include "devices/CalibratedPhProbe.h"
#include "hal/Ads1115Adc.h"
#include "util/MedianFilter.h"

class PhSensor : public CalibratedPhProbe {
public:
  PhSensor(Ads1115Adc& adc, uint8_t channel, const TemperatureProbes& temps,
           const PhCalibration& cal)
      : adc_(adc), channel_(channel), temps_(temps), cal_(cal) {}

  bool begin() override { return adc_.ok(); }

  void update(uint32_t nowMs) override {
    now_ = nowMs;
    if (!adc_.ok()) return;
    if (!adc_.busy()) {
      adc_.startSingleEnded(channel_);
      startedMs_ = nowMs;
      return;
    }
    float v;
    if (adc_.poll(v)) {
      filter_.push(v);
      volts_ = filter_.median();
      lastOkMs_ = nowMs;
      haveReading_ = true;
    } else if (nowMs - startedMs_ > kConversionTimeoutMs) {
      adc_.startSingleEnded(channel_);  // reintentar
      startedMs_ = nowMs;
    }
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
  static constexpr uint32_t kConversionTimeoutMs = 100;  // a 128 SPS tarda ~8 ms
  static constexpr uint32_t kFreshMs = 2000;

  bool fresh() const { return haveReading_ && now_ - lastOkMs_ <= kFreshMs; }

  Ads1115Adc& adc_;
  uint8_t channel_;
  const TemperatureProbes& temps_;
  PhCalibration cal_;
  MedianFilter<float, 7> filter_;
  float volts_ = 0.0f;
  uint32_t startedMs_ = 0;
  uint32_t lastOkMs_ = 0;
  uint32_t now_ = 0;
  bool haveReading_ = false;
};
