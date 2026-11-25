#pragma once
// Pulsador con antirrebote; reporta flancos de pulsación.
#include "config/Constants.h"
#include "hal/DigitalIn.h"
#include "util/Debouncer.h"

class Button {
public:
  explicit Button(uint8_t pin) : in_(pin, /*pullUp=*/true, /*activeLow=*/true),
                                 deb_(constants::kButtonDebounceMs) {}

  void begin() {
    in_.begin();
    deb_.reset(in_.read());
  }

  void update(uint32_t nowMs) {
    if (deb_.update(in_.read(), nowMs) && deb_.state()) pressed_ = true;
  }

  // true una sola vez por pulsación.
  bool takePressed() {
    const bool p = pressed_;
    pressed_ = false;
    return p;
  }

private:
  DigitalIn in_;
  Debouncer deb_;
  bool pressed_ = false;
};
