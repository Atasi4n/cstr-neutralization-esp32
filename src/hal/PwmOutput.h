#pragma once
// Salida PWM (LEDC, API del core 3.x). Único lugar del firmware que llama a ledc*().
#include <Arduino.h>

class PwmOutput {
public:
  PwmOutput(uint8_t pin, uint32_t freqHz = 20000, uint8_t resolutionBits = 10)
      : pin_(pin), freqHz_(freqHz), resBits_(resolutionBits) {}

  bool begin() {
    // Primero en bajo: el gate del MOSFET tiene pull-down, pero no dejamos la salida flotando.
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    ok_ = ledcAttach(pin_, freqHz_, resBits_);
    if (ok_) ledcWrite(pin_, 0);
    return ok_;
  }

  void write(float fraction) {
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    fraction_ = fraction;
    if (!ok_) return;
    const uint32_t maxDuty = (1UL << resBits_) - 1UL;
    ledcWrite(pin_, static_cast<uint32_t>(fraction * maxDuty + 0.5f));
  }

  float fraction() const { return fraction_; }

private:
  uint8_t pin_;
  uint32_t freqHz_;
  uint8_t resBits_;
  float fraction_ = 0.0f;
  bool ok_ = false;
};
