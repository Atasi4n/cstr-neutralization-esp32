// Serialización de los mensajes del panel.

#include "comm/PanelJson.h"

#include <cstring>

#include "sim/SimFaults.h"
#include "util/JsonWriter.h"

namespace {

constexpr Fault kAllFaults[] = {Fault::PhNotCalibrated, Fault::PhStale, Fault::EffluentFull};

void faultList(JsonWriter& w, const char* key, FaultFlags f) {
  w.beginArray(key);
  for (Fault x : kAllFaults)
    if (f.has(x)) w.vS(faultName(x));
  w.endArray();
}

void recipeObject(JsonWriter& w, const Recipe& r) {
  w.beginObject("recipe")
      .kvU("durationS", r.durationS)
      .kvF("citricM", r.citricM, 4)
      .kvF("bicarbonateM", r.bicarbonateM, 4)
      .kvF("bottleCapacityL", r.bottleCapacityL, 2)
      .endObject();
}

size_t finish(const JsonWriter& w) { return w.ok() ? w.length() : 0; }

}  // namespace

namespace panel_json {

const char* pumpName(uint8_t id) {
  switch (id) {
    case 0: return "A";
    case 1: return "B";
  }
  return "?";
}

int pumpIdFromName(const char* name) {
  if (name == nullptr) return -1;
  for (uint8_t i = 0; i < kPanelPumps; ++i)
    if (std::strcmp(name, pumpName(i)) == 0) return i;
  return -1;
}

size_t calibration(char* buf, size_t cap, const CalView& v) {
  JsonWriter w(buf, cap);
  w.beginObject().kvS("type", "cal").beginArray("pumps");
  for (uint8_t i = 0; i < kPanelPumps; ++i) {
    w.beginObject()
        .kvS("id", pumpName(i))
        .kvB("saved", v.pumpSaved[i])
        .kvF("lpm", v.pumps[i].flowLpm(), 4)
        .endObject();
  }
  w.endArray()
      .beginObject("ph")
      .kvB("valid", v.ph.valid())
      .kvB("saved", v.phSaved)
      .kvF("slope", v.ph.slopeVoltsPerPh(), 5)
      .kvF("offset", v.ph.offsetVolts(), 4)
      .kvF("tcal", v.ph.calTempC(), 1)
      .beginArray("points");
  for (size_t k = 0; k < v.book->phPointCount(); ++k) {
    const PhCalPoint& p = v.book->phPoint(k);
    w.beginArray().vF(p.ph, 2).vF(p.volts, 4).vF(p.tempC, 1).endArray();
  }
  w.endArray().endObject().endObject();
  return finish(w);
}

size_t status(char* buf, size_t cap, const StatusView& v) {
  JsonWriter w(buf, cap);
  const Sample& s = v.sample;
  w.beginObject()
      .kvS("type", "status")
      .kvU("runId", v.runId)
      .kvU("runNumber", v.runNumber)
      .kvS("state", stateName(v.state))
      .kvF("pumpedS", v.pumpedMs / 1000.0f, 1)
      .kvF("remainingS", v.remainingMs / 1000.0f, 1)
      .kvB("logging", v.logging);
  faultList(w, "faults", v.active);
  faultList(w, "latched", v.latched);
  w.kvS("reject", rejectName(v.reject))
      .kvS("recipeError", recipeErrorName(v.recipeError))
      .kvB("sim", v.simulation)
      .kvB("testMode", v.testMode)
      .kvB("temp", v.temperature)
      .kvB("valve", v.valveOpen)
      .kvB("stirrer", v.stirrerOn)
      .kvB("pumpsCal", v.pumpsCalibrated)
      .kvB("phCal", v.phCalibrated)
      .kvF("phVolts", v.phVolts, 4);
  w.beginObject("relays")
      .kvB("a", v.pumpAOn)
      .kvB("b", v.pumpBOn)
      .kvB("stirrer", v.stirrerOn)
      .kvB("valve", v.valveOpen)
      .endObject();
  if (v.state == State::Manual) w.kvF("manualS", v.manualRemainingMs / 1000.0f, 0);
  if (v.state == State::Calibrating) {
    w.beginObject("cal")
        .kvS("pump", pumpName(v.calPump))
        .kvF("seconds", v.calSeconds, 1)
        .kvF("remainingS", v.calRemainingMs / 1000.0f, 1)
        .endObject();
  }
  if (v.simulation) {
    w.beginObject("simCtl")
        .kvB("phDead", (v.simFaults & static_cast<uint8_t>(SimFault::PhDead)) != 0)
        .kvF("buffer", v.simBuffer, 2)
        .endObject();
  }
  w.beginObject("s")
      .kvF("t", s.tMs / 1000.0f, 1)
      .kvF("ph", s.ph, 3)
      .kvF("tR", s.tReactorC, 2)
      .kvF("tA", s.tFeedAC, 2)
      .kvF("tB", s.tFeedBC, 2)
      .kvF("qA", s.flowALpm, 3)
      .kvF("qB", s.flowBLpm, 3)
      .endObject()
      .endObject();
  return finish(w);
}

size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, const PumpFlows& flows,
                     float reactorVolumeL) {
  const ProcessPlan p = ProcessCalculator::plan(r, flows, reactorVolumeL);
  const RecipeError e = ProcessCalculator::validate(r, flows, reactorVolumeL);
  JsonWriter w(buf, cap);
  w.beginObject();
  recipeObject(w, r);
  w.beginObject("plan")
      .kvF("flowALpm", p.flowALpm, 3)
      .kvF("flowBLpm", p.flowBLpm, 3)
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
      .kvF("stoichRatio", p.stoichRatio, 3)
      .kvF("flowImbalance", p.flowImbalance, 3)
      .endObject()
      .kvS("error", recipeErrorName(e))
      .kvB("valid", e == RecipeError::None)
      .kvB("applicable", e == RecipeError::None || e == RecipeError::PumpNotCalibrated)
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
        .endArray();
  }
  w.endArray().endObject();
  return finish(w);
}

}  // namespace panel_json
