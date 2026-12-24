#include <gtest/gtest.h>

#include <Arduino.h>

#include "../Software/src/communication/can/comm_can.h"
#include "../Software/src/datalayer/battery_aggregate.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/utils/events.h"
#include "../Software/src/shunt/CAB500.h"

class Cab500Test : public ::testing::Test {
 protected:
  void SetUp() override {
    init_events();
    now = 100000;
    set_millis64(now);
    cab500_variant = 2;
    cab500_reversed = false;
    cab500_kbps = 500;
    sensor = new Cab500Shunt();
    sensor->setup();
  }
  void TearDown() override {
    datalayer.shunt = decltype(datalayer.shunt){};
    cab500_variant = 0;
    cab500_reversed = false;
    cab500_kbps = 500;
  }
  void frame(int32_t mA, uint32_t id = 0x3C2, uint8_t status = 0) {
    const uint32_t raw = (uint32_t)mA + 0x80000000u;
    raw_frame(raw, id, status);
  }
  void raw_frame(uint32_t raw, uint32_t id = 0x3C2, uint8_t status = 0) {
    CAN_frame f = {.FD = false,
                   .ext_ID = false,
                   .DLC = 8,
                   .ID = id,
                   .data = {(uint8_t)(raw >> 24), (uint8_t)(raw >> 16), (uint8_t)(raw >> 8), (uint8_t)raw, status}};
    sensor->handle_incoming_can_frame(f);
  }
  void answer(std::initializer_list<uint8_t> bytes) {
    CAN_frame f = {.FD = false, .ext_ID = false, .DLC = 8, .ID = 0x68E, .data = {0}};
    std::copy(bytes.begin(), bytes.end(), f.data.u8);
    sensor->handle_incoming_can_frame(f);
  }
  void pass(int ms, bool sending = false, int32_t mA = 0) {
    for (int i = 0; i < ms; i += 10) {
      now += 10;
      set_millis64(now);
      if (sending) {
        frame(mA);
      }
      sensor->transmit_can(now);
      sensor->sample(now);
    }
  }
  uint64_t now;
  Cab500Shunt* sensor;  // The list of receivers keeps it, so it is never deleted
};

TEST_F(Cab500Test, ReadsTheCurrent) {
  pass(2000, true, -123400);
  EXPECT_TRUE(datalayer.shunt.available);
  EXPECT_EQ(datalayer.shunt.measured_amperage_mA, -123400);
  EXPECT_TRUE(shunt_replaces_battery_current());
  cab500_reversed = true;
  pass(2000, true, -123400);
  EXPECT_EQ(datalayer.shunt.measured_amperage_mA, 123400);
}

TEST_F(Cab500Test, OtherVariantIsNotRead) {
  frame(5000, 0x3C3);
  pass(1500);
  EXPECT_FALSE(datalayer.shunt.available);
}

TEST_F(Cab500Test, SilentOrFaultySensorIsReported) {
  pass(2000, true, 1000);
  pass(4000);
  EXPECT_FALSE(datalayer.shunt.available);
  EXPECT_EQ(get_event_pointer(EVENT_CURRENT_SENSOR_MISSING)->state, EVENT_STATE_ACTIVE);
  pass(2000, true, 1000);
  EXPECT_TRUE(datalayer.shunt.available);
  EXPECT_NE(get_event_pointer(EVENT_CURRENT_SENSOR_MISSING)->state, EVENT_STATE_ACTIVE);
  for (int i = 0; i < 400; i++) {
    raw_frame(0xFFFFFFFF);
    frame(5000, 0x3C2, 1);
    pass(10);
  }
  EXPECT_FALSE(datalayer.shunt.available);
}

TEST_F(Cab500Test, ChangesTheSpeed) {
  EXPECT_FALSE(sensor->change_speed(1000));
  datalayer.system.status.contactors_engaged = 1;
  EXPECT_FALSE(sensor->change_speed(250));
  datalayer.system.status.contactors_engaged = 0;
  EXPECT_TRUE(sensor->change_speed(250));
  EXPECT_STREQ(sensor->speed_state(), "busy");
  pass(1100);       // Nothing at 500
  pass(100, true);  // There it is, at 250
  answer({3, 0x6E, 0xF0, 0x12});
  pass(1600, true);
  answer({2, 0x51, 1});
  pass(1600);
  EXPECT_STREQ(sensor->speed_state(), "busy");
  answer({5, 0x62, 0xF0, 0x12, 0x00, 0xFA});
  pass(20);
  EXPECT_STREQ(sensor->speed_state(), "done");
  EXPECT_EQ(cab500_kbps, 250);
}

TEST_F(Cab500Test, SpeedRefusedOrNoSensor) {
  EXPECT_TRUE(sensor->change_speed(125));
  pass(50, true);
  answer({3, 0x7F, 0x2E, 0x22});
  pass(20);
  EXPECT_STREQ(sensor->speed_state(), "refused");
  EXPECT_EQ(cab500_kbps, 500);
  EXPECT_TRUE(sensor->change_speed(125));
  pass(4000);
  EXPECT_STREQ(sensor->speed_state(), "notfound");
}
