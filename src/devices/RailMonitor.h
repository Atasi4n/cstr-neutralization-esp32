#pragma once
// Detecta el riel de 12 V de actuadores por un divisor resistivo a un pin de ADC1.
// El ESP32 puede seguir vivo por USB con el interruptor general apagado.
// active() == true cuando HAY tensión.
#include <Arduino.h>

#include "core/Interfaces.h"
#include "util/Debouncer.h"

class RailMonitor : public BinaryInput {
public:
  // dividerRatio = V_riel / V_pin (p. ej. 100k/22k -> 5.545)
  RailMonitor(uint8_t pin, float dividerRatio, float onVolts = 10.0f, float offVolts = 9.0f)
      : pin_(pin), ratio_(dividerRatio), onV_(onVolts), offV_(offVolts), deb_(100) {}

  void begin() {
    analogSetPinAttenuation(pin_, ADC_11db);
    deb_.reset(false);
  }

  void update(uint32_t nowMs) {
    volts_ = analogReadMilliVolts(pin_) / 1000.0f * ratio_;
    // Histéresis: entre offV y onV conserva el estado anterior.
    bool raw = deb_.state();
    if (volts_ >= onV_) raw = true;
    else if (volts_ <= offV_) raw = false;
    deb_.update(raw, nowMs);
  }

  bool active() const override { return deb_.state(); }
  float volts() const { return volts_; }

private:
  uint8_t pin_;
  float ratio_, onV_, offV_;
  Debouncer deb_;
  float volts_ = 0.0f;
};
