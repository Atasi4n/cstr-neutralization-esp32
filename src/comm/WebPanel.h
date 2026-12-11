#pragma once
// Panel web servido por el ESP32 como punto de acceso Wi-Fi: entrega las páginas,
// recibe órdenes por REST y publica el estado por WebSocket.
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
  bool takeNewClient(uint32_t& clientId);  // Clientes que esperan el historial.
  void setSnapshot(const Recipe& r, const PumpFlows& flows, const char* csvPath);
  void maintenance();                      // Limpia los clientes desconectados.
  size_t clientCount() const { return ws_.count(); }

private:
  struct Snapshot {
    Recipe recipe;
    PumpFlows flows;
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
