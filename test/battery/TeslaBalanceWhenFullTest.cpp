#include <gtest/gtest.h>

#include <Arduino.h>
#include <vector>

#include "../../Software/src/battery/BATTERIES.h"
#include "../../Software/src/battery/TESLA-BATTERY.h"
#include "../../Software/src/datalayer/datalayer.h"

void clear_transmitted_frames();
const std::vector<CAN_frame>& get_transmitted_frames();

class TeslaBalanceWhenFullTest : public ::testing::Test {
 protected:
  void SetUp() override {
    saved_type = user_selected_battery_type;
    user_selected_battery_type = BatteryType::TeslaModel3Y;
    user_selected_tesla_balance_when_full = true;
    datalayer = DataLayer();
    datalayer_extended.tesla = DATALAYER_INFO_TESLA{};
    datalayer.system.status.inverter_allows_contactor_closing = true;
    datalayer.system.status.system_status = ACTIVE;
    datalayer.battery.status.override_charge_power_W = 5000;
    pack = new TeslaBattery();
    pack->setup();
    set_millis64(now);
    balancing(1);
    // Mux 1: the highest and the lowest cell, 4.10 V. No current is allowed before
    pack->handle_incoming_can_frame(
        {.FD = false, .ext_ID = false, .DLC = 8, .ID = 0x332, .data = {0x09, 0x20, 0x02, 0x08}});
  }
  void TearDown() override {
    delete pack;
    user_selected_battery_type = saved_type;
    user_selected_tesla_balance_when_full = false;
    datalayer = DataLayer();
  }
  // 0x132: volts and amps, 0x292: SOC, 0x372: what the BMS does
  void amps(int A) {
    const int16_t raw = (int16_t)(-A * 10);
    CAN_frame frame = {.FD = false, .ext_ID = false, .DLC = 8, .ID = 0x132, .data = {0x90, 0x9C, 0, 0}};
    frame.data.u8[2] = raw & 0xFF;
    frame.data.u8[3] = raw >> 8 & 0xFF;
    pack->handle_incoming_can_frame(frame);
  }
  void balancing(uint8_t state) {
    CAN_frame frame = {.FD = false, .ext_ID = false, .DLC = 8, .ID = 0x372, .data = {3, state}};
    pack->handle_incoming_can_frame(frame);
  }
  void run(int seconds, uint16_t soc_x10) {
    for (int i = 0; i < seconds; i++) {
      set_millis64(now += 1000);
      CAN_frame soc = {.FD = false, .ext_ID = false, .DLC = 8, .ID = 0x292, .data = {}};
      soc.data.u8[1] = soc_x10 << 2 & 0xFC;
      soc.data.u8[2] = soc_x10 >> 6 & 0x0F;
      pack->handle_incoming_can_frame(soc);
      pack->update_values();
      datalayer.battery.status.reported_soc = datalayer.battery.status.real_soc;
    }
  }
  TeslaBalance phase() { return datalayer_extended.tesla.balance_when_full; }
  uint64_t now = 1000000;
  TeslaBattery* pack = nullptr;
  BatteryType saved_type;
};

TEST_F(TeslaBalanceWhenFullTest, FullAndAtRestForThreeMinutes) {
  amps(5);
  run(300, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Waiting);
  EXPECT_GT(datalayer.battery.status.max_charge_power_W, 0u);
  amps(0);
  run(170, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Waiting);
  run(15, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Active);
  EXPECT_EQ(datalayer.battery.status.max_charge_power_W, 0u);

  clear_transmitted_frames();
  for (unsigned long t = 1; t < 2000; t += 10) {
    pack->transmit_can(t);
  }
  int sent = 0;
  for (const CAN_frame& frame : get_transmitted_frames()) {
    if (frame.ID == 0x221) {
      sent++;
      EXPECT_EQ(frame.data.u8[0] >> 5 & 3, 1);  // Conditioning
    }
  }
  EXPECT_GT(sent, 5);
}

TEST_F(TeslaBalanceWhenFullTest, ALoadEndsItAtOnce) {
  run(200, 1000);
  ASSERT_EQ(phase(), TeslaBalance::Active);
  amps(-3);
  run(1, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Waiting);
  EXPECT_GT(datalayer.battery.status.max_charge_power_W, 0u);
  run(1, 975);
  EXPECT_EQ(phase(), TeslaBalance::Off);
}

TEST_F(TeslaBalanceWhenFullTest, DoneWhenTheBmsStopsAndOnceOnly) {
  run(3 * 3600, 1000);
  ASSERT_EQ(phase(), TeslaBalance::Active);
  balancing(0);
  run(29 * 60, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Active);
  run(70, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Done);
  run(3600, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Done);
  EXPECT_GT(datalayer.battery.status.max_charge_power_W, 0u);
}

TEST_F(TeslaBalanceWhenFullTest, NotWhenOffOrStoppedOrAnotherPack) {
  user_selected_tesla_balance_when_full = false;
  run(400, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Off);
  user_selected_tesla_balance_when_full = true;
  run(200, 1000);
  ASSERT_EQ(phase(), TeslaBalance::Active);
  datalayer.system.info.equipment_stop_active = true;
  run(1, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Off);
  datalayer.system.info.equipment_stop_active = false;
  user_selected_battery_type = BatteryType::TeslaModelSX;
  run(400, 1000);
  EXPECT_EQ(phase(), TeslaBalance::Off);
}
