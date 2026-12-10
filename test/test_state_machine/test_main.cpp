// Pruebas de la máquina de estados de ReactorController y de SafetyMonitor.
#include <unity.h>

#include "../fakes/Fakes.h"
#include "config/Constants.h"
#include "core/ReactorController.h"

namespace {

struct FakeConfig : ConfigHandler {
  bool applyConfig(const Command& c) override {
    ++calls;
    last = c.type;
    return result;
  }
  int calls = 0;
  CommandType last = CommandType::Start;
  bool result = true;
};

struct Rig {
  FakeConfig config;
  FakeQueue queue;
  FakePump pumpA{0.25f}, pumpB{0.25f};
  FakeSwitch stirrer;
  FakeValve valve;
  FakePh ph;
  SafetyMonitor safety{ph, pumpA, pumpB, SafetyConfig{10000, 0.9f}};
  ReactorController ctl{queue, safety,
                        ReactorController::Actuators{pumpA, pumpB, stirrer, valve},
                        ControllerConfig{2.5f, 120000}, &config};
  uint32_t now = 1000;

  Rig() {
    ctl.begin(now);
    Recipe r;
    r.durationS = 60;
    queue.push(Command::setRecipe(r));
    tick();
  }
  void tick(uint32_t dtMs = 10) {
    now += dtMs;
    ctl.update(now);
  }
  void send(CommandType t) {
    queue.push(t);
    tick();
  }
  // Provoca una falla que se activa en el mismo ciclo: botellón al 90 %.
  void fillBottle() {
    pumpA.liters_ = 9.0f;
    pumpB.liters_ = 9.0f;
  }
};

Rig* rig = nullptr;

Command calRun(uint8_t pump, float seconds) {
  CalArgs a;
  a.target = pump;
  a.seconds = seconds;
  return Command::withCal(CommandType::CalibratePump, a);
}

}  // namespace

void setUp() { rig = new Rig(); }
void tearDown() {
  delete rig;
  rig = nullptr;
}

void test_boots_idle_with_everything_off() {
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_FALSE(rig->pumpB.running());
  TEST_ASSERT_FALSE(rig->stirrer.isOn());
  TEST_ASSERT_FALSE(rig->valve.isOpen());
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));
}

void test_start_turns_on_pumps_stirrer_and_valve() {
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->pumpA.running());
  TEST_ASSERT_TRUE(rig->pumpB.running());
  TEST_ASSERT_EQUAL_FLOAT(0.25f, rig->pumpA.flowLpm());
  TEST_ASSERT_TRUE(rig->stirrer.isOn());
  TEST_ASSERT_TRUE(rig->valve.isOpen());
  TEST_ASSERT_EQUAL_UINT32(1, rig->ctl.runId());
}

void test_start_blocked_until_pumps_calibrated() {
  rig->pumpB.rated = 0.0f;  // bomba B sin calibrar
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::InvalidRecipe, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL(RecipeError::PumpNotCalibrated, rig->ctl.lastRecipeError());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  rig->pumpB.rated = 0.3f;
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
}

void test_recipe_accepted_before_calibrating_pumps() {
  rig->pumpA.rated = 0.0f;
  rig->pumpB.rated = 0.0f;
  Recipe r = rig->ctl.recipe();
  r.durationS = 900;
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::None, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL_UINT32(900, rig->ctl.recipe().durationS);
  TEST_ASSERT_EQUAL(RecipeError::PumpNotCalibrated, rig->ctl.lastRecipeError());

  r.durationS = 0;  // inválida por sí misma: se rechaza aunque falte calibrar
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidRecipe, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL(RecipeError::InvalidDuration, rig->ctl.lastRecipeError());
  TEST_ASSERT_EQUAL_UINT32(900, rig->ctl.recipe().durationS);
}

void test_pause_then_second_press_stops() {
  rig->send(CommandType::Start);
  rig->send(CommandType::PauseStop);
  TEST_ASSERT_EQUAL(State::Paused, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_TRUE(rig->stirrer.isOn());  // agitación sigue
  TEST_ASSERT_TRUE(rig->ctl.loggingActive(rig->now));
  rig->send(CommandType::PauseStop);
  TEST_ASSERT_EQUAL(State::Stopped, rig->ctl.state());
}

void test_pause_does_not_count_pumping_time() {
  rig->send(CommandType::Start);
  for (int i = 0; i < 100; ++i) rig->tick(100);  // 10 s bombeando
  const uint32_t pumped = rig->ctl.pumpedMs();
  TEST_ASSERT_UINT32_WITHIN(20, 10000, pumped);
  rig->send(CommandType::PauseStop);
  for (int i = 0; i < 300; ++i) rig->tick(100);  // 30 s en pausa
  TEST_ASSERT_UINT32_WITHIN(20, pumped, rig->ctl.pumpedMs());
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  TEST_ASSERT_UINT32_WITHIN(20, pumped, rig->ctl.pumpedMs());
  TEST_ASSERT_EQUAL_UINT32(1, rig->ctl.runId());  // reanudar no es corrida nueva
}

void test_stops_when_pumping_duration_reached_and_keeps_tail() {
  rig->send(CommandType::Start);
  for (int i = 0; i < 61; ++i) rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Stopped, rig->ctl.state());
  TEST_ASSERT_EQUAL_UINT32(60000, rig->ctl.pumpedMs());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_TRUE(rig->stirrer.isOn());  // cola de registro
  TEST_ASSERT_TRUE(rig->ctl.loggingActive(rig->now));
  for (int i = 0; i < 121; ++i) rig->tick(1000);
  TEST_ASSERT_FALSE(rig->stirrer.isOn());
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));
}

void test_ph_stale_faults_after_timeout_and_turns_everything_off() {
  rig->send(CommandType::Start);
  rig->ph.ok = false;
  for (int i = 0; i < 99; ++i) rig->tick(100);  // 9.9 s
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  for (int i = 0; i < 3; ++i) rig->tick(100);
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->ctl.latchedFaults().has(Fault::PhStale));
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_FALSE(rig->pumpB.running());
  TEST_ASSERT_FALSE(rig->stirrer.isOn());
  TEST_ASSERT_FALSE(rig->valve.isOpen());
}

void test_fault_command_in_same_cycle_cannot_restart_pumps() {
  rig->send(CommandType::Start);
  rig->fillBottle();
  rig->queue.push(CommandType::Start);  // llega en el mismo ciclo que la falla
  rig->tick();
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpA.running());
}

void test_reset_blocked_while_fault_active_then_allowed() {
  rig->send(CommandType::Start);
  rig->ph.ok = false;
  for (int i = 0; i < 11; ++i) rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  rig->send(CommandType::Reset);
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::FaultActive, rig->ctl.lastReject());
  rig->ph.ok = true;
  rig->tick();
  rig->send(CommandType::Reset);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->ctl.latchedFaults().any());
}

void test_fault_in_idle_blocks_start_without_entering_fault() {
  rig->ph.ok = false;
  for (int i = 0; i < 11; ++i) rig->tick(1000);
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::FaultActive, rig->ctl.lastReject());
  TEST_ASSERT_FALSE(rig->pumpA.running());
}

void test_effluent_full_faults_and_reset_clears_it() {
  Recipe r = rig->ctl.recipe();
  r.bottleCapacityL = 10.0f;
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  rig->send(CommandType::Start);
  rig->pumpA.liters_ = 4.5f;  // 9 L de 10 => 90 %
  rig->pumpB.liters_ = 4.5f;
  rig->tick();
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->ctl.latchedFaults().has(Fault::EffluentFull));
  rig->send(CommandType::Reset);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.dispensedLiters());
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
}

void test_recipe_exceeding_bottle_rejected() {
  Recipe r;
  r.durationS = 3600;  // 0.5 L/min × 60 min = 30 L de efluente
  r.bottleCapacityL = 19.0f;
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidRecipe, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL(RecipeError::ExceedsBottle, rig->ctl.lastRecipeError());
  TEST_ASSERT_EQUAL_UINT32(60, rig->ctl.recipe().durationS);  // conserva la anterior
}

void test_set_recipe_rejected_while_running() {
  rig->send(CommandType::Start);
  Recipe r = rig->ctl.recipe();
  r.durationS = 120;
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL_UINT32(60, rig->ctl.recipe().durationS);
}

void test_start_ignored_when_stopped_requires_reset() {
  rig->send(CommandType::Start);
  rig->send(CommandType::PauseStop);
  rig->send(CommandType::PauseStop);
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Stopped, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
  rig->send(CommandType::Reset);
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  TEST_ASSERT_EQUAL_UINT32(2, rig->ctl.runId());
}

// ── Válvula de salida ────────────────────────────────────────
void test_valve_open_only_while_running() {
  TEST_ASSERT_FALSE(rig->valve.isOpen());  // Idle
  rig->send(CommandType::Start);
  TEST_ASSERT_TRUE(rig->valve.isOpen());
  rig->send(CommandType::PauseStop);       // Paused: sin entrada, se conserva el nivel
  TEST_ASSERT_FALSE(rig->valve.isOpen());
  rig->send(CommandType::Start);           // reanuda
  TEST_ASSERT_TRUE(rig->valve.isOpen());
  rig->send(CommandType::PauseStop);
  rig->send(CommandType::PauseStop);       // Stopped
  TEST_ASSERT_EQUAL(State::Stopped, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->valve.isOpen());
  rig->send(CommandType::Reset);
  TEST_ASSERT_FALSE(rig->valve.isOpen());
}

void test_valve_closes_when_duration_reached() {
  rig->send(CommandType::Start);
  for (int i = 0; i < 61; ++i) rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Stopped, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->valve.isOpen());
}

void test_logging_continues_tail_after_fault() {
  rig->send(CommandType::Start);
  rig->fillBottle();
  rig->tick();
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->ctl.loggingActive(rig->now));
  for (int i = 0; i < 121; ++i) rig->tick(1000);
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));
}

// ── Calibración simple de bombas y configuración ─────────────
void test_calibrate_pump_runs_for_seconds_then_returns_to_idle() {
  rig->queue.push(calRun(1, 60));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Calibrating, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->pumpB.running());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_FALSE(rig->stirrer.isOn());
  TEST_ASSERT_FALSE(rig->valve.isOpen());  // se recoge en probeta, no en el reactor
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));
  for (int i = 0; i < 59; ++i) rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Calibrating, rig->ctl.state());
  TEST_ASSERT_UINT32_WITHIN(20, 1000, rig->ctl.calibrationRemainingMs(rig->now));
  rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpB.running());
  TEST_ASSERT_EQUAL_UINT32(0, rig->ctl.runId());  // calibrar no es una corrida
}

void test_calibrate_uncalibrated_pump_is_allowed() {
  rig->pumpA.rated = 0.0f;
  rig->queue.push(calRun(0, 30));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Calibrating, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->pumpA.running());
}

void test_calibration_can_be_aborted() {
  rig->queue.push(calRun(0, 60));
  rig->tick();
  rig->send(CommandType::PauseStop);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpA.running());
}

void test_calibration_ignores_ph_fault() {
  rig->ph.ok = false;
  for (int i = 0; i < 12; ++i) rig->tick(1000);  // PhStale activa
  TEST_ASSERT_TRUE(rig->ctl.activeFaults().has(Fault::PhStale));
  rig->queue.push(calRun(0, 10));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Calibrating, rig->ctl.state());
  rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Calibrating, rig->ctl.state());
}

void test_calibrate_rejects_invalid_args() {
  rig->queue.push(calRun(2, 60));  // bomba inexistente (ya no hay bomba de aire)
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidArgs, rig->ctl.lastReject());
  rig->queue.push(calRun(0, 0));   // sin duración
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidArgs, rig->ctl.lastReject());
  rig->queue.push(calRun(0, constants::kMaxCalibrationS + 1));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidArgs, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
}

void test_config_commands_only_in_idle() {
  rig->queue.push(Command::of(CommandType::PhCalSave));
  rig->tick();
  TEST_ASSERT_EQUAL(1, rig->config.calls);
  TEST_ASSERT_EQUAL(Reject::None, rig->ctl.lastReject());

  rig->config.result = false;
  rig->queue.push(Command::of(CommandType::PumpCalSet));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::ConfigFailed, rig->ctl.lastReject());

  rig->config.result = true;
  rig->send(CommandType::Start);
  rig->queue.push(Command::of(CommandType::PhCalClear));
  rig->tick();
  TEST_ASSERT_EQUAL(2, rig->config.calls);  // no se reenvió
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
}

void test_new_pump_flow_revalidates_recipe() {
  Recipe r = rig->ctl.recipe();
  r.durationS = 1800;  // 0.5 L/min × 30 min = 15 L, entra en 19 L × 90 %
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(RecipeError::None, rig->ctl.lastRecipeError());
  rig->pumpA.rated = 0.5f;  // nueva calibración: 0.75 L/min × 30 min = 22.5 L
  rig->queue.push(Command::of(CommandType::PumpCalSet));
  rig->tick();
  TEST_ASSERT_EQUAL(RecipeError::ExceedsBottle, rig->ctl.lastRecipeError());
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
}

// ── pH sin calibrar y modo prueba ────────────────────────────
static Command testMode(bool on) {
  CalArgs a;
  a.value = on ? 1.0f : 0.0f;
  return Command::withCal(CommandType::SetTestMode, a);
}

void test_uncalibrated_ph_blocks_start_with_its_own_fault() {
  rig->ph.cal = false;
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::FaultActive, rig->ctl.lastReject());
  TEST_ASSERT_TRUE(rig->ctl.activeFaults().has(Fault::PhNotCalibrated));
  TEST_ASSERT_FALSE(rig->ctl.activeFaults().has(Fault::PhStale));  // no es "sin lectura"
  for (int i = 0; i < 20; ++i) rig->tick(1000);
  TEST_ASSERT_FALSE(rig->ctl.activeFaults().has(Fault::PhStale));
}

void test_calibrating_ph_does_not_trigger_stale_immediately() {
  rig->ph.cal = false;
  for (int i = 0; i < 30; ++i) rig->tick(1000);
  rig->ph.cal = true;  // recién calibrada: el contador de "sin lectura" arranca ahora
  rig->ph.ok = false;
  rig->tick(1000);
  TEST_ASSERT_FALSE(rig->ctl.activeFaults().any());
  rig->ph.ok = true;
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
}

void test_test_mode_runs_without_ph() {
  rig->ph.cal = false;
  rig->queue.push(testMode(true));
  rig->tick();
  TEST_ASSERT_TRUE(rig->ctl.testMode());
  TEST_ASSERT_FALSE(rig->ctl.blockingFaults().any());
  TEST_ASSERT_TRUE(rig->ctl.activeFaults().has(Fault::PhNotCalibrated));  // se informa igual
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->pumpA.running());
  TEST_ASSERT_TRUE(rig->valve.isOpen());
  rig->ph.cal = true;
  rig->ph.ok = false;  // sonda muerta durante la corrida: en modo prueba no detiene
  for (int i = 0; i < 20; ++i) rig->tick(1000);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
}

void test_test_mode_still_stops_on_full_bottle() {
  rig->queue.push(testMode(true));
  rig->tick();
  rig->send(CommandType::Start);
  rig->fillBottle();
  rig->tick();
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->ctl.latchedFaults().has(Fault::EffluentFull));
}

void test_test_mode_only_changes_in_idle() {
  rig->send(CommandType::Start);
  rig->queue.push(testMode(true));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
  TEST_ASSERT_FALSE(rig->ctl.testMode());
}

void test_reset_allowed_in_test_mode_without_ph() {
  rig->queue.push(testMode(true));
  rig->tick();
  rig->ph.cal = false;
  rig->send(CommandType::Start);
  rig->send(CommandType::PauseStop);
  rig->send(CommandType::PauseStop);
  rig->send(CommandType::Reset);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  rig->queue.push(testMode(false));
  rig->tick();
  TEST_ASSERT_FALSE(rig->ctl.testMode());
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());  // sin modo prueba vuelve a bloquear
}

// ── Prueba de componentes (estado Manual) ───────────────────
static Command manual(uint8_t mask, bool on) {
  CalArgs a;
  a.target = mask;
  a.value = on ? 1.0f : 0.0f;
  return Command::withCal(CommandType::ManualSet, a);
}

void test_manual_turns_relays_on_individually() {
  rig->queue.push(manual(kRelayStirrer, true));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Manual, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->stirrer.isOn());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_FALSE(rig->valve.isOpen());  // la válvula no acompaña: es independiente
  rig->queue.push(manual(kRelayPumpA, true));
  rig->tick();
  TEST_ASSERT_TRUE(rig->pumpA.running());
  TEST_ASSERT_FALSE(rig->pumpB.running());
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));  // no es una corrida
  TEST_ASSERT_EQUAL_UINT32(0, rig->ctl.runId());
}

void test_manual_several_at_once_and_back_to_idle_when_all_off() {
  rig->queue.push(manual(kRelayAll, true));
  rig->tick();
  TEST_ASSERT_TRUE(rig->pumpA.running());
  TEST_ASSERT_TRUE(rig->pumpB.running());
  TEST_ASSERT_TRUE(rig->stirrer.isOn());
  TEST_ASSERT_TRUE(rig->valve.isOpen());
  rig->queue.push(manual(kRelayPumpA | kRelayPumpB, false));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Manual, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_TRUE(rig->stirrer.isOn());
  rig->queue.push(manual(kRelayStirrer | kRelayValve, false));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->valve.isOpen());
}

void test_manual_pause_turns_everything_off() {
  rig->queue.push(manual(kRelayAll, true));
  rig->tick();
  rig->send(CommandType::PauseStop);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpA.running());
  TEST_ASSERT_FALSE(rig->stirrer.isOn());
  TEST_ASSERT_FALSE(rig->valve.isOpen());
}

void test_manual_times_out() {
  rig->queue.push(manual(kRelayPumpB, true));
  rig->tick();
  for (int i = 0; i < 9; ++i) rig->tick(60000);  // 9 min: sigue
  TEST_ASSERT_EQUAL(State::Manual, rig->ctl.state());
  rig->queue.push(manual(kRelayStirrer, true));    // tocar un relé reinicia la cuenta
  rig->tick();
  for (int i = 0; i < 9; ++i) rig->tick(60000);
  TEST_ASSERT_EQUAL(State::Manual, rig->ctl.state());
  rig->tick(60000);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->pumpB.running());
  TEST_ASSERT_FALSE(rig->stirrer.isOn());
}

void test_manual_rules() {
  rig->ph.cal = false;  // sin pH igual se pueden probar los componentes
  rig->queue.push(manual(kRelayPumpA, true));
  rig->tick();
  TEST_ASSERT_EQUAL(State::Manual, rig->ctl.state());
  rig->send(CommandType::Start);  // no se puede iniciar una corrida desde la prueba
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
  rig->queue.push(manual(0x10, true));  // relé inexistente
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidArgs, rig->ctl.lastReject());
  rig->send(CommandType::PauseStop);
  rig->ph.cal = true;
  rig->send(CommandType::Start);
  rig->queue.push(manual(kRelayPumpA, true));  // durante una corrida, no
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_boots_idle_with_everything_off);
  RUN_TEST(test_start_turns_on_pumps_stirrer_and_valve);
  RUN_TEST(test_start_blocked_until_pumps_calibrated);
  RUN_TEST(test_recipe_accepted_before_calibrating_pumps);
  RUN_TEST(test_pause_then_second_press_stops);
  RUN_TEST(test_pause_does_not_count_pumping_time);
  RUN_TEST(test_stops_when_pumping_duration_reached_and_keeps_tail);
  RUN_TEST(test_ph_stale_faults_after_timeout_and_turns_everything_off);
  RUN_TEST(test_fault_command_in_same_cycle_cannot_restart_pumps);
  RUN_TEST(test_reset_blocked_while_fault_active_then_allowed);
  RUN_TEST(test_fault_in_idle_blocks_start_without_entering_fault);
  RUN_TEST(test_effluent_full_faults_and_reset_clears_it);
  RUN_TEST(test_recipe_exceeding_bottle_rejected);
  RUN_TEST(test_set_recipe_rejected_while_running);
  RUN_TEST(test_start_ignored_when_stopped_requires_reset);
  RUN_TEST(test_valve_open_only_while_running);
  RUN_TEST(test_valve_closes_when_duration_reached);
  RUN_TEST(test_logging_continues_tail_after_fault);
  RUN_TEST(test_calibrate_pump_runs_for_seconds_then_returns_to_idle);
  RUN_TEST(test_calibrate_uncalibrated_pump_is_allowed);
  RUN_TEST(test_calibration_can_be_aborted);
  RUN_TEST(test_calibration_ignores_ph_fault);
  RUN_TEST(test_calibrate_rejects_invalid_args);
  RUN_TEST(test_config_commands_only_in_idle);
  RUN_TEST(test_new_pump_flow_revalidates_recipe);
  RUN_TEST(test_uncalibrated_ph_blocks_start_with_its_own_fault);
  RUN_TEST(test_calibrating_ph_does_not_trigger_stale_immediately);
  RUN_TEST(test_test_mode_runs_without_ph);
  RUN_TEST(test_test_mode_still_stops_on_full_bottle);
  RUN_TEST(test_test_mode_only_changes_in_idle);
  RUN_TEST(test_reset_allowed_in_test_mode_without_ph);
  RUN_TEST(test_manual_turns_relays_on_individually);
  RUN_TEST(test_manual_several_at_once_and_back_to_idle_when_all_off);
  RUN_TEST(test_manual_pause_turns_everything_off);
  RUN_TEST(test_manual_times_out);
  RUN_TEST(test_manual_rules);
  return UNITY_END();
}
