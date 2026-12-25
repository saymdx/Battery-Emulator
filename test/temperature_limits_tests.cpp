#include <gtest/gtest.h>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/battery/TEST-FAKE-BATTERY.h"
#include "../Software/src/datalayer/battery_aggregate.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/safety/safety.h"
#include "../Software/src/devboard/utils/events.h"

// How much of the user's largest current a cold or a warm battery is allowed, whatever its type
class TemperatureLimitsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    init_events();
    battery = new TestFakeBattery();
    datalayer.system.info.CPU_free_heap = 200000;
    emulator_pause_request_ON = false;
    emulator_pause_status = NORMAL;
    battery_detected = true;
    battery2_detected = battery3_detected = false;
    user_selected_inverter_offgrid = false;
    datalayer.battery_settings.max_user_set_charge_dA = 1000;
    datalayer.battery_settings.max_user_set_discharge_dA = 2000;
    datalayer.battery.status.voltage_dV = 4000;
    datalayer.battery.status.cell_max_voltage_mV = 3800;
    datalayer.battery.status.cell_min_voltage_mV = 3750;
    datalayer.battery.info.total_capacity_Wh = 40000;  // 100 Ah: 5 A at 5 to 10 °C
    at(25);
    reset_all_events();
  }
  void TearDown() override { at(25); }

  void at(float coldest, float hottest, int16_t current_dA = 0, int seconds = 1) {
    for (int i = 0; i < seconds; i++) {
      datalayer.battery.status.temperature_min_dC = (int16_t)(coldest * 10);
      datalayer.battery.status.temperature_max_dC = (int16_t)(hottest * 10);
      datalayer.battery.status.max_charge_power_W = bms_W;
      datalayer.battery.status.max_discharge_power_W = bms_W;
      datalayer.battery.status.real_soc = 5000;
      datalayer.battery.status.CAN_battery_still_alive = CAN_STILL_ALIVE;
      datalayer.aggregate.real_soc = 5000;
      datalayer.aggregate.reported_soc = 5000;
      datalayer.aggregate.current_dA = current_dA;
      update_machineryprotection(0);
      update_aggregate_limits();
    }
  }
  void at(float both) { at(both, both); }
  // In A at 400 V
  float charge() const { return datalayer.battery.status.max_charge_power_W / 400.0f; }
  float discharge() const { return datalayer.battery.status.max_discharge_power_W / 400.0f; }
  void expect(float charge_A, float discharge_A) const {
    EXPECT_NEAR(charge(), charge_A, 0.5f);
    EXPECT_NEAR(discharge(), discharge_A, 0.5f);
  }
  static bool faulted() { return datalayer.system.status.system_status == FAULT; }
  uint32_t bms_W = 400 * 500;
};

TEST_F(TemperatureLimitsTest, EveryBand) {
  at(25);
  expect(500, 500);  // Only what the battery allows
  at(12);
  expect(50, 100);
  at(7);
  expect(5, 100);
  at(4.9f);
  expect(0, 0);
  at(-20);
  expect(0, 0);
  at(25);
  at(40);
  expect(20, 500);
  at(46);
  expect(0, 160);
  at(48);
  expect(0, 80);
  at(50);
  expect(0, 0);
}

TEST_F(TemperatureLimitsTest, ComesBackALittleLater) {
  at(4.9f);
  at(6.9f);
  expect(0, 0);
  at(7.1f);
  expect(5, 100);
  at(11.9f);
  expect(5, 100);
  at(12.1f);
  expect(50, 100);
  at(15.5f);
  expect(50, 100);
  at(16.1f);
  expect(500, 500);

  at(45);
  EXPECT_EQ(charge(), 0);
  at(43.5f);
  EXPECT_EQ(charge(), 0);
  at(42);
  expect(20, 500);
  at(34.5f);
  expect(20, 500);
  at(33.9f);
  expect(500, 500);
}

TEST_F(TemperatureLimitsTest, ColdestAndHottestSensorBothCount) {
  at(8, 40);
  expect(5, 100);
  at(8, 46);
  expect(0, 100);
}

TEST_F(TemperatureLimitsTest, SmallerLimitOfTheBatteryStays) {
  bms_W = 400 * 10;
  at(12);
  expect(10, 10);
}

TEST_F(TemperatureLimitsTest, SaysSo) {
  at(12);
  EXPECT_EQ(get_event_pointer(EVENT_TEMPERATURE_LIMITS_CURRENT)->state, EVENT_STATE_ACTIVE);
  at(20);
  EXPECT_NE(get_event_pointer(EVENT_TEMPERATURE_LIMITS_CURRENT)->state, EVENT_STATE_ACTIVE);
}

TEST_F(TemperatureLimitsTest, CurrentAgainstTheBanOpens) {
  at(2, 3, -10, 600);  // An inverter in standby takes 1 A
  EXPECT_FALSE(faulted());
  at(2, 3, -50, 59);
  EXPECT_FALSE(faulted());
  at(2, 3, -50, 3);
  EXPECT_TRUE(faulted());
}

TEST_F(TemperatureLimitsTest, ChargingAColdBatteryOpens) {
  at(7, 8, 65, 600);  // It may have 5 A
  EXPECT_FALSE(faulted());
  at(7, 8, 80, 70);
  EXPECT_TRUE(faulted());
}

TEST_F(TemperatureLimitsTest, UnknownCapacityGetsNothingInTheCold) {
  datalayer.battery.info.total_capacity_Wh = 0;
  at(7);
  expect(0, 100);
}

TEST_F(TemperatureLimitsTest, BatteryWithoutTemperaturesIsLeftAlone) {
  class Silent : public TestFakeBattery {
    bool reports_temperature() override { return false; }
  };
  delete battery;
  battery = new Silent();
  at(0);
  expect(500, 500);
}
