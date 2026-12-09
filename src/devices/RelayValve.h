#pragma once
// Válvula solenoide de salida de líquido manejada por un canal del módulo de relé.
// Usar una válvula NORMALMENTE CERRADA: sin energía (corte de 12 V, ESP32 reiniciando,
// relé suelto) queda cerrada. El caudal de salida lo fija la llave de paso manual en serie.
#include "core/Interfaces.h"
#include "hal/DigitalOut.h"

class RelayValve : public ValveActuator {
public:
  explicit RelayValve(DigitalOut& out) : out_(out) {}

  void begin() { out_.begin(); }  // cerrada

  void open() override { out_.write(true); }
  void close() override { out_.write(false); }
  bool isOpen() const override { return out_.active(); }

private:
  DigitalOut& out_;
};
