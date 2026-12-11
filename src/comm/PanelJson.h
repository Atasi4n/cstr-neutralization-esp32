#pragma once
// Construye los mensajes JSON que recibe el panel web.
#include <cstddef>
#include <cstdint>

#include "core/FaultFlags.h"
#include "core/ProcessCalculator.h"
#include "core/ReactorController.h"
#include "core/Recipe.h"
#include "data/Sample.h"
#include "devices/CalibrationBook.h"
#include "devices/PhCalibration.h"
#include "devices/PumpCalibration.h"

struct StatusView {
  uint32_t runId;
  uint32_t runNumber;   // Número del CSV de la corrida.
  State state;
  uint32_t pumpedMs;
  uint32_t remainingMs;
  bool logging;
  FaultFlags active;   // Fallas que bloquean.
  FaultFlags latched;
  bool testMode;       // Corre sin vigilar el pH.
  Reject reject;
  RecipeError recipeError;
  bool simulation;
  bool temperature;   // Hay medición de temperatura.
  bool valveOpen;     // Válvula de salida de líquido.
  bool stirrerOn;
  bool pumpAOn;
  bool pumpBOn;
  uint32_t manualRemainingMs;  // Tiempo restante de la prueba de componentes.
  bool pumpsCalibrated;
  bool phCalibrated;
  float phVolts;      // Voltaje del módulo de pH.
  // Calibración de bomba en curso.
  uint8_t calPump;
  float calSeconds;
  uint32_t calRemainingMs;
  // Solo simulación.
  uint8_t simFaults;
  float simBuffer;    // NAN: sonda en el reactor.
  Sample sample;
};

constexpr uint8_t kPanelPumps = 2;  // Bombas A y B.

struct CalView {
  const CalibrationBook* book;
  PumpCalibration pumps[kPanelPumps];
  bool pumpSaved[kPanelPumps];
  PhCalibration ph;
  bool phSaved;
};

namespace panel_json {

const char* pumpName(uint8_t id);           // "A" o "B".
int pumpIdFromName(const char* name);       // -1 si no existe.

// {"type":"status",...}
size_t status(char* buf, size_t cap, const StatusView& v);

// {"type":"cal",...}
size_t calibration(char* buf, size_t cap, const CalView& v);

// {"recipe":{...},"plan":{...},"error":"ok","valid":true,"applicable":true}
//   valid: se puede iniciar con ella. applicable: se puede guardar.
size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, const PumpFlows& flows,
                     float reactorVolumeL);

// {"type":"history","runId":N,"final":bool,"samples":[[t_s,pumped_s,ph,tR],...]}
// Las muestras desde first se leen con la función at, de un buffer circular.
using SampleAt = const Sample& (*)(const void* ctx, size_t i);
size_t historyChunk(char* buf, size_t cap, uint32_t runId, SampleAt at, const void* ctx,
                    size_t first, size_t n, bool final);

}  // namespace panel_json
