#include <gtest/gtest.h>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/battery/TEST-FAKE-BATTERY.h"
#include "../Software/src/datalayer/battery_aggregate.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/safety/safety.h"
#include "../Software/src/devboard/utils/events.h"

/* When 0 A is enough and when the contactors have to open after all. Opening is system_status FAULT. */
class ZeroCurrentTest : public ::testing::Test {
 protected:
  void SetUp() override {
    init_events();
    battery = new TestFakeBattery();
    datalayer.system.info.CPU_free_heap = 200000;
    emulator_pause_request_ON = false;
    emulator_pause_status = NORMAL;
    battery_detected = true;
    battery2_detected = false;
    battery3_detected = false;
    user_selected_inverter_offgrid = false;
    datalayer.battery.status.voltage_dV = 3700;
    datalayer.battery.status.temperature_min_dC = datalayer.battery.status.temperature_max_dC = 200;
    datalayer.battery.status.cell_max_voltage_mV = 3800;
    datalayer.battery.status.cell_min_voltage_mV = 3750;
    run(1, 5000, 0);  // Releases the counters an earlier test left
    reset_all_events();
  }
  void TearDown() override {
    user_selected_inverter_offgrid = false;
    user_selected_battery_type = BatteryType::None;
    run(1, 5000, 0);
  }

  static void run(int seconds, uint16_t soc_pptt, int16_t current_dA) {
    for (int i = 0; i < seconds; i++) {
      datalayer.battery.status.max_charge_power_W = 5000;
      datalayer.battery.status.max_discharge_power_W = 5000;
      datalayer.battery.status.real_soc = soc_pptt;
      datalayer.battery.status.CAN_battery_still_alive = CAN_STILL_ALIVE;
      datalayer.aggregate.real_soc = soc_pptt;
      datalayer.aggregate.reported_soc = soc_pptt;
      datalayer.aggregate.current_dA = current_dA;
      update_machineryprotection(0);
      update_aggregate_limits();
    }
  }
  static bool faulted() { return datalayer.system.status.system_status == FAULT; }
  static void expect_limits(bool allowed) {
    EXPECT_EQ(datalayer.aggregate.max_charge_current_dA > 0, allowed);
    EXPECT_EQ(datalayer.aggregate.max_discharge_current_dA > 0, allowed);
  }
};

TEST_F(ZeroCurrentTest, InverterInStandbyLivesOnTheBattery) {
  run(1, 5000, 0);
  expect_limits(true);
  set_event(EVENT_CAN_INVERTER_MISSING, 0);
  run(7200, 5000, -5);
  expect_limits(false);
  EXPECT_FALSE(faulted());
  run(7200, 300, -5);  // 3.00 % is not below 3 %
  EXPECT_FALSE(faulted());

  clear_event(EVENT_CAN_INVERTER_MISSING);  // It is back
  run(1, 300, -5);
  expect_limits(true);
}

TEST_F(ZeroCurrentTest, StandbyOpensWithTheBatteryNearlyEmpty) {
  set_event(EVENT_CAN_INVERTER_MISSING, 0);
  run(600, 299, -1);  // 0.1 A is within the tolerance
  EXPECT_FALSE(faulted());
  run(60, 299, -2);
  EXPECT_FALSE(faulted());
  run(1, 299, -2);
  EXPECT_TRUE(faulted());
  run(100, 299, 0);  // Open contactors stop the current. It must not close again by itself.
  EXPECT_TRUE(faulted());
}

TEST_F(ZeroCurrentTest, LowBatteryInNormalUseStaysClosed) {
  run(600, 200, -100);  // 2 %, and the discharge is allowed
  EXPECT_FALSE(faulted());
}

TEST_F(ZeroCurrentTest, ChargingAgainstZeroOpensAfterAMinute) {
  set_event(EVENT_CAN_INVERTER_MISSING, 0);
  run(600, 5000, 1);
  EXPECT_FALSE(faulted());
  run(59, 5000, 2);
  run(1, 5000, 0);  // Starts over
  run(60, 5000, 2);
  EXPECT_FALSE(faulted());
  run(1, 5000, 2);
  EXPECT_TRUE(faulted());
  EXPECT_EQ(get_event_pointer(EVENT_ZERO_CHARGE_IGNORED)->state, EVENT_STATE_ACTIVE_LATCHED);
}

TEST_F(ZeroCurrentTest, ChargingAtAHighCellVoltageOpensAfterAMinute) {
  datalayer.battery.status.cell_max_voltage_mV = datalayer.battery.info.max_cell_voltage_mV;
  datalayer.battery.status.cell_min_voltage_mV = datalayer.battery.info.max_cell_voltage_mV - 10;
  run(60, 9500, 20);
  EXPECT_FALSE(faulted());
  run(2, 9500, 20);
  EXPECT_TRUE(faulted());
}

TEST_F(ZeroCurrentTest, ATrickleIntoAFullBatteryStaysClosed) {
  run(600, 10000, 5);
  EXPECT_EQ(datalayer.aggregate.max_charge_current_dA, 0);
  EXPECT_FALSE(faulted());
}

TEST_F(ZeroCurrentTest, LowSohStopsTheCurrentOnly) {
  datalayer.aggregate.soh_pptt = 2000;
  run(600, 5000, -5);
  expect_limits(false);
  EXPECT_FALSE(faulted());
}

TEST_F(ZeroCurrentTest, OffgridInverterIsNotLimited) {
  user_selected_inverter_offgrid = true;
  set_event(EVENT_CAN_INVERTER_MISSING, 0);
  run(600, 5000, 50);
  expect_limits(true);
  EXPECT_FALSE(faulted());
}

TEST_F(ZeroCurrentTest, LastingCellDeviationOpensATeslaSX) {
  datalayer.battery.info.max_cell_voltage_deviation_mV = 500;
  datalayer.battery.status.cell_max_voltage_mV = 4000;
  datalayer.battery.status.cell_min_voltage_mV = 3499;
  user_selected_battery_type = BatteryType::TeslaModel3Y;
  run(60, 5000, 0);
  EXPECT_FALSE(faulted());
  user_selected_battery_type = BatteryType::TeslaModelSX;
  run(9, 5000, 0);
  EXPECT_FALSE(faulted());
  run(1, 5000, 0);
  EXPECT_TRUE(faulted());
  datalayer.battery.status.cell_min_voltage_mV = 3990;
  run(5, 5000, 0);
  EXPECT_TRUE(faulted());  // Latched
}
