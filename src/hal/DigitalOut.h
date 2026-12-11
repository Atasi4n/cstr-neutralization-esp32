#pragma once
// Salida digital para un relé, con polaridad configurable. Los relés activos en
// bajo usan open-drain para que se suelten correctamente.
#include <Arduino.h>

class DigitalOut {
public:
  DigitalOut(uint8_t pin, bool activeLow) : pin_(pin), activeLow_(activeLow) {}

  void begin() {
    pinMode(pin_, activeLow_ ? OUTPUT_OPEN_DRAIN : OUTPUT);
    write(false);  // Relé suelto desde el arranque.
  }

  void write(bool active) {
    active_ = active;
    // Activo en bajo: LOW enciende y HIGH suelta el pin.
    digitalWrite(pin_, (active != activeLow_) ? HIGH : LOW);
  }

  bool active() const { return active_; }

private:
  uint8_t pin_;
  bool activeLow_;
  bool active_ = false;
};
