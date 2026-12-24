#include <gtest/gtest.h>

#include "../Software/src/devboard/utils/events.h"
#include "../Software/src/devboard/utils/types.h"

/* Losing the inverter, or a worn out battery, stops the current but doesn't open the contactors: an
 * inverter in standby lives on the battery. The ERROR level would raise system_status to FAULT, which
 * opens them and gates precharge, so blocks a black start outright. */
class ZeroCurrentOnlyEventsTest : public ::testing::TestWithParam<bool> {
 protected:
  void SetUp() override {
    user_selected_inverter_offgrid = GetParam();
    init_events();
  }
  void TearDown() override { user_selected_inverter_offgrid = false; }
};

TEST_P(ZeroCurrentOnlyEventsTest, TheyAreWarnings) {
  for (EVENTS_ENUM_TYPE event : {EVENT_CAN_INVERTER_MISSING, EVENT_MODBUS_INVERTER_MISSING, EVENT_SOH_LOW}) {
    set_event(event, 0);
    EXPECT_STREQ(get_event_level_string(event), "WARNING")
        << "Downgraded before storage, so the events page shows what was recorded";
    EXPECT_EQ(get_event_level(), EVENT_LEVEL_WARNING)
        << "The aggregate must not reach ERROR, or system_status still gates precharge";
  }
}

// The list is the whole point: nothing else may be softened
TEST_P(ZeroCurrentOnlyEventsTest, OtherFaultsStayErrors) {
  for (EVENTS_ENUM_TYPE event :
       {EVENT_BATTERY_OVERHEAT, EVENT_CELL_CRITICAL_OVER_VOLTAGE, EVENT_CELL_CRITICAL_UNDER_VOLTAGE,
        EVENT_CAN_BATTERY_MISSING, EVENT_EQUIPMENT_STOP, EVENT_INTERNAL_OPEN_FAULT, EVENT_CELL_DEVIATION_CRITICAL,
        EVENT_ZERO_CHARGE_IGNORED, EVENT_ZERO_DISCHARGE_IGNORED}) {
    EXPECT_EQ(get_event_level(event), EVENT_LEVEL_ERROR) << (int)event;
  }
}

INSTANTIATE_TEST_SUITE_P(GridTiedAndOffgrid, ZeroCurrentOnlyEventsTest, ::testing::Bool());
