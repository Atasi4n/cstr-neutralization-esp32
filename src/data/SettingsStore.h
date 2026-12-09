#pragma once
// Persistencia en NVS (Preferences). Namespaces: pump, ph, recipe, run.
// Llamar solo desde el loop principal (no desde callbacks web).
#include <cstdint>

#include "core/Recipe.h"
#include "devices/PhCalibration.h"
#include "devices/PumpCalibration.h"

enum class PumpId : uint8_t { A = 0, B = 1 };
constexpr uint8_t kPumpCount = 2;

class SettingsStore {
public:
  // Devuelven false si no había datos guardados (deja `out` intacto).
  bool loadPump(PumpId id, PumpCalibration& out);
  void savePump(PumpId id, const PumpCalibration& cal);
  void clearPump(PumpId id);

  bool loadPh(PhCalibration& out);
  void savePh(const PhCalibration& cal);

  bool loadRecipe(Recipe& out);
  void saveRecipe(const Recipe& r);

  // Número de la próxima corrida (para nombrar los CSV; sobrevive a reinicios).
  uint32_t nextRunNumber();  // devuelve el número y lo incrementa en NVS
};
