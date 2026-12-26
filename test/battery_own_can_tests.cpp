#include <gtest/gtest.h>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/communication/can/comm_can.h"
#include "../Software/src/devboard/utils/events.h"
#include "../Software/src/inverter/INVERTERS.h"

/* The Volvo and the BYD can't share a CAN bus with an inverter: battery_fits_inverter(), and what setup_inverter()
   does when the settings say so nevertheless. */

static constexpr InverterProtocolType WIRED[] = {InverterProtocolType::BydCan, InverterProtocolType::Pylon,
                                                 InverterProtocolType::DeyeBOS, InverterProtocolType::FelicityTRex};
static constexpr BatteryType OWN[] = {BatteryType::VolvoSpa, BatteryType::BydAtto3};
static constexpr BatteryType SHARING[] = {BatteryType::TeslaModel3Y, BatteryType::TeslaModelSX, BatteryType::FordMachE,
                                          BatteryType::FordF150Lightning};

TEST(BatteryOwnCanTest, OneCanOnlyWithTheRadio) {
  for (BatteryType type : OWN) {
    for (InverterProtocolType wired : WIRED) {
      EXPECT_FALSE(battery_fits_inverter(type, wired, true, true));
      EXPECT_FALSE(battery_fits_inverter(type, wired, false, true));
    }
    EXPECT_TRUE(battery_fits_inverter(type, InverterProtocolType::RadioLink, true, true));
    EXPECT_TRUE(battery_fits_inverter(type, InverterProtocolType::None, true, true));
  }
}

TEST(BatteryOwnCanTest, TwoCansNeedDifferentPorts) {
  for (BatteryType type : OWN) {
    for (InverterProtocolType wired : WIRED) {
      EXPECT_FALSE(battery_fits_inverter(type, wired, true, false));
      EXPECT_TRUE(battery_fits_inverter(type, wired, false, false));
    }
    EXPECT_TRUE(battery_fits_inverter(type, InverterProtocolType::RadioLink, true, false));
    EXPECT_TRUE(battery_fits_inverter(type, InverterProtocolType::BydModbus, true, false));  // Not on CAN
  }
}

TEST(BatteryOwnCanTest, TheOthersShare) {
  for (BatteryType type : SHARING) {
    for (InverterProtocolType wired : WIRED) {
      EXPECT_TRUE(battery_fits_inverter(type, wired, true, true));
      EXPECT_TRUE(battery_fits_inverter(type, wired, true, false));
    }
  }
}

class OwnCanStartTest : public testing::Test {
 protected:
  void SetUp() override {
    was_inverter = inverter;
    was_battery_type = user_selected_battery_type;
    was_inverter_type = user_selected_inverter_protocol;
    inverter = nullptr;
    init_events();
  }
  void TearDown() override {
    inverter = was_inverter;
    user_selected_battery_type = was_battery_type;
    user_selected_inverter_protocol = was_inverter_type;
    init_events();
  }
  InverterProtocol* was_inverter;
  BatteryType was_battery_type;
  InverterProtocolType was_inverter_type;
};

TEST_F(OwnCanStartTest, SettingsThatClashStartNoInverterAndAreAFault) {
  user_selected_battery_type = BatteryType::VolvoSpa;
  user_selected_inverter_protocol = InverterProtocolType::Pylon;
  EXPECT_FALSE(setup_inverter());
  EXPECT_EQ(inverter, nullptr);
  EXPECT_EQ(get_event_pointer(EVENT_BATTERY_NEEDS_OWN_CAN)->state, EVENT_STATE_ACTIVE);
  EXPECT_EQ(get_event_level(EVENT_BATTERY_NEEDS_OWN_CAN), EVENT_LEVEL_ERROR);
}

TEST_F(OwnCanStartTest, NoInverterIsNoClash) {
  user_selected_battery_type = BatteryType::BydAtto3;
  user_selected_inverter_protocol = InverterProtocolType::None;
  EXPECT_TRUE(setup_inverter());
  EXPECT_NE(get_event_pointer(EVENT_BATTERY_NEEDS_OWN_CAN)->state, EVENT_STATE_ACTIVE);
}
