#pragma once
// Guarda en memoria no volátil las calibraciones, la receta y el número de corrida.
#include <cstdint>

#include "core/Recipe.h"
#include "devices/PhCalibration.h"
#include "devices/PumpCalibration.h"

enum class PumpId : uint8_t { A = 0, B = 1 };
constexpr uint8_t kPumpCount = 2;

class SettingsStore {
public:
  // Devuelven false si no hay datos guardados.
  bool loadPump(PumpId id, PumpCalibration& out);
  void savePump(PumpId id, const PumpCalibration& cal);
  void clearPump(PumpId id);

  bool loadPh(PhCalibration& out);
  void savePh(const PhCalibration& cal);

  bool loadRecipe(Recipe& out);
  void saveRecipe(const Recipe& r);

  // Número de la próxima corrida.
  uint32_t nextRunNumber();  // Devuelve el número y lo incrementa.
};
