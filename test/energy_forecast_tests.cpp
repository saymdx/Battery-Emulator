#include <gtest/gtest.h>

#include "../Software/src/devboard/utils/energy_forecast.h"

namespace {
// Tuesday 2026-12-22 00:00 in Kyiv
constexpr uint64_t TUESDAY = 1797890400;
constexpr uint64_t HOUR = 3600;

// Runs whole hours at a constant power, a minute at a time
int run(EnergyForecast& f, uint64_t from, int hours, int32_t power) {
  int saved = 0;
  for (uint64_t t = from; t < from + hours * HOUR; t += 60) {
    saved += f.add(t, power, 60000);
  }
  return saved;
}
}  // namespace

TEST(EnergyForecast, LocalTimeFollowsKyiv) {
  EXPECT_EQ(local_time_s(TUESDAY) % 86400, 0u);
  EXPECT_EQ(local_time_s(1774745999) - 1774745999, 7200u);   // 2026-03-29 00:59:59 UTC
  EXPECT_EQ(local_time_s(1774746000) - 1774746000, 10800u);  // 01:00:00
  EXPECT_EQ(local_time_s(1792889999) - 1792889999, 10800u);  // 2026-10-25 00:59:59 UTC
  EXPECT_EQ(local_time_s(1792890000) - 1792890000, 7200u);
  EXPECT_EQ(local_time_s(1798761600) - 1798761600, 7200u);  // 2027-01-01 00:00 UTC
  EXPECT_EQ(local_time_s(1735689600) - 1735689600, 7200u);  // 2025-01-01 00:00 UTC
}

TEST(EnergyForecast, HourIsFiledUnderItsOwnHourAndMixedByAThird) {
  EnergyForecast f;
  EXPECT_EQ(run(f, TUESDAY + 18 * HOUR, 1, -3000), 0);
  EXPECT_TRUE(f.add(TUESDAY + 19 * HOUR, -600, 1000));
  EXPECT_EQ(f.profile(false, 18), 3000);
  EXPECT_EQ(f.profile(true, 18), EnergyForecast::UNKNOWN);
  EXPECT_EQ(f.profile(false, 19), EnergyForecast::UNKNOWN);
  run(f, TUESDAY + 42 * HOUR, 1, -1500);
  f.add(TUESDAY + 43 * HOUR, 0, 1000);
  EXPECT_EQ(f.profile(false, 18), 2500);
}

TEST(EnergyForecast, WeekendHasItsOwnProfile) {
  EnergyForecast f;
  run(f, TUESDAY + 4 * 24 * HOUR + 9 * HOUR, 1, -2000);  // Saturday
  f.add(TUESDAY + 4 * 24 * HOUR + 10 * HOUR, 0, 1000);
  EXPECT_EQ(f.profile(true, 9), 2000);
  EXPECT_EQ(f.profile(false, 9), EnergyForecast::UNKNOWN);
}

TEST(EnergyForecast, ChargingIdleAndShortHoursSayNothing) {
  EnergyForecast f;
  run(f, TUESDAY + 12 * HOUR, 1, 1500);
  run(f, TUESDAY + 13 * HOUR, 1, 0);
  for (int i = 0; i < 20; i++) {
    f.add(TUESDAY + 14 * HOUR + 2400 + i * 60, -900, 60000);
  }
  f.add(TUESDAY + 15 * HOUR, 0, 1000);
  for (int h = 12; h < 15; h++) {
    EXPECT_EQ(f.profile(false, h), EnergyForecast::UNKNOWN);
  }
  EnergyForecast::Hour hours[EnergyForecast::HOURS_AHEAD];
  EXPECT_FALSE(f.ahead(TUESDAY + 15 * HOUR, hours));
}

TEST(EnergyForecast, FirstHourStandsInUntilOneIsComplete) {
  EnergyForecast f;
  EnergyForecast::Hour hours[EnergyForecast::HOURS_AHEAD];
  for (int i = 0; i < 9; i++) {
    f.add(TUESDAY + i * 60, -1000, 60000);
  }
  EXPECT_FALSE(f.ahead(TUESDAY + 540, hours));
  f.add(TUESDAY + 540, -1000, 60000);
  ASSERT_TRUE(f.ahead(TUESDAY + 600, hours));
  EXPECT_EQ(hours[0].watt, 1000);
  EXPECT_TRUE(hours[0].estimated);
}

TEST(EnergyForecast, AheadFillsGapsFromTheOtherKindOfDayAndThenTheAverage) {
  EnergyForecast f;
  run(f, TUESDAY + 18 * HOUR, 1, -3000);
  run(f, TUESDAY + 19 * HOUR, 1, -1000);
  f.add(TUESDAY + 20 * HOUR, 0, 1000);
  EnergyForecast::Hour hours[EnergyForecast::HOURS_AHEAD];
  ASSERT_TRUE(f.ahead(TUESDAY + 20 * HOUR + 1800, hours));
  EXPECT_EQ(hours[0].watt, 2000);  // 20:00, never measured
  EXPECT_TRUE(hours[0].estimated);
  EXPECT_EQ(hours[22].watt, 3000);  // Wednesday 18:00
  EXPECT_FALSE(hours[22].estimated);
  // Saturday 18:00, taken from the working days
  ASSERT_TRUE(f.ahead(TUESDAY + 4 * 24 * HOUR + 18 * HOUR, hours));
  EXPECT_EQ(hours[0].watt, 3000);
  EXPECT_TRUE(hours[0].estimated);
}

TEST(EnergyForecast, SurvivesSavingAndRefusesRubbish) {
  EnergyForecast f;
  run(f, TUESDAY + 7 * HOUR, 1, -2345);
  f.add(TUESDAY + 8 * HOUR, 0, 1000);
  EnergyForecast g;
  g.load(f.save().c_str());
  EXPECT_EQ(g.profile(false, 7), 2345);
  EXPECT_EQ(g.profile(true, 7), EnergyForecast::UNKNOWN);
  g.load("12");
  EXPECT_EQ(g.profile(false, 7), EnergyForecast::UNKNOWN);
  g.load("");
  EXPECT_EQ(g.profile(false, 7), EnergyForecast::UNKNOWN);
}
