#pragma once
// Lector de líneas del puerto serie para la consola de diagnóstico (sin String ni heap).
// No bloquea: poll() consume lo disponible y devuelve true cuando hay una línea completa.
// Los comandos los interpreta ReactorApp y van por la MISMA cola que el panel web.
#include <Arduino.h>

#include <cstring>

class SerialConsole {
public:
  // true si hay una línea completa en line() (sin \r\n, en minúsculas).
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
