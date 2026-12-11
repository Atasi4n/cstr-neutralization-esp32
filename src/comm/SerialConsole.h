#pragma once
// Lector no bloqueante de líneas del puerto serie para la consola de diagnóstico.
#include <Arduino.h>

#include <cstring>

class SerialConsole {
public:
  // Devuelve true cuando hay una línea completa, en minúsculas.
  bool poll() {
    while (Serial.available() > 0) {
      const int c = Serial.read();
      if (c == '\n' || c == '\r') {
        if (len_ == 0) continue;
        buf_[len_] = '\0';
        len_ = 0;
        return true;
      }
      if (c >= 32 && c < 127 && len_ < kMax - 1) {
        buf_[len_++] = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
      }
    }
    return false;
  }

  const char* line() const { return buf_; }

private:
  static constexpr size_t kMax = 32;
  char buf_[kMax] = {};
  size_t len_ = 0;
};
