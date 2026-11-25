#pragma once
// Mensajes JSON del panel (WebSocket y REST). Sin Arduino: se prueba en env:native.
#include <cstddef>
#include <cstdint>

#include "core/FaultFlags.h"
#include "core/ProcessCalculator.h"
#include "core/ReactorController.h"
#include "core/Recipe.h"
#include "data/Sample.h"

struct StatusView {
  uint32_t runId;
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
  bool pumpsCalibrated;
  bool phCalibrated;
  float phVolts;      // voltaje crudo de la sonda (para calibrar)
  float railVolts;
  Sample sample;
};

namespace panel_json {

// {"type":"status",...}
size_t status(char* buf, size_t cap, const StatusView& v);

// {"recipe":{...},"plan":{...},"error":"ok"}
size_t recipeAndPlan(char* buf, size_t cap, const Recipe& r, float reactorVolumeL);

// {"type":"history","runId":N,"final":bool,"samples":[[t_s,pumped_s,ph,tR,co2Rate,co2Cum],...]}
// Las muestras se leen con `at(ctx, i)` para i en [first, first + n) (buffer circular).
using SampleAt = const Sample& (*)(const void* ctx, size_t i);
size_t historyChunk(char* buf, size_t cap, uint32_t runId, SampleAt at, const void* ctx,
                    size_t first, size_t n, bool final);

}  // namespace panel_json
