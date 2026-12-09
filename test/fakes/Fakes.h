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

// Bomba de velocidad fija: caudal `rated` cuando está encendida.
class FakePump : public PumpActuator {
public:
  explicit FakePump(float ratedLpm = 0.25f) : rated(ratedLpm) {}
  void start() override { on_ = true; }
  void stop() override { on_ = false; }
  bool running() const override { return on_; }
  float flowLpm() const override { return on_ ? rated : 0.0f; }
  float ratedFlowLpm() const override { return rated; }
  float dispensedLiters() const override { return liters_; }
  void resetTotal() override { liters_ = 0.0f; }
  // Simula el paso del tiempo con el caudal actual.
  void advance(float minutes) { liters_ += flowLpm() * minutes; }
  float rated;
  float liters_ = 0.0f;

private:
  bool on_ = false;
};

class FakeSwitch : public SwitchActuator {
public:
  void on() override { on_ = true; }
  void off() override { on_ = false; }
  bool isOn() const override { return on_; }

private:
  bool on_ = false;
};

class FakeValve : public ValveActuator {
public:
  void open() override { open_ = true; }
  void close() override { open_ = false; }
  bool isOpen() const override { return open_; }

private:
  bool open_ = false;
};

class FakeSensor : public Sensor {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return ok; }
  bool ok = true;
};

// Sonda de pH: `ok` = lectura válida, `cal` = tiene calibración.
class FakePh : public PhProbe {
public:
  bool begin() override { return true; }
  void update(uint32_t) override {}
  bool healthy() const override { return cal && ok; }
  float ph() const override { return healthy() ? 6.3f : NAN; }
  bool calibrated() const override { return cal; }
  bool ok = true;
  bool cal = true;
};
