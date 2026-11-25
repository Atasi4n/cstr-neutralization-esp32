#pragma once
// Panel web en modo Access Point: AsyncWebServer + AsyncWebSocket ("/ws").
// Sirve index.html, app.js y chart.umd.min.js desde LittleFS (sin CDN: no hay internet en AP).
//
// Concurrencia: los callbacks corren en la tarea de AsyncTCP. Solo hacen:
//   - push() de comandos a la CommandQueue,
//   - leer la copia de la receta protegida con un spinlock,
//   - anotar clientes nuevos (el historial se les envía desde el loop principal).
#include <Arduino.h>
#include <ESPAsyncWebServer.h>

#include "core/Commands.h"
#include "core/Recipe.h"

class WebPanel {
public:
  WebPanel(CommandSink& sink, float reactorVolumeL);

  bool begin(const char* ssid, const char* password);

  // ── Llamar desde el loop principal ──
  void broadcast(const char* json, size_t len);
  bool sendTo(uint32_t clientId, const char* json, size_t len);
  bool takeNewClient(uint32_t& clientId);  // clientes que esperan el historial
  void setRecipe(const Recipe& r);         // copia para GET /api/recipe
  void maintenance();                      // cada ~1 s: limpia clientes caídos
  size_t clientCount() const { return ws_.count(); }

private:
  void setupRoutes();
  Recipe recipeCopy();
  void pushCommand(AsyncWebServerRequest* req, CommandType t);

  static constexpr size_t kPendingMax = 4;

  CommandSink& sink_;
  float reactorVolumeL_;
  AsyncWebServer server_{80};
  AsyncWebSocket ws_{"/ws"};
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  Recipe recipe_{};
  uint32_t pending_[kPendingMax] = {};
  size_t pendingCount_ = 0;
};
