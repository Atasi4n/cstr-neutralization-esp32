#pragma once
// Persistencia en NVS (Preferences). Namespaces: pump, ph, recipe (co2: pendiente).
// Llamar solo desde el loop principal (no desde callbacks web).
#include "core/Recipe.h"
#include "devices/PhCalibration.h"
#include "devices/PumpCalibration.h"

enum class PumpId : uint8_t { A = 0, B = 1, Air = 2 };

class SettingsStore {
public:
  // Devuelven false si no había datos guardados (deja `out` intacto).
  bool loadPump(PumpId id, PumpCalibration& out);
  void savePump(PumpId id, const PumpCalibration& cal);

  bool loadPh(PhCalibration& out);
  void savePh(const PhCalibration& cal);

  bool loadRecipe(Recipe& out);
  void saveRecipe(const Recipe& r);

  // Dirección OneWire asignada a cada rol de temperatura (0 reactor, 1 alim. A, 2 alim. B).
  bool loadTempRole(uint8_t role, uint8_t address[8]);
  void saveTempRole(uint8_t role, const uint8_t address[8]);

  // Número de la próxima corrida (para nombrar los CSV; sobrevive a reinicios).
  uint32_t nextRunNumber();  // devuelve el número y lo incrementa en NVS
};
