#include <gtest/gtest.h>

#include "../../Software/src/battery/JK-BALANCERS.h"
#include "../../Software/src/battery/JK-CAPACITY.h"

namespace {
// So much out of (negative) or into the battery, evenly over these hours
void flow(JkCapacity& c, float Ah, float hours, bool trusted = true) {
  const int seconds = (int)(hours * 3600);
  for (int i = 0; i < seconds; i++) {
    c.update(1, Ah / seconds, -1, trusted, 100);
  }
}
}  // namespace

TEST(JkCapacityTest, LearnsFromFullToEmptyInSteps) {
  JkCapacity c;
  EXPECT_FALSE(c.update(1, 0, 100, true, 100));
  flow(c, -76, 8);
  EXPECT_TRUE(c.update(1, 0, 5, true, 100));
  EXPECT_NEAR(c.measured(), 80, 0.2);
  EXPECT_NEAR(c.capacity(), 90, 0.2);  // At most 10 % by one cycle
  flow(c, 76 / JkCapacity::CHARGE_EFFICIENCY, 8);
  EXPECT_TRUE(c.update(1, 0, 100, true, 100));
  EXPECT_NEAR(c.measured(), 80, 0.2);
  EXPECT_NEAR(c.capacity(), 85, 0.2);
}

TEST(JkCapacityTest, NotFromAShortOrInterruptedOrSlowCycle) {
  JkCapacity c;
  c.update(1, 0, 100, true, 100);
  flow(c, -50, 5);
  EXPECT_FALSE(c.update(1, 0, 50, true, 100));
  c.update(1, 0, 100, true, 100);
  flow(c, -40, 4);
  flow(c, -1, 0.01f, false);
  flow(c, -40, 4);
  EXPECT_FALSE(c.update(1, 0, 5, true, 100));
  c.update(1, 0, 100, true, 100);
  flow(c, -90, 73);
  EXPECT_FALSE(c.update(1, 0, 5, true, 100));
  c.update(1, 0, 100, true, 100);
  flow(c, -20, 4);  // Would be 21 Ah out of 100: the setting or the sensor is wrong
  EXPECT_FALSE(c.update(1, 0, 5, true, 100));
  EXPECT_EQ(c.capacity(), 0);
}

TEST(JkBadWiresTest, NextToTheOthers) {
  JkReading r;
  r.seen = 0xFFFF;
  EXPECT_EQ(jk_bad_wires(r), 0u);  // Not measured
  for (int c = 0; c < 16; c++) {
    r.wire_mOhm[c] = 390 + c * 2;  // As such balancers do show
  }
  EXPECT_EQ(jk_bad_wires(r), 0u);
  r.wire_mOhm[4] = 1200;
  EXPECT_EQ(jk_bad_wires(r), 1u << 4);
  r.wire_warning = 1u << 7 | 1u << 20;  // Cell 21 isn't there
  EXPECT_EQ(jk_bad_wires(r), 1u << 4 | 1u << 7);
}
