#pragma once
// Pinout de relés de ESP32 DevKit V1 (30 pines). Sin CSTR_PINOUT_DIAGRAM se conserva el
// cableado original; con esa macro se seleccionan los GPIO del diagrama. No mezclar mapas.
#include <cstdint>

namespace pins {
#if defined(CSTR_PINOUT_DIAGRAM)
constexpr uint8_t kRelayPumpA = 25;    // IN1: bomba A (diagrama eléctrico)
constexpr uint8_t kRelayPumpB = 26;    // IN2: bomba B (diagrama eléctrico)
constexpr uint8_t kRelayStirrer = 27;  // IN3: agitador (diagrama eléctrico)
constexpr uint8_t kRelayValve = 14;    // IN4: válvula (diagrama eléctrico)
constexpr const char* kRelayPinoutName = "diagrama 25/26/27/14";
#else
constexpr uint8_t kRelayPumpA = 23;    // relé 1: bomba A (ácido cítrico)
constexpr uint8_t kRelayPumpB = 22;    // relé 2: bomba B (bicarbonato)
constexpr uint8_t kRelayStirrer = 21;  // relé 3: motor del agitador
constexpr uint8_t kRelayValve = 19;    // relé 4: válvula de salida (abierta solo en Running)
constexpr const char* kRelayPinoutName = "montaje original 23/22/21/19";
#endif
constexpr uint8_t kPhAnalog = 34;      // ADC1 (solo entrada): Po del PH-4502C por divisor 10k/10k
constexpr uint8_t kDht11 = 18;         // DATA del DHT11 (open-drain + pull-up; módulo a 3.3 V)

// Módulos de relé de 5 V: la mayoría se dispara en BAJO. CONFIRMAR en cada módulo.
constexpr bool kRelayActiveLow = true;
}  // namespace pins
