#pragma once
// Salida digital todo/nada (entrada de un módulo de relé). Polaridad configurable.
//
// Relés activos en BAJO -> salida OPEN-DRAIN: encendido = pin a 0 V; apagado = pin "suelto"
// (alta impedancia). Con push-pull, el "apagado" sería 3.3 V y en los módulos de 5 V eso NO alcanza
// para cortar el optoacoplador (o el transistor PNP): el relé queda activado siempre. Suelto, no
// circula corriente por la entrada y el relé se suelta. (El pin queda unos µA por encima de 3.3 V a
// través de su diodo de protección: es lo habitual con estos módulos.)
//
// Relés activos en ALTO -> push-pull normal (3.3 V = encendido).
#include <Arduino.h>

class DigitalOut {
public:
  DigitalOut(uint8_t pin, bool activeLow) : pin_(pin), activeLow_(activeLow) {}

  void begin() {
    pinMode(pin_, activeLow_ ? OUTPUT_OPEN_DRAIN : OUTPUT);
    write(false);  // inactivo (relé suelto) desde el arranque
  }

  void write(bool active) {
    active_ = active;
    // Activo en bajo: LOW = encendido; HIGH en open-drain = pin suelto = apagado.
    digitalWrite(pin_, (active != activeLow_) ? HIGH : LOW);
  }

  bool active() const { return active_; }

private:
  uint8_t pin_;
  bool activeLow_;
  bool active_ = false;
};
