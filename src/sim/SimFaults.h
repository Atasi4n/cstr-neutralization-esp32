#pragma once
// Fallas inyectables en la simulación (para probar FALLA/Reset sin hardware).
// Se pueden activar desde la tarea de AsyncTCP: flags atómicos, sin tocar al controlador.
#include <cstdint>

// Bits 0 y 1 libres (eran el flotador y la falta de 12 V, quitados del montaje real).
enum class SimFault : uint8_t {
  PhDead = 1u << 2,  // sonda de pH sin lectura
};

class SimFaultControl {
public:
  virtual void setFault(SimFault f, bool on) = 0;
  virtual uint8_t faults() const = 0;  // bitmask de SimFault
  // Sumergir la sonda simulada en un buffer de pH conocido (para practicar la calibración).
  // NAN = sonda de vuelta en el reactor.
  virtual void setProbeBuffer(float ph) = 0;
  virtual float probeBuffer() const = 0;
  virtual ~SimFaultControl() = default;
};
