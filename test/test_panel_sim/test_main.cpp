// Pruebas de JsonWriter, mensajes del panel y del modelo SimulatedReactor.
#include <unity.h>

#include <cmath>
#include <cstring>

#include "../fakes/Fakes.h"
#include "comm/PanelJson.h"
#include "sim/SimulatedReactor.h"
#include "util/JsonWriter.h"

void setUp() {}
void tearDown() {}

static bool contains(const char* hay, const char* needle) { return std::strstr(hay, needle) != nullptr; }

// ── JsonWriter ───────────────────────────────────────────────
void test_json_writer_basic_nan_and_escape() {
  char buf[128];
  JsonWriter w(buf, sizeof buf);
  w.beginObject()
      .kvS("s", "a\"b")
      .kvF("x", 1.25f, 2)
      .kvF("n", NAN, 2)
      .kvB("b", true)
      .beginArray("arr")
      .vU(1)
      .vU(2)
      .endArray()
      .endObject();
  TEST_ASSERT_TRUE(w.ok());
  TEST_ASSERT_EQUAL_STRING("{\"s\":\"a\\\"b\",\"x\":1.25,\"n\":null,\"b\":true,\"arr\":[1,2]}", buf);
}

void test_json_writer_overflow_reports_not_ok() {
  char buf[16];
  JsonWriter w(buf, sizeof buf);
  w.beginObject().kvS("key", "a long value that does not fit").endObject();
  TEST_ASSERT_FALSE(w.ok());
  TEST_ASSERT_TRUE(std::strlen(buf) < sizeof buf);
}

// ── Mensajes del panel ───────────────────────────────────────
void test_status_json() {
  StatusView v{};
  v.runId = 3;
  v.state = State::Running;
  v.pumpedMs = 12345;
  v.active.set(Fault::PhStale);
  v.active.set(Fault::PhNotCalibrated);
  v.testMode = true;
  v.sample.ph = 6.3f;
  v.sample.tReactorC = NAN;
  v.phVolts = NAN;
  v.valveOpen = true;
  v.stirrerOn = true;
  v.pumpAOn = true;
  char buf[2048];
  const size_t n = panel_json::status(buf, sizeof buf, v);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_EQUAL(std::strlen(buf), n);
  TEST_ASSERT_TRUE(contains(buf, "\"state\":\"running\""));
  TEST_ASSERT_TRUE(contains(buf, "\"pumpedS\":12.3"));
  TEST_ASSERT_TRUE(contains(buf, "\"faults\":[\"pH sin calibrar\",\"pH sin lectura\"]"));
  TEST_ASSERT_TRUE(contains(buf, "\"testMode\":true"));
  TEST_ASSERT_TRUE(contains(buf, "\"ph\":6.300"));
  TEST_ASSERT_TRUE(contains(buf, "\"valve\":true"));
  TEST_ASSERT_TRUE(contains(buf, "\"stirrer\":true"));
  TEST_ASSERT_TRUE(contains(buf, "\"relays\":{\"a\":true,\"b\":false,\"stirrer\":true,\"valve\":true}"));
  TEST_ASSERT_FALSE(contains(buf, "\"manualS\""));
  TEST_ASSERT_TRUE(contains(buf, "\"tR\":null"));
  TEST_ASSERT_FALSE(contains(buf, "co2"));
  TEST_ASSERT_FALSE(contains(buf, "simCtl"));  // build real: nada de simulación
}

void test_recipe_and_plan_json() {
  Recipe r;  // 30 min
  PumpFlows f;
  f.aLpm = 0.25f;
  f.bLpm = 0.25f;
  char buf[1024];
  TEST_ASSERT_TRUE(panel_json::recipeAndPlan(buf, sizeof buf, r, f, 2.5f) > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"effluentL\":15.000"));
  TEST_ASSERT_TRUE(contains(buf, "\"tauMin\":5.00"));
  TEST_ASSERT_TRUE(contains(buf, "\"stoichRatio\":1.000"));
  TEST_ASSERT_TRUE(contains(buf, "\"valid\":true"));
  r.durationS = 3600;  // 30 L > 17.1 L
  TEST_ASSERT_TRUE(panel_json::recipeAndPlan(buf, sizeof buf, r, f, 2.5f) > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"valid\":false,\"applicable\":false"));
  // Sin calibrar: no se puede iniciar, pero sí guardar la receta.
  r.durationS = 1800;
  f.bLpm = 0.0f;
  TEST_ASSERT_TRUE(panel_json::recipeAndPlan(buf, sizeof buf, r, f, 2.5f) > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"error\":\"bombas sin calibrar\""));
  TEST_ASSERT_TRUE(contains(buf, "\"valid\":false,\"applicable\":true"));
}

static Sample gSamples[100];
static const Sample& sampleAt(const void*, size_t i) { return gSamples[i]; }

void test_history_chunks_fit_buffer() {
  for (size_t i = 0; i < 100; ++i) {
    gSamples[i] = Sample{};
    gSamples[i].tMs = 100000u * i;
    gSamples[i].pumpedMs = 100000u * i;
    gSamples[i].ph = 6.3f;
    gSamples[i].tReactorC = 24.8f;
  }
  char buf[2048];
  const size_t n = panel_json::historyChunk(buf, sizeof buf, 1, sampleAt, nullptr, 50, 40, false);
  TEST_ASSERT_TRUE(n > 0);  // el tamaño de bloque del firmware (40) cabe en 2 KB
  TEST_ASSERT_TRUE(contains(buf, "\"samples\":[[5000.0,5000.0,6.300,24.80]"));
  const size_t empty = panel_json::historyChunk(buf, sizeof buf, 1, sampleAt, nullptr, 0, 0, true);
  TEST_ASSERT_TRUE(empty > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"samples\":[]"));
}

// ── Simulación ───────────────────────────────────────────────
struct SimRig {
  FakePump a{0.25f}, b{0.25f};
  FakeValve valve;
  SimulatedReactor sim{a, b, valve};
  uint32_t now = 0;
  SimRig() { valve.open(); }
  void run(float minutes) {
    const uint32_t steps = static_cast<uint32_t>(minutes * 600.0f);  // pasos de 100 ms
    for (uint32_t i = 0; i < steps; ++i) {
      now += 100;
      sim.update(now);
    }
  }
};

void test_sim_starts_as_distilled_water() {
  SimRig r;
  r.run(1.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 5.8f, r.sim.truePh());
}

void test_sim_equivalence_steady_state() {
  SimRig r;
  r.a.start();
  r.b.start();
  r.run(30.0f);  // 6 τ
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 6.3f, r.sim.truePh());
}

void test_sim_acid_and_base_excess() {
  SimRig acid;
  acid.a.start();
  acid.run(30.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.3f, 2.4f, acid.sim.truePh());

  SimRig base;
  base.b.start();
  base.run(30.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.3f, 8.2f, base.sim.truePh());
}

void test_sim_no_feed_with_valve_closed() {
  SimRig r;
  r.valve.close();  // calibrando: la bomba descarga en una probeta
  r.a.start();
  r.run(10.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 5.8f, r.sim.truePh());
}

// ── Calibración en el panel ─────────────────────────────────
void test_pump_names() {
  TEST_ASSERT_EQUAL(0, panel_json::pumpIdFromName("A"));
  TEST_ASSERT_EQUAL(1, panel_json::pumpIdFromName("B"));
  TEST_ASSERT_EQUAL(-1, panel_json::pumpIdFromName("air"));  // ya no hay bomba de aire
  TEST_ASSERT_EQUAL(-1, panel_json::pumpIdFromName("C"));
}

void test_calibration_json() {
  CalibrationBook book;
  book.addPhPoint(7.0f, 2.5f, 25.0f);
  CalView v{};
  v.book = &book;
  v.pumps[0] = PumpCalibration(0.25f);
  v.pumpSaved[0] = true;
  v.ph = SimulatedReactor::idealCalibration();
  char buf[2048];
  TEST_ASSERT_TRUE(panel_json::calibration(buf, sizeof buf, v) > 0);
  TEST_ASSERT_TRUE(contains(buf, "{\"id\":\"A\",\"saved\":true,\"lpm\":0.2500}"));
  TEST_ASSERT_TRUE(contains(buf, "{\"id\":\"B\",\"saved\":false,\"lpm\":0.0000}"));
  TEST_ASSERT_TRUE(contains(buf, "\"ph\":{\"valid\":true"));
  TEST_ASSERT_TRUE(contains(buf, "\"points\":[[7.00,2.5000,25.0]]"));
}

void test_status_json_calibrating_and_sim() {
  StatusView v{};
  v.state = State::Calibrating;
  v.calPump = 1;
  v.calSeconds = 60.0f;
  v.calRemainingMs = 42000;
  v.simulation = true;
  v.simFaults = static_cast<uint8_t>(SimFault::PhDead);
  v.simBuffer = NAN;
  char buf[2048];
  TEST_ASSERT_TRUE(panel_json::status(buf, sizeof buf, v) > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"cal\":{\"pump\":\"B\",\"seconds\":60.0,\"remainingS\":42.0}"));
  TEST_ASSERT_TRUE(contains(buf, "\"phDead\":true"));
  TEST_ASSERT_TRUE(contains(buf, "\"buffer\":null"));
}

// ── Sonda de pH simulada y fallas ───────────────────────────
void test_sim_ph_goes_through_calibration_and_buffer() {
  SimRig r;
  r.run(1.0f);
  CalibratedPhProbe& ph = r.sim.ph();
  TEST_ASSERT_TRUE(ph.healthy());
  TEST_ASSERT_FLOAT_WITHIN(0.05f, r.sim.truePh(), ph.ph());

  r.sim.setProbeBuffer(4.0f);
  r.run(0.1f);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 4.0f, ph.ph());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.5f + 0.18f * 3.0f, ph.volts());

  PhCalibration none;  // sin calibrar: sin pH
  ph.setCalibration(none);
  TEST_ASSERT_FALSE(ph.healthy());
  ph.setCalibration(SimulatedReactor::idealCalibration());

  r.sim.setProbeBuffer(NAN);
  r.sim.setFault(SimFault::PhDead, true);
  TEST_ASSERT_FALSE(ph.healthy());
  TEST_ASSERT_TRUE(std::isnan(ph.volts()));
  TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>(SimFault::PhDead), r.sim.faults());
  r.sim.setFault(SimFault::PhDead, false);
  TEST_ASSERT_TRUE(ph.healthy());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_json_writer_basic_nan_and_escape);
  RUN_TEST(test_json_writer_overflow_reports_not_ok);
  RUN_TEST(test_status_json);
  RUN_TEST(test_recipe_and_plan_json);
  RUN_TEST(test_history_chunks_fit_buffer);
  RUN_TEST(test_sim_starts_as_distilled_water);
  RUN_TEST(test_sim_equivalence_steady_state);
  RUN_TEST(test_sim_acid_and_base_excess);
  RUN_TEST(test_sim_no_feed_with_valve_closed);
  RUN_TEST(test_pump_names);
  RUN_TEST(test_calibration_json);
  RUN_TEST(test_status_json_calibrating_and_sim);
  RUN_TEST(test_sim_ph_goes_through_calibration_and_buffer);
  return UNITY_END();
}
