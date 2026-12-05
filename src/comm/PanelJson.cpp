#include "comm/PanelJson.h"

#include <cstring>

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

int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

namespace panel_json {

const char* pumpName(uint8_t id) {
  switch (id) {
    case 0: return "A";
    case 1: return "B";
    case 2: return "air";
  }
  return "?";
}

int pumpIdFromName(const char* name) {
  if (name == nullptr) return -1;
  for (uint8_t i = 0; i < CalibrationBook::kPumps; ++i)
    if (std::strcmp(name, pumpName(i)) == 0) return i;
  return -1;
}

const char* tempRoleName(int8_t role) {
  switch (role) {
    case 0: return "reactor";
    case 1: return "feedA";
    case 2: return "feedB";
  }
  return nullptr;
}

int tempRoleFromName(const char* name) {
  if (name == nullptr) return -1;
  for (int8_t r = 0; r < 3; ++r)
    if (std::strcmp(name, tempRoleName(r)) == 0) return r;
  return -1;
}

bool parseAddress(const char* hex, uint8_t out[8]) {
  if (hex == nullptr || std::strlen(hex) != 16) return false;
  for (int i = 0; i < 8; ++i) {
    const int hi = hexNibble(hex[2 * i]), lo = hexNibble(hex[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

void formatAddress(const uint8_t addr[8], char out[17]) {
  static const char* kHex = "0123456789abcdef";
  for (int i = 0; i < 8; ++i) {
    out[2 * i] = kHex[addr[i] >> 4];
    out[2 * i + 1] = kHex[addr[i] & 0x0F];
  }
  out[16] = '\0';
}

size_t calibration(char* buf, size_t cap, const CalView& v) {
  JsonWriter w(buf, cap);
  w.beginObject().kvS("type", "cal").beginArray("pumps");
  for (uint8_t i = 0; i < CalibrationBook::kPumps; ++i) {
    if (i == 2 && !v.airPresent) continue;
    const PumpCalibration& c = v.pumps[i];
    w.beginObject()
        .kvS("id", pumpName(i))
        .kvB("saved", v.pumpSaved[i])
        .kvF("a", c.a(), 4)
        .kvF("b", c.b(), 4)
        .kvF("minDuty", c.minDuty(), 3)
        .kvF("maxLpm", c.maxFlowLpm(), 3)
        .beginArray("points");
    for (size_t k = 0; k < v.book->pumpPointCount(i); ++k) {
      const CalibrationPoint& p = v.book->pumpPoint(i, k);
      w.beginArray().vF(p.duty, 3).vF(p.lpm, 4).endArray();
    }
    w.endArray().endObject();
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
  w.endArray().endObject().beginArray("probes");
  for (size_t k = 0; k < v.probeCount; ++k) {
    char addr[17];
    formatAddress(v.probes[k].address, addr);
    w.beginObject().kvS("addr", addr).kvF("t", v.probes[k].tempC, 2);
    const char* role = tempRoleName(v.probes[k].role);
    if (role) w.kvS("role", role);
    else w.kvNull("role");
    w.endObject();
  }
  w.endArray().endObject();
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
      .kvB("co2", v.co2Available)
      .kvB("temp", v.temperature)
      .kvB("pumpsCal", v.pumpsCalibrated)
      .kvB("phCal", v.phCalibrated)
      .kvF("phVolts", v.phVolts, 4)
      .kvF("railV", v.railVolts, 1)
      .kvF("maxPumpLpm", v.limits.maxPumpLpm, 3)
      .kvF("maxAirLpm", v.limits.maxAirLpm, 3);
  if (v.state == State::Calibrating) {
    w.beginObject("cal")
        .kvS("pump", pumpName(v.calPump))
        .kvF("duty", v.calDuty, 3)
        .kvF("remainingS", v.calRemainingMs / 1000.0f, 1)
        .endObject();
  }
  if (v.simulation) {
    w.beginObject("simCtl")
        .kvB("highLevel", (v.simFaults & 1u) != 0)
        .kvB("railLost", (v.simFaults & 2u) != 0)
        .kvB("phDead", (v.simFaults & 4u) != 0)
        .kvF("buffer", v.simBuffer, 2)
        .endObject();
  }
  w.beginObject("s")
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

size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, float reactorVolumeL,
                     const FlowLimits& limits) {
  const ProcessPlan p = ProcessCalculator::plan(r, reactorVolumeL);
  const RecipeError e = ProcessCalculator::validate(r, reactorVolumeL, limits);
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
