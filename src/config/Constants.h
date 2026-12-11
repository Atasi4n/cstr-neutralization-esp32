#pragma once
// Constantes del proceso y del firmware.
#include <cstdint>

namespace constants {

// ── Reactor ──────────────────────────────────────────────────
constexpr float kReactorVolumeL = 2.5f;  // Volumen útil.

// ── Química ──────────────────────────────────────────────────
// C6H8O7 + 3 NaHCO3 -> Na3C6H5O7 + 3 H2O + 3 CO2
constexpr float kBicarbonatePerCitric = 3.0f;
constexpr float kMolarMassCitricAnhydrous = 192.12f;  // g/mol
constexpr float kMolarMassCitricMonohydrate = 210.14f;
constexpr float kMolarMassBicarbonate = 84.01f;

// ── Operación ────────────────────────────────────────────────
constexpr uint32_t kStoppedTailMs = 120000;       // Registro posterior a Stop o Falla.
constexpr uint32_t kSensorStaleMs = 10000;        // Tiempo sin pH válido que genera falla.
constexpr float kEffluentFaultFraction = 0.9f;    // Fracción del botellón que genera falla.
constexpr uint32_t kMaxRunDurationS = 24UL * 3600UL;
constexpr uint32_t kMaxCalibrationS = 600;        // Duración máxima al calibrar una bomba.
// Apagado automático de la prueba de componentes.
constexpr uint32_t kManualTimeoutMs = 10UL * 60UL * 1000UL;
// Diferencia de caudal entre bombas a partir de la cual el panel avisa.
constexpr float kFlowImbalanceWarn = 0.05f;

// ── Hardware ─────────────────────────────────────────────────
// Factor del divisor de tensión del sensor de pH.
constexpr float kPhDividerFactor = 2.0f;
constexpr uint8_t kPhAdcSamples = 32;  // Lecturas promediadas por actualización.

// ── Tiempos del superloop ────────────────────────────────────
constexpr uint32_t kControlPeriodMs = 10;
constexpr uint32_t kSensorPeriodMs = 100;
constexpr uint32_t kSamplePeriodMs = 1000;

}  // namespace constants
