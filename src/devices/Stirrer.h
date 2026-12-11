#pragma once
// Agitador controlado por un relé.
#include "core/Interfaces.h"
#include "hal/DigitalOut.h"

class Stirrer : public SwitchActuator {
public:
  explicit Stirrer(DigitalOut& relay) : relay_(relay) {}

  void begin() { relay_.begin(); }  // Apagado.

  void on() override { relay_.write(true); }
  void off() override { relay_.write(false); }
  bool isOn() const override { return relay_.active(); }

private:
  DigitalOut& relay_;
};
