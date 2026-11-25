// Pruebas de ProcessCalculator y de los estimadores de CO2.
// Valores de referencia: tabla de CLAUDE.md §3.
#include <unity.h>

#include <cmath>

#include "../fakes/Fakes.h"
#include "core/DirectFlowEstimator.h"
#include "core/ProcessCalculator.h"
#include "core/SweepEstimator.h"

void setUp() {}
void tearDown() {}

static Recipe recipe(float lpm, uint32_t durationS) {
  Recipe r;
  r.pumpFlowLpm = lpm;
  r.durationS = durationS;
  r.citricM = 0.05f;
  r.bicarbonateM = 0.15f;
  r.bottleCapacityL = 19.0f;
  return r;
}

void test_molar_volume_at_28C() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 24.71f, ProcessCalculator::molarVolumeL(28.0f, 1.0f));
}

void test_residence_time_table() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.5f, ProcessCalculator::residenceTimeMin(2.5f, 0.1f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5.0f, ProcessCalculator::residenceTimeMin(2.5f, 0.25f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.25f, ProcessCalculator::residenceTimeMin(2.5f, 1.0f));
  TEST_ASSERT_TRUE(std::isinf(ProcessCalculator::residenceTimeMin(2.5f, 0.0f)));
}

void test_approach_fraction() {
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.950f, ProcessCalculator::approachFraction(15.0f, 5.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.993f, ProcessCalculator::approachFraction(25.0f, 5.0f));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, ProcessCalculator::approachFraction(0.0f, 5.0f));
}

void test_plan_consumption_and_effluent() {
  const ProcessPlan p = ProcessCalculator::plan(recipe(0.25f, 1800), 2.5f);  // 30 min
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, p.totalFlowLpm);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 7.5f, p.feedAL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 7.5f, p.feedBL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 15.0f, p.effluentL);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 6.0f, p.residenceTimesInRun);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 72.0f, p.citricGrams);       // 9.6 g/L × 7.5 L
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 94.5f, p.bicarbonateGrams);  // 12.6 g/L × 7.5 L
}

void test_plan_co2_rate_table() {
  // 0.075 mol/L de efluente; tabla: 0.37 / 0.9 / 3.7 L/min
  ProcessPlan p = ProcessCalculator::plan(recipe(0.1f, 600), 2.5f);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.075f, p.co2PerLiterEffluentMol);
  TEST_ASSERT_FLOAT_WITHIN(5.0f, 370.0f, p.co2RateMlMin);
  p = ProcessCalculator::plan(recipe(0.25f, 600), 2.5f);
  TEST_ASSERT_FLOAT_WITHIN(10.0f, 927.0f, p.co2RateMlMin);
  p = ProcessCalculator::plan(recipe(1.0f, 60), 2.5f);
  TEST_ASSERT_FLOAT_WITHIN(20.0f, 3707.0f, p.co2RateMlMin);
}

void test_plan_limiting_reagent() {
  Recipe r = recipe(0.25f, 600);
  r.bicarbonateM = 0.06f;  // bicarbonato limita: min(0.15, 0.06) = 0.06
  const ProcessPlan p = ProcessCalculator::plan(r, 2.5f);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.03f, p.co2PerLiterEffluentMol);
  // Total: 0.25 L/min × 10 min × 0.06 mol/L = 0.15 mol
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.15f, p.co2TotalMol);
}

void test_releasable_less_than_total() {
  const ProcessPlan p = ProcessCalculator::plan(recipe(0.25f, 1800), 2.5f);
  TEST_ASSERT_TRUE(p.co2ReleasableMl < p.co2TotalMl);
  TEST_ASSERT_TRUE(p.co2ReleasableMl > 0.0f);
}

void test_validate() {
  TEST_ASSERT_EQUAL(RecipeError::None, ProcessCalculator::validate(recipe(0.25f, 1800), 2.5f));
  TEST_ASSERT_EQUAL(RecipeError::InvalidFlow, ProcessCalculator::validate(recipe(0.0f, 60), 2.5f));
  TEST_ASSERT_EQUAL(RecipeError::InvalidDuration,
                    ProcessCalculator::validate(recipe(0.25f, 0), 2.5f));
  // 0.25 × 2 × 36 min = 18 L > 0.9 × 19 = 17.1 L
  TEST_ASSERT_EQUAL(RecipeError::ExceedsBottle,
                    ProcessCalculator::validate(recipe(0.25f, 36 * 60), 2.5f));
  Recipe r = recipe(0.25f, 60);
  r.citricM = -1.0f;
  TEST_ASSERT_EQUAL(RecipeError::InvalidConcentration, ProcessCalculator::validate(r, 2.5f));
  r = recipe(0.25f, 60);
  r.bottleCapacityL = 0.0f;
  TEST_ASSERT_EQUAL(RecipeError::InvalidCapacity, ProcessCalculator::validate(r, 2.5f));
  r = recipe(0.25f, 60);
  r.pumpFlowLpm = NAN;
  TEST_ASSERT_EQUAL(RecipeError::InvalidFlow, ProcessCalculator::validate(r, 2.5f));
}

void test_sweep_estimator() {
  FakeGas gas;
  FakeFlow air;
  air.setFlowLpm(1.0f);  // 1000 mL/min
  gas.pct = 50.0f;       // x/(1-x) = 1
  SweepEstimator est(gas, air);
  est.update(0);
  TEST_ASSERT_TRUE(est.valid());
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 1000.0f, est.rateMlMin());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, est.cumulativeMl());
  est.update(60000);  // 1 min
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1000.0f, est.cumulativeMl());

  gas.ok = false;
  est.update(120000);
  TEST_ASSERT_FALSE(est.valid());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, est.rateMlMin());
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1000.0f, est.cumulativeMl());  // no integra sin lectura

  gas.ok = true;
  gas.pct = 100.0f;  // satura en 99 %
  est.update(120100);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 99000.0f, est.rateMlMin());

  est.reset();
  TEST_ASSERT_EQUAL_FLOAT(0.0f, est.cumulativeMl());
}

void test_direct_flow_estimator() {
  FakeGasFlow flow;
  FakeGas purity;
  flow.mlMin = 400.0f;
  purity.pct = 25.0f;  // espacio de cabeza aún purgándose
  DirectFlowEstimator withPurity(flow, &purity);
  withPurity.update(0);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, withPurity.rateMlMin());

  DirectFlowEstimator plain(flow);
  plain.update(0);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 400.0f, plain.rateMlMin());

  purity.ok = false;
  withPurity.update(1000);
  TEST_ASSERT_FALSE(withPurity.valid());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_molar_volume_at_28C);
  RUN_TEST(test_residence_time_table);
  RUN_TEST(test_approach_fraction);
  RUN_TEST(test_plan_consumption_and_effluent);
  RUN_TEST(test_plan_co2_rate_table);
  RUN_TEST(test_plan_limiting_reagent);
  RUN_TEST(test_releasable_less_than_total);
  RUN_TEST(test_validate);
  RUN_TEST(test_sweep_estimator);
  RUN_TEST(test_direct_flow_estimator);
  return UNITY_END();
}
