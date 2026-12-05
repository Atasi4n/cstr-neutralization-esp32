#pragma once
// DS18B20 en un bus OneWire (reactor, alimentación A y B), lectura ASÍNCRONA:
// pedir conversión -> esperar ~750 ms sin bloquear -> leer por dirección.
// Roles: por dirección guardada en NVS (assign); sin asignación, por orden de descubrimiento.
#include <DallasTemperature.h>
#include <OneWire.h>

#include <cmath>
#include <cstring>

#include "core/Interfaces.h"

class TemperatureArray : public TemperatureProbes {
public:
  static constexpr uint8_t kMaxProbes = 4;

  explicit TemperatureArray(uint8_t pin) : wire_(pin), dallas_(&wire_) {}

  bool begin() override {
    dallas_.begin();
    dallas_.setWaitForConversion(false);
    count_ = 0;
    const uint8_t n = dallas_.getDeviceCount();
    for (uint8_t i = 0; i < n && count_ < kMaxProbes; ++i) {
      if (dallas_.getAddress(addr_[count_], i)) {
        dallas_.setResolution(addr_[count_], 12);
        temp_[count_] = NAN;
        ++count_;
      }
    }
    // Por defecto: orden de descubrimiento. Las asignaciones guardadas se aplican con assign().
    for (uint8_t r = 0; r < kTempRoleCount; ++r) role_[r] = r < count_ ? r : kNone;
    return count_ > 0;
  }

  // Asigna un rol a la sonda con esa dirección. false si no está en el bus.
  bool assign(TempRole role, const uint8_t address[8]) {
    for (uint8_t i = 0; i < count_; ++i) {
      if (std::memcmp(addr_[i], address, 8) == 0) {
        for (uint8_t r = 0; r < kTempRoleCount; ++r)
          if (role_[r] == i) role_[r] = kNone;  // una sonda, un rol
        role_[static_cast<uint8_t>(role)] = i;
        return true;
      }
    }
    return false;
  }

  void update(uint32_t nowMs) override {
    now_ = nowMs;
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
      if (ok && i == role_[0]) lastOkMs_ = nowMs;
    }
    requested_ = false;
  }

  bool healthy() const override {
    const uint8_t i = role_[0];
    return i != kNone && std::isfinite(temp_[i]) && now_ - lastOkMs_ < kFreshMs;
  }

  float tempC(TempRole role) const override {
    const uint8_t i = role_[static_cast<uint8_t>(role)];
    return i != kNone ? temp_[i] : NAN;
  }

  // Para el panel: sondas descubiertas.
  uint8_t probeCount() const { return count_; }
  const uint8_t* address(uint8_t i) const { return addr_[i]; }
  float probeTempC(uint8_t i) const { return i < count_ ? temp_[i] : NAN; }
  int8_t roleOf(uint8_t i) const {  // -1 si no tiene rol
    for (uint8_t r = 0; r < kTempRoleCount; ++r)
      if (role_[r] == i) return static_cast<int8_t>(r);
    return -1;
  }

private:
  static constexpr uint32_t kConversionMs = 760;  // 12 bits: 750 ms
  static constexpr uint32_t kFreshMs = 5000;
  static constexpr uint8_t kNone = 0xFF;

  OneWire wire_;
  DallasTemperature dallas_;
  DeviceAddress addr_[kMaxProbes] = {};
  float temp_[kMaxProbes] = {NAN, NAN, NAN, NAN};
  uint8_t role_[kTempRoleCount] = {kNone, kNone, kNone};
  uint8_t count_ = 0;
  bool requested_ = false;
  uint32_t requestedMs_ = 0;
  uint32_t lastOkMs_ = 0;
  uint32_t now_ = 0;
};
