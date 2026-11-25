#pragma once
// Composición del sistema: crea todos los objetos UNA vez (estáticos) e inyecta
// dependencias por constructor. Cambiar de modelo de sensor/bomba = cambiar una línea aquí.
#include <Arduino.h>
#include <LittleFS.h>

#include "comm/CommandQueue.h"
#include "comm/PhysicalControls.h"
#include "comm/WebPanel.h"
#include "config/Constants.h"
#include "config/Pins.h"
#include "core/Co2Estimator.h"
#include "core/ReactorController.h"
#include "core/SafetyMonitor.h"
#include "core/SweepEstimator.h"
#include "data/DataLogger.h"
#include "data/Sample.h"
#include "data/SettingsStore.h"
#include "devices/Button.h"
#include "devices/Pump.h"
#include "devices/Stirrer.h"
#include "hal/PwmOutput.h"
#include "util/PeriodicTimer.h"

#ifdef SIMULATION
#include "sim/SimulatedReactor.h"
#else
#include "devices/LevelSwitch.h"
#include "devices/PhSensor.h"
#include "devices/RailMonitor.h"
#include "devices/TemperatureArray.h"
#include "hal/Ads1115Adc.h"
#endif

class ReactorApp {
public:
  ReactorApp();
  void begin();
  void update();

private:
  void updateSensors(uint32_t nowMs);
  void everySecond(uint32_t nowMs);
  void sendHistoryToNewClients();
  Sample buildSample(uint32_t nowMs) const;
  void loadSettings();

  static PumpCalibration defaultPumpCal();

  // ── HAL ──
  PwmOutput pwmA_{pins::kPumpA};
  PwmOutput pwmB_{pins::kPumpB};
  PwmOutput pwmStirrer_{pins::kStirrer};
  PwmOutput pwmAir_{pins::kAirPump};

  // ── Actuadores ──
  Pump pumpA_{pwmA_, defaultPumpCal()};
  Pump pumpB_{pwmB_, defaultPumpCal()};
  Pump airPump_{pwmAir_, defaultPumpCal()};  // bomba de aire de barrido (si aplica)
  Stirrer stirrer_{pwmStirrer_};
  Button btnStart_{pins::kButtonStart};
  Button btnPause_{pins::kButtonPause};

  // ── Sensores ──
#ifdef SIMULATION
  struct ConstInput : BinaryInput {
    explicit ConstInput(bool v) : v_(v) {}
    bool active() const override { return v_; }
    bool v_;
  };
  SimulatedReactor sim_{pumpA_, pumpB_, stirrer_, &airPump_};
  ConstInput highLevel_{false};
  ConstInput rail_{true};
  PhProbe& ph_ = sim_.ph();
  TemperatureProbes& temps_ = sim_.temps();
  GasSensor* co2Sensor_ = &sim_.co2();
  SweepEstimator sweep_{sim_.co2(), airPump_};
  Co2Estimator* co2Estimator_ = &sweep_;
#else
  Ads1115Adc adc_{};
  TemperatureArray tempArray_{pins::kOneWire};
  PhSensor phSensor_{adc_, constants::kPhAdcChannel, tempArray_, PhCalibration{}};
  LevelSwitch highLevel_{pins::kLevelHigh};
  RailMonitor rail_{pins::kRail12vSense, constants::kRailDividerRatio};
  PhProbe& ph_ = phSensor_;
  TemperatureProbes& temps_ = tempArray_;
  // Sensor de CO2 PENDIENTE de elegir: sin él no hay estimación ni falla Co2Stale.
  GasSensor* co2Sensor_ = nullptr;
  Co2Estimator* co2Estimator_ = nullptr;
#endif

  // ── Dominio ──
  CommandQueue queue_;
  SafetyMonitor safety_;
  ReactorController controller_;

  // ── Interfaz y datos ──
  PhysicalControls controls_{btnStart_, btnPause_, queue_};
  WebPanel web_{queue_, constants::kReactorVolumeL};
  DataLogger logger_{LittleFS};
  SettingsStore settings_;

  PeriodicTimer controlTimer_{constants::kControlPeriodMs};
  PeriodicTimer sensorTimer_{constants::kSensorPeriodMs};
  PeriodicTimer sampleTimer_{constants::kSamplePeriodMs};

  uint32_t lastRunId_ = 0;
  Recipe lastRecipe_{};
  State lastState_ = State::Idle;
  bool wasLogging_ = false;
  bool pumpsCalibrated_ = false;
  bool fsOk_ = false;

  static constexpr size_t kJsonBufSize = 2048;
  static constexpr size_t kHistoryChunk = 30;
  char json_[kJsonBufSize] = {};
};
