#pragma once
// Sensor de temperatura DHT11, leído sin bloquear el ciclo principal.
#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_timer.h>

#include <cmath>

#include "core/Interfaces.h"
#include "util/Dht11Decoder.h"

class Dht11Sensor : public TemperatureProbes {
public:
  explicit Dht11Sensor(uint8_t pin) : pin_(static_cast<gpio_num_t>(pin)) {}

  bool begin() override {
    gpio_reset_pin(pin_);
    gpio_set_direction(pin_, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_pull_mode(pin_, GPIO_PULLUP_ONLY);
    gpio_set_level(pin_, 1);
    gpio_set_intr_type(pin_, GPIO_INTR_NEGEDGE);
    const esp_err_t e = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return false;  // Ya instalado no es error.
    if (gpio_isr_handler_add(pin_, &Dht11Sensor::onEdge, this) != ESP_OK) return false;
    gpio_intr_enable(pin_);

    esp_timer_create_args_t args = {};
    args.callback = &Dht11Sensor::onStartSignalDone;
    args.arg = this;
    args.name = "dht11";
    if (esp_timer_create(&args, &timer_) != ESP_OK) return false;

    lastStartMs_ = millis();  // Da tiempo al sensor para encender.
    ok_ = true;
    return true;
  }

  void update(uint32_t nowMs) override {
    now_ = nowMs;
    if (!ok_) return;
    if (!reading_) {
      if (nowMs - lastStartMs_ < kPeriodMs) return;
      capturing_ = false;
      gpio_set_level(pin_, 0);  // Señal de inicio.
      esp_timer_start_once(timer_, kStartLowUs);
      lastStartMs_ = nowMs;
      reading_ = true;
      return;
    }
    if (nowMs - lastStartMs_ < kReadWindowMs) return;
    capturing_ = false;
    reading_ = false;

    uint32_t edges[kMaxEdges];
    const size_t n = edgeCount_ < kMaxEdges ? edgeCount_ : kMaxEdges;
    for (size_t i = 0; i < n; ++i) edges[i] = edges_[i];
    uint8_t bytes[5];
    float t, rh;
    if (dht11::bytesFromEdges(edges, n, bytes) && dht11::parse(bytes, t, rh)) {
      temp_ = t;
      humidity_ = rh;
      lastOkMs_ = nowMs;
      haveReading_ = true;
    } else {
      ++errors_;
    }
  }

  bool healthy() const override { return haveReading_ && now_ - lastOkMs_ < kFreshMs; }

  float tempC(TempRole role) const override {
    return role == TempRole::Reactor && healthy() ? temp_ : NAN;
  }

  float humidityPct() const { return healthy() ? humidity_ : NAN; }
  uint32_t errorCount() const { return errors_; }

private:
  static constexpr uint32_t kPeriodMs = 2000;
  static constexpr uint64_t kStartLowUs = 20000;  // Duración de la señal de inicio.
  static constexpr uint32_t kReadWindowMs = 40;   // Tiempo para recibir la trama.
  static constexpr uint32_t kFreshMs = 5000;      // Vigencia de una lectura.
  static constexpr size_t kMaxEdges = 48;

  static void IRAM_ATTR onEdge(void* arg) {
    auto* self = static_cast<Dht11Sensor*>(arg);
    if (!self->capturing_) return;
    const uint32_t n = self->edgeCount_;
    if (n < kMaxEdges) {
      self->edges_[n] = static_cast<uint32_t>(esp_timer_get_time());
      self->edgeCount_ = n + 1;
    }
  }

  // Termina la señal de inicio y empieza a capturar.
  static void onStartSignalDone(void* arg) {
    auto* self = static_cast<Dht11Sensor*>(arg);
    self->edgeCount_ = 0;
    self->capturing_ = true;
    gpio_set_level(self->pin_, 1);
  }

  gpio_num_t pin_;
  esp_timer_handle_t timer_ = nullptr;
  volatile uint32_t edges_[kMaxEdges] = {};
  volatile uint32_t edgeCount_ = 0;
  volatile bool capturing_ = false;
  bool ok_ = false;
  bool reading_ = false;
  bool haveReading_ = false;
  uint32_t lastStartMs_ = 0;
  uint32_t lastOkMs_ = 0;
  uint32_t now_ = 0;
  uint32_t errors_ = 0;
  float temp_ = NAN;
  float humidity_ = NAN;
};
