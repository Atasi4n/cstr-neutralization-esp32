#pragma once
// Temporizador periódico no bloqueante basado en milisegundos.
#include <cstdint>

class PeriodicTimer {
public:
  explicit PeriodicTimer(uint32_t periodMs) : period_(periodMs) {}

  // Devuelve true una vez por período.
  bool due(uint32_t nowMs) {
    if (!started_) {
      started_ = true;
      next_ = nowMs + period_;
      return true;
    }
    if (static_cast<int32_t>(nowMs - next_) < 0) return false;
    next_ += period_;
    // Si hubo atraso, resincroniza sin disparar en ráfaga.
    if (static_cast<int32_t>(nowMs - next_) >= 0) next_ = nowMs + period_;
    return true;
  }

  void reset() { started_ = false; }
  uint32_t period() const { return period_; }

private:
  uint32_t period_;
  uint32_t next_ = 0;
  bool started_ = false;
};
