#pragma once
// Mensajes JSON del panel (WebSocket y REST). Sin Arduino: se prueba en env:native.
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
  uint32_t runNumber;   // número del CSV de la corrida (persistente)
  State state;
  uint32_t pumpedMs;
  uint32_t remainingMs;
  bool logging;
  FaultFlags active;   // las que bloquean (en modo prueba, sin las de pH)
  FaultFlags latched;
  bool testMode;       // modo prueba: corre sin vigilar el pH
  Reject reject;
  RecipeError recipeError;
  bool simulation;
  bool temperature;   // hay medición de temperatura (features::kTemperature)
  bool valveOpen;     // válvula de salida de líquido
  bool stirrerOn;
  bool pumpAOn;
  bool pumpBOn;
  uint32_t manualRemainingMs;  // state == Manual: apagado automático
  bool pumpsCalibrated;
  bool phCalibrated;
  float phVolts;      // voltaje del módulo de pH (ya multiplicado por el divisor)
  // Calibración de bomba en curso (state == Calibrating)
  uint8_t calPump;
  float calSeconds;
  uint32_t calRemainingMs;
  // Solo simulación
  uint8_t simFaults;
  float simBuffer;    // NAN = sonda en el reactor
  Sample sample;
};

constexpr uint8_t kPanelPumps = 2;  // A y B

struct CalView {
  const CalibrationBook* book;
  PumpCalibration pumps[kPanelPumps];
  bool pumpSaved[kPanelPumps];
  PhCalibration ph;
  bool phSaved;
};

namespace panel_json {

const char* pumpName(uint8_t id);           // "A", "B"
int pumpIdFromName(const char* name);       // -1 si no existe

// {"type":"status",...}
size_t status(char* buf, size_t cap, const StatusView& v);

// {"type":"cal",...}
size_t calibration(char* buf, size_t cap, const CalView& v);

// {"recipe":{...},"plan":{...},"error":"ok","valid":true,"applicable":true}
//   valid: se puede iniciar con ella; applicable: se puede guardar (aunque falte calibrar bombas).
size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, const PumpFlows& flows,
                     float reactorVolumeL);

// {"type":"history","runId":N,"final":bool,"samples":[[t_s,pumped_s,ph,tR],...]}
// Las muestras se leen con `at(ctx, i)` para i en [first, first + n) (buffer circular).
using SampleAt = const Sample& (*)(const void* ctx, size_t i);
size_t historyChunk(char* buf, size_t cap, uint32_t runId, SampleAt at, const void* ctx,
                    size_t first, size_t n, bool final);

}  // namespace panel_json
