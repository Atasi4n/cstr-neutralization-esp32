#pragma once
// Mapa de pines TENTATIVO (ver CLAUDE.md §9). Ajustar al elegir hardware.
// Salidas fuera de pines strapping (0, 2, 5, 12, 15) para que nada arranque al encender.
#include <cstdint>

namespace pins {
constexpr uint8_t kPumpA = 25;        // PWM
constexpr uint8_t kPumpB = 26;        // PWM
constexpr uint8_t kStirrer = 27;      // PWM
constexpr uint8_t kAirPump = 32;      // PWM (solo arquitectura de barrido)
constexpr uint8_t kButtonStart = 18;  // pull-up interno, activo en bajo
constexpr uint8_t kButtonPause = 19;  // pull-up interno, activo en bajo
constexpr uint8_t kLevelHigh = 23;    // flotador NC: abierto = nivel alto o cable roto
constexpr uint8_t kOneWire = 4;       // DS18B20
constexpr uint8_t kI2cSda = 21;       // ADS1115
constexpr uint8_t kI2cScl = 22;
constexpr uint8_t kCo2Rx = 16;        // UART2
constexpr uint8_t kCo2Tx = 17;
constexpr uint8_t kRail12vSense = 36; // divisor resistivo, ADC1 (solo entrada)
}  // namespace pins
