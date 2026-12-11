#pragma once
// Entrada analógica del ADC1 con promediado de lecturas.
#include <Arduino.h>

class AnalogIn {
public:
  AnalogIn(uint8_t pin, uint8_t samples) : pin_(pin), samples_(samples ? samples : 1) {}

  void begin() {
    analogReadResolution(12);
    // El pin debe leerse una vez antes de fijar la atenuación.
    (void)analogReadMilliVolts(pin_);
    analogSetPinAttenuation(pin_, ADC_11db);
  }

  // Voltaje promedio en el pin, en voltios.
  float readVolts() const {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < samples_; ++i) sum += analogReadMilliVolts(pin_);
    return static_cast<float>(sum) / samples_ / 1000.0f;
  }

private:
  uint8_t pin_;
  uint8_t samples_;
};
