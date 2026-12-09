#pragma once
// Bomba de velocidad fija manejada por un relé. Su caudal es el de la calibración simple
// (medido a mano); integra ese caudal para obtener los litros dispensados.
#include "core/Interfaces.h"
#include "devices/PumpCalibration.h"
#include "hal/DigitalOut.h"

class Pump : public PumpActuator {
public:
  Pump(DigitalOut& relay, const PumpCalibration& cal) : relay_(relay), cal_(cal) {}

  void begin() { relay_.begin(); }  // apagada

  // Llamar periódicamente (cada ~100 ms) para integrar el volumen.
  void update(uint32_t nowMs) {
    if (haveLast_) liters_ += flowLpm() * (static_cast<float>(nowMs - lastMs_) / 60000.0f);
    lastMs_ = nowMs;
    haveLast_ = true;
  }

  void start() override { relay_.write(true); }
  void stop() override { relay_.write(false); }
  bool running() const override { return relay_.active(); }
  float flowLpm() const override { return running() ? cal_.flowLpm() : 0.0f; }
  float ratedFlowLpm() const override { return cal_.flowLpm(); }
  float dispensedLiters() const override { return liters_; }
  void resetTotal() override { liters_ = 0.0f; }

  void setCalibration(const PumpCalibration& cal) { cal_ = cal; }
  const PumpCalibration& calibration() const { return cal_; }

private:
  DigitalOut& relay_;
  PumpCalibration cal_;
  float liters_ = 0.0f;
  uint32_t lastMs_ = 0;
  bool haveLast_ = false;
};
