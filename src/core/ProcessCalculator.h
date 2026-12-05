#pragma once
// Cálculos del proceso CSTR: residencia, consumos, efluente y CO2 teórico.
// Funciones puras, sin estado.
#include "core/Recipe.h"

enum class RecipeError : uint8_t {
  None,
  InvalidFlow,
  InvalidDuration,
  InvalidConcentration,
  InvalidCapacity,
  InvalidAirFlow,
  ExceedsBottle,  // el efluente previsto supera el límite de seguridad del botellón
  FlowAboveMax,   // la bomba (según su calibración) no alcanza ese caudal
  AirAboveMax,    // la bomba de aire no alcanza ese caudal (o no hay bomba de aire)
};

const char* recipeErrorName(RecipeError e);

// Caudales máximos alcanzables según la calibración de las bombas.
struct FlowLimits {
  float maxPumpLpm = 1e9f;  // mínimo entre bomba A y B
  float maxAirLpm = 1e9f;   // 0 si no hay bomba de aire
};

struct ProcessPlan {
  float totalFlowLpm;            // Q_A + Q_B
  float residenceTimeMin;        // τ = V / Q_total
  float steadyStateMin;          // 3τ (~95 %)
  float durationMin;
  float residenceTimesInRun;     // duración / τ
  float feedAL;                  // consumo de alimentación A (cítrico)
  float feedBL;                  // consumo de alimentación B (bicarbonato)
  float effluentL;               // = feedA + feedB (rebose)
  float citricGrams;             // ácido cítrico anhidro a disolver para feedAL
  float bicarbonateGrams;        // NaHCO3 a disolver para feedBL
  float co2PerLiterEffluentMol;  // min(3·Ccit, Cbic) / 2
  float co2RateMolMin;           // en estado estable
  float co2RateMlMin;            // en estado estable, a T y P de referencia
  float co2TotalMol;             // producido en toda la corrida
  float co2TotalMl;
  float co2ReleasableMl;         // descontando el CO2 que sale disuelto (estimación)
};

class ProcessCalculator {
public:
  static float molarVolumeL(float tempC = 28.0f, float pressureAtm = 1.0f);
  static float residenceTimeMin(float reactorVolumeL, float pumpFlowLpm);
  static float approachFraction(float elapsedMin, float tauMin);  // 1 − e^(−t/τ)

  static ProcessPlan plan(const Recipe& r, float reactorVolumeL, float gasTempC = 28.0f,
                          float pressureAtm = 1.0f);

  // Valida la receta y que el efluente previsto quepa en el botellón
  // (con el mismo margen que dispara la falla EffluentFull).
  static RecipeError validate(const Recipe& r, float reactorVolumeL,
                              const FlowLimits& limits = FlowLimits{});
};
