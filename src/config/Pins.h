#pragma once
// Mapa de pines del ESP32. Con CSTR_PINOUT_DIAGRAM los relés usan los pines
// alternativos.
#include <cstdint>

namespace pins {
#if defined(CSTR_PINOUT_DIAGRAM)
constexpr uint8_t kRelayPumpA = 25;    // IN1: bomba A.
constexpr uint8_t kRelayPumpB = 26;    // IN2: bomba B.
constexpr uint8_t kRelayStirrer = 27;  // IN3: agitador.
constexpr uint8_t kRelayValve = 14;    // IN4: válvula.
constexpr const char* kRelayPinoutName = "diagrama 25/26/27/14";
#else
constexpr uint8_t kRelayPumpA = 23;    // Relé 1: bomba A, ácido cítrico.
constexpr uint8_t kRelayPumpB = 22;    // Relé 2: bomba B, bicarbonato.
constexpr uint8_t kRelayStirrer = 21;  // Relé 3: agitador.
constexpr uint8_t kRelayValve = 19;    // Relé 4: válvula de salida.
constexpr const char* kRelayPinoutName = "montaje original 23/22/21/19";
#endif
constexpr uint8_t kPhAnalog = 34;      // Salida del módulo de pH.
constexpr uint8_t kDht11 = 18;         // Datos del DHT11.

// Los módulos de relé se activan en bajo.
constexpr bool kRelayActiveLow = true;
}  // namespace pins
