#pragma once
// Dobles de prueba de las interfaces del dominio (solo para env:native).
#include <cstddef>

#include "core/Commands.h"
#include "core/Interfaces.h"

class FakeQueue : public CommandSource, public CommandSink {
public:
  bool push(const Command& c) override {
    if (count_ == kCap) return false;
    buf_[(head_ + count_) % kCap] = c;
    ++count_;
    return true;
  }
  bool pop(Command& out) override {
    if (count_ == 0) return false;
    out = buf_[head_];
    head_ = (head_ + 1) % kCap;
    --count_;
    return true;
  }
  void push(CommandType t) { push(Command::of(t)); }

private:
  static constexpr size_t kCap = 16;
  Command buf_[kCap];
  size_t head_ = 0;
  size_t count_ = 0;
};

class FakeFlow : public FlowActuator {
public:
  void setFlowLpm(float lpm) override { flow_ = lpm; }
  void stop() override { flow_ = 0.0f; }
  float flowLpm() const override { return flow_; }
  float dispensedLiters() const override { return liters_; }
  void resetTotal() override { liters_ = 0.0f; }
  void setRawDuty(float duty) override {
    rawDuty = duty;
    flow_ = duty * maxLpm;
  }
  float maxFlowLpm() const override { return maxLpm; }
  float rawDuty = 0.0f;
  float maxLpm = 1.0f;
  // Simula el paso del tiempo con el caudal actual.
  void advance(float minutes) { liters_ += flow_ * minutes; }
  float liters_ = 0.0f;

private:
  float flow_ = 0.0f;
};

class FakePower : public PowerActuator {
public:
  void setPower(float f) override { p_ = f; }
  void stop() override { p_ = 0.0f; }
  float power() const override { return p_; }

private:
  float p_ = 0.0f;
};

class FakeBinary : public BinaryInput {
public:
  explicit FakeBinary(bool v = false) : value(v) {}
  bool active() const override { return value; }
  bool value;
};

class FakeSensor : public Sensor {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return ok; }
  bool ok = true;
};

class FakeGas : public GasSensor {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return ok; }
  float concentrationPct() const override { return pct; }
  bool ok = true;
  float pct = 0.0f;
};

class FakeGasFlow : public GasFlowSensor {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return ok; }
  float flowMlMin() const override { return mlMin; }
  bool ok = true;
  float mlMin = 0.0f;
};
