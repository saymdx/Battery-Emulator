#include <gtest/gtest.h>

#include <vector>

#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/utils/events.h"
#include "../Software/src/inverter/BYD-CAN.h"
#include "../Software/src/inverter/DEYE-BOS-CAN.h"
#include "../Software/src/inverter/DISCHARGE-STOP.h"
#include "../Software/src/inverter/PYLON-CAN.h"

void clear_transmitted_frames();
const std::vector<CAN_frame>& get_transmitted_frames();

class DischargeStopTest : public ::testing::Test {
 protected:
  void SetUp() override {
    datalayer = DataLayer();
    init_events();
    user_selected_inverter_discharge_stop = true;
    datalayer.battery.status.voltage_dV = 3500;
    pack.voltage_dV = 3500;
    pack.min_design_voltage_dV = 3000;
    pack.max_design_voltage_dV = 4000;
    pack.max_discharge_current_dA = 500;
    pack.reported_soc = 5000;
  }
  void TearDown() override {
    user_selected_inverter_discharge_stop = false;
    datalayer = DataLayer();
  }
  uint16_t run(int seconds) {
    uint16_t dV = 0;
    for (int i = 0; i < seconds; i++) {
      dV = stop.cutoff_dV(3020, 3980);
    }
    return dV;
  }
  decltype(datalayer.aggregate)& pack = datalayer.aggregate;
  DischargeStop stop;
};

TEST_F(DischargeStopTest, NothingWhileDischargingIsAllowed) {
  EXPECT_EQ(run(100), 3020);
  EXPECT_FALSE(stop.active());
}

TEST_F(DischargeStopTest, OffUnlessSwitchedOn) {
  user_selected_inverter_discharge_stop = false;
  pack.max_discharge_current_dA = 0;
  EXPECT_EQ(run(100), 3020);
  EXPECT_FALSE(stop.active());
}

TEST_F(DischargeStopTest, NothingBeforeTheBatteryHasAVoltage) {
  datalayer.battery.status.voltage_dV = 0;
  pack.max_discharge_current_dA = 0;
  EXPECT_EQ(run(100), 3020);
}

TEST_F(DischargeStopTest, SendsThePackVoltageAndRaisesItWhenIgnored) {
  pack.max_discharge_current_dA = 0;
  EXPECT_EQ(run(2), 3020);
  EXPECT_EQ(run(1), 3500);
  EXPECT_EQ(get_event_pointer(EVENT_DISCHARGE_STOPPED)->data, 350);
  pack.voltage_dV = 3510;  // It obeyed, the voltage recovers
  EXPECT_EQ(run(100), 3500);
  pack.current_dA = -50;
  EXPECT_EQ(run(10), 3505);
  EXPECT_EQ(run(300), 3530);  // Never more than 2 V above the pack
}

TEST_F(DischargeStopTest, StaysBelowTheChargeVoltageAndAboveTheUsual) {
  pack.max_discharge_current_dA = 0;
  pack.voltage_dV = 3975;
  EXPECT_EQ(run(5), 3960);
  stop = DischargeStop();
  pack.voltage_dV = 2950;
  EXPECT_EQ(run(5), 3020);
}

TEST_F(DischargeStopTest, AnEmptyBatteryHasToBeChargedFirst) {
  pack.max_discharge_current_dA = 0;
  pack.reported_soc = 0;
  run(5);
  pack.max_discharge_current_dA = 500;
  pack.reported_soc = 150;
  run(200);
  EXPECT_TRUE(stop.active());
  pack.reported_soc = 200;
  EXPECT_EQ(run(1), 3020);
  EXPECT_FALSE(stop.active());
  EXPECT_NE(get_event_pointer(EVENT_DISCHARGE_STOPPED)->state, EVENT_STATE_ACTIVE);
}

TEST_F(DischargeStopTest, AnotherReasonEndsAfterAMinute) {
  pack.max_discharge_current_dA = 0;
  run(5);
  pack.max_discharge_current_dA = 500;
  run(59);
  EXPECT_TRUE(stop.active());
  run(1);
  EXPECT_FALSE(stop.active());
}

// The frame with the limits as the protocol sends it
template <typename Inverter>
static CAN_frame limits(uint32_t id, int updates) {
  Inverter inverter;
  inverter.setup();
  for (int i = 0; i < updates; i++) {
    inverter.update_values();
  }
  clear_transmitted_frames();
  CAN_frame ask = {.FD = false, .ext_ID = true, .DLC = 8, .ID = 0x4200, .data = {0}};
  CAN_frame hello = {.FD = false, .ext_ID = false, .DLC = 8, .ID = 0x151, .data = {1}};
  inverter.map_can_frame_to_variable(ask);
  inverter.map_can_frame_to_variable(hello);
  for (unsigned long now = 0; now <= 70000; now += 10) {
    inverter.transmit_can(now);
  }
  for (const CAN_frame& frame : get_transmitted_frames()) {
    if (frame.ID == id) {
      return frame;
    }
  }
  ADD_FAILURE() << "not sent: " << std::hex << id;
  return CAN_frame{};
}

TEST_F(DischargeStopTest, GoesOutOverEveryProtocol) {
  pack.max_discharge_current_dA = 0;
  const CAN_frame byd = limits<BydCanInverter>(0x110, 5);
  EXPECT_EQ(byd.data.u8[2] << 8 | byd.data.u8[3], 3500);
  EXPECT_EQ(byd.data.u8[4] << 8 | byd.data.u8[5], 0);
  const CAN_frame deye = limits<DeyeBOSInverter>(0x4220, 5);
  EXPECT_EQ(deye.data.u8[3] << 8 | deye.data.u8[2], 3500);
  EXPECT_EQ(deye.data.u8[7] << 8 | deye.data.u8[6], 30000);
  const CAN_frame pylon = limits<PylonInverter>(0x4220, 5);
  EXPECT_EQ(pylon.data.u8[2] << 8 | pylon.data.u8[3], 3500);

  user_selected_inverter_discharge_stop = false;
  const CAN_frame usual = limits<BydCanInverter>(0x110, 5);
  EXPECT_EQ(usual.data.u8[2] << 8 | usual.data.u8[3], 3020);
}
