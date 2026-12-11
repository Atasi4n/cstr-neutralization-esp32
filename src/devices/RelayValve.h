#pragma once
// Válvula solenoide de salida, normalmente cerrada, controlada por un relé.
#include "core/Interfaces.h"
#include "hal/DigitalOut.h"

class RelayValve : public ValveActuator {
public:
  explicit RelayValve(DigitalOut& out) : out_(out) {}

  void begin() { out_.begin(); }  // Cerrada.

  void open() override { out_.write(true); }
  void close() override { out_.write(false); }
  bool isOpen() const override { return out_.active(); }

private:
  DigitalOut& out_;
};
