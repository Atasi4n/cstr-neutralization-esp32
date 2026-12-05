#include "comm/WebPanel.h"

#include <ArduinoJson.h>
#include <AsyncJson.h>
#include <LittleFS.h>
#include <WiFi.h>

#include <cmath>
#include <cstring>

#include "comm/PanelJson.h"
#include "data/DataLogger.h"
#include "util/JsonWriter.h"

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
char gReplyBuf[2048];

void badRequest(AsyncWebServerRequest* req, const char* why) {
  req->send(400, "text/plain", why);
}

}  // namespace

WebPanel::WebPanel(CommandSink& sink, float reactorVolumeL, SimFaultControl* sim)
    : sink_(sink), reactorVolumeL_(reactorVolumeL), sim_(sim) {}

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
  setupCalibrationRoutes();
  if (sim_ != nullptr) setupSimRoutes();
  server_.begin();
  return true;
}

void WebPanel::addJsonRoute(const char* uri, ArJsonRequestHandlerFunction fn) {
  // exact(): con un string simple la librería también acepta "uri/..." (p. ej. /api/recipe
  // capturaría /api/recipe/preview).
  auto* h = new AsyncCallbackJsonWebHandler(AsyncURIMatcher::exact(uri));  // una vez, en begin()
  h->setMethod(HTTP_POST);
  h->onRequest(std::move(fn));
  server_.addHandler(h);
}

void WebPanel::setupRoutes() {
  server_.on("/api/recipe", HTTP_GET, [this](AsyncWebServerRequest* req) {
    const Snapshot s = snapshot();
    const size_t n = panel_json::recipeAndPlan(gReplyBuf, sizeof gReplyBuf, s.recipe,
                                               reactorVolumeL_, s.limits);
    if (n == 0) return req->send(500, "text/plain", "json overflow");
    req->send(200, "application/json", gReplyBuf);
  });

  // Aplica la receta: va por la cola; el controlador la valida y solo la acepta en Idle.
  // El resultado (lastReject / recipeError) llega por el WebSocket.
  addJsonRoute("/api/recipe", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    pushCommand(req, Command::setRecipe(recipeFromJson(json, snapshot().recipe)));
  });

  // Calcula consumo/efluente/CO2 de una receta candidata SIN aplicarla.
  addJsonRoute("/api/recipe/preview", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const Snapshot s = snapshot();
    const Recipe r = recipeFromJson(json, s.recipe);
    const size_t n =
        panel_json::recipeAndPlan(gReplyBuf, sizeof gReplyBuf, r, reactorVolumeL_, s.limits);
    if (n == 0) return req->send(500, "text/plain", "json overflow");
    req->send(200, "application/json", gReplyBuf);
  });

  server_.on("/api/cmd/start", HTTP_POST, [this](AsyncWebServerRequest* req) {
    pushCommand(req, Command::of(CommandType::Start));
  });
  server_.on("/api/cmd/pause", HTTP_POST, [this](AsyncWebServerRequest* req) {
    pushCommand(req, Command::of(CommandType::PauseStop));
  });
  server_.on("/api/cmd/reset", HTTP_POST, [this](AsyncWebServerRequest* req) {
    pushCommand(req, Command::of(CommandType::Reset));
  });

  // Corrida actual (o la última).
  server_.on("/api/run.csv", HTTP_GET, [this](AsyncWebServerRequest* req) {
    const Snapshot s = snapshot();
    if (s.csvPath[0] == '\0' || !LittleFS.exists(s.csvPath))
      return req->send(404, "text/plain", "sin corrida");
    req->send(LittleFS, s.csvPath, "text/csv", /*download=*/true);
  });

  // Lista de corridas guardadas: [{"name":"run_0003.csv","size":1234},...]
  server_.on("/api/runs", HTTP_GET, [](AsyncWebServerRequest* req) {
    JsonWriter w(gReplyBuf, sizeof gReplyBuf);
    w.beginArray();
    fs::File dir = LittleFS.open(DataLogger::kRunsDir);
    if (dir && dir.isDirectory()) {
      for (fs::File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        const char* base = std::strrchr(f.name(), '/');
        base = base ? base + 1 : f.name();
        w.beginObject().kvS("name", base).kvU("size", f.size()).endObject();
      }
    }
    w.endArray();
    if (!w.ok()) return req->send(500, "text/plain", "json overflow");
    req->send(200, "application/json", gReplyBuf);
  });
  server_.serveStatic("/runs/", LittleFS, "/runs/");

  server_.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

  server_.onNotFound([](AsyncWebServerRequest* req) {
    if (req->url() == "/" || req->url() == "/index.html")
      return req->send(200, "text/plain",
                       "Falta el panel en LittleFS: ejecutar `pio run -t uploadfs`.");
    req->send(404, "text/plain", "no encontrado");
  });
}

void WebPanel::setupCalibrationRoutes() {
  // Correr una bomba a duty fijo N segundos (el usuario recoge el líquido).
  addJsonRoute("/api/cal/pump/run", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const int id = panel_json::pumpIdFromName(json["pump"] | "");
    if (id < 0) return badRequest(req, "bomba invalida");
    CalArgs a;
    a.target = static_cast<uint8_t>(id);
    a.duty = (json["dutyPct"] | 0.0f) / 100.0f;
    a.seconds = json["seconds"] | 60.0f;
    pushCommand(req, Command::withCal(CommandType::CalibratePump, a));
  });

  // Registrar los mL recogidos de una corrida de calibración.
  addJsonRoute("/api/cal/pump/point", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const int id = panel_json::pumpIdFromName(json["pump"] | "");
    if (id < 0) return badRequest(req, "bomba invalida");
    CalArgs a;
    a.target = static_cast<uint8_t>(id);
    a.duty = (json["dutyPct"] | 0.0f) / 100.0f;
    a.seconds = json["seconds"] | 0.0f;
    a.value = json["ml"] | -1.0f;
    pushCommand(req, Command::withCal(CommandType::PumpCalPoint, a));
  });

  addJsonRoute("/api/cal/pump/save", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const int id = panel_json::pumpIdFromName(json["pump"] | "");
    if (id < 0) return badRequest(req, "bomba invalida");
    CalArgs a;
    a.target = static_cast<uint8_t>(id);
    a.duty = (json["minDutyPct"] | 0.0f) / 100.0f;
    pushCommand(req, Command::withCal(CommandType::PumpCalSave, a));
  });

  addJsonRoute("/api/cal/pump/clear", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const int id = panel_json::pumpIdFromName(json["pump"] | "");
    if (id < 0) return badRequest(req, "bomba invalida");
    CalArgs a;
    a.target = static_cast<uint8_t>(id);
    pushCommand(req, Command::withCal(CommandType::PumpCalClear, a));
  });

  // pH: capturar el voltaje actual con la sonda en un buffer conocido.
  addJsonRoute("/api/cal/ph/capture", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    CalArgs a;
    a.value = json["ph"] | -1.0f;
    if (!(a.value >= 0.0f && a.value <= 14.0f)) return badRequest(req, "pH invalido");
    pushCommand(req, Command::withCal(CommandType::PhCalCapture, a));
  });
  server_.on("/api/cal/ph/save", HTTP_POST, [this](AsyncWebServerRequest* req) {
    pushCommand(req, Command::of(CommandType::PhCalSave));
  });
  server_.on("/api/cal/ph/clear", HTTP_POST, [this](AsyncWebServerRequest* req) {
    pushCommand(req, Command::of(CommandType::PhCalClear));
  });

  // Sondas de temperatura: asignar un rol a una dirección OneWire.
  addJsonRoute("/api/cal/temp", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const int role = panel_json::tempRoleFromName(json["role"] | "");
    CalArgs a;
    if (role < 0) return badRequest(req, "rol invalido");
    if (!panel_json::parseAddress(json["addr"] | "", a.address))
      return badRequest(req, "direccion invalida");
    a.target = static_cast<uint8_t>(role);
    pushCommand(req, Command::withCal(CommandType::TempAssign, a));
  });
}

void WebPanel::setupSimRoutes() {
  // {"fault":"highLevel"|"railLost"|"phDead","on":true}
  addJsonRoute("/api/sim/fault", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const char* name = json["fault"] | "";
    SimFault f;
    if (std::strcmp(name, "highLevel") == 0) f = SimFault::HighLevel;
    else if (std::strcmp(name, "railLost") == 0) f = SimFault::RailLost;
    else if (std::strcmp(name, "phDead") == 0) f = SimFault::PhDead;
    else return badRequest(req, "falla invalida");
    sim_->setFault(f, json["on"] | false);
    req->send(200, "application/json", "{\"ok\":true}");
  });
  // {"ph":7.0} sumerge la sonda simulada en un buffer; {"ph":null} la devuelve al reactor.
  addJsonRoute("/api/sim/buffer", [this](AsyncWebServerRequest* req, JsonVariant& json) {
    const float ph = json["ph"].is<float>() ? json["ph"].as<float>() : NAN;
    sim_->setProbeBuffer(ph);
    req->send(200, "application/json", "{\"ok\":true}");
  });
}

void WebPanel::pushCommand(AsyncWebServerRequest* req, const Command& c) {
  if (!sink_.push(c)) return req->send(503, "text/plain", "cola llena");
  req->send(202, "application/json", "{\"queued\":true}");
}

WebPanel::Snapshot WebPanel::snapshot() {
  portENTER_CRITICAL(&mux_);
  const Snapshot s = snap_;
  portEXIT_CRITICAL(&mux_);
  return s;
}

void WebPanel::setSnapshot(const Recipe& r, const FlowLimits& limits, const char* csvPath) {
  portENTER_CRITICAL(&mux_);
  snap_.recipe = r;
  snap_.limits = limits;
  std::strncpy(snap_.csvPath, csvPath ? csvPath : "", sizeof snap_.csvPath - 1);
  snap_.csvPath[sizeof snap_.csvPath - 1] = '\0';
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
