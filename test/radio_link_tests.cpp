#include <gtest/gtest.h>
#include <string.h>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/battery/RADIO-BATTERY.h"
#include "../Software/src/battery/TEST-FAKE-BATTERY.h"
#include "../Software/src/communication/contactorcontrol/comm_contactorcontrol.h"
#include "../Software/src/datalayer/battery_aggregate.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/espnow/radio_link.h"
#include "../Software/src/devboard/safety/auto_restart.h"
#include "../Software/src/devboard/safety/safety.h"
#include "../Software/src/devboard/utils/events.h"
#include "../Software/src/inverter/INVERTERS.h"
#include "../Software/src/inverter/RADIO-INVERTER.h"

const char* version_number = "test";
void set_millis64(uint64_t time);

static uint32_t next_random() {
  static uint32_t number = 1000;
  return number += 7919;
}

struct Frame {
  uint8_t bytes[RadioLink::MAX_FRAME] = {};
  size_t length = 0;
};

static Frame frame_of(RadioLink& from) {
  Frame frame;
  frame.length = from.build(frame.bytes);
  return frame;
}

static void hand_over(const Frame& frame, RadioLink& to, uint64_t now_ms) {
  to.receive(frame.bytes, frame.length, -60, now_ms);
}

class RadioLinkTest : public ::testing::Test {
 protected:
  RadioLink battery_board;
  RadioLink inverter_board;
  uint64_t now = 1000;

  void SetUp() override { start("Kaktus2027", "Kaktus2027"); }
  void start(const char* code_a, const char* code_b, uint16_t version_b = 1) {
    battery_board.begin(RadioRole::AtBattery, code_a, 1, next_random(), next_random);
    inverter_board.begin(RadioRole::AtInverter, code_b, version_b, next_random(), next_random);
    RadioBatteryData data = {};
    data.soc_pptt = 5500;
    battery_board.set(data);
    inverter_board.set(RadioInverterData{RadioInverterData::MAY_CLOSE});
  }
  void exchange(int rounds) {
    for (int i = 0; i < rounds; i++) {
      now += RadioLink::SEND_MS;
      hand_over(frame_of(battery_board), inverter_board, now);
      hand_over(frame_of(inverter_board), battery_board, now);
    }
  }
};

TEST(SipHash, KnownValue) {
  // From the paper of its authors
  const uint64_t key[2] = {0x0706050403020100ULL, 0x0f0e0d0c0b0a0908ULL};
  uint8_t message[15];
  for (uint8_t i = 0; i < 15; i++) {
    message[i] = i;
  }
  EXPECT_EQ(siphash(key, message, sizeof(message)), 0xa129ca6149be45e5ULL);
}

TEST_F(RadioLinkTest, BothHearEachOtherWithinTwoSeconds) {
  EXPECT_FALSE(inverter_board.alive(now));
  exchange(4);
  EXPECT_TRUE(inverter_board.alive(now));
  EXPECT_TRUE(battery_board.alive(now));
  RadioBatteryData data;
  ASSERT_TRUE(inverter_board.get(data));
  EXPECT_EQ(data.soc_pptt, 5500);
  RadioInverterData back;
  ASSERT_TRUE(battery_board.get(back));
  EXPECT_EQ(back.flags, RadioInverterData::MAY_CLOSE);
  EXPECT_EQ(inverter_board.rssi(), -60);
}

TEST_F(RadioLinkTest, LostAfterTenSecondsAndForGood) {
  exchange(4);
  EXPECT_TRUE(inverter_board.alive(now + 9999));
  EXPECT_FALSE(inverter_board.alive(now + 10000));
  // Where a 32 bit clock would start over
  EXPECT_FALSE(inverter_board.alive(now + (1ULL << 31) + 5000));
  EXPECT_FALSE(inverter_board.alive(now + (1ULL << 32) + 5000));
  now += 60000;
  exchange(2);
  EXPECT_TRUE(inverter_board.alive(now));
}

TEST_F(RadioLinkTest, AnotherCodeIsNotHeard) {
  start("Kaktus2027", "Kaktus2028");
  exchange(10);
  EXPECT_FALSE(inverter_board.ever());
  EXPECT_FALSE(battery_board.ever());
  EXPECT_TRUE(inverter_board.other_code(now));
}

TEST_F(RadioLinkTest, NothingWithoutACode) {
  start("short", "short");
  EXPECT_FALSE(battery_board.ready());
  EXPECT_EQ(frame_of(battery_board).length, 0u);
}

TEST_F(RadioLinkTest, AnotherFirmwareWorksAndIsShown) {
  start("Kaktus2027", "Kaktus2027", 2);
  exchange(4);
  EXPECT_TRUE(inverter_board.alive(now));
  EXPECT_TRUE(inverter_board.other_version(now));
}

TEST_F(RadioLinkTest, EveryChangedByteIsNoticed) {
  exchange(4);
  const Frame good = frame_of(battery_board);
  RadioBatteryData before;
  inverter_board.get(before);
  for (size_t i = 0; i < good.length; i++) {
    Frame bad = good;
    bad.bytes[i] ^= 0x10;
    hand_over(bad, inverter_board, now + 60000);
    EXPECT_FALSE(inverter_board.alive(now + 60000)) << i;
  }
  for (size_t length = 0; length < good.length; length++) {
    Frame bad = good;
    bad.length = length;
    hand_over(bad, inverter_board, now + 60000);
    EXPECT_FALSE(inverter_board.alive(now + 60000)) << length;
  }
}

TEST_F(RadioLinkTest, RecordedFramesDontCount) {
  exchange(4);
  const Frame recorded = frame_of(battery_board);
  hand_over(recorded, inverter_board, now);
  now += 60000;
  hand_over(recorded, inverter_board, now);
  EXPECT_FALSE(inverter_board.alive(now));

  // Nor after the board at the inverter has started again
  inverter_board.begin(RadioRole::AtInverter, "Kaktus2027", 1, next_random(), next_random);
  inverter_board.set(RadioInverterData{0});
  hand_over(recorded, inverter_board, now);
  EXPECT_FALSE(inverter_board.ever());
}

TEST_F(RadioLinkTest, RecordedFramesOfBeforeARestartDontCount) {
  exchange(4);
  const Frame recorded = frame_of(battery_board);
  battery_board.begin(RadioRole::AtBattery, "Kaktus2027", 1, next_random(), next_random);
  battery_board.set(RadioBatteryData{});
  exchange(4);
  EXPECT_TRUE(inverter_board.alive(now));
  now += 60000;
  hand_over(recorded, inverter_board, now);
  hand_over(recorded, inverter_board, now);
  EXPECT_FALSE(inverter_board.alive(now));
  exchange(4);  // And don't disturb for long
  EXPECT_TRUE(inverter_board.alive(now));
}

TEST_F(RadioLinkTest, HalfTheFramesLostIsNoTrouble) {
  for (int i = 0; i < 200; i++) {
    now += RadioLink::SEND_MS;
    const Frame a = frame_of(battery_board);
    const Frame b = frame_of(inverter_board);
    if (next_random() / 16 % 2) {
      hand_over(a, inverter_board, now);
    }
    if (next_random() / 32 % 2) {
      hand_over(b, battery_board, now);
    }
    if (i > 40) {
      ASSERT_TRUE(inverter_board.alive(now)) << i;
      ASSERT_TRUE(battery_board.alive(now)) << i;
    }
  }
}

TEST_F(RadioLinkTest, CellsArriveInParts) {
  uint16_t sent[108];
  uint16_t got[110] = {};
  for (int i = 0; i < 108; i++) {
    sent[i] = 3200 + i;
  }
  got[108] = got[109] = 7;
  inverter_board.put_cells_to(got, 108);
  exchange(4);
  for (uint8_t first = 0; first < 108; first += RadioLink::CELLS_IN_FRAME) {
    Frame frame;
    frame.length = battery_board.build_cells(frame.bytes, sent, 108, first);
    ASSERT_GT(frame.length, 0u);
    ASSERT_LE(frame.length, RadioLink::MAX_FRAME);
    hand_over(frame, inverter_board, now);
  }
  EXPECT_EQ(memcmp(sent, got, sizeof(sent)), 0);
  EXPECT_EQ(got[108], 7);
  // More of them than there is room for
  inverter_board.put_cells_to(got, 50);
  got[0] = 9;
  Frame frame;
  frame.length = battery_board.build_cells(frame.bytes, sent, 108, 0);
  hand_over(frame, inverter_board, now);
  EXPECT_EQ(got[0], 9);
}

/* ---- The channel ---- */

static int seconds_to_meet(uint8_t battery_channel, bool battery_fixed, uint8_t inverter_channel, bool inverter_fixed) {
  RadioChannelSearch a, b;
  uint64_t together_ms = 0;
  for (uint64_t now = 0; now < 3600000; now += RadioLink::SEND_MS) {
    // Both hear each other after one second on the same channel
    together_ms = battery_channel == inverter_channel ? together_ms + RadioLink::SEND_MS : 0;
    if (together_ms > 1000) {
      return now / 1000;
    }
    if (const uint8_t next = a.next(RadioRole::AtBattery, !battery_fixed, false, battery_channel, now)) {
      battery_channel = next;
    }
    if (const uint8_t next = b.next(RadioRole::AtInverter, !inverter_fixed, false, inverter_channel, now)) {
      inverter_channel = next;
    }
  }
  return -1;
}

TEST(RadioChannelSearchTest, MeetWhateverTheChannels) {
  for (uint8_t a = 1; a <= 13; a++) {
    for (uint8_t b = 1; b <= 13; b++) {
      for (int fixed = 0; fixed < 3; fixed++) {
        const int seconds = seconds_to_meet(a, fixed == 1, b, fixed == 2);
        EXPECT_GE(seconds, 0) << (int)a << " " << (int)b << " " << fixed;
        // The slow one has to go around by itself if the other one can't move
        EXPECT_LE(seconds, fixed == 1 ? 300 : 60) << (int)a << " " << (int)b << " " << fixed;
      }
    }
  }
}

TEST(RadioChannelSearchTest, StaysWhereItIsHeard) {
  RadioChannelSearch search;
  for (uint64_t now = 0; now < 600000; now += 500) {
    EXPECT_EQ(search.next(RadioRole::AtBattery, true, true, 6, now), 0);
    EXPECT_EQ(search.next(RadioRole::AtBattery, false, false, 6, now), 0);
  }
}

/* ---- With the rest of a board. The other one is played by the test ---- */

class RadioBoardTest : public ::testing::Test {
 protected:
  RadioLink other;
  uint64_t now = 100000;

  void SetUp() override {
    init_events();
    datalayer.system.info.CPU_free_heap = 200000;
    emulator_pause_request_ON = false;
    emulator_pause_status = NORMAL;
    battery_detected = battery2_detected = battery3_detected = inverter_detected = false;
    contactor_control_enabled = false;
    radio_remote_stop = false;
    user_selected_wait_for_charge = user_selected_auto_restart = user_selected_cut_bms_supply = false;
    user_selected_inverter_offgrid = false;
    datalayer.battery_settings.max_user_set_charge_dA = datalayer.battery_settings.max_user_set_discharge_dA = 1000;
    strcpy(user_selected_radio_code, "Kaktus2027");
    set_millis64(now);
  }
  void TearDown() override {
    user_selected_battery_type = BatteryType::None;
    user_selected_inverter_protocol = InverterProtocolType::None;
    user_selected_radio_code[0] = 0;
    init_radio_link();
    battery_detected = inverter_detected = false;
    emulator_pause_request_ON = false;
    emulator_pause_status = NORMAL;
    radio_remote_stop = false;
    set_millis64(0);
    datalayer = DataLayer();
    reset_all_events();
  }
  void at_inverter() {
    user_selected_battery_type = BatteryType::RadioLink;
    user_selected_inverter_protocol = InverterProtocolType::BydCan;
    init_radio_link();
    other.begin(RadioRole::AtBattery, "Kaktus2027", 1, next_random(), next_random);
    battery = create_battery(BatteryType::RadioLink);
    battery->setup();
    RadioBatteryData data = {};
    data.total_Wh = 70000;
    data.remaining_Wh = 35000;
    data.max_charge_W = 9000;
    data.max_discharge_W = 8000;
    data.max_design_dV = 4000;
    data.min_design_dV = 2800;
    data.max_cell_mV = 3650;
    data.min_cell_mV = 2900;
    data.max_cell_deviation_mV = 500;
    data.voltage_dV = 3500;
    data.current_dA = -120;
    data.soc_pptt = 5000;
    data.real_soc_pptt = 4500;
    data.soh_pptt = 9500;
    data.cell_max_mV = 3310;
    data.cell_min_mV = 3290;
    data.temperature_max_dC = 220;
    data.temperature_min_dC = 210;
    data.cells = 106;
    data.chemistry = (uint8_t)battery_chemistry_enum::LFP;
    data.fault = EVENT_NOF_EVENTS;
    data.flags = RadioBatteryData::HEARD | RadioBatteryData::SOH_KNOWN;
    sent = data;
    other.set(data);
  }
  void at_battery() {
    user_selected_battery_type = BatteryType::TestFake;
    user_selected_inverter_protocol = InverterProtocolType::RadioLink;
    init_radio_link();
    other.begin(RadioRole::AtInverter, "Kaktus2027", 1, next_random(), next_random);
    battery = new TestFakeBattery();
    battery->setup();
    inverter = nullptr;
    ASSERT_TRUE(setup_inverter());
    ASSERT_NE(inverter, nullptr);
    datalayer.battery.info.min_cell_voltage_mV = 2900;
    datalayer.battery.status.voltage_dV = 3500;
    datalayer.battery.status.cell_max_voltage_mV = datalayer.battery.status.cell_min_voltage_mV = 3300;
    datalayer.battery.status.temperature_min_dC = datalayer.battery.status.temperature_max_dC = 200;
    datalayer.battery.status.real_soc = 5000;
    battery_detected = true;
    other.set(RadioInverterData{RadioInverterData::MAY_CLOSE | RadioInverterData::INVERTER_TALKS});
  }
  void run(int seconds, bool link = true, int16_t current_dA = 0) {
    for (int i = 0; i < seconds; i++) {
      for (int half = 0; half < 2; half++) {
        now += 500;
        set_millis64(now);
        if (link) {
          hand_over(frame_of(radio_link), other, now);
          hand_over(frame_of(other), radio_link, now);
        }
      }
      if (inverter) {  // At the battery
        datalayer.battery.status.max_charge_power_W = datalayer.battery.status.max_discharge_power_W = 5000;
        datalayer.battery.status.current_dA = current_dA;
        datalayer.battery.status.CAN_battery_still_alive = CAN_STILL_ALIVE;
      } else {
        battery->update_values();
      }
      datalayer.battery.status.reported_current_dA = datalayer.battery.status.current_dA;
      update_aggregate_values();
      update_machineryprotection(now);
      update_aggregate_limits();
      if (inverter) {
        inverter->update_values();
      }
    }
  }
  static bool active(EVENTS_ENUM_TYPE event) {
    const EVENTS_STATE_TYPE state = get_event_pointer(event)->state;
    return state == EVENT_STATE_ACTIVE || state == EVENT_STATE_ACTIVE_LATCHED;
  }
  RadioBatteryData sent = {};
};

TEST_F(RadioBoardTest, RoleFollowsTheTypes) {
  user_selected_battery_type = BatteryType::RadioLink;
  user_selected_inverter_protocol = InverterProtocolType::DeyeBOS;
  EXPECT_EQ(selected_radio_role(), RadioRole::AtInverter);
  user_selected_inverter_protocol = InverterProtocolType::RadioLink;
  EXPECT_EQ(selected_radio_role(), RadioRole::None);
  user_selected_battery_type = BatteryType::TeslaModel3Y;
  EXPECT_EQ(selected_radio_role(), RadioRole::AtBattery);
}

TEST_F(RadioBoardTest, InverterGetsWhatTheBatteryBoardSays) {
  at_inverter();
  run(5);
  const auto& all = datalayer.aggregate;
  EXPECT_EQ(all.reported_soc, 5000);
  EXPECT_EQ(all.voltage_dV, 3500);
  EXPECT_EQ(all.current_dA, -120);
  EXPECT_EQ(all.max_charge_power_W, 9000u);
  EXPECT_EQ(all.max_discharge_power_W, 8000u);
  EXPECT_EQ(all.soh_pptt, 9500);
  EXPECT_EQ(all.cell_min_voltage_mV, 3290);
  EXPECT_EQ(datalayer.battery.info.total_capacity_Wh, 70000u);
  EXPECT_EQ(datalayer.battery.info.number_of_cells, 106);
  EXPECT_TRUE(battery_detected);
  EXPECT_FALSE(active(EVENT_RADIO_LINK_LOST));
}

TEST_F(RadioBoardTest, ZeroAmpsWithoutTheLinkAndBackAgain) {
  at_inverter();
  run(5);
  run(8, false);
  EXPECT_GT(datalayer.aggregate.max_discharge_power_W, 0u);
  run(4, false);
  EXPECT_EQ(datalayer.aggregate.max_discharge_power_W, 0u);
  EXPECT_EQ(datalayer.aggregate.max_charge_power_W, 0u);
  EXPECT_EQ(datalayer.aggregate.reported_soc, 5000);  // Not an empty battery
  EXPECT_TRUE(active(EVENT_RADIO_LINK_LOST));
  run(300, false);
  EXPECT_EQ(datalayer.system.status.system_status, FAULT);
  EXPECT_FALSE(active(EVENT_ZERO_DISCHARGE_IGNORED));
  run(5);
  EXPECT_NE(datalayer.system.status.system_status, FAULT);
  EXPECT_GT(datalayer.aggregate.max_discharge_power_W, 0u);
  EXPECT_FALSE(active(EVENT_RADIO_LINK_LOST));
}

TEST_F(RadioBoardTest, FaultAtTheBatteryStopsTheInverterAndGoesAway) {
  at_inverter();
  run(5);
  sent.flags |= RadioBatteryData::FAULT;
  sent.fault = EVENT_CELL_CRITICAL_UNDER_VOLTAGE;
  sent.cell_min_mV = 2500;  // Judged over there. Nothing may stay latched here
  other.set(sent);
  run(5);
  EXPECT_TRUE(active(EVENT_RADIO_BATTERY_FAULT));
  EXPECT_EQ(datalayer.system.status.system_status, FAULT);
  EXPECT_EQ(datalayer.aggregate.max_charge_power_W, 0u);
  sent.flags &= ~RadioBatteryData::FAULT;
  sent.cell_min_mV = 3290;
  other.set(sent);
  run(5);
  EXPECT_NE(datalayer.system.status.system_status, FAULT);
  EXPECT_GT(datalayer.aggregate.max_charge_power_W, 0u);
}

TEST_F(RadioBoardTest, StopAtTheInverterIsSent) {
  at_inverter();
  run(5);
  RadioInverterData got;
  ASSERT_TRUE(other.get(got));
  EXPECT_FALSE(got.flags & RadioInverterData::STOP);
  datalayer.system.info.equipment_stop_active = true;
  run(2);
  other.get(got);
  EXPECT_TRUE(got.flags & RadioInverterData::STOP);
}

TEST_F(RadioBoardTest, BatteryBoardSendsWhatItWouldTellTheInverter) {
  at_battery();
  run(5);
  RadioBatteryData got;
  ASSERT_TRUE(other.get(got));
  EXPECT_EQ(got.voltage_dV, 3500);
  EXPECT_EQ(got.max_charge_W, datalayer.aggregate.max_charge_power_W);
  EXPECT_GT(got.max_charge_W, 0u);
  EXPECT_EQ(got.soc_pptt, datalayer.aggregate.reported_soc);
  EXPECT_TRUE(got.flags & RadioBatteryData::HEARD);
  EXPECT_FALSE(got.flags & RadioBatteryData::FAULT);
  EXPECT_TRUE(inverter_talks());
  EXPECT_TRUE(inverter->allows_contactor_closing());
}

TEST_F(RadioBoardTest, FaultIsSentWithItsReason) {
  at_battery();
  run(5);
  datalayer.battery.status.cell_min_voltage_mV = 2700;
  run(3);
  RadioBatteryData got;
  ASSERT_TRUE(other.get(got));
  EXPECT_TRUE(got.flags & RadioBatteryData::FAULT);
  EXPECT_EQ(got.fault, EVENT_CELL_CRITICAL_UNDER_VOLTAGE);
  EXPECT_EQ(got.max_discharge_W, 0u);
}

TEST_F(RadioBoardTest, ContactorsWaitForTheOtherBoardButNotForEver) {
  now = 0;
  at_battery();
  run(25, false);
  EXPECT_FALSE(inverter->allows_contactor_closing());
  run(10, false);
  EXPECT_TRUE(inverter->allows_contactor_closing());
}

TEST_F(RadioBoardTest, LostLinkDoesntOpenAnything) {
  at_battery();
  run(5);
  run(600, false);
  EXPECT_TRUE(inverter->allows_contactor_closing());
  EXPECT_NE(datalayer.system.status.system_status, FAULT);
  EXPECT_FALSE(inverter_talks());
  EXPECT_EQ(datalayer.aggregate.max_charge_power_W, 0u);
}

TEST_F(RadioBoardTest, ChargedOnWithoutTheLinkOpens) {
  at_battery();
  run(5);
  run(65, false, 100);
  EXPECT_FALSE(active(EVENT_ZERO_CHARGE_IGNORED));
  run(70, false, 100);
  EXPECT_TRUE(active(EVENT_ZERO_CHARGE_IGNORED));
  EXPECT_EQ(datalayer.system.status.system_status, FAULT);
}

TEST_F(RadioBoardTest, StopOfTheOtherBoard) {
  at_battery();
  run(5);
  const auto& info = datalayer.system.info;
  other.set(RadioInverterData{RadioInverterData::MAY_CLOSE | RadioInverterData::STOP});
  run(2);
  EXPECT_TRUE(info.equipment_stop_active);
  EXPECT_TRUE(emulator_pause_request_ON);
  EXPECT_TRUE(radio_remote_stop);

  // Can't be released here while the other board holds it
  setBatteryPause(false, false, EquipmentStop::RESUME);
  EXPECT_TRUE(info.equipment_stop_active);
  EXPECT_TRUE(emulator_pause_request_ON);

  other.set(RadioInverterData{RadioInverterData::MAY_CLOSE});
  run(2);
  EXPECT_FALSE(info.equipment_stop_active);
  EXPECT_FALSE(emulator_pause_request_ON);
  EXPECT_FALSE(radio_remote_stop);
}

TEST_F(RadioBoardTest, StopPressedOnBothNeedsBothReleased) {
  at_battery();
  run(5);
  const auto& info = datalayer.system.info;
  setBatteryPause(true, false, EquipmentStop::STOP);
  other.set(RadioInverterData{RadioInverterData::MAY_CLOSE | RadioInverterData::STOP});
  run(2);
  other.set(RadioInverterData{RadioInverterData::MAY_CLOSE});
  run(2);
  EXPECT_TRUE(info.equipment_stop_active);
  EXPECT_TRUE(emulator_pause_request_ON);
  setBatteryPause(false, false, EquipmentStop::RESUME);
  EXPECT_FALSE(info.equipment_stop_active);
}

TEST_F(RadioBoardTest, StopOutlastsARestartAndCanBeReleasedWithoutTheOtherBoard) {
  radio_remote_stop = true;
  at_battery();
  const auto& info = datalayer.system.info;
  EXPECT_TRUE(info.equipment_stop_active);
  run(60, false);
  EXPECT_TRUE(info.equipment_stop_active);
  setBatteryPause(false, false, EquipmentStop::RESUME);
  run(2, false);
  EXPECT_FALSE(info.equipment_stop_active);
  EXPECT_FALSE(radio_remote_stop);
}
