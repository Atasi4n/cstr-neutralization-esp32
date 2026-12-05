#pragma once
// Fallas inyectables en la simulación (para probar FALLA/Reset sin hardware).
// Se pueden activar desde la tarea de AsyncTCP: flags atómicos, sin tocar al controlador.
#include <cstdint>

enum class SimFault : uint8_t {
  HighLevel = 1u << 0,  // flotador de nivel alto
  RailLost = 1u << 1,   // interruptor general apagado / sin 12 V
  PhDead = 1u << 2,     // sonda de pH sin lectura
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
