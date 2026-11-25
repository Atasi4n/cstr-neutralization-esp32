#pragma once
// ADS1115 por I2C con conversión NO bloqueante (single-shot: pedir -> consultar -> leer).
// Nunca usar el ADC interno para pH (ruidoso; ADC2 no funciona con Wi-Fi).
#include <Adafruit_ADS1X15.h>
#include <Arduino.h>
#include <Wire.h>

class Ads1115Adc {
public:
  explicit Ads1115Adc(uint8_t address = 0x48) : address_(address) {}

  bool begin(TwoWire& wire, adsGain_t gain = GAIN_ONE) {  // GAIN_ONE: ±4.096 V
    ok_ = ads_.begin(address_, &wire);
    if (ok_) {
      ads_.setGain(gain);
      ads_.setDataRate(RATE_ADS1115_128SPS);
    }
    return ok_;
  }

  // Arranca una conversión del canal single-ended 0..3.
  void startSingleEnded(uint8_t channel) {
    if (!ok_ || channel > 3) return;
    ads_.startADCReading(MUX_BY_CHANNEL[channel], /*continuous=*/false);
    busy_ = true;
  }

  bool busy() const { return busy_; }

  // true cuando hay un resultado nuevo; lo deja en `volts`.
  bool poll(float& volts) {
    if (!ok_ || !busy_) return false;
    if (!ads_.conversionComplete()) return false;
    busy_ = false;
    volts = ads_.computeVolts(ads_.getLastConversionResults());
    return true;
  }

  bool ok() const { return ok_; }

private:
  Adafruit_ADS1115 ads_;
  uint8_t address_;
  bool ok_ = false;
  bool busy_ = false;
};
