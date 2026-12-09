#pragma once
// Cálculos del proceso CSTR: residencia, consumos, efluente y relación estequiométrica.
// Funciones puras, sin estado.
#include "core/Recipe.h"

enum class RecipeError : uint8_t {
  None,
  PumpNotCalibrated,  // alguna bomba no tiene caudal medido
  InvalidDuration,
  InvalidConcentration,
  InvalidCapacity,
  ExceedsBottle,  // el efluente previsto supera el límite de seguridad del botellón
};

const char* recipeErrorName(RecipeError e);

// Caudales calibrados de las bombas (velocidad fija). 0 = sin calibrar.
struct PumpFlows {
  float aLpm = 0.0f;
  float bLpm = 0.0f;
};

struct ProcessPlan {
  float flowALpm;
  float flowBLpm;
  float totalFlowLpm;            // Q_A + Q_B
  float residenceTimeMin;        // τ = V / Q_total
  float steadyStateMin;          // 3τ (~95 %)
  float durationMin;
  float residenceTimesInRun;     // duración / τ
  float feedAL;                  // consumo de alimentación A (cítrico)
  float feedBL;                  // consumo de alimentación B (bicarbonato)
  float effluentL;               // = feedA + feedB
  float citricGrams;             // ácido cítrico anhidro a disolver para feedAL
  float bicarbonateGrams;        // NaHCO3 a disolver para feedBL
  // NaHCO3 que entra / NaHCO3 necesario para el ácido que entra: 1 = equivalencia,
  // < 1 sobra ácido, > 1 sobra bicarbonato. Con bombas de velocidad fija depende de Q_A/Q_B.
  float stoichRatio;
  float flowImbalance;           // |Q_A − Q_B| / promedio
};

class ProcessCalculator {
public:
  static float residenceTimeMin(float reactorVolumeL, float totalFlowLpm);
  static float approachFraction(float elapsedMin, float tauMin);  // 1 − e^(−t/τ)

  static ProcessPlan plan(const Recipe& r, const PumpFlows& flows, float reactorVolumeL);

  // Valida, en este orden: los campos de la receta, que ambas bombas estén calibradas y que el
  // efluente previsto quepa en el botellón (con el mismo margen que dispara EffluentFull).
  static RecipeError validate(const Recipe& r, const PumpFlows& flows, float reactorVolumeL);
};
