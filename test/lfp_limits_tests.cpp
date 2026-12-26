#include <gtest/gtest.h>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/battery/TEST-FAKE-BATTERY.h"
#include "../Software/src/datalayer/battery_aggregate.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/safety/auto_restart.h"
#include "../Software/src/devboard/safety/lfp_limits.h"
#include "../Software/src/devboard/safety/safety.h"
#include "../Software/src/devboard/utils/events.h"

static LfpInput cells(uint16_t min_mV, uint16_t max_mV, uint16_t soc = 6000, int16_t current_dA = 100) {
  LfpInput in;
  in.min_mV = min_mV;
  in.max_mV = max_mV;
  in.soc_pptt = soc;
  in.current_dA = current_dA;
  return in;
}

static void run(LfpLimits& limits, const LfpInput& in, int seconds = 1) {
  for (int i = 0; i < seconds; i++) {
    limits.update(in);
  }
}

TEST(LfpLimitsTest, HighestCellLowersTheCharge) {
  LfpLimits limits;
  run(limits, cells(3440, 3450));
  EXPECT_EQ(limits.charge(), 100);
  EXPECT_EQ(limits.reason(), LfpReason::None);
  run(limits, cells(3465, 3475));
  EXPECT_EQ(limits.charge(), 50);
  EXPECT_EQ(limits.reason(), LfpReason::CellHigh);
  run(limits, cells(3490, 3500));
  EXPECT_EQ(limits.charge(), 0);
  run(limits, cells(3600, 3640));
  EXPECT_EQ(limits.charge(), 0);
  EXPECT_EQ(limits.discharge(), 100);
}

TEST(LfpLimitsTest, ChargeComesBackSlowly) {
  LfpLimits limits;
  run(limits, cells(3500, 3510));
  run(limits, cells(3330, 3340), 10);
  EXPECT_EQ(limits.charge(), 10);
  run(limits, cells(3330, 3340), 90);
  EXPECT_EQ(limits.charge(), 100);
}

TEST(LfpLimitsTest, UnevenNearTheTopWhileCharging) {
  LfpLimits limits;
  run(limits, cells(3355, 3410), 29);
  EXPECT_EQ(limits.charge(), 100);
  run(limits, cells(3355, 3410));
  EXPECT_EQ(limits.charge(), 0);
  EXPECT_EQ(limits.reason(), LfpReason::Uneven);
  run(limits, cells(3375, 3410), 60);  // 35 mV
  EXPECT_EQ(limits.charge(), 0);
  run(limits, cells(3385, 3410), 5);
  EXPECT_EQ(limits.charge(), 5);
}

TEST(LfpLimitsTest, UnevenDoesNotCountLowerDownOrWithoutCharge) {
  LfpLimits limits;
  run(limits, cells(3300, 3390), 600);
  EXPECT_EQ(limits.charge(), 100);
  run(limits, cells(3340, 3420, 9000, -100), 600);
  EXPECT_EQ(limits.charge(), 100);
}

TEST(LfpLimitsTest, FarApartInTheUpperHalf) {
  LfpLimits limits;
  run(limits, cells(3140, 3350, 6000), 4);
  EXPECT_EQ(limits.charge(), 100);
  run(limits, cells(3140, 3350, 6000));
  EXPECT_EQ(limits.charge(), 20);
  EXPECT_EQ(limits.discharge(), 100);
  run(limits, cells(3140, 3350, 6000), 5 * 60);
  EXPECT_EQ(limits.charge(), 0);
  EXPECT_EQ(limits.reason(), LfpReason::Imbalance);
}

TEST(LfpLimitsTest, FarApartInTheLowerHalf) {
  LfpLimits limits;
  run(limits, cells(3000, 3210, 3000, -100), 4);
  EXPECT_EQ(limits.discharge(), 100);
  run(limits, cells(3000, 3210, 3000, -100));
  EXPECT_EQ(limits.discharge(), 0);
  EXPECT_TRUE(limits.no_discharge());
  EXPECT_EQ(limits.charge(), 100);
  run(limits, cells(3050, 3210, 3000, 0), 60);  // 160 mV
  EXPECT_EQ(limits.discharge(), 0);
  run(limits, cells(3070, 3210, 3000, 0), 20);
  EXPECT_FALSE(limits.no_discharge());
  EXPECT_EQ(limits.discharge(), 20);
}

TEST(LfpLimitsTest, TemperaturesFarApart) {
  LfpLimits limits;
  LfpInput in = cells(3300, 3310);
  in.spread_dC = 50;
  run(limits, in);
  EXPECT_EQ(limits.charge(), 100);
  in.spread_dC = 51;
  run(limits, in);
  EXPECT_EQ(limits.charge(), 20);
  in.spread_dC = 41;
  run(limits, in, 10);
  EXPECT_EQ(limits.charge(), 20);
  in.spread_dC = 40;
  run(limits, in, 10);
  EXPECT_EQ(limits.charge(), 30);
}

TEST(LfpLimitsTest, NearlyEmpty) {
  LfpLimits limits;
  run(limits, cells(3200, 3210, 1000));
  EXPECT_EQ(limits.discharge(), 100);
  run(limits, cells(3200, 3210, 750));
  EXPECT_EQ(limits.discharge(), 50);
  run(limits, cells(3200, 3210, 500));
  EXPECT_EQ(limits.discharge(), 0);
  EXPECT_FALSE(limits.no_discharge());  // An inverter in standby may live on it
  EXPECT_EQ(limits.charge(), 100);
  EXPECT_EQ(limits.reason(), LfpReason::NearlyEmpty);
}

TEST(LfpLimitsTest, UnknownCellsLimitNothing) {
  LfpLimits limits;
  run(limits, cells(0, 0), 10);
  run(limits, cells(0, 3500), 10);
  EXPECT_EQ(limits.charge(), 100);
  EXPECT_EQ(limits.discharge(), 100);
}

// The same through the safety layer
class LfpPackTest : public ::testing::Test {
 protected:
  void SetUp() override {
    init_events();
    battery = new TestFakeBattery();
    battery2 = battery3 = nullptr;
    saved_type = user_selected_battery_type;
    user_selected_battery_type = BatteryType::TeslaModel3Y;
    datalayer.system.info.CPU_free_heap = 200000;
    emulator_pause_request_ON = false;
    emulator_pause_status = NORMAL;
    battery_detected = true;
    battery2_detected = battery3_detected = false;
    user_selected_inverter_offgrid = false;
    user_selected_wait_for_charge = false;
    auto& pack = datalayer.battery;
    saved_info = pack.info;
    pack.info.chemistry = battery_chemistry_enum::LFP;
    pack.info.max_cell_voltage_mV = 3650;
    pack.info.min_cell_voltage_mV = 2950;
    pack.info.max_cell_voltage_deviation_mV = 400;
    pack.info.max_design_voltage_dV = 4100;
    pack.info.min_design_voltage_dV = 2968;
    pack.info.total_capacity_Wh = 40000;  // 100 Ah: 2 A is the smallest
    pack.status.voltage_dV = 4000;
    datalayer.battery_settings.max_user_set_charge_dA = 300;
    datalayer.battery_settings.max_user_set_discharge_dA = 300;
    datalayer.battery_settings.user_requests_balancing = false;
    pack.info.chemistry = battery_chemistry_enum::NCA;  // Forgets what other tests left
    at(3300, 3310, 60);
    pack.info.chemistry = battery_chemistry_enum::LFP;
    at(3300, 3310, 60);
    reset_all_events();
  }
  void TearDown() override {
    datalayer.battery_settings.user_requests_balancing = false;
    datalayer.battery.info.chemistry = battery_chemistry_enum::NCA;
    at(3300, 3310, 60);
    datalayer.battery.info = saved_info;
    datalayer.battery.status.cell_max_voltage_mV = datalayer.battery.status.cell_min_voltage_mV = 3700;
    datalayer.battery.status.current_dA = 0;
    user_selected_battery_type = saved_type;
    reset_all_events();
  }

  void at(uint16_t min_mV, uint16_t max_mV, float soc, int16_t current_dA = 0, int seconds = 1) {
    for (int i = 0; i < seconds; i++) {
      auto& status = datalayer.battery.status;
      status.cell_min_voltage_mV = min_mV;
      status.cell_max_voltage_mV = max_mV;
      status.temperature_min_dC = 200;
      status.temperature_max_dC = 200 + spread_dC;
      status.max_charge_power_W = status.max_discharge_power_W = 400 * 25;
      status.real_soc = (uint16_t)(soc * 100);
      status.current_dA = current_dA;
      status.CAN_battery_still_alive = CAN_STILL_ALIVE;
      datalayer.aggregate.real_soc = datalayer.aggregate.reported_soc = status.real_soc;
      datalayer.aggregate.current_dA = current_dA;
      update_machineryprotection(0);
    }
  }
  float charge() const { return datalayer.battery.status.max_charge_power_W / 400.0f; }
  float discharge() const { return datalayer.battery.status.max_discharge_power_W / 400.0f; }
  static bool active(EVENTS_ENUM_TYPE event) { return get_event_pointer(event)->state == EVENT_STATE_ACTIVE; }
  static bool faulted() { return datalayer.system.status.system_status == FAULT; }

  BatteryType saved_type = BatteryType::None;
  decltype(datalayer.battery.info) saved_info;
  int16_t spread_dC = 0;
};

TEST_F(LfpPackTest, SmallerLimitCountsAndTheChargeGoesOn) {
  at(3300, 3310, 60);
  EXPECT_NEAR(charge(), 25, 0.1f);  // What the battery allows
  EXPECT_FALSE(active(EVENT_LFP_LIMITS_CURRENT));
  at(3450, 3455, 95);  // 90 % of 30 A
  EXPECT_NEAR(charge(), 25, 0.1f);
  at(3470, 3475, 96);
  EXPECT_NEAR(charge(), 15, 0.1f);
  EXPECT_TRUE(active(EVENT_LFP_LIMITS_CURRENT));
  EXPECT_EQ(get_event_pointer(EVENT_LFP_LIMITS_CURRENT)->data, 1);
  EXPECT_TRUE(lfp_limits_charge());
  EXPECT_EQ(charge_W_before_lfp_limits, 400u * 25);
  at(3550, 3560, 99);
  EXPECT_NEAR(charge(), 2, 0.1f);
  at(3640, 3650, 99);
  EXPECT_EQ(charge(), 0);  // As before
}

TEST_F(LfpPackTest, OtherChemistryIsLeftAlone) {
  datalayer.battery.info.chemistry = battery_chemistry_enum::NCA;
  at(3500, 3510, 8);
  EXPECT_NEAR(charge(), 25, 0.1f);
  EXPECT_NEAR(discharge(), 25, 0.1f);
}

TEST_F(LfpPackTest, JkBalancersHaveTheirOwnRules) {
  user_selected_battery_type = BatteryType::JkBalancers;
  at(3500, 3510, 8);
  EXPECT_NEAR(charge(), 25, 0.1f);
  EXPECT_NEAR(discharge(), 25, 0.1f);
}

TEST_F(LfpPackTest, NotWhileTeslaBalancesOnRequest) {
  datalayer.battery_settings.user_requests_balancing = true;
  at(3500, 3510, 99);
  EXPECT_NEAR(charge(), 25, 0.1f);
}

TEST_F(LfpPackTest, NearlyEmptyFeedsAnInverterInStandby) {
  at(3200, 3210, 7.5f);
  EXPECT_NEAR(discharge(), 15, 0.1f);
  at(3150, 3160, 2.5f, -8, 300);
  EXPECT_EQ(discharge(), 0);
  EXPECT_FALSE(faulted());
}

TEST_F(LfpPackTest, DischargeWithCellsFarApartOpens) {
  at(3000, 3250, 30, -8, 300);  // Standby
  EXPECT_EQ(discharge(), 0);
  EXPECT_TRUE(zero_discharge_needed());
  EXPECT_FALSE(faulted());
  at(3000, 3250, 30, -60, 65);
  EXPECT_TRUE(faulted());
}

TEST_F(LfpPackTest, TemperaturesFarApart) {
  spread_dC = 60;
  at(3300, 3310, 60);
  EXPECT_NEAR(charge(), 6, 0.1f);
}
