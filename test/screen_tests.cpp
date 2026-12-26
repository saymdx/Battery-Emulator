#include <gtest/gtest.h>

#include <string>

#include "../Software/src/battery/BATTERIES.h"
#include "../Software/src/battery/TEST-FAKE-BATTERY.h"
#include "../Software/src/communication/contactorcontrol/comm_contactorcontrol.h"
#include "../Software/src/datalayer/datalayer.h"
#include "../Software/src/devboard/display/screen_data.h"
#include "../Software/src/devboard/safety/auto_restart.h"
#include "../Software/src/devboard/safety/safety.h"

static std::string pixels(const ScreenData& data, uint32_t seconds) {
  ScreenCanvas canvas;
  draw_screen(canvas, data, seconds);
  return std::string((const char*)canvas.pages, sizeof(canvas.pages));
}

TEST(ScreenTest, LettersAreCountedNotBytes) {
  EXPECT_EQ(screen_letters("Заряд 5 %"), 9u);
}

TEST(ScreenTest, EveryEventFitsTheLine) {
  for (int i = 0; i < EVENT_NOF_EVENTS; i++) {
    const char* text = screen_event_text((EVENTS_ENUM_TYPE)i);
    if (text) {
      EXPECT_LE(screen_letters(text), 21u) << text;
    }
  }
}

TEST(ScreenTest, PagesTakeTurnsAndAFaultStopsThem) {
  ScreenData data;
  data.soc = 76;
  const std::string main_page = pixels(data, 0);
  EXPECT_EQ(pixels(data, 4), main_page);
  EXPECT_NE(pixels(data, 5), main_page);
  EXPECT_NE(pixels(data, 10), pixels(data, 5));
  EXPECT_EQ(pixels(data, 15), main_page);
  data.batteries = 2;  // One page more
  EXPECT_NE(pixels(data, 15), main_page);
  EXPECT_NE(pixels(data, 5), pixels(data, 10));

  data.fault = "Батарея мовчить";
  EXPECT_EQ(pixels(data, 0), pixels(data, 5));
}

TEST(ScreenTest, ExtremeNumbersStayOnTheCanvas) {
  ScreenData data;
  data.soc = 255;
  data.power_W = -2000000;
  data.current_dA = -32768;
  data.voltage_dV = 65535;
  data.remaining_Wh = 4000000000u;
  data.minutes = 6000;
  data.uptime_s = 4000000000u;
  data.battery[0] = {0, 65535, -32768, 32767, 4000000000u, 65535};
  for (uint32_t s = 0; s < 15; s += 5) {
    pixels(data, s);
  }
  data.restart = true;
  data.restart_left_s = 65535;
  pixels(data, 0);
}

TEST(ScreenTest, DimmedAfterTenMinutesButNotDuringAFault) {
  ScreenData data;
  data.uptime_s = 599;
  EXPECT_FALSE(screen_dimmed(data));
  data.uptime_s = 600;
  EXPECT_TRUE(screen_dimmed(data));
  data.fault = "x";
  EXPECT_FALSE(screen_dimmed(data));
}

class ScreenDataTest : public ::testing::Test {
 protected:
  void SetUp() override {
    datalayer = DataLayer();
    init_events();
    reset_all_events();
    reset_auto_restart();
    battery = new TestFakeBattery();
    battery2 = battery3 = nullptr;
    battery_detected = true;
    emulator_pause_request_ON = false;
    contactor_control_enabled = false;
    datalayer.system.status.inverter_allows_contactor_closing = true;
    datalayer.battery.status.voltage_dV = 3700;
    datalayer.aggregate.voltage_dV = 3700;
    datalayer.aggregate.reported_soc = 5000;
    datalayer.battery.status.reported_remaining_capacity_Wh = 37000;
    datalayer.battery.info.reported_total_capacity_Wh = 74000;
  }
  void TearDown() override {
    battery_detected = false;
    reset_all_events();
    datalayer = DataLayer();
  }
  ScreenData collect(uint64_t now_ms = 1000) {
    ScreenData data;
    collect_screen_data(data, now_ms);
    return data;
  }
};

TEST_F(ScreenDataTest, ForecastBothWays) {
  datalayer.aggregate.current_dA = -100;  // 3.7 kW
  ScreenData data = collect();
  EXPECT_EQ(data.power_W, -3700);
  EXPECT_EQ(data.minutes, 600);
  datalayer.aggregate.current_dA = 50;
  EXPECT_EQ(collect().minutes, 1200);
  datalayer.aggregate.current_dA = 0;
  EXPECT_LT(collect(100000).minutes, 0);
  EXPECT_EQ(data.fault, nullptr);
  EXPECT_EQ(data.waits_for, nullptr);
}

TEST_F(ScreenDataTest, OnlyActiveWarningsAndTheRealFault) {
  set_event(EVENT_12V_LOW, 0, 1);
  EXPECT_STREQ(collect().warning, "12 В: низька напруга");
  clear_event(EVENT_12V_LOW, 1);
  EXPECT_EQ(collect().warning, nullptr);

  datalayer.battery.status.cell_min_voltage_mV = 2850;
  set_event_latched(EVENT_CELL_CRITICAL_UNDER_VOLTAGE, 0, 1);
  ScreenData data = collect(2000);
  EXPECT_STREQ(data.fault, "Комірка розряджена");
  EXPECT_STREQ(data.fault_value, "2.85");
  EXPECT_EQ(collect(62000).fault_s, 60u);
}

TEST_F(ScreenDataTest, TellsWhatItWaitsFor) {
  datalayer.system.status.inverter_allows_contactor_closing = false;
  EXPECT_STREQ(collect(1000).waits_for, "ЧЕКАЮ ІНВЕРТОР");
  EXPECT_EQ(collect(11000).waits_s, 10u);
  battery_detected = false;
  EXPECT_STREQ(collect(12000).waits_for, "ЧЕКАЮ БАТАРЕЮ");
  EXPECT_EQ(collect(12000).waits_s, 0u);
}
