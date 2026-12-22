#include <gtest/gtest.h>

#include "../../Software/src/battery/FORD-F150-LIGHTNING-BATTERY.h"
#include "../../Software/src/datalayer/datalayer.h"

#include "Arduino.h"

namespace {

CAN_frame frame(uint32_t id, std::initializer_list<uint8_t> bytes) {
  CAN_frame f = {};
  f.DLC = 8;
  f.ID = id;
  uint8_t i = 0;
  for (uint8_t b : bytes) {
    f.data.u8[i++] = b;
  }
  return f;
}

class FordF150LightningTests : public ::testing::Test {
 protected:
  void SetUp() override {
    saved = datalayer.battery;
    datalayer.battery = {};
    battery = new FordF150LightningBattery();
    battery->setup();
  }
  void TearDown() override { datalayer.battery = saved; }

  void set_cells(int count) {
    for (int i = 0; i < count; i++) {
      datalayer.battery.status.cell_voltages_mV[i] = 3700;
    }
  }
  void update(int times) {
    for (int i = 0; i < times; i++) {
      battery->update_values();
    }
  }

  decltype(datalayer.battery) saved;
  FordF150LightningBattery* battery;
};

}  // namespace

TEST_F(FordF150LightningTests, ExtendedRange) {
  set_cells(96);
  update(10);
  EXPECT_EQ(datalayer.battery.info.total_capacity_Wh, 143000u);
  EXPECT_EQ(datalayer.battery.info.max_design_voltage_dV, 4032);
  EXPECT_EQ(datalayer.battery.info.min_design_voltage_dV, 2880);
}

TEST_F(FordF150LightningTests, StandardRange) {
  set_cells(90);
  update(10);
  EXPECT_EQ(datalayer.battery.info.total_capacity_Wh, 107600u);
  EXPECT_EQ(datalayer.battery.info.max_design_voltage_dV, 3780);
  EXPECT_EQ(datalayer.battery.info.min_design_voltage_dV, 2700);
}

TEST_F(FordF150LightningTests, PartialCellReadoutDoesNotLowerTheLimits) {
  set_cells(90);
  update(2);
  EXPECT_EQ(datalayer.battery.info.max_design_voltage_dV, 4032);
  set_cells(96);
  update(10);
  EXPECT_EQ(datalayer.battery.info.total_capacity_Wh, 143000u);
}

TEST_F(FordF150LightningTests, CurrentSocAndTemperature) {
  // +20.0 A discharge = raw 200, with the unrelated top bits set
  battery->handle_incoming_can_frame(frame(0x07B, {0xE0, 0x64, 0x00, 0, 0, 0, 0, 0}));
  // 80.00 % = 8000 = 0x1F40, with the unrelated top bits set
  battery->handle_incoming_can_frame(frame(0x24C, {0, 0, 0, 0xDF, 0x40, 0, 0, 0}));
  battery->handle_incoming_can_frame(frame(0x444, {0, 40 + 12, 40 + 17, 0, 0, 0, 0, 0}));
  update(1);
  EXPECT_EQ(datalayer.battery.status.current_dA, -200);
  EXPECT_EQ(datalayer.battery.status.real_soc, 8000);
  EXPECT_EQ(datalayer.battery.status.temperature_min_dC, 120);
  EXPECT_EQ(datalayer.battery.status.temperature_max_dC, 170);

  // Charging at 20.0 A = raw -200 = 0x3F38
  battery->handle_incoming_can_frame(frame(0x07B, {0x1F, 0x9C, 0x00, 0, 0, 0, 0, 0}));
  // The Mach-E temperature frame must not overwrite them
  battery->handle_incoming_can_frame(frame(0x4A3, {0xA8, 0xC0, 200, 200, 200, 200, 200, 200}));
  update(1);
  EXPECT_EQ(datalayer.battery.status.current_dA, 200);
  EXPECT_EQ(datalayer.battery.status.temperature_max_dC, 170);
  EXPECT_EQ(datalayer.battery.status.cell_voltages_mV[95], 3700);
}
