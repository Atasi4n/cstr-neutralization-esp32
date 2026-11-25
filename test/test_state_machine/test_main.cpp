// Pruebas de la máquina de estados de ReactorController y de SafetyMonitor.
#include <unity.h>

#include "../fakes/Fakes.h"
#include "config/Constants.h"
#include "core/ReactorController.h"

namespace {

struct Rig {
  FakeQueue queue;
  FakeFlow pumpA, pumpB, air;
  FakePower stirrer;
  FakeBinary highLevel{false};
  FakeBinary rail{true};
  FakeSensor ph;
  FakeSensor co2;
  SafetyMonitor safety{highLevel, rail, ph, &co2, pumpA, pumpB, SafetyConfig{10000, 0.9f}};
  ReactorController ctl{queue, safety,
                        ReactorController::Actuators{pumpA, pumpB, stirrer, &air},
                        ControllerConfig{2.5f, 0.6f, 120000}};
  uint32_t now = 1000;

  Rig() {
    ctl.begin(now);
    Recipe r;
    r.pumpFlowLpm = 0.25f;
    r.durationS = 60;
    r.sweepAirLpm = 1.0f;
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
};

Rig* rig = nullptr;

}  // namespace

void setUp() { rig = new Rig(); }
void tearDown() {
  delete rig;
  rig = nullptr;
}

void test_boots_idle_with_everything_off() {
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpB.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->stirrer.power());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->air.flowLpm());
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));
}

void test_start_turns_on_pumps_stirrer_and_air() {
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  TEST_ASSERT_EQUAL_FLOAT(0.25f, rig->pumpA.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.25f, rig->pumpB.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.6f, rig->stirrer.power());
  TEST_ASSERT_EQUAL_FLOAT(1.0f, rig->air.flowLpm());
  TEST_ASSERT_EQUAL_UINT32(1, rig->ctl.runId());
}

void test_pause_then_second_press_stops() {
  rig->send(CommandType::Start);
  rig->send(CommandType::PauseStop);
  TEST_ASSERT_EQUAL(State::Paused, rig->ctl.state());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.6f, rig->stirrer.power());  // agitación sigue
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
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.6f, rig->stirrer.power());  // cola de CO2
  TEST_ASSERT_EQUAL_FLOAT(1.0f, rig->air.flowLpm());
  TEST_ASSERT_TRUE(rig->ctl.loggingActive(rig->now));
  for (int i = 0; i < 121; ++i) rig->tick(1000);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->stirrer.power());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->air.flowLpm());
  TEST_ASSERT_FALSE(rig->ctl.loggingActive(rig->now));
}

void test_high_level_faults_and_turns_everything_off() {
  rig->send(CommandType::Start);
  rig->highLevel.value = true;
  rig->tick();
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->ctl.latchedFaults().has(Fault::HighLevel));
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpB.flowLpm());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->stirrer.power());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->air.flowLpm());
}

void test_fault_command_in_same_cycle_cannot_restart_pumps() {
  rig->send(CommandType::Start);
  rig->highLevel.value = true;
  rig->queue.push(CommandType::Start);  // llega en el mismo ciclo que la falla
  rig->tick();
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.flowLpm());
}

void test_reset_blocked_while_fault_active_then_allowed() {
  rig->send(CommandType::Start);
  rig->highLevel.value = true;
  rig->tick();
  rig->send(CommandType::Reset);
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::FaultActive, rig->ctl.lastReject());
  rig->highLevel.value = false;
  rig->send(CommandType::Reset);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_FALSE(rig->ctl.latchedFaults().any());
}

void test_fault_in_idle_blocks_start_without_entering_fault() {
  rig->rail.value = false;  // interruptor general apagado
  rig->send(CommandType::Start);
  TEST_ASSERT_EQUAL(State::Idle, rig->ctl.state());
  TEST_ASSERT_EQUAL(Reject::FaultActive, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, rig->pumpA.flowLpm());
}

void test_ph_stale_faults_after_timeout() {
  rig->send(CommandType::Start);
  rig->ph.ok = false;
  for (int i = 0; i < 99; ++i) rig->tick(100);  // 9.9 s
  TEST_ASSERT_EQUAL(State::Running, rig->ctl.state());
  for (int i = 0; i < 3; ++i) rig->tick(100);
  TEST_ASSERT_EQUAL(State::Fault, rig->ctl.state());
  TEST_ASSERT_TRUE(rig->ctl.latchedFaults().has(Fault::PhStale));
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

void test_invalid_recipe_rejected() {
  Recipe r;
  r.pumpFlowLpm = 2.0f;
  r.durationS = 3600;  // 240 L de efluente
  r.bottleCapacityL = 19.0f;
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::InvalidRecipe, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL(RecipeError::ExceedsBottle, rig->ctl.lastRecipeError());
  TEST_ASSERT_EQUAL_FLOAT(0.25f, rig->ctl.recipe().pumpFlowLpm);  // conserva la anterior
}

void test_set_recipe_rejected_while_running() {
  rig->send(CommandType::Start);
  Recipe r = rig->ctl.recipe();
  r.pumpFlowLpm = 0.1f;
  rig->queue.push(Command::setRecipe(r));
  rig->tick();
  TEST_ASSERT_EQUAL(Reject::WrongState, rig->ctl.lastReject());
  TEST_ASSERT_EQUAL_FLOAT(0.25f, rig->pumpA.flowLpm());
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

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_boots_idle_with_everything_off);
  RUN_TEST(test_start_turns_on_pumps_stirrer_and_air);
  RUN_TEST(test_pause_then_second_press_stops);
  RUN_TEST(test_pause_does_not_count_pumping_time);
  RUN_TEST(test_stops_when_pumping_duration_reached_and_keeps_tail);
  RUN_TEST(test_high_level_faults_and_turns_everything_off);
  RUN_TEST(test_fault_command_in_same_cycle_cannot_restart_pumps);
  RUN_TEST(test_reset_blocked_while_fault_active_then_allowed);
  RUN_TEST(test_fault_in_idle_blocks_start_without_entering_fault);
  RUN_TEST(test_ph_stale_faults_after_timeout);
  RUN_TEST(test_effluent_full_faults_and_reset_clears_it);
  RUN_TEST(test_invalid_recipe_rejected);
  RUN_TEST(test_set_recipe_rejected_while_running);
  RUN_TEST(test_start_ignored_when_stopped_requires_reset);
  return UNITY_END();
}
