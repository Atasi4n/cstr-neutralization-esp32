// Pruebas de Debouncer, JsonWriter, mensajes del panel y del modelo SimulatedReactor.
#include <unity.h>

#include <cmath>
#include <cstring>

#include "../fakes/Fakes.h"
#include "comm/PanelJson.h"
#include "core/SweepEstimator.h"
#include "sim/SimulatedReactor.h"
#include "util/Debouncer.h"
#include "util/JsonWriter.h"

void setUp() {}
void tearDown() {}

static bool contains(const char* hay, const char* needle) { return std::strstr(hay, needle) != nullptr; }

// ── Debouncer ────────────────────────────────────────────────
void test_debouncer_ignores_bounces() {
  Debouncer d(50, false);
  TEST_ASSERT_FALSE(d.update(true, 0));
  TEST_ASSERT_FALSE(d.update(false, 10));  // rebote
  TEST_ASSERT_FALSE(d.update(true, 20));
  TEST_ASSERT_FALSE(d.update(true, 60));   // 40 ms estable: todavía no
  TEST_ASSERT_TRUE(d.update(true, 70));    // 50 ms estable
  TEST_ASSERT_TRUE(d.state());
  TEST_ASSERT_FALSE(d.update(true, 200));  // sin cambio, sin flanco
}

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
  v.active.set(Fault::HighLevel);
  v.sample.ph = 6.3f;
  v.sample.co2Pct = NAN;
  v.phVolts = NAN;
  v.railVolts = 12.1f;
  char buf[2048];
  const size_t n = panel_json::status(buf, sizeof buf, v);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_EQUAL(std::strlen(buf), n);
  TEST_ASSERT_TRUE(contains(buf, "\"state\":\"running\""));
  TEST_ASSERT_TRUE(contains(buf, "\"pumpedS\":12.3"));
  TEST_ASSERT_TRUE(contains(buf, "\"faults\":[\"nivel alto\"]"));
  TEST_ASSERT_TRUE(contains(buf, "\"ph\":6.300"));
  TEST_ASSERT_TRUE(contains(buf, "\"co2Pct\":null"));
}

void test_recipe_and_plan_json() {
  Recipe r;  // 0.25 L/min, 30 min
  char buf[1024];
  TEST_ASSERT_TRUE(panel_json::recipeAndPlan(buf, sizeof buf, r, 2.5f) > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"effluentL\":15.000"));
  TEST_ASSERT_TRUE(contains(buf, "\"tauMin\":5.00"));
  TEST_ASSERT_TRUE(contains(buf, "\"valid\":true"));
  r.durationS = 3600;  // 30 L > 17.1 L
  TEST_ASSERT_TRUE(panel_json::recipeAndPlan(buf, sizeof buf, r, 2.5f) > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"valid\":false"));
}

static Sample gSamples[100];
static const Sample& sampleAt(const void*, size_t i) { return gSamples[i]; }

void test_history_chunks_fit_buffer() {
  for (size_t i = 0; i < 100; ++i) {
    gSamples[i] = Sample{};
    gSamples[i].tMs = 1000u * i;
    gSamples[i].ph = 6.3f;
    gSamples[i].tReactorC = 24.8f;
    gSamples[i].co2RateMlMin = 1234.5f;
    gSamples[i].co2CumulativeMl = 99999.9f;
  }
  char buf[2048];
  const size_t n = panel_json::historyChunk(buf, sizeof buf, 1, sampleAt, nullptr, 10, 30, false);
  TEST_ASSERT_TRUE(n > 0);  // el tamaño de bloque del firmware (30) cabe en 2 KB
  TEST_ASSERT_TRUE(contains(buf, "\"samples\":[[10.0,"));
  const size_t empty = panel_json::historyChunk(buf, sizeof buf, 1, sampleAt, nullptr, 0, 0, true);
  TEST_ASSERT_TRUE(empty > 0);
  TEST_ASSERT_TRUE(contains(buf, "\"samples\":[]"));
}

// ── Simulación ───────────────────────────────────────────────
struct SimRig {
  FakeFlow a, b, air;
  FakePower stirrer;
  SimulatedReactor sim{a, b, stirrer, &air};
  SweepEstimator est{sim.co2(), air};
  uint32_t now = 0;
  void run(float minutes) {
    const uint32_t steps = static_cast<uint32_t>(minutes * 600.0f);  // pasos de 100 ms
    for (uint32_t i = 0; i < steps; ++i) {
      now += 100;
      sim.update(now);
      est.update(now);
    }
  }
};

void test_sim_starts_as_distilled_water() {
  SimRig r;
  r.run(1.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 5.8f, r.sim.truePh());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, r.sim.headspaceCo2Fraction());
}

void test_sim_equivalence_steady_state() {
  SimRig r;
  r.a.setFlowLpm(0.25f);
  r.b.setFlowLpm(0.25f);
  r.air.setFlowLpm(1.0f);
  r.stirrer.setPower(0.6f);
  r.run(30.0f);  // 6 τ
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 6.3f, r.sim.truePh());
  // Liberado < generado teórico (927 mL/min): parte sale disuelto.
  TEST_ASSERT_TRUE(r.sim.releaseMlMin() > 300.0f);
  TEST_ASSERT_TRUE(r.sim.releaseMlMin() < 927.0f);
  // El estimador de barrido recupera lo liberado a partir del % medido.
  TEST_ASSERT_FLOAT_WITHIN(0.1f * r.sim.releaseMlMin(), r.sim.releaseMlMin(), r.est.rateMlMin());
  TEST_ASSERT_TRUE(r.est.cumulativeMl() > 0.0f);
}

void test_sim_acid_and_base_excess() {
  SimRig acid;
  acid.a.setFlowLpm(0.25f);
  acid.run(30.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.3f, 2.4f, acid.sim.truePh());

  SimRig base;
  base.b.setFlowLpm(0.25f);
  base.run(30.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.3f, 8.2f, base.sim.truePh());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_debouncer_ignores_bounces);
  RUN_TEST(test_json_writer_basic_nan_and_escape);
  RUN_TEST(test_json_writer_overflow_reports_not_ok);
  RUN_TEST(test_status_json);
  RUN_TEST(test_recipe_and_plan_json);
  RUN_TEST(test_history_chunks_fit_buffer);
  RUN_TEST(test_sim_starts_as_distilled_water);
  RUN_TEST(test_sim_equivalence_steady_state);
  RUN_TEST(test_sim_acid_and_base_excess);
  return UNITY_END();
}
