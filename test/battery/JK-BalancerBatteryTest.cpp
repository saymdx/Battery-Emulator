#include <gtest/gtest.h>

#include <Arduino.h>

#include "../../Software/src/battery/BATTERIES.h"
#include "../../Software/src/battery/JK-BALANCER-BATTERY.h"
#include "../../Software/src/communication/contactorcontrol/comm_contactorcontrol.h"
#include "../../Software/src/datalayer/datalayer.h"
#include "../../Software/src/devboard/utils/events.h"
#include "../../Software/src/inverter/INVERTERS.h"
#include "../../Software/src/shunt/Shunt.h"

enum SeqState { DISCONNECTED, START_PRECHARGE, PRECHARGE, POSITIVE, PRECHARGE_OFF, COMPLETED, SHUTDOWN_REQUESTED };
extern SeqState contactorStatus;

// Two groups of 16 and 14 cells
class JkBalancerBatteryTest : public ::testing::Test {
 protected:
  void SetUp() override {
    datalayer = DataLayer();
    init_events();
    inverter = nullptr;  // One left by another test would decide about the contactors
    set_millis64(1000000);
    now = 1000000;
    for (int i = 0; i < JK_BALANCERS; i++) {
      jk_balancers.places[i] = JkPlace{};
      jk_balancers.readings[i] = JkReading{};
    }
    jk_balancers.wanted = JkWanted{};
    user_selected_jk_can = false;
    user_selected_jk_trust_meter = false;
    user_selected_jk_discharger_A = 1;
    user_selected_battery_chemistry = battery_chemistry_enum::LFP;
    user_selected_battery_type = BatteryType::JkBalancers;
    user_selected_inverter_offgrid = true;
    user_selected_shunt_type = ShuntType::Cab500;
    datalayer.shunt.available = true;
    datalayer.shunt.replaces_battery_current = true;
    datalayer.battery_settings.max_user_set_charge_dA = 500;
    datalayer.battery_settings.max_user_set_discharge_dA = 1000;
    BatteryEmulatorSettingsStore settings(true);
    jk_load_settings(settings);
    jk = new JkBalancerBattery();
    battery = jk;
    jk->setup();
    place(0, 16);
    place(1, 14);
  }
  void TearDown() override {
    user_selected_battery_type = BatteryType::None;
    user_selected_shunt_type = ShuntType::None;
    user_selected_inverter_offgrid = false;
    contactor_control_enabled = false;
    contactorStatus = DISCONNECTED;
  }
  void place(int i, uint8_t cells) {
    jk_balancers.places[i].used = 1;
    jk_balancers.places[i].cells = cells;
    talks[i] = cells;
  }
  void second(int seconds = 1) {
    for (int s = 0; s < seconds; s++) {
      now += 1000;
      set_millis64(now);
      for (int i = 0; i < JK_BALANCERS; i++) {
        if (talks[i]) {
          JkReading& r = jk_balancers.readings[i];
          r.connected = true;
          r.heard_ms = now;
          r.seen = (1UL << talks[i]) - 1;
          for (int c = 0; c < talks[i]; c++) {
            r.mV[c] = mV - lower[i];
          }
          r.has_temperature = true;
          r.temperature_dC = 200 + i * 10;
        }
      }
      jk->update_values();
    }
  }
  uint64_t now = 0;
  uint16_t mV = 3300;
  uint16_t lower[JK_BALANCERS] = {};
  int talks[JK_BALANCERS] = {};
  JkBalancerBattery* jk = nullptr;
};

TEST_F(JkBalancerBatteryTest, NothingBeforeAllAreThere) {
  talks[1] = 0;
  second(5);
  EXPECT_TRUE(jk->contactors_must_open());
  EXPECT_EQ(datalayer.battery.status.max_charge_power_W, 0u);
  talks[1] = 13;  // One cell too few
  second(5);
  EXPECT_TRUE(jk->contactors_must_open());
  talks[1] = 14;
  second(5);
  EXPECT_FALSE(jk->contactors_must_open());
}

TEST_F(JkBalancerBatteryTest, GroupsAddUp) {
  second(120);
  EXPECT_EQ(datalayer.battery.info.number_of_cells, 30);
  EXPECT_EQ(datalayer.battery.status.voltage_dV, 990);
  EXPECT_EQ(datalayer.battery.status.cell_voltages_mV[29], 3300);
  EXPECT_EQ(datalayer.battery.status.temperature_min_dC, 200);
  EXPECT_EQ(datalayer.battery.status.temperature_max_dC, 210);
  EXPECT_NEAR(datalayer.battery.status.max_charge_power_W, 50 * 99, 60);
  EXPECT_NEAR(datalayer.battery.status.max_discharge_power_W, 100 * 99, 120);
  EXPECT_EQ(datalayer.battery.info.chemistry, battery_chemistry_enum::LFP);
}

TEST_F(JkBalancerBatteryTest, SilentBalancerStopsThenOpensThenComesBack) {
  second(120);
  talks[1] = 0;
  second(12);
  EXPECT_EQ(datalayer.battery.status.max_charge_power_W, 0u);
  EXPECT_EQ(datalayer.battery.status.max_discharge_power_W, 0u);
  EXPECT_FALSE(jk->contactors_must_open());
  EXPECT_EQ(get_event_pointer(EVENT_JK_BALANCER_SILENT)->data, 2);
  second(60);
  EXPECT_TRUE(jk->contactors_must_open());
  talks[1] = 14;
  second(3);
  EXPECT_FALSE(jk->contactors_must_open());
  EXPECT_NE(get_event_pointer(EVENT_JK_BALANCER_SILENT)->state, EVENT_STATE_ACTIVE);
}

TEST_F(JkBalancerBatteryTest, SilentSensorStopsThenOpens) {
  second(120);
  datalayer.shunt.available = false;
  second(12);
  EXPECT_EQ(datalayer.battery.status.max_discharge_power_W, 0u);
  second(60);
  EXPECT_TRUE(jk->contactors_must_open());
}

TEST_F(JkBalancerBatteryTest, OvervoltageOpensAtOnceAndStaysOpen) {
  second(120);
  mV = 3705;
  second(1);
  EXPECT_TRUE(jk->contactors_must_open());
  mV = 3300;
  second(100);
  EXPECT_TRUE(jk->contactors_must_open());
  jk->user_clears_trip();
  second(2);
  EXPECT_FALSE(jk->contactors_must_open());
}

TEST_F(JkBalancerBatteryTest, MissingTemperatureSensorIsOnlyAWarning) {
  second(120);
  for (int s = 0; s < 3; s++) {
    second(1);
    jk_balancers.readings[0].has_temperature = false;
    jk_balancers.readings[0].temperature_dC = 0;
    jk->update_values();
  }
  EXPECT_EQ(get_event_pointer(EVENT_JK_NO_TEMPERATURE)->state, EVENT_STATE_ACTIVE);
  EXPECT_EQ(datalayer.battery.status.temperature_min_dC, 210);
  EXPECT_FALSE(jk->contactors_must_open());
}

TEST_F(JkBalancerBatteryTest, ContactorsFollowTheBattery) {
  contactor_control_enabled = true;
  contactorStatus = COMPLETED;
  battery_detected = false;  // Not to go on to the precharge, whatever ran before
  datalayer.system.status.system_status = ACTIVE;
  datalayer.system.status.inverter_allows_contactor_closing = true;
  second(120);
  handle_contactors();
  EXPECT_EQ(contactorStatus, COMPLETED);
  mV = 3705;
  second(1);
  for (int i = 0; i < 300; i++) {  // The relays are off at once, and it waits before the precharge
    now += 10;
    set_millis64(now);
    handle_contactors();
    EXPECT_EQ(contactorStatus, START_PRECHARGE);
    EXPECT_EQ(datalayer.system.status.contactors_engaged, 0);
  }
}

TEST_F(JkBalancerBatteryTest, MultimeterMakesTheBalancersAgree) {
  second(10);
  EXPECT_NE(jk->user_measured(0, 52.9f), nullptr);  // Not started
  jk->user_calibrates(true);
  second(1);
  EXPECT_FALSE(jk_balancers.wanted.balancing_on);
  for (int i = 0; i < 2; i++) {
    jk_balancers.readings[i].has_settings = true;
    jk_balancers.readings[i].balancing_on = false;
  }
  EXPECT_NE(jk->user_measured(0, 60), nullptr);             // Another group
  EXPECT_EQ(jk->user_measured(0, 52.8f * 1.01f), nullptr);  // The meter shows 1 % more...
  second(1);
  EXPECT_EQ(datalayer.battery.status.cell_voltages_mV[0], 3300);
  EXPECT_EQ(jk->user_measured(1, 46.2f * 1.012f), nullptr);  // ...and this balancer 0.2 % less than the first
  second(1);
  EXPECT_EQ(datalayer.battery.status.cell_voltages_mV[0], 3300);
  EXPECT_NEAR(datalayer.battery.status.cell_voltages_mV[16], 3307, 1);
  user_selected_jk_trust_meter = true;
  second(1);
  EXPECT_NEAR(datalayer.battery.status.cell_voltages_mV[0], 3333, 1);
  jk->user_forgets_measurements();
  second(1);
  EXPECT_EQ(datalayer.battery.status.cell_voltages_mV[16], 3300);
  datalayer.shunt.measured_amperage_mA = 5000;
  second(1);
  EXPECT_NE(jk->user_measured(0, 52.8f), nullptr);  // With a current
}

TEST_F(JkBalancerBatteryTest, ReadsOverCan) {
  user_selected_jk_can = true;
  jk_balancers.places[1].used = 0;
  jk_balancers.places[0].cells = 5;
  talks[0] = talks[1] = 0;
  auto send = [this](std::initializer_list<uint8_t> bytes) {
    CAN_frame frame = {.FD = false, .ext_ID = false, .DLC = 8, .ID = 1, .data = {0}};
    std::copy(bytes.begin(), bytes.end(), frame.data.u8);
    jk->receive_can_frame(&frame);
  };
  for (int s = 0; s < 20; s++) {
    second(1);
    send({1, 0x00, 21, 0x06, 0x72, 0, 0, 5});
    send({2, 0, 0, 0, 3, 0, 0x01, 0x2C});
    send({3, 0, 0, 0x07, 0xD0, 1, 5, 0});
    send({4, 0, 0x0C, 0xE4, 0x0C, 0xE5, 0x0C, 0xE6});
    send({4, 3, 0x0C, 0xE7, 0x0C, 0xE8, 0, 0});
  }
  jk->update_values();
  EXPECT_FALSE(jk->contactors_must_open());
  EXPECT_EQ(datalayer.battery.info.number_of_cells, 5);
  EXPECT_EQ(datalayer.battery.status.cell_voltages_mV[4], 3304);
  EXPECT_EQ(datalayer.battery.status.temperature_max_dC, 210);
  EXPECT_EQ(jk_balancers.readings[0].max_mA, 2000);
}

TEST_F(JkBalancerBatteryTest, StatusForThePage) {
  second(120);
  strcpy(jk_balancers.readings[0].name, "a\"\\\xD0");
  const String json = jk->status_json();
  EXPECT_NE(strstr(json.c_str(), "\"name\":\"a\\\"\\\\?\""), nullptr) << json.c_str();
  EXPECT_NE(strstr(json.c_str(), "\"open\":0"), nullptr) << json.c_str();
}

TEST_F(JkBalancerBatteryTest, GroupsForTheCellPage) {
  second(5);
  talks[1] = 0;
  second(12);
  EXPECT_STREQ(jk->cell_groups_json().c_str(), "[[\"JK-01\",16,1,20.0],[\"JK-02\",14,0,null]]");
}

TEST_F(JkBalancerBatteryTest, ReplacedBalancerKeepsTheNumberAndTheCells) {
  for (int i = 0; i < 7; i++) {
    place(i, 10 + i);
    jk_balancers.places[i].address[0] = 50 + i;
    jk_balancers.places[i].ratio = 1.001f;
  }
  jk_balancers.found_count = 2;
  jk_balancers.found[0] = JkFound{{99}, 0, true, -50, "JK_B2A24S20P"};
  jk_balancers.found[1] = JkFound{{55}, 0, true, -50, "JK-06"};
  EXPECT_FALSE(jk_replace_balancer(2, 1));  // Has a place already
  EXPECT_FALSE(jk_replace_balancer(8, 0));
  EXPECT_TRUE(jk_replace_balancer(2, 0));
  EXPECT_EQ(jk_balancers.places[2].address[0], 99);
  EXPECT_EQ(jk_balancers.places[2].cells, 12);
  EXPECT_EQ(jk_balancers.places[2].ratio, 0);
  EXPECT_EQ(jk_balancers.places[7].used, 0);
  EXPECT_EQ(jk_balancers.places[3].address[0], 53);

  // Removed first, then the new one is added: the free number again
  jk_remove_balancer(2);
  EXPECT_TRUE(jk_add_balancer(0));
  EXPECT_EQ(jk_balancers.places[2].address[0], 99);
}

TEST_F(JkBalancerBatteryTest, BalancersChangeNumbers) {
  jk_balancers.places[0].address[0] = 50;
  jk_balancers.places[1].address[0] = 51;
  second(5);
  EXPECT_TRUE(jk_move_balancer(0, 1));
  EXPECT_EQ(jk_balancers.places[0].address[0], 51);
  EXPECT_EQ(jk_balancers.places[0].cells, 14);
  EXPECT_EQ(jk_balancers.places[1].address[0], 50);
  EXPECT_EQ(jk_balancers.readings[0].heard_ms, 0u);
  EXPECT_TRUE(jk_move_balancer(0, 4));
  EXPECT_EQ(jk_balancers.places[0].used, 0);
  EXPECT_EQ(jk_balancers.places[4].address[0], 51);
  EXPECT_FALSE(jk_move_balancer(0, 1));  // Nothing there
  EXPECT_FALSE(jk_move_balancer(1, 8));
}

TEST_F(JkBalancerBatteryTest, GroupsAreComparedWhenFull) {
  jk_balancers.places[0].compared = jk_balancers.places[1].compared = 0;
  second(100);
  EXPECT_EQ(jk->advice().length(), 0u);
  EXPECT_NE(std::string(jk->status_json().c_str()).find("\"known\":false"), std::string::npos);
  EXPECT_NE(jk->user_levels(0, true), nullptr);
  lower[1] = 130;  // 3.37 V while the first group is at 3.50 V
  for (mV = 3400; mV < 3552; mV += 10) {
    second(5);
  }
  mV = 3552;
  second(5);
  EXPECT_EQ(jk_balancers.places[0].compared, 1);
  const float apart = (jk_balancers.places[0].level - jk_balancers.places[1].level) / 100.0f;
  EXPECT_GT(apart, 4);
  EXPECT_LT(apart, 7);
  EXPECT_NE(std::string(jk->advice().c_str()).find("JK-01"), std::string::npos);
  EXPECT_EQ(get_event_pointer(EVENT_JK_GROUPS_UNEVEN)->data, 1);

  EXPECT_NE(JkBalancerBattery::user_sets_discharger(0), nullptr);

  // Half the time takes away half of it
  EXPECT_EQ(JkBalancerBattery::user_sets_discharger(2), nullptr);
  mV = 3330;
  lower[1] = 0;
  EXPECT_EQ(jk->user_levels(0, true), nullptr);
  EXPECT_NE(jk->user_levels(1, true), nullptr);
  second((int)(apart / 2 / 2 * 3600));
  EXPECT_EQ(get_event_pointer(EVENT_JK_LEVELER_OFF)->occurences, 0);
  EXPECT_EQ(jk->user_levels(0, false), nullptr);
  EXPECT_NEAR((jk_balancers.places[0].level - jk_balancers.places[1].level) / 100.0f, apart / 2, 0.1);

  // Then the rest, and on until it is switched off
  EXPECT_EQ(jk->user_levels(0, true), nullptr);
  second((int)(apart / 2 / 2 * 3600) + 60);
  EXPECT_EQ(get_event_pointer(EVENT_JK_LEVELER_OFF)->data, 1);
  EXPECT_NE(std::string(jk->advice().c_str()).find("Вимкніть"), std::string::npos);
  EXPECT_EQ(jk->user_levels(0, false), nullptr);
  second(2);
  EXPECT_EQ(jk->advice().length(), 0u);
}

// Cells that drift apart end the charge before the voltage does
TEST_F(JkBalancerBatteryTest, GroupsAreComparedWhenUnevenCellsEndTheCharge) {
  jk_balancers.places[0].compared = jk_balancers.places[1].compared = 0;
  second(100);
  lower[1] = 60;
  datalayer.shunt.measured_amperage_mA = 2000;
  mV = 3300;
  second(5);
  mV = 3420;
  second(1700);
  EXPECT_EQ(jk_balancers.places[0].compared, 0);
  second(200);
  EXPECT_EQ(jk_balancers.places[0].compared, 1);
  EXPECT_GT(jk_balancers.places[0].level, jk_balancers.places[1].level + 100);
}

TEST_F(JkBalancerBatteryTest, LevelerGoesOffAtALowCell) {
  jk_balancers.places[0].compared = jk_balancers.places[1].compared = 1;
  jk_balancers.places[0].level = 10000;
  jk_balancers.places[1].level = 9500;
  second(100);
  EXPECT_EQ(jk->user_levels(0, true), nullptr);
  second(5);
  EXPECT_EQ(jk->advice().length(), 0u);
  mV = 2990;
  second(2);
  EXPECT_NE(std::string(jk->advice().c_str()).find("Вимкніть"), std::string::npos);
}

TEST(JkLevelsTest, DifferentGroupsGetDifferentAmounts) {
  const bool there[8] = {true, true, true, false, false, false, false, false};
  const float level[8] = {99, 95, 98.5f, 0, 0, 0, 0, 0};
  float Ah[8];
  jk_level_plan(there, level, 200, Ah);
  EXPECT_NEAR(Ah[0], 8, 0.01);
  EXPECT_EQ(Ah[1], 0);
  EXPECT_NEAR(Ah[2], 7, 0.01);
  EXPECT_EQ(Ah[3], 0);
  const float close[8] = {99, 98.6f, 98.1f, 0, 0, 0, 0, 0};
  jk_level_plan(there, close, 200, Ah);
  EXPECT_EQ(Ah[0], 0);  // Less than a percent isn't worth it
}

// A group of a smaller capacity falls behind towards the bottom, but is as full as the others at the top
TEST_F(JkBalancerBatteryTest, SmallerGroupIsNotComparedLowDown) {
  second(100);
  for (int cycle = 0; cycle < 2; cycle++) {
    for (mV = 3300; mV > 2950; mV -= 10) {
      lower[1] = (3300 - mV) / 2;
      second(20);
    }
    EXPECT_EQ(jk_balancers.places[1].compared, cycle);  // Nothing at first, then what the full charge showed
    EXPECT_EQ(jk->advice().length(), 0u);
    for (; mV < 3300; mV += 10) {
      lower[1] = (3300 - mV) / 2;
      second(20);
    }
    EXPECT_EQ(jk->advice().length(), 0u);
    lower[1] = 0;
    for (; mV < 3552; mV += 10) {
      second(5);
    }
    mV = 3552;
    second(5);
    EXPECT_EQ(jk_balancers.places[1].compared, 1);
    EXPECT_EQ(jk_balancers.places[0].level, jk_balancers.places[1].level);
    EXPECT_EQ(jk->advice().length(), 0u);
  }
}

TEST_F(JkBalancerBatteryTest, LearnsTheCapacityAndForgetsIt) {
  auto flows = [this](int amps, int seconds) {
    datalayer.shunt.measured_amperage_mA = amps * 1000;
    second(seconds);
  };
  mV = 3500;
  flows(1, 5);
  mV = 3300;
  flows(-20, 4 * 3600);  // 80 Ah
  mV = 2995;
  flows(-1, 5);
  EXPECT_NEAR(datalayer.battery.status.soh_pptt, 9200, 60);
  EXPECT_NE(std::string(jk->status_json().c_str()).find("\"nom\":100"), std::string::npos);
  jk->user_forgets_capacity();
  second();
  EXPECT_GT(datalayer.battery.status.soh_pptt, 9900);
}

TEST_F(JkBalancerBatteryTest, TellsABadWireOnlyWhenItStays) {
  for (int c = 0; c < 14; c++) {
    jk_balancers.readings[1].wire_mOhm[c] = 100;
  }
  jk_balancers.readings[1].wire_mOhm[3] = 900;
  set_millis64(now += 100000);
  second(30);
  EXPECT_NE(get_event_pointer(EVENT_JK_WIRE_RESISTANCE)->state, EVENT_STATE_ACTIVE);
  second(40);
  EXPECT_EQ(get_event_pointer(EVENT_JK_WIRE_RESISTANCE)->data, 2);
  EXPECT_NE(std::string(jk->status_json().c_str()).find("\"badW\":8,"), std::string::npos);
  jk_balancers.readings[1].wire_mOhm[3] = 100;
  second(70);
  EXPECT_NE(get_event_pointer(EVENT_JK_WIRE_RESISTANCE)->state, EVENT_STATE_ACTIVE);
}

static bool page_says(JkBalancerBattery* jk, const char* text) {
  return std::string(jk->status_json().c_str()).find(text) != std::string::npos;
}

TEST_F(JkBalancerBatteryTest, ServiceOpensOnlyWithoutACurrent) {
  contactor_control_enabled = true;
  datalayer.system.status.contactors_engaged = 1;
  datalayer.shunt.measured_amperage_mA = -20000;
  second(5);
  EXPECT_GT(datalayer.battery.status.max_discharge_power_W, 0u);
  jk->user_starts_service();
  second(300);  // The inverter doesn't care
  EXPECT_EQ(datalayer.battery.status.max_charge_power_W, 0u);
  EXPECT_EQ(datalayer.battery.status.max_discharge_power_W, 0u);
  EXPECT_FALSE(jk->contactors_must_open());
  EXPECT_NE(jk->user_says_no_current(), nullptr);
  datalayer.shunt.measured_amperage_mA = -500;
  second(4);
  EXPECT_FALSE(jk->contactors_must_open());
  second(2);
  EXPECT_TRUE(jk->contactors_must_open());
  datalayer.battery_settings.user_requests_forced_charging_recovery_mode = true;
  EXPECT_TRUE(jk->contactors_must_open());
  EXPECT_FALSE(jk_balancers.wanted.balancing_on);
}

TEST_F(JkBalancerBatteryTest, ServiceEndsOnlyWithEverythingInOrder) {
  contactor_control_enabled = true;
  datalayer.system.status.contactors_engaged = 0;
  second(100);
  jk->user_starts_service();
  second(1);  // Already open
  EXPECT_TRUE(jk->contactors_must_open());
  EXPECT_EQ(get_event_pointer(EVENT_JK_SERVICE)->state, EVENT_STATE_ACTIVE);

  talks[1] = 0;  // Taken out
  jk_balancers.readings[1] = JkReading{};
  second(200);
  EXPECT_NE(get_event_pointer(EVENT_JK_BALANCER_SILENT)->state, EVENT_STATE_ACTIVE);
  EXPECT_NE(jk->user_ends_service(), nullptr);
  EXPECT_TRUE(page_says(jk, "JK-02: не на"));
  talks[1] = 13;  // The new one, with a wire off
  second(20);
  EXPECT_NE(jk->user_ends_service(), nullptr);
  EXPECT_TRUE(page_says(jk, "JK-02: бачить 13"));
  talks[1] = 14;
  second(600);
  EXPECT_TRUE(jk->contactors_must_open());  // Never by itself
  EXPECT_TRUE(page_says(jk, "\"bad\":\"\""));
  EXPECT_EQ(jk->user_ends_service(), nullptr);
  second(2);
  EXPECT_FALSE(jk->contactors_must_open());
  EXPECT_GT(datalayer.battery.status.max_charge_power_W, 0u);
  EXPECT_TRUE(jk_balancers.wanted.balancing_on);
}

TEST_F(JkBalancerBatteryTest, ServiceWithoutASensorAsksTheUserAndCanBeCalledOff) {
  contactor_control_enabled = true;
  datalayer.system.status.contactors_engaged = 1;
  second(5);
  datalayer.shunt.available = false;
  second(8);
  jk->user_starts_service();
  second(20);
  EXPECT_FALSE(jk->contactors_must_open());
  EXPECT_EQ(jk->user_ends_service(), nullptr);
  jk->user_starts_service();
  EXPECT_EQ(jk->user_says_no_current(), nullptr);
  EXPECT_TRUE(jk->contactors_must_open());
}
