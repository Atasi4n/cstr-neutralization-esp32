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
  FaultFlags active;
  FaultFlags latched;
  Reject reject;
  RecipeError recipeError;
  bool simulation;
  bool co2Available;
  bool temperature;   // hay medición de temperatura (features::kTemperature)
  bool pumpsCalibrated;
  bool phCalibrated;
  float phVolts;      // voltaje crudo de la sonda (para calibrar)
  float railVolts;
  FlowLimits limits;
  // Calibración de bomba en curso (state == Calibrating)
  uint8_t calPump;
  float calDuty;
  uint32_t calRemainingMs;
  // Solo simulación
  uint8_t simFaults;
  float simBuffer;    // NAN = sonda en el reactor
  Sample sample;
};

struct ProbeView {
  uint8_t address[8];
  float tempC;
  int8_t role;  // -1 sin rol; 0 reactor, 1 alim. A, 2 alim. B
};

struct CalView {
  const CalibrationBook* book;
  PumpCalibration pumps[CalibrationBook::kPumps];
  bool pumpSaved[CalibrationBook::kPumps];
  bool airPresent;
  PhCalibration ph;
  bool phSaved;
  const ProbeView* probes;
  size_t probeCount;
};

namespace panel_json {

const char* pumpName(uint8_t id);           // "A", "B", "air"
int pumpIdFromName(const char* name);       // -1 si no existe
const char* tempRoleName(int8_t role);      // "reactor", "feedA", "feedB" o nullptr
int tempRoleFromName(const char* name);     // -1 si no existe
// "28ff4a..." (16 hex) -> 8 bytes. false si el formato no es válido.
bool parseAddress(const char* hex, uint8_t out[8]);
void formatAddress(const uint8_t addr[8], char out[17]);

// {"type":"status",...}
size_t status(char* buf, size_t cap, const StatusView& v);

// {"type":"cal",...}
size_t calibration(char* buf, size_t cap, const CalView& v);

// {"recipe":{...},"plan":{...},"error":"ok","valid":true}
size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, float reactorVolumeL,
                     const FlowLimits& limits = FlowLimits{});

// {"type":"history","runId":N,"final":bool,"samples":[[t_s,pumped_s,ph,tR,co2Rate,co2Cum],...]}
// Las muestras se leen con `at(ctx, i)` para i en [first, first + n) (buffer circular).
using SampleAt = const Sample& (*)(const void* ctx, size_t i);
size_t historyChunk(char* buf, size_t cap, uint32_t runId, SampleAt at, const void* ctx,
                    size_t first, size_t n, bool final);

}  // namespace panel_json
