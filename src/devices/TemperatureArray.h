#pragma once
// Hasta 3 DS18B20 en un bus OneWire (reactor, alimentación A y B), lectura ASÍNCRONA:
// pedir conversión -> esperar ~750 ms sin bloquear -> leer por dirección.
// Asignación de roles: por orden de descubrimiento (TODO: fijar direcciones desde el panel/NVS).
#include <DallasTemperature.h>
#include <OneWire.h>

#include <cmath>

#include "core/Interfaces.h"

class TemperatureArray : public TemperatureProbes {
public:
  explicit TemperatureArray(uint8_t pin) : wire_(pin), dallas_(&wire_) {}

  bool begin() override {
    dallas_.begin();
    dallas_.setWaitForConversion(false);
    count_ = 0;
    const uint8_t n = dallas_.getDeviceCount();
    for (uint8_t i = 0; i < n && count_ < kTempRoleCount; ++i) {
      if (dallas_.getAddress(addr_[count_], i)) {
        dallas_.setResolution(addr_[count_], 12);
        ++count_;
      }
    }
    for (float& t : temp_) t = NAN;
    return count_ > 0;
  }

  void update(uint32_t nowMs) override {
    if (count_ == 0) return;
    if (!requested_) {
      dallas_.requestTemperatures();  // no bloquea con setWaitForConversion(false)
      requestedMs_ = nowMs;
      requested_ = true;
      return;
    }
    if (nowMs - requestedMs_ < kConversionMs) return;
    for (uint8_t i = 0; i < count_; ++i) {
      const float t = dallas_.getTempC(addr_[i]);
      const bool ok = t != DEVICE_DISCONNECTED_C && t > -20.0f && t < 100.0f;
      temp_[i] = ok ? t : NAN;
      if (ok && i == static_cast<uint8_t>(TempRole::Reactor)) lastOkMs_ = nowMs;
    }
    requested_ = false;
    now_ = nowMs;
  }

  bool healthy() const override {
    return count_ > 0 && std::isfinite(temp_[0]) && now_ - lastOkMs_ < kFreshMs;
  }

  float tempC(TempRole role) const override {
    const uint8_t i = static_cast<uint8_t>(role);
    return i < count_ ? temp_[i] : NAN;
  }

  uint8_t probeCount() const { return count_; }

private:
  static constexpr uint32_t kConversionMs = 760;  // 12 bits: 750 ms
  static constexpr uint32_t kFreshMs = 5000;

  OneWire wire_;
  DallasTemperature dallas_;
  DeviceAddress addr_[kTempRoleCount] = {};
  float temp_[kTempRoleCount] = {NAN, NAN, NAN};
  uint8_t count_ = 0;
  bool requested_ = false;
  uint32_t requestedMs_ = 0;
  uint32_t lastOkMs_ = 0;
  uint32_t now_ = 0;
};
