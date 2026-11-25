#include "comm/PanelJson.h"

#include "util/JsonWriter.h"

namespace {

constexpr Fault kAllFaults[] = {Fault::HighLevel, Fault::PhStale, Fault::Co2Stale,
                                Fault::RailLost, Fault::EffluentFull};

void faultList(JsonWriter& w, const char* key, FaultFlags f) {
  w.beginArray(key);
  for (Fault x : kAllFaults)
    if (f.has(x)) w.vS(faultName(x));
  w.endArray();
}

void recipeObject(JsonWriter& w, const Recipe& r) {
  w.beginObject("recipe")
      .kvF("pumpFlowLpm", r.pumpFlowLpm, 3)
      .kvU("durationS", r.durationS)
      .kvF("citricM", r.citricM, 4)
      .kvF("bicarbonateM", r.bicarbonateM, 4)
      .kvF("bottleCapacityL", r.bottleCapacityL, 2)
      .kvF("sweepAirLpm", r.sweepAirLpm, 3)
      .endObject();
}

size_t finish(const JsonWriter& w) { return w.ok() ? w.length() : 0; }

}  // namespace

namespace panel_json {

size_t status(char* buf, size_t cap, const StatusView& v) {
  JsonWriter w(buf, cap);
  const Sample& s = v.sample;
  w.beginObject()
      .kvS("type", "status")
      .kvU("runId", v.runId)
      .kvS("state", stateName(v.state))
      .kvF("pumpedS", v.pumpedMs / 1000.0f, 1)
      .kvF("remainingS", v.remainingMs / 1000.0f, 1)
      .kvB("logging", v.logging);
  faultList(w, "faults", v.active);
  faultList(w, "latched", v.latched);
  w.kvS("reject", rejectName(v.reject))
      .kvS("recipeError", recipeErrorName(v.recipeError))
      .kvB("sim", v.simulation)
      .kvB("co2", v.co2Available)
      .kvB("pumpsCal", v.pumpsCalibrated)
      .kvB("phCal", v.phCalibrated)
      .kvF("phVolts", v.phVolts, 4)
      .kvF("railV", v.railVolts, 1)
      .beginObject("s")
      .kvF("t", s.tMs / 1000.0f, 1)
      .kvF("ph", s.ph, 3)
      .kvF("tR", s.tReactorC, 2)
      .kvF("tA", s.tFeedAC, 2)
      .kvF("tB", s.tFeedBC, 2)
      .kvF("co2Pct", s.co2Pct, 2)
      .kvF("co2Rate", s.co2RateMlMin, 1)
      .kvF("co2Cum", s.co2CumulativeMl, 1)
      .kvF("qA", s.flowALpm, 3)
      .kvF("qB", s.flowBLpm, 3)
      .endObject()
      .endObject();
  return finish(w);
}

size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, float reactorVolumeL) {
  const ProcessPlan p = ProcessCalculator::plan(r, reactorVolumeL);
  const RecipeError e = ProcessCalculator::validate(r, reactorVolumeL);
  JsonWriter w(buf, cap);
  w.beginObject();
  recipeObject(w, r);
  w.beginObject("plan")
      .kvF("totalFlowLpm", p.totalFlowLpm, 3)
      .kvF("tauMin", p.residenceTimeMin, 2)
      .kvF("steadyStateMin", p.steadyStateMin, 2)
      .kvF("durationMin", p.durationMin, 2)
      .kvF("residenceTimes", p.residenceTimesInRun, 2)
      .kvF("feedAL", p.feedAL, 3)
      .kvF("feedBL", p.feedBL, 3)
      .kvF("effluentL", p.effluentL, 3)
      .kvF("citricG", p.citricGrams, 1)
      .kvF("bicarbonateG", p.bicarbonateGrams, 1)
      .kvF("co2RateMlMin", p.co2RateMlMin, 1)
      .kvF("co2TotalMl", p.co2TotalMl, 0)
      .kvF("co2ReleasableMl", p.co2ReleasableMl, 0)
      .endObject()
      .kvS("error", recipeErrorName(e))
      .kvB("valid", e == RecipeError::None)
      .endObject();
  return finish(w);
}

size_t historyChunk(char* buf, size_t cap, uint32_t runId, SampleAt at, const void* ctx,
                    size_t first, size_t n, bool final) {
  JsonWriter w(buf, cap);
  w.beginObject().kvS("type", "history").kvU("runId", runId).kvB("final", final).beginArray("samples");
  for (size_t i = first; i < first + n; ++i) {
    const Sample& s = at(ctx, i);
    w.beginArray()
        .vF(s.tMs / 1000.0f, 1)
        .vF(s.pumpedMs / 1000.0f, 1)
        .vF(s.ph, 3)
        .vF(s.tReactorC, 2)
        .vF(s.co2RateMlMin, 1)
        .vF(s.co2CumulativeMl, 1)
        .endArray();
  }
  w.endArray().endObject();
  return finish(w);
}

}  // namespace panel_json
