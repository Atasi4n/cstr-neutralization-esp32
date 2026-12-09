#pragma once
// Composición del sistema: crea todos los objetos UNA vez (estáticos) e inyecta
// dependencias por constructor. Cambiar de modelo de sensor/actuador = cambiar una línea aquí.
// También aplica los comandos de configuración (calibraciones) en el loop principal.
//
// Montaje real (2026-12-09): relés todo/nada para bombas A/B, agitador y válvula; pH por el ADC
// interno (GPIO34); DHT11. Sin botones físicos, sin detección de 12 V y sin CO2.
#include <Arduino.h>
#include <LittleFS.h>

#include "comm/CommandQueue.h"
#include "comm/SerialConsole.h"
#include "comm/WebPanel.h"
#include "config/Constants.h"
#include "config/Features.h"
#include "config/Pins.h"
#include "core/ReactorController.h"
#include "core/SafetyMonitor.h"
#include "data/DataLogger.h"
#include "data/Sample.h"
#include "data/SettingsStore.h"
#include "devices/CalibratedPhProbe.h"
#include "devices/CalibrationBook.h"
#include "devices/Pump.h"
#include "devices/RelayValve.h"
#include "devices/Stirrer.h"
#include "hal/DigitalOut.h"
#include "util/PeriodicTimer.h"

#ifdef SIMULATION
#include "sim/SimulatedReactor.h"
#else
#include "devices/PhSensor.h"
#include "hal/AnalogIn.h"
#if REACTOR_TEMPERATURE
#include "devices/Dht11Sensor.h"
#endif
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
  void serviceConsole();
  void printStatus();
  void printHelp();
  void broadcastCalibration(int32_t clientId = -1);  // -1 = todos
  Sample buildSample(uint32_t nowMs) const;
  void loadSettings();
  void publishSnapshot();
  Pump* pumpById(uint8_t id);

  static PumpCalibration defaultPumpCal();

  // ── HAL: relés ──
  DigitalOut relayPumpA_{pins::kRelayPumpA, pins::kRelayActiveLow};
  DigitalOut relayPumpB_{pins::kRelayPumpB, pins::kRelayActiveLow};
  DigitalOut relayStirrer_{pins::kRelayStirrer, pins::kRelayActiveLow};
  DigitalOut relayValve_{pins::kRelayValve, pins::kRelayActiveLow};

  // ── Actuadores ──
  Pump pumpA_{relayPumpA_, defaultPumpCal()};
  Pump pumpB_{relayPumpB_, defaultPumpCal()};
  Stirrer stirrer_{relayStirrer_};
  RelayValve outletValve_{relayValve_};

  // ── Sensores ──
#ifdef SIMULATION
  SimulatedReactor sim_{pumpA_, pumpB_, outletValve_};
  CalibratedPhProbe& ph_ = sim_.ph();
#if REACTOR_TEMPERATURE
  TemperatureProbes& temps_ = sim_.temps();
#else
  NoTemperatureProbes noTemps_;
  TemperatureProbes& temps_ = noTemps_;
#endif
  SimFaultControl* simControl_ = &sim_;
#else
  AnalogIn phAdc_{pins::kPhAnalog, constants::kPhAdcSamples};
#if REACTOR_TEMPERATURE
  Dht11Sensor dht_{pins::kDht11};
  TemperatureProbes& temps_ = dht_;
#else
  NoTemperatureProbes noTemps_;
  TemperatureProbes& temps_ = noTemps_;
#endif
  PhSensor phSensor_{phAdc_, constants::kPhDividerFactor, temps_, PhCalibration{}};
  CalibratedPhProbe& ph_ = phSensor_;
  SimFaultControl* simControl_ = nullptr;
#endif

  // ── Dominio ──
  CommandQueue queue_;
  SafetyMonitor safety_;
  ReactorController controller_;

  // ── Interfaz y datos ──
  WebPanel web_{queue_, constants::kReactorVolumeL, simControl_};
  DataLogger logger_{LittleFS};
  SettingsStore settings_;
  CalibrationBook calBook_;
  SerialConsole console_;

  PeriodicTimer controlTimer_{constants::kControlPeriodMs};
  PeriodicTimer sensorTimer_{constants::kSensorPeriodMs};
  PeriodicTimer sampleTimer_{constants::kSamplePeriodMs};
  PeriodicTimer calTimer_{2000};

  uint32_t lastRunId_ = 0;
  uint32_t runNumber_ = 0;  // número del CSV de la corrida actual (persistente en NVS)
  Recipe lastRecipe_{};
  State lastState_ = State::Idle;
  bool wasLogging_ = false;
  bool pumpSaved_[kPumpCount] = {};
  bool phSaved_ = false;
  bool calDirty_ = true;  // publicar el mensaje "cal" cuanto antes
  bool fsOk_ = false;

  static constexpr size_t kJsonBufSize = 2048;
  static constexpr size_t kHistoryChunk = 40;
  char json_[kJsonBufSize] = {};
};
