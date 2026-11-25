#pragma once
// Antirrebote por tiempo: el estado estable cambia solo cuando la entrada cruda se
// mantuvo distinta durante `stableMs`. Sin Arduino (se prueba en env:native).
#include <cstdint>

class Debouncer {
public:
  explicit Debouncer(uint32_t stableMs, bool initial = false)
      : stableMs_(stableMs), stable_(initial), candidate_(initial) {}

  // Devuelve true si el estado estable cambió en esta llamada.
  bool update(bool raw, uint32_t nowMs) {
    if (raw != candidate_) {
      candidate_ = raw;
      sinceMs_ = nowMs;
      return false;
    }
    if (candidate_ != stable_ && nowMs - sinceMs_ >= stableMs_) {
      stable_ = candidate_;
      return true;
    }
    return false;
  }

  bool state() const { return stable_; }
  void reset(bool state) {
    stable_ = candidate_ = state;
  }

private:
  uint32_t stableMs_;
  bool stable_;
  bool candidate_;
  uint32_t sinceMs_ = 0;
};
