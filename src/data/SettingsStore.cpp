#include "data/SettingsStore.h"

#include <Preferences.h>

namespace {
// Caudal calibrado (L/min) de cada bomba de velocidad fija. Claves nuevas: las de la
// calibración vieja por duty ("a_a", "a_b", "a_min") se ignoran.
const char* pumpKey(PumpId id) { return id == PumpId::A ? "a_lpm" : "b_lpm"; }
}  // namespace

bool SettingsStore::loadPump(PumpId id, PumpCalibration& out) {
  Preferences p;
  if (!p.begin("pump", /*readOnly=*/true)) return false;
  const bool found = p.isKey(pumpKey(id));
  PumpCalibration cal;
  if (found) cal = PumpCalibration(p.getFloat(pumpKey(id), 0.0f));
  p.end();
  if (!found || !cal.valid()) return false;
  out = cal;
  return true;
}

void SettingsStore::savePump(PumpId id, const PumpCalibration& cal) {
  Preferences p;
  if (!p.begin("pump", false)) return;
  p.putFloat(pumpKey(id), cal.flowLpm());
  p.end();
}

void SettingsStore::clearPump(PumpId id) {
  Preferences p;
  if (!p.begin("pump", false)) return;
  p.remove(pumpKey(id));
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
  const bool found = p.isKey("dur");
  if (found) {
    out.durationS = p.getULong("dur", out.durationS);
    out.citricM = p.getFloat("cit", out.citricM);
    out.bicarbonateM = p.getFloat("bic", out.bicarbonateM);
    out.bottleCapacityL = p.getFloat("bottle", out.bottleCapacityL);
  }
  p.end();
  return found;
}

void SettingsStore::saveRecipe(const Recipe& r) {
  Preferences p;
  if (!p.begin("recipe", false)) return;
  p.putULong("dur", r.durationS);
  p.putFloat("cit", r.citricM);
  p.putFloat("bic", r.bicarbonateM);
  p.putFloat("bottle", r.bottleCapacityL);
  p.end();
}

uint32_t SettingsStore::nextRunNumber() {
  Preferences p;
  if (!p.begin("run", false)) return 0;
  const uint32_t n = p.getULong("next", 1);
  p.putULong("next", n + 1);
  p.end();
  return n;
}
