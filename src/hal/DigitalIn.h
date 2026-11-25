#pragma once
// Entrada digital cruda (sin antirrebote).
#include <Arduino.h>

class DigitalIn {
public:
  DigitalIn(uint8_t pin, bool pullUp, bool activeLow) : pin_(pin), pullUp_(pullUp), activeLow_(activeLow) {}

  void begin() { pinMode(pin_, pullUp_ ? INPUT_PULLUP : INPUT); }

  // true = nivel "activo" según la polaridad configurada.
  bool read() const {
    const bool high = digitalRead(pin_) == HIGH;
    return activeLow_ ? !high : high;
  }

private:
  uint8_t pin_;
  bool pullUp_;
  bool activeLow_;
};
