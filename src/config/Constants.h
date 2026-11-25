#pragma once
// Constantes del proceso y del firmware. Sin dependencias de Arduino.
#include <cstdint>

namespace constants {

// ── Reactor ──────────────────────────────────────────────────
constexpr float kReactorVolumeL = 2.5f;  // volumen útil (rebose interno)

// ── Química ──────────────────────────────────────────────────
// C6H8O7 + 3 NaHCO3 -> Na3C6H5O7 + 3 H2O + 3 CO2
constexpr float kCo2PerCitric = 3.0f;
constexpr float kMolarMassCitricAnhydrous = 192.12f;  // g/mol
constexpr float kMolarMassCitricMonohydrate = 210.14f;
constexpr float kMolarMassBicarbonate = 84.01f;
constexpr float kGasConstantLatm = 0.082057f;  // L·atm/(mol·K)
constexpr float kKelvinOffset = 273.15f;
constexpr float kDefaultGasTempC = 28.0f;
constexpr float kDefaultPressureAtm = 1.0f;
// CO2 que sale disuelto en el efluente (~25-30 °C bajo 1 atm de CO2).
constexpr float kCo2DissolvedMolPerL = 0.03f;

// ── Operación ────────────────────────────────────────────────
constexpr float kStirrerPower = 0.6f;             // fracción 0..1
constexpr uint32_t kStoppedTailMs = 120000;       // seguir registrando tras Stop (cola de CO2)
constexpr uint32_t kSensorStaleMs = 10000;        // sin lectura válida > N ms = falla
constexpr float kEffluentFaultFraction = 0.9f;    // efluente >= 90 % del botellón = falla
constexpr uint32_t kMaxRunDurationS = 24UL * 3600UL;
constexpr float kMaxCo2Fraction = 0.99f;          // evita dividir por ~0 en el barrido

// ── Hardware (TENTATIVO) ─────────────────────────────────────
constexpr float kRailDividerRatio = (100.0f + 22.0f) / 22.0f;  // 100k / 22k
constexpr uint8_t kPhAdcChannel = 0;                           // AIN0 del ADS1115
// Calibración por defecto hasta medir cada bomba (0.5 L/min a duty 100 %).
constexpr float kDefaultPumpLpmPerDuty = 0.5f;
constexpr float kDefaultPumpMinDuty = 0.15f;

// ── Tiempos del superloop ────────────────────────────────────
constexpr uint32_t kControlPeriodMs = 10;
constexpr uint32_t kSensorPeriodMs = 100;
constexpr uint32_t kSamplePeriodMs = 1000;
constexpr uint32_t kButtonDebounceMs = 50;

}  // namespace constants
