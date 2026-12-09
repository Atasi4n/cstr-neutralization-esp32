#pragma once
// Entrada analógica por el ADC interno (solo ADC1: GPIO32–39; ADC2 no funciona con Wi-Fi).
// Promedia N lecturas calibradas de fábrica (analogReadMilliVolts). Con 11 dB de atenuación el
// rango útil y razonablemente lineal es ~0.15–2.45 V en el pin.
#include <Arduino.h>

class AnalogIn {
public:
  AnalogIn(uint8_t pin, uint8_t samples) : pin_(pin), samples_(samples ? samples : 1) {}

  void begin() {
    analogReadResolution(12);
    // Core 3.x: el pin debe estar configurado como ADC (primera lectura) antes de fijar la atenuación.
    (void)analogReadMilliVolts(pin_);
    analogSetPinAttenuation(pin_, ADC_11db);
  }

  // Voltaje promedio en el pin (V). ~15 µs por lectura: 32 lecturas ≈ 0.5 ms.
  float readVolts() const {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < samples_; ++i) sum += analogReadMilliVolts(pin_);
    return static_cast<float>(sum) / samples_ / 1000.0f;
  }

private:
  uint8_t pin_;
  uint8_t samples_;
};
