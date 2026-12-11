#pragma once
// Cálculos del reactor continuo: tiempo de residencia, consumo de reactivos,
// efluente, relación estequiométrica y validación de la receta.
#include "core/Recipe.h"

enum class RecipeError : uint8_t {
  None,
  PumpNotCalibrated,  // Alguna bomba no tiene caudal medido.
  InvalidDuration,
  InvalidConcentration,
  InvalidCapacity,
  ExceedsBottle,  // El efluente previsto no cabe en el botellón.
};

const char* recipeErrorName(RecipeError e);

// Caudales calibrados de las bombas, 0 si no están calibradas.
struct PumpFlows {
  float aLpm = 0.0f;
  float bLpm = 0.0f;
};

struct ProcessPlan {
  float flowALpm;
  float flowBLpm;
  float totalFlowLpm;            // Q_A + Q_B
  float residenceTimeMin;        // τ = V / Q_total
  float steadyStateMin;          // 3τ, cerca del 95 %.
  float durationMin;
  float residenceTimesInRun;     // duración / τ
  float feedAL;                  // Consumo de ácido cítrico.
  float feedBL;                  // Consumo de bicarbonato.
  float effluentL;               // Efluente total.
  float citricGrams;             // Ácido cítrico anhidro a disolver.
  float bicarbonateGrams;        // NaHCO3 a disolver.
  // Relación estequiométrica: 1 es la equivalencia, menor que 1 sobra ácido,
  // mayor que 1 sobra bicarbonato.
  float stoichRatio;
  float flowImbalance;           // Diferencia relativa entre caudales.
};

class ProcessCalculator {
public:
  static float residenceTimeMin(float reactorVolumeL, float totalFlowLpm);
  static float approachFraction(float elapsedMin, float tauMin);  // 1 − e^-t/τ

  static ProcessPlan plan(const Recipe& r, const PumpFlows& flows, float reactorVolumeL);

  // Valida los campos de la receta, la calibración de las bombas y la capacidad del
  // botellón.
  static RecipeError validate(const Recipe& r, const PumpFlows& flows, float reactorVolumeL);
};
