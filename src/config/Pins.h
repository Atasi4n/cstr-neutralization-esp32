#pragma once
// Mapa de pines del montaje REAL (ESP32 DevKit V1, 30 pines), según el armador del circuito
// (2026-12-09). Relés individuales todo/nada: sin PWM, sin potenciómetros, sin MOSFET.
// Salidas fuera de pines strapping (0, 2, 5, 12, 15) para que nada arranque al encender.
#include <cstdint>

namespace pins {
constexpr uint8_t kRelayPumpA = 23;    // relé 1: bomba A (ácido cítrico)
constexpr uint8_t kRelayPumpB = 22;    // relé 2: bomba B (bicarbonato)
constexpr uint8_t kRelayStirrer = 21;  // relé 3: motor del agitador
constexpr uint8_t kRelayValve = 19;    // relé 4: válvula de salida (abierta solo en Running)
constexpr uint8_t kPhAnalog = 34;      // ADC1 (solo entrada): Po del PH-4502C por divisor 10k/10k
constexpr uint8_t kDht11 = 18;         // DATA del DHT11 (open-drain + pull-up; módulo a 3.3 V)

// Módulos de relé de 5 V: la mayoría se dispara en BAJO. CONFIRMAR en cada módulo.
constexpr bool kRelayActiveLow = true;
}  // namespace pins
