#include "comm/WebPanel.h"

#include <ArduinoJson.h>
#include <AsyncJson.h>
#include <LittleFS.h>
#include <WiFi.h>

#include "comm/PanelJson.h"
#include "data/DataLogger.h"

namespace {

// Campos ausentes conservan el valor de `base`.
Recipe recipeFromJson(JsonVariantConst j, const Recipe& base) {
  Recipe r = base;
  r.pumpFlowLpm = j["pumpFlowLpm"] | r.pumpFlowLpm;
  r.durationS = j["durationS"] | r.durationS;
  r.citricM = j["citricM"] | r.citricM;
  r.bicarbonateM = j["bicarbonateM"] | r.bicarbonateM;
  r.bottleCapacityL = j["bottleCapacityL"] | r.bottleCapacityL;
  r.sweepAirLpm = j["sweepAirLpm"] | r.sweepAirLpm;
  return r;
}

// Los callbacks de AsyncTCP corren todos en la misma tarea: un buffer estático basta.
char gReplyBuf[1024];

}  // namespace

WebPanel::WebPanel(CommandSink& sink, float reactorVolumeL)
    : sink_(sink), reactorVolumeL_(reactorVolumeL) {}

bool WebPanel::begin(const char* ssid, const char* password) {
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid, password)) return false;

  ws_.onEvent([this](AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void*,
                     uint8_t*, size_t) {
    if (type != WS_EVT_CONNECT) return;
    portENTER_CRITICAL(&mux_);
    if (pendingCount_ < kPendingMax) pending_[pendingCount_++] = client->id();
    portEXIT_CRITICAL(&mux_);
  });
  server_.addHandler(&ws_);
  setupRoutes();
  server_.begin();
  return true;
}

void WebPanel::setupRoutes() {
  server_.on("/api/recipe", HTTP_GET, [this](AsyncWebServerRequest* req) {
    const size_t n = panel_json::recipeAndPlan(gReplyBuf, sizeof gReplyBuf, recipeCopy(),
                                               reactorVolumeL_);
    if (n == 0) return req->send(500, "text/plain", "json overflow");
    req->send(200, "application/json", gReplyBuf);
  });

  // Aplica la receta: va por la cola; el controlador la valida y solo la acepta en Idle.
  // El resultado (lastReject / recipeError) llega por el WebSocket.
  auto* setRecipe = new AsyncCallbackJsonWebHandler("/api/recipe");
  setRecipe->setMethod(HTTP_POST);
  setRecipe->onRequest([this](AsyncWebServerRequest* req, JsonVariant& json) {
    const Recipe r = recipeFromJson(json, recipeCopy());
    if (!sink_.push(Command::setRecipe(r))) return req->send(503, "text/plain", "cola llena");
    req->send(202, "application/json", "{\"queued\":true}");
  });
  server_.addHandler(setRecipe);

  // Calcula consumo/efluente/CO2 de una receta candidata SIN aplicarla.
  auto* preview = new AsyncCallbackJsonWebHandler("/api/recipe/preview");
  preview->setMethod(HTTP_POST);
  preview->onRequest([this](AsyncWebServerRequest* req, JsonVariant& json) {
    const Recipe r = recipeFromJson(json, recipeCopy());
    const size_t n = panel_json::recipeAndPlan(gReplyBuf, sizeof gReplyBuf, r, reactorVolumeL_);
    if (n == 0) return req->send(500, "text/plain", "json overflow");
    req->send(200, "application/json", gReplyBuf);
  });
  server_.addHandler(preview);

  server_.on("/api/cmd/start", HTTP_POST,
             [this](AsyncWebServerRequest* req) { pushCommand(req, CommandType::Start); });
  server_.on("/api/cmd/pause", HTTP_POST,
             [this](AsyncWebServerRequest* req) { pushCommand(req, CommandType::PauseStop); });
  server_.on("/api/cmd/reset", HTTP_POST,
             [this](AsyncWebServerRequest* req) { pushCommand(req, CommandType::Reset); });

  server_.on("/api/run.csv", HTTP_GET, [](AsyncWebServerRequest* req) {
    if (!LittleFS.exists(DataLogger::kCsvPath)) return req->send(404, "text/plain", "sin corrida");
    req->send(LittleFS, DataLogger::kCsvPath, "text/csv", /*download=*/true);
  });

  server_.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

  server_.onNotFound([](AsyncWebServerRequest* req) {
    if (req->url() == "/" || req->url() == "/index.html")
      return req->send(200, "text/plain",
                       "Falta el panel en LittleFS: ejecutar `pio run -t uploadfs`.");
    req->send(404, "text/plain", "no encontrado");
  });
}

void WebPanel::pushCommand(AsyncWebServerRequest* req, CommandType t) {
  if (!sink_.push(Command::of(t))) return req->send(503, "text/plain", "cola llena");
  req->send(202, "application/json", "{\"queued\":true}");
}

Recipe WebPanel::recipeCopy() {
  portENTER_CRITICAL(&mux_);
  const Recipe r = recipe_;
  portEXIT_CRITICAL(&mux_);
  return r;
}

void WebPanel::setRecipe(const Recipe& r) {
  portENTER_CRITICAL(&mux_);
  recipe_ = r;
  portEXIT_CRITICAL(&mux_);
}

bool WebPanel::takeNewClient(uint32_t& clientId) {
  bool got = false;
  portENTER_CRITICAL(&mux_);
  if (pendingCount_ > 0) {
    clientId = pending_[0];
    for (size_t i = 1; i < pendingCount_; ++i) pending_[i - 1] = pending_[i];
    --pendingCount_;
    got = true;
  }
  portEXIT_CRITICAL(&mux_);
  return got;
}

void WebPanel::broadcast(const char* json, size_t len) {
  if (len == 0 || ws_.count() == 0) return;
  ws_.textAll(json, len);
}

bool WebPanel::sendTo(uint32_t clientId, const char* json, size_t len) {
  return len > 0 && ws_.text(clientId, json, len);
}

void WebPanel::maintenance() { ws_.cleanupClients(); }
