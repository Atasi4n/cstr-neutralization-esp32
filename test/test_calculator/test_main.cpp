// Pruebas de ProcessCalculator (bombas de velocidad fija, caudal medido a mano).
// Valores de referencia: tabla de CLAUDE.md §3.
#include <unity.h>

#include <cmath>

#include "core/ProcessCalculator.h"

void setUp() {}
void tearDown() {}

static Recipe recipe(uint32_t durationS) {
  Recipe r;
  r.durationS = durationS;
  r.citricM = 0.05f;
  r.bicarbonateM = 0.15f;
  r.bottleCapacityL = 19.0f;
  return r;
}

static PumpFlows flows(float a, float b) {
  PumpFlows f;
  f.aLpm = a;
  f.bLpm = b;
  return f;
}

void test_residence_time_table() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.5f, ProcessCalculator::residenceTimeMin(2.5f, 0.2f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5.0f, ProcessCalculator::residenceTimeMin(2.5f, 0.5f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.25f, ProcessCalculator::residenceTimeMin(2.5f, 2.0f));
  TEST_ASSERT_TRUE(std::isinf(ProcessCalculator::residenceTimeMin(2.5f, 0.0f)));
}

void test_approach_fraction() {
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.950f, ProcessCalculator::approachFraction(15.0f, 5.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.993f, ProcessCalculator::approachFraction(25.0f, 5.0f));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, ProcessCalculator::approachFraction(0.0f, 5.0f));
}

void test_plan_consumption_and_effluent() {
  const ProcessPlan p = ProcessCalculator::plan(recipe(1800), flows(0.25f, 0.25f), 2.5f);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, p.totalFlowLpm);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 5.0f, p.residenceTimeMin);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 7.5f, p.feedAL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 7.5f, p.feedBL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 15.0f, p.effluentL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 6.0f, p.residenceTimesInRun);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 72.0f, p.citricGrams);       // 9.6 g/L × 7.5 L
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 94.5f, p.bicarbonateGrams);  // 12.6 g/L × 7.5 L
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, p.stoichRatio);       // 0.15 = 3 × 0.05
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, p.flowImbalance);
}

void test_plan_with_different_pump_flows() {
  // Bombas fijas distintas: A 0.30, B 0.20 L/min.
  const ProcessPlan p = ProcessCalculator::plan(recipe(600), flows(0.30f, 0.20f), 2.5f);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, p.totalFlowLpm);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 3.0f, p.feedAL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 2.0f, p.feedBL);
  // NaHCO3 que entra 0.15·0.20 = 0.030; necesario 3·0.05·0.30 = 0.045 -> 0.667 (sobra ácido)
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.667f, p.stoichRatio);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.4f, p.flowImbalance);  // 0.1 / 0.25
}

void test_plan_without_acid_has_no_ratio() {
  Recipe r = recipe(600);
  r.citricM = 0.0f;
  const ProcessPlan p = ProcessCalculator::plan(r, flows(0.25f, 0.25f), 2.5f);
  TEST_ASSERT_TRUE(std::isnan(p.stoichRatio));
}

void test_validate() {
  const PumpFlows ok = flows(0.25f, 0.25f);
  TEST_ASSERT_EQUAL(RecipeError::None, ProcessCalculator::validate(recipe(1800), ok, 2.5f));
  TEST_ASSERT_EQUAL(RecipeError::PumpNotCalibrated,
                    ProcessCalculator::validate(recipe(60), flows(0.0f, 0.25f), 2.5f));
  TEST_ASSERT_EQUAL(RecipeError::PumpNotCalibrated,
                    ProcessCalculator::validate(recipe(60), flows(0.25f, NAN), 2.5f));
  TEST_ASSERT_EQUAL(RecipeError::InvalidDuration, ProcessCalculator::validate(recipe(0), ok, 2.5f));
  // Los campos inválidos se reportan antes que la falta de calibración.
  TEST_ASSERT_EQUAL(RecipeError::InvalidDuration,
                    ProcessCalculator::validate(recipe(0), flows(0.0f, 0.0f), 2.5f));
  // 0.25 × 2 × 36 min = 18 L > 0.9 × 19 = 17.1 L
  TEST_ASSERT_EQUAL(RecipeError::ExceedsBottle,
                    ProcessCalculator::validate(recipe(36 * 60), ok, 2.5f));
  Recipe r = recipe(60);
  r.citricM = -1.0f;
  TEST_ASSERT_EQUAL(RecipeError::InvalidConcentration, ProcessCalculator::validate(r, ok, 2.5f));
  r = recipe(60);
  r.bottleCapacityL = 0.0f;
  TEST_ASSERT_EQUAL(RecipeError::InvalidCapacity, ProcessCalculator::validate(r, ok, 2.5f));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_residence_time_table);
  RUN_TEST(test_approach_fraction);
  RUN_TEST(test_plan_consumption_and_effluent);
  RUN_TEST(test_plan_with_different_pump_flows);
  RUN_TEST(test_plan_without_acid_has_no_ratio);
  RUN_TEST(test_validate);
  return UNITY_END();
}
