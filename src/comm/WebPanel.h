#pragma once
// Panel web en modo Access Point: AsyncWebServer + AsyncWebSocket ("/ws").
// Sirve index.html, app.js y chart.umd.min.js(.gz) desde LittleFS (sin CDN: no hay internet en AP).
//
// Concurrencia: los callbacks corren en la tarea de AsyncTCP. Solo hacen:
//   - push() de comandos a la CommandQueue,
//   - leer la copia de la receta/límites/ruta del CSV protegida con un spinlock,
//   - anotar clientes nuevos (el historial se les envía desde el loop principal),
//   - (solo simulación) activar fallas simuladas: flags atómicos del modelo.
#include <Arduino.h>
#include <ESPAsyncWebServer.h>

#include "core/Commands.h"
#include "core/ProcessCalculator.h"
#include "core/Recipe.h"
#include "sim/SimFaults.h"

class WebPanel {
public:
  WebPanel(CommandSink& sink, float reactorVolumeL, SimFaultControl* sim = nullptr);

  bool begin(const char* ssid, const char* password);

  // ── Llamar desde el loop principal ──
  void broadcast(const char* json, size_t len);
  bool sendTo(uint32_t clientId, const char* json, size_t len);
  bool takeNewClient(uint32_t& clientId);  // clientes que esperan el historial
  void setSnapshot(const Recipe& r, const FlowLimits& limits, const char* csvPath);
  void maintenance();                      // cada ~1 s: limpia clientes caídos
  size_t clientCount() const { return ws_.count(); }

private:
  struct Snapshot {
    Recipe recipe;
    FlowLimits limits;
    char csvPath[32];
  };

  void setupRoutes();
  void setupCalibrationRoutes();
  void setupSimRoutes();
  Snapshot snapshot();
  void pushCommand(AsyncWebServerRequest* req, const Command& c);
  void addJsonRoute(const char* uri, ArJsonRequestHandlerFunction fn);

  static constexpr size_t kPendingMax = 4;

  CommandSink& sink_;
  float reactorVolumeL_;
  SimFaultControl* sim_;
  AsyncWebServer server_{80};
  AsyncWebSocket ws_{"/ws"};
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  Snapshot snap_{};
  uint32_t pending_[kPendingMax] = {};
  size_t pendingCount_ = 0;
};
