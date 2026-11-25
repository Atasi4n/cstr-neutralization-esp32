#include "data/SettingsStore.h"

#include <Preferences.h>

namespace {
const char* pumpPrefix(PumpId id) {
  switch (id) {
    case PumpId::A: return "a";
    case PumpId::B: return "b";
    case PumpId::Air: return "air";
  }
  return "x";
}

// Claves NVS: máx. 15 caracteres.
void key(char* out, size_t n, const char* prefix, const char* field) {
  snprintf(out, n, "%s_%s", prefix, field);
}
}  // namespace

bool SettingsStore::loadPump(PumpId id, PumpCalibration& out) {
  Preferences p;
  if (!p.begin("pump", /*readOnly=*/true)) return false;
  char ka[16], kb[16], km[16];
  key(ka, sizeof ka, pumpPrefix(id), "a");
  key(kb, sizeof kb, pumpPrefix(id), "b");
  key(km, sizeof km, pumpPrefix(id), "min");
  const bool found = p.isKey(ka);
  if (found) out = PumpCalibration(p.getFloat(ka), p.getFloat(kb), p.getFloat(km));
  p.end();
  return found && out.valid();
}

void SettingsStore::savePump(PumpId id, const PumpCalibration& cal) {
  Preferences p;
  if (!p.begin("pump", false)) return;
  char ka[16], kb[16], km[16];
  key(ka, sizeof ka, pumpPrefix(id), "a");
  key(kb, sizeof kb, pumpPrefix(id), "b");
  key(km, sizeof km, pumpPrefix(id), "min");
  p.putFloat(ka, cal.a());
  p.putFloat(kb, cal.b());
  p.putFloat(km, cal.minDuty());
  p.end();
}

bool SettingsStore::loadPh(PhCalibration& out) {
  Preferences p;
  if (!p.begin("ph", true)) return false;
  const bool found = p.isKey("slope");
  if (found) out.set(p.getFloat("slope"), p.getFloat("offset"), p.getFloat("tcal", 25.0f));
  p.end();
  return found && out.valid();
}

void SettingsStore::savePh(const PhCalibration& cal) {
  Preferences p;
  if (!p.begin("ph", false)) return;
  p.putFloat("slope", cal.slopeVoltsPerPh());
  p.putFloat("offset", cal.offsetVolts());
  p.putFloat("tcal", cal.calTempC());
  p.end();
}

bool SettingsStore::loadRecipe(Recipe& out) {
  Preferences p;
  if (!p.begin("recipe", true)) return false;
  const bool found = p.isKey("flow");
  if (found) {
    out.pumpFlowLpm = p.getFloat("flow", out.pumpFlowLpm);
    out.durationS = p.getULong("dur", out.durationS);
    out.citricM = p.getFloat("cit", out.citricM);
    out.bicarbonateM = p.getFloat("bic", out.bicarbonateM);
    out.bottleCapacityL = p.getFloat("bottle", out.bottleCapacityL);
    out.sweepAirLpm = p.getFloat("air", out.sweepAirLpm);
  }
  p.end();
  return found;
}

void SettingsStore::saveRecipe(const Recipe& r) {
  Preferences p;
  if (!p.begin("recipe", false)) return;
  p.putFloat("flow", r.pumpFlowLpm);
  p.putULong("dur", r.durationS);
  p.putFloat("cit", r.citricM);
  p.putFloat("bic", r.bicarbonateM);
  p.putFloat("bottle", r.bottleCapacityL);
  p.putFloat("air", r.sweepAirLpm);
  p.end();
}
