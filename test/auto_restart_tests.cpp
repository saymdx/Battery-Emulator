#include <gtest/gtest.h>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/battery/TEST-FAKE-BATTERY.h"
#include "../Software/src/communication/contactorcontrol/comm_contactorcontrol.h"
#include "../Software/src/datalayer/battery_aggregate.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/hal/hal.h"
#include "../Software/src/devboard/safety/auto_restart.h"
#include "../Software/src/devboard/safety/safety.h"
#include "../Software/src/devboard/utils/events.h"
#include "../Software/src/inverter/INVERTERS.h"

/* ---- The rules alone ---- */

class AutoRestartRules : public ::testing::Test {
 protected:
  AutoRestart restart;
  AutoRestartInput in;
  bool open = false;
  int closings = 0;

  void SetUp() override {
    in.enabled = true;
    in.battery_heard = true;
  }
  void run(int seconds, OpenReason why = OpenReason::None) {
    if (why != OpenReason::None) {
      in.opened = why;
      open = true;
    }
    for (int i = 0; i < seconds; i++) {
      const AutoRestartOutput& out = restart.update(in);
      if (out.close) {
        in.opened = OpenReason::None;
        open = false;
        closings++;
      }
      if (out.open_empty) {
        in.opened = OpenReason::Empty;
        open = true;
      }
    }
  }
};

TEST_F(AutoRestartRules, OffByDefaultAndThenDoesNothing) {
  EXPECT_FALSE(AutoRestartInput().enabled);
  in.enabled = false;
  run(100000, OpenReason::ChargeIgnored);
  EXPECT_TRUE(open);
  EXPECT_EQ(restart.state(), RestartState::Idle);
}

TEST_F(AutoRestartRules, FiveAttemptsWithGrowingPausesAndThenAPerson) {
  const int pauses[] = {60, 300, 900, 3600, 3600};
  for (int i = 0; i < 5; i++) {
    run(pauses[i] - 1, OpenReason::ChargeIgnored);
    EXPECT_EQ(closings, i);
    EXPECT_EQ(restart.attempt(), i + 1);
    run(AutoRestart::HEARD_S + 5);
    EXPECT_EQ(closings, i + 1);
    run(60);
  }
  run(200000, OpenReason::ChargeIgnored);
  EXPECT_TRUE(open);
  EXPECT_EQ(closings, 5);
  EXPECT_EQ(restart.state(), RestartState::Stopped);
  EXPECT_EQ(restart.waits_for(), RestartWait::Person);

  restart.start_now();
  run(20);
  EXPECT_FALSE(open);
}

TEST_F(AutoRestartRules, TenGoodMinutesStartTheCountAgain) {
  run(80, OpenReason::ChargeIgnored);
  ASSERT_FALSE(open);
  run(AutoRestart::PROVEN_S);
  EXPECT_EQ(restart.state(), RestartState::Idle);
  run(1, OpenReason::ChargeIgnored);
  EXPECT_EQ(restart.attempt(), 1);
}

TEST_F(AutoRestartRules, WaitsUntilTheCauseIsGone) {
  in.cause_gone = false;
  run(5000, OpenReason::ChargeIgnored);
  EXPECT_TRUE(open);
  EXPECT_EQ(restart.waits_for(), RestartWait::Cause);
  in.cause_gone = true;
  run(1);
  EXPECT_FALSE(open);
}

TEST_F(AutoRestartRules, AnotherFaultBlocksItAndTheButton) {
  in.blocked = true;
  run(5000, OpenReason::ChargeIgnored);
  restart.start_now();
  run(5000);
  EXPECT_TRUE(open);
  EXPECT_EQ(restart.waits_for(), RestartWait::Person);
  in.blocked = false;
  run(20);
  EXPECT_FALSE(open);
}

TEST_F(AutoRestartRules, EmptyWaitsForAMinuteOfTheInverterAndForItsCharge) {
  run(10 * 3600, OpenReason::Empty);
  EXPECT_TRUE(open);
  EXPECT_EQ(restart.waits_for(), RestartWait::Inverter);

  in.inverter_talks = true;
  run(59);
  EXPECT_EQ(restart.state(), RestartState::Waiting);
  run(12);
  EXPECT_FALSE(open);

  run(AutoRestart::CHARGE_WITHIN_S + 1);  // Doesn't charge
  EXPECT_TRUE(open);
  run(10 * 60);
  EXPECT_TRUE(open);
  run(6 * 60);
  EXPECT_FALSE(open);
  in.charging = true;
  run(10);
  in.charging = false;
  run(AutoRestart::PROVEN_S);
  EXPECT_FALSE(open);
  EXPECT_EQ(restart.state(), RestartState::Idle);
}

TEST_F(AutoRestartRules, ASignalWithGapsIsNotSteady) {
  run(400, OpenReason::Empty);
  for (int i = 0; i < 50; i++) {
    in.inverter_talks = true;
    run(50);
    in.inverter_talks = false;
    run(1);
  }
  EXPECT_TRUE(open);
}

TEST_F(AutoRestartRules, EmptyIsNeverGivenUp) {
  in.inverter_talks = true;
  run(1, OpenReason::Empty);
  run(20 * 3700);
  EXPECT_GT(closings, 15);
  EXPECT_LT(closings, 25);  // About once an hour
}

TEST_F(AutoRestartRules, CutsTheSupplyOnlyWithoutCurrentAndWithOpenContactors) {
  in.cut_supply = true;
  in.confirmed_open = false;
  run(200, OpenReason::Empty);
  EXPECT_FALSE(restart.update(in).supply_off);
  in.confirmed_open = true;
  in.no_current = false;
  run(200);
  EXPECT_FALSE(restart.update(in).supply_off);
  in.no_current = true;
  run(9);
  run(2);
  EXPECT_TRUE(restart.update(in).supply_off);

  // Back on for the start, and the battery has to be heard first
  in.battery_heard = false;
  in.inverter_talks = true;
  run(70);
  EXPECT_FALSE(restart.update(in).supply_off);
  EXPECT_EQ(restart.waits_for(), RestartWait::Battery);
  EXPECT_TRUE(open);
  in.battery_heard = true;
  run(11);
  EXPECT_FALSE(open);
}

TEST_F(AutoRestartRules, TheSupplyStaysForOtherReasons) {
  in.cut_supply = true;
  in.cause_gone = false;
  run(500, OpenReason::ChargeIgnored);
  EXPECT_FALSE(restart.update(in).supply_off);
}

TEST_F(AutoRestartRules, ASilentBatteryGoesBackToSaving) {
  in.cut_supply = true;
  in.inverter_talks = true;
  in.battery_heard = false;
  run(5 * 60 + 2, OpenReason::Empty);
  EXPECT_EQ(restart.state(), RestartState::Starting);
  run(AutoRestart::BATTERY_WITHIN_S + 30);
  EXPECT_EQ(restart.state(), RestartState::Waiting);
  EXPECT_TRUE(restart.update(in).supply_off);
}

TEST_F(AutoRestartRules, TooLittleSupplyForTheContactors) {
  in.supply_ok = false;
  run(500, OpenReason::LowSupply);
  EXPECT_TRUE(open);
  EXPECT_EQ(restart.waits_for(), RestartWait::Supply);
  in.supply_ok = true;
  run(1);
  EXPECT_FALSE(open);
}

/* ---- With the safety layer ---- */

class WaitForChargeTest : public ::testing::Test {
 protected:
  void SetUp() override {
    init_events();
    inverter = nullptr;  // One left by another test would decide about the contactors
    battery = new TestFakeBattery();
    datalayer.system.info.CPU_free_heap = 200000;
    datalayer.system.info.equipment_stop_active = false;
    emulator_pause_request_ON = false;
    emulator_pause_status = NORMAL;
    battery_detected = true;
    battery2_detected = battery3_detected = false;
    user_selected_battery_type = BatteryType::None;
    user_selected_inverter_offgrid = false;
    datalayer.battery.info.min_cell_voltage_mV = 2950;
    datalayer.battery.info.max_cell_voltage_mV = 3650;
    datalayer.battery.info.min_design_voltage_dV = 2800;
    datalayer.battery.info.max_design_voltage_dV = 4000;
    datalayer.battery.status.voltage_dV = 3400;
    datalayer.battery.status.temperature_min_dC = datalayer.battery.status.temperature_max_dC = 200;
    datalayer.battery.status.cell_max_voltage_mV = 3250;
    datalayer.battery.status.cell_min_voltage_mV = 3200;
    user_selected_wait_for_charge = user_selected_auto_restart = user_selected_cut_bms_supply = false;
    user_selected_wait_soc = 5;
    reset_auto_restart();
    run(1, 5000, 0);
    reset_all_events();
  }
  void TearDown() override {
    user_selected_wait_for_charge = user_selected_auto_restart = user_selected_cut_bms_supply = false;
    contactor_control_enabled = false;
    reset_auto_restart();
    run(1, 5000, 0);
    datalayer.battery.info = DATALAYER_BATTERY_INFO_TYPE();
    datalayer.battery.status = DATALAYER_BATTERY_STATUS_TYPE();
    battery_detected = false;
    reset_all_events();
  }
  static void run(int seconds, uint16_t soc_pptt, int16_t current_dA) {
    for (int i = 0; i < seconds; i++) {
      datalayer.battery.status.max_charge_power_W = 5000;
      datalayer.battery.status.max_discharge_power_W = 5000;
      datalayer.battery.status.real_soc = soc_pptt;
      datalayer.battery.status.current_dA = current_dA;
      datalayer.battery.status.CAN_battery_still_alive = CAN_STILL_ALIVE;
      datalayer.aggregate.real_soc = soc_pptt;
      datalayer.aggregate.reported_soc = soc_pptt;
      datalayer.aggregate.current_dA = current_dA;
      update_machineryprotection(0);
      update_aggregate_limits();
    }
  }
  static bool faulted() { return datalayer.system.status.system_status == FAULT; }
  static bool discharge() { return datalayer.aggregate.max_discharge_current_dA > 0; }
  static bool charge() { return datalayer.aggregate.max_charge_current_dA > 0; }
};

TEST_F(WaitForChargeTest, OffItChangesNothing) {
  run(100, 400, -5);
  EXPECT_TRUE(discharge());
  EXPECT_FALSE(faulted());
}

TEST_F(WaitForChargeTest, ZeroDischargeFromFivePercentAndOneAmpereForTheSystem) {
  user_selected_wait_for_charge = true;
  run(1, 501, -50);
  EXPECT_TRUE(discharge());
  run(1, 500, -50);
  EXPECT_FALSE(discharge());
  EXPECT_TRUE(charge());
  run(20000, 200, -10);  // 1.0 A, also below the 3 % where it opened at 0.1 A
  EXPECT_FALSE(faulted());

  run(10, 600, 50);  // Charging. Allowed again 2 % above the limit
  EXPECT_FALSE(discharge());
  run(1, 700, 50);
  EXPECT_TRUE(discharge());
}

TEST_F(WaitForChargeTest, MoreThanOneAmpereOpensAfterAMinute) {
  user_selected_wait_for_charge = true;
  run(60, 400, -11);
  EXPECT_FALSE(faulted());
  run(1, 400, -11);
  EXPECT_TRUE(faulted());
}

TEST_F(WaitForChargeTest, OpensBeforeTheCellsAreHarmed) {
  user_selected_wait_for_charge = true;
  run(200, 400, -5);
  datalayer.battery.status.cell_min_voltage_mV = 2901;
  run(200, 400, -5);
  EXPECT_FALSE(faulted());
  datalayer.battery.status.cell_min_voltage_mV = 2900;
  run(9, 400, -5);
  EXPECT_FALSE(faulted());
  run(1, 400, -5);
  EXPECT_TRUE(faulted());
  EXPECT_NE(get_event_pointer(EVENT_CELL_CRITICAL_UNDER_VOLTAGE)->state, EVENT_STATE_ACTIVE);
}

TEST_F(WaitForChargeTest, OpensAtOnePercent) {
  user_selected_wait_for_charge = true;
  run(200, 101, -5);
  EXPECT_FALSE(faulted());
  run(11, 100, -5);
  EXPECT_TRUE(faulted());
}

TEST_F(WaitForChargeTest, ClosesByHandAndOpensAgainWithoutACharge) {
  user_selected_wait_for_charge = user_selected_auto_restart = true;
  run(140, 100, -5);
  ASSERT_TRUE(faulted());
  run(3600, 100, 0);  // No inverter to be heard
  EXPECT_TRUE(faulted());

  request_auto_restart();
  run(15, 100, 0);
  EXPECT_FALSE(faulted());
  run(AutoRestart::CHARGE_WITHIN_BY_HAND_S + 5, 100, -5);
  EXPECT_TRUE(faulted());

  request_auto_restart();
  run(15, 100, 0);
  run(700, 150, 60);
  EXPECT_FALSE(faulted());
  EXPECT_EQ(auto_restart().state(), RestartState::Idle);
}

TEST_F(WaitForChargeTest, ClearingTheEventsDoesNotCloseThem) {
  user_selected_wait_for_charge = user_selected_auto_restart = true;
  run(140, 100, -5);
  ASSERT_TRUE(faulted());
  reset_all_events();
  run(2, 100, 0);
  EXPECT_TRUE(faulted());
}

TEST_F(WaitForChargeTest, TheIgnoredChargeIsTriedAgainOnceTheVoltageIsDown) {
  user_selected_auto_restart = true;
  datalayer.battery.status.cell_max_voltage_mV = 3660;
  run(61, 9900, 20);
  ASSERT_TRUE(faulted());
  run(600, 9900, 0);
  EXPECT_TRUE(faulted());
  datalayer.battery.status.cell_max_voltage_mV = 3500;
  run(5, 9900, 0);
  EXPECT_FALSE(faulted());
}

TEST_F(WaitForChargeTest, ACriticalCellVoltageNeedsAPerson) {
  user_selected_auto_restart = user_selected_wait_for_charge = true;
  datalayer.battery.status.cell_min_voltage_mV = 2850;
  run(1, 100, 0);
  datalayer.battery.status.cell_min_voltage_mV = 3200;
  request_auto_restart();
  run(4000, 4000, 0);
  EXPECT_TRUE(faulted());
}

TEST_F(WaitForChargeTest, TheEquipmentStopKeepsThemOpen) {
  user_selected_auto_restart = user_selected_wait_for_charge = true;
  run(140, 100, -5);
  ASSERT_TRUE(faulted());
  datalayer.system.info.equipment_stop_active = true;
  request_auto_restart();
  run(100, 100, 0);
  EXPECT_TRUE(faulted());
  EXPECT_NE(auto_restart().state(), RestartState::Trial);
  datalayer.system.info.equipment_stop_active = false;
}

TEST_F(WaitForChargeTest, ABatteryWithoutSupplyIsNotMissing) {
  user_selected_auto_restart = user_selected_wait_for_charge = user_selected_cut_bms_supply = true;
  run(140, 100, -5);
  ASSERT_TRUE(faulted());
  run(40, 100, 0);
  // Nothing comes from the battery any more
  auto silent = [](int seconds) {
    for (int i = 0; i < seconds; i++) {
      update_machineryprotection(0);
    }
  };
  silent(3600);
  EXPECT_NE(get_event_pointer(EVENT_CAN_BATTERY_MISSING)->state, EVENT_STATE_ACTIVE);
  request_auto_restart();
  silent(60);
  EXPECT_TRUE(faulted());
  EXPECT_EQ(auto_restart().waits_for(), RestartWait::Battery);
  run(12, 100, 0);
  EXPECT_FALSE(faulted());
}

// The board's own contactors stay open after ten seconds of a fault, until this lets go of them
TEST_F(WaitForChargeTest, ReleasesTheContactorsOfTheBoard) {
  contactor_control_enabled = true;
  user_selected_auto_restart = user_selected_wait_for_charge = true;
  datalayer.system.status.inverter_allows_contactor_closing = true;
  run(140, 100, -5);
  ASSERT_TRUE(faulted());
  for (int i = 0; i < 1100; i++) {
    handle_contactors();
  }
  EXPECT_EQ(datalayer.system.status.contactors_engaged, 2);
  request_auto_restart();
  run(15, 100, 0);
  handle_contactors();
  EXPECT_NE(datalayer.system.status.contactors_engaged, 2);  // Open, or closing already if the clock is past 10 s
  EXPECT_NE(get_event_pointer(EVENT_ERROR_OPEN_CONTACTOR)->state, EVENT_STATE_ACTIVE);
}
