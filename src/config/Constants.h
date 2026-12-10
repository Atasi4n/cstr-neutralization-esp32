#pragma once
// Constantes del proceso y del firmware. Sin dependencias de Arduino.
#include <cstdint>

namespace constants {

// ── Reactor ──────────────────────────────────────────────────
constexpr float kReactorVolumeL = 2.5f;  // volumen útil (nivel fijado con la llave de paso)

// ── Química ──────────────────────────────────────────────────
// C6H8O7 + 3 NaHCO3 -> Na3C6H5O7 + 3 H2O + 3 CO2
constexpr float kBicarbonatePerCitric = 3.0f;
constexpr float kMolarMassCitricAnhydrous = 192.12f;  // g/mol
constexpr float kMolarMassCitricMonohydrate = 210.14f;
constexpr float kMolarMassBicarbonate = 84.01f;

// ── Operación ────────────────────────────────────────────────
constexpr uint32_t kStoppedTailMs = 120000;       // seguir registrando tras Stop/Falla
constexpr uint32_t kSensorStaleMs = 10000;        // pH sin lectura válida > N ms = falla
constexpr float kEffluentFaultFraction = 0.9f;    // efluente >= 90 % del botellón = falla
constexpr uint32_t kMaxRunDurationS = 24UL * 3600UL;
constexpr uint32_t kMaxCalibrationS = 600;        // corrida de calibración de bomba
// Prueba de componentes: si nadie toca un relé en este tiempo, se apaga todo (panel cerrado, etc.).
constexpr uint32_t kManualTimeoutMs = 10UL * 60UL * 1000UL;
// Diferencia de caudal entre bombas A y B a partir de la cual el panel avisa.
constexpr float kFlowImbalanceWarn = 0.05f;       // 5 %

// ── Hardware ─────────────────────────────────────────────────
// Divisor Po -> 10 kΩ -> GPIO34 -> 10 kΩ -> GND: V_módulo = V_pin · 2.
// La calibración con buffers absorbe el error de las resistencias.
constexpr float kPhDividerFactor = 2.0f;
constexpr uint8_t kPhAdcSamples = 32;  // lecturas promediadas por actualización (~0.5 ms)

// ── Tiempos del superloop ────────────────────────────────────
constexpr uint32_t kControlPeriodMs = 10;
constexpr uint32_t kSensorPeriodMs = 100;
constexpr uint32_t kSamplePeriodMs = 1000;

}  // namespace constants
