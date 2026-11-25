// Pruebas de PumpCalibration, PhCalibration y utilidades (MedianFilter, PeriodicTimer).
#include <unity.h>

#include <cmath>

#include "devices/PhCalibration.h"
#include "devices/PumpCalibration.h"
#include "util/MedianFilter.h"
#include "util/PeriodicTimer.h"

void setUp() {}
void tearDown() {}

// ── Bombas ───────────────────────────────────────────────────
void test_pump_fit_and_duty() {
  // flow = 0.5·duty − 0.05
  const CalibrationPoint pts[] = {{0.3f, 0.10f}, {0.6f, 0.25f}, {0.9f, 0.40f}};
  PumpCalibration cal;
  TEST_ASSERT_TRUE(cal.fit(pts, 3));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, cal.a());
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.05f, cal.b());
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.6f, cal.dutyFor(0.25f));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.45f, cal.maxFlowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, cal.dutyFor(0.0f));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, cal.dutyFor(5.0f));  // satura
}

void test_pump_min_duty() {
  PumpCalibration cal(0.5f, -0.05f, 0.25f);
  TEST_ASSERT_EQUAL_FLOAT(0.25f, cal.dutyFor(0.01f));  // por debajo del arranque
  TEST_ASSERT_EQUAL_FLOAT(0.0f, cal.flowFor(0.2f));
}

void test_pump_fit_rejects_bad_points() {
  PumpCalibration cal(0.5f, 0.0f, 0.0f);
  const CalibrationPoint same[] = {{0.5f, 0.2f}, {0.5f, 0.3f}};
  TEST_ASSERT_FALSE(cal.fit(same, 2));
  const CalibrationPoint negative[] = {{0.3f, 0.3f}, {0.8f, 0.1f}};
  TEST_ASSERT_FALSE(cal.fit(negative, 2));
  TEST_ASSERT_FALSE(cal.fit(same, 1));
  TEST_ASSERT_EQUAL_FLOAT(0.5f, cal.a());  // no cambió
}

void test_pump_collected_volume() {
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.25f, PumpCalibration::lpmFromCollected(250.0f, 60.0f));
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.5f, PumpCalibration::lpmFromCollected(250.0f, 30.0f));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, PumpCalibration::lpmFromCollected(250.0f, 0.0f));
}

// ── pH ───────────────────────────────────────────────────────
// Módulo típico: 2.5 V en pH 7, −0.18 V/pH a 25 °C.
static float volts(float ph) { return 2.5f - 0.18f * (ph - 7.0f); }

void test_ph_two_point() {
  const PhPoint pts[] = {{volts(4.0f), 4.0f}, {volts(7.0f), 7.0f}};
  PhCalibration cal;
  TEST_ASSERT_TRUE(cal.fit(pts, 2, 25.0f));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.18f, cal.slopeVoltsPerPh());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.3f, cal.phFor(volts(6.3f), 25.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.4f, cal.phFor(volts(2.4f), 25.0f));
}

void test_ph_three_point_least_squares() {
  const PhPoint pts[] = {{volts(4.0f) + 0.005f, 4.0f}, {volts(7.0f), 7.0f},
                         {volts(10.0f) - 0.005f, 10.0f}};
  PhCalibration cal;
  TEST_ASSERT_TRUE(cal.fit(pts, 3, 25.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 8.0f, cal.phFor(volts(8.0f), 25.0f));
}

void test_ph_temperature_compensation() {
  const PhPoint pts[] = {{volts(4.0f), 4.0f}, {volts(10.0f), 10.0f}};
  PhCalibration cal;
  TEST_ASSERT_TRUE(cal.fit(pts, 2, 25.0f));
  // pH 7 es isopotencial: no depende de la temperatura.
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 7.0f, cal.phFor(2.5f, 40.0f));
  // A 40 °C la pendiente es mayor: el mismo voltaje corresponde a un pH más cerca de 7.
  const float v = volts(4.0f);
  const float expected = 7.0f + (v - 2.5f) / (-0.18f * (313.15f / 298.15f));
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, expected, cal.phFor(v, 40.0f));
  TEST_ASSERT_TRUE(cal.phFor(v, 40.0f) > 4.0f);
}

void test_ph_rejects_bad_calibration() {
  PhCalibration cal;
  const PhPoint close[] = {{2.5f, 7.0f}, {2.45f, 7.2f}};
  TEST_ASSERT_FALSE(cal.fit(close, 2, 25.0f));
  const PhPoint flat[] = {{2.5f, 4.0f}, {2.5f, 10.0f}};  // sonda muerta
  TEST_ASSERT_FALSE(cal.fit(flat, 2, 25.0f));
  TEST_ASSERT_FALSE(cal.valid());
  TEST_ASSERT_TRUE(std::isnan(cal.phFor(2.5f, 25.0f)));
}

// ── Utilidades ───────────────────────────────────────────────
void test_median_filter_rejects_spike() {
  MedianFilter<float, 5> f;
  TEST_ASSERT_TRUE(f.empty());
  f.push(7.0f);
  f.push(7.1f);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 7.05f, f.median());  // par: promedio
  f.push(2.0f);                                        // pico por burbuja
  f.push(6.9f);
  f.push(7.0f);
  TEST_ASSERT_TRUE(f.full());
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 7.0f, f.median());
  f.push(7.2f);  // sobrescribe la más vieja
  TEST_ASSERT_EQUAL(5, f.size());
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 7.0f, f.median());
}

void test_periodic_timer() {
  PeriodicTimer t(100);
  TEST_ASSERT_TRUE(t.due(0));
  TEST_ASSERT_FALSE(t.due(50));
  TEST_ASSERT_TRUE(t.due(100));
  TEST_ASSERT_FALSE(t.due(150));
  TEST_ASSERT_TRUE(t.due(1000));   // atrasado: dispara una vez y resincroniza
  TEST_ASSERT_FALSE(t.due(1050));
  TEST_ASSERT_TRUE(t.due(1100));
}

void test_periodic_timer_wraparound() {
  PeriodicTimer t(100);
  TEST_ASSERT_TRUE(t.due(0xFFFFFFF0u));
  TEST_ASSERT_FALSE(t.due(0x00000010u));  // pasaron 32 ms
  TEST_ASSERT_TRUE(t.due(0x00000060u));   // pasaron 112 ms
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_pump_fit_and_duty);
  RUN_TEST(test_pump_min_duty);
  RUN_TEST(test_pump_fit_rejects_bad_points);
  RUN_TEST(test_pump_collected_volume);
  RUN_TEST(test_ph_two_point);
  RUN_TEST(test_ph_three_point_least_squares);
  RUN_TEST(test_ph_temperature_compensation);
  RUN_TEST(test_ph_rejects_bad_calibration);
  RUN_TEST(test_median_filter_rejects_spike);
  RUN_TEST(test_periodic_timer);
  RUN_TEST(test_periodic_timer_wraparound);
  return UNITY_END();
}
