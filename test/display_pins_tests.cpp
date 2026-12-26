#include <gtest/gtest.h>

#include "../Software/src/devboard/hal/hw_lilygo.h"

// The T-CAN485 has its display on the pins of the contactors, 32 and 33. It is the default there, so it has to stay
// off them as soon as anything that may switch a relay is on.
class DisplayPinsTest : public ::testing::Test {
 protected:
  void SetUp() override { Defaults(); }
  void TearDown() override { Defaults(); }

  static void Defaults() {
    user_selected_gpioopt3 = GPIOOPT3::DEFAULT_SMA_ENABLE_05;
    user_selected_gpioopt7 = GPIOOPT7::I2C_DISPLAY_SSD1306;
    contactor_control_enabled = false;
    precharge_control_enabled = false;
  }

  void ExpectNoDisplay() {
    EXPECT_EQ(hal.DISPLAY_SDA_PIN(), GPIO_NUM_NC);
    EXPECT_EQ(hal.DISPLAY_SCL_PIN(), GPIO_NUM_NC);
  }

  LilyGoHal hal;
};

TEST_F(DisplayPinsTest, TheDisplayIsOnPins32And33AndLeavesTheCardAlone) {
  EXPECT_EQ(hal.DISPLAY_SDA_PIN(), GPIO_NUM_32);
  EXPECT_EQ(hal.DISPLAY_SCL_PIN(), GPIO_NUM_33);
  EXPECT_NE(hal.BMS_POWER(), GPIO_NUM_32);
  EXPECT_NE(hal.BMS_POWER(), GPIO_NUM_33);
}

TEST_F(DisplayPinsTest, WhateverElseUsesThePinsGoesFirst) {
  contactor_control_enabled = true;
  ExpectNoDisplay();
  Defaults();
  precharge_control_enabled = true;
  ExpectNoDisplay();
  Defaults();
  user_selected_gpioopt3 = GPIOOPT3::SMA_ENABLE_33;
  ExpectNoDisplay();
  Defaults();
  user_selected_gpioopt7 = GPIOOPT7::CONTACTORS;
  ExpectNoDisplay();
}
