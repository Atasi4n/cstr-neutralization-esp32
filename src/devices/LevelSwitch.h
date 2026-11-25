#pragma once
// Flotador de nivel alto cableado NORMALMENTE CERRADO a GND con pull-up:
//   cerrado (LOW)  = nivel normal
//   abierto (HIGH) = nivel alto O cable roto  -> active() == true -> falla
#include "core/Interfaces.h"
#include "hal/DigitalIn.h"
#include "util/Debouncer.h"

class LevelSwitch : public BinaryInput {
public:
  explicit LevelSwitch(uint8_t pin, uint32_t debounceMs = 200)
      : in_(pin, /*pullUp=*/true, /*activeLow=*/false), deb_(debounceMs, /*initial=*/true) {}

  void begin() {
    in_.begin();
    deb_.reset(in_.read());
  }
  void update(uint32_t nowMs) { deb_.update(in_.read(), nowMs); }
  bool active() const override { return deb_.state(); }

private:
  DigitalIn in_;
  Debouncer deb_;
};
