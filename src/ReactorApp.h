#pragma once
// Composición del sistema: crea todos los objetos UNA vez (estáticos) e inyecta
// dependencias por constructor. Cambiar de modelo de sensor/bomba = cambiar una línea aquí.
// También aplica los comandos de configuración (calibraciones, sondas) en el loop principal.
#include <Arduino.h>
#include <LittleFS.h>

#include "comm/CommandQueue.h"
#include "comm/PhysicalControls.h"
#include "comm/WebPanel.h"
#include "config/Constants.h"
#include "config/Features.h"
#include "config/Pins.h"
#include "core/Co2Estimator.h"
#include "core/ReactorController.h"
#include "core/SafetyMonitor.h"
#include "core/SweepEstimator.h"
#include "data/DataLogger.h"
#include "data/Sample.h"
#include "data/SettingsStore.h"
#include "devices/Button.h"
#include "devices/CalibratedPhProbe.h"
#include "devices/CalibrationBook.h"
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
#if REACTOR_TEMPERATURE
#include "devices/TemperatureArray.h"
#endif
#include "hal/Ads1115Adc.h"
#endif

class ReactorApp : public ConfigHandler {
public:
  ReactorApp();
  void begin();
  void update();

  // ConfigHandler: corre dentro de controller_.update() (loop principal, solo en Idle).
  bool applyConfig(const Command& cmd) override;

private:
  void updateSensors(uint32_t nowMs);
  void everySecond(uint32_t nowMs);
  void sendHistoryToNewClients();
  void broadcastCalibration(int32_t clientId = -1);  // -1 = todos
  Sample buildSample(uint32_t nowMs) const;
  void loadSettings();
  void publishSnapshot();
  Pump* pumpById(uint8_t id);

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
  SimulatedReactor sim_{pumpA_, pumpB_, stirrer_, &airPump_};
  BinaryInput& highLevel_ = sim_.highLevel();
  BinaryInput& rail_ = sim_.railPresent();
  CalibratedPhProbe& ph_ = sim_.ph();
#if REACTOR_TEMPERATURE
  TemperatureProbes& temps_ = sim_.temps();
#else
  NoTemperatureProbes noTemps_;
  TemperatureProbes& temps_ = noTemps_;
#endif
#if REACTOR_CO2
  GasSensor* co2Sensor_ = &sim_.co2();
  SweepEstimator sweep_{sim_.co2(), airPump_};
  Co2Estimator* co2Estimator_ = &sweep_;
#else
  GasSensor* co2Sensor_ = nullptr;  // CO2 desactivado (features::kCo2)
  Co2Estimator* co2Estimator_ = nullptr;
#endif
  SimFaultControl* simControl_ = &sim_;
#else
  Ads1115Adc adc_{};
#if REACTOR_TEMPERATURE
  TemperatureArray tempArray_{pins::kOneWire};
  TemperatureProbes& temps_ = tempArray_;
#else
  NoTemperatureProbes noTemps_;
  TemperatureProbes& temps_ = noTemps_;
#endif
  PhSensor phSensor_{adc_, constants::kPhAdcChannel, temps_, PhCalibration{}};
  LevelSwitch highLevel_{pins::kLevelHigh};
  RailMonitor rail_{pins::kRail12vSense, constants::kRailDividerRatio};
  CalibratedPhProbe& ph_ = phSensor_;
  // Sensor de CO2 PENDIENTE de elegir: sin él no hay estimación ni falla Co2Stale.
#if REACTOR_CO2
#warning "REACTOR_CO2=1 sin driver del sensor de CO2: no habra medicion (ver docs/pendientes-implementacion.md)"
#endif
  GasSensor* co2Sensor_ = nullptr;
  Co2Estimator* co2Estimator_ = nullptr;
  SimFaultControl* simControl_ = nullptr;
#endif

  // ── Dominio ──
  CommandQueue queue_;
  SafetyMonitor safety_;
  ReactorController controller_;

  // ── Interfaz y datos ──
  PhysicalControls controls_{btnStart_, btnPause_, queue_};
  WebPanel web_{queue_, constants::kReactorVolumeL, simControl_};
  DataLogger logger_{LittleFS};
  SettingsStore settings_;
  CalibrationBook calBook_;

  PeriodicTimer controlTimer_{constants::kControlPeriodMs};
  PeriodicTimer sensorTimer_{constants::kSensorPeriodMs};
  PeriodicTimer sampleTimer_{constants::kSamplePeriodMs};
  PeriodicTimer calTimer_{2000};

  uint32_t lastRunId_ = 0;
  uint32_t runNumber_ = 0;  // número del CSV de la corrida actual (persistente en NVS)
  Recipe lastRecipe_{};
  State lastState_ = State::Idle;
  bool wasLogging_ = false;
  bool pumpSaved_[CalibrationBook::kPumps] = {};
  bool phSaved_ = false;
  bool calDirty_ = true;  // publicar el mensaje "cal" cuanto antes
  bool fsOk_ = false;

  static constexpr size_t kJsonBufSize = 2560;
  static constexpr size_t kHistoryChunk = 30;
  char json_[kJsonBufSize] = {};
};
