#include <gtest/gtest.h>
#include <algorithm>
#include <string>

#include "../../Software/src/battery/JK-LOGIC.h"

namespace {

class JkLogicTest : public ::testing::Test {
 protected:
  JkLogic jk;
  JkInput in;

  void SetUp() override {
    jk.config.has_sensor = true;
    in.complete = true;
    in.max_charge_A = in.max_discharge_A = 100;
    in.inverter_alive = in.contactors_closed = true;
    cells(3.30f);
  }
  void nmc() {
    jk.config.lfp = false;
    jk.config.taper_soc = 90;
    jk.config.taper_V = 4.10f;
    jk.config.full_V = 4.15f;
  }
  void cells(float low, float high = 0) {
    in.min_V = low;
    in.max_V = high > 0 ? high : low;
  }
  const JkOutput& run(int seconds = 1) {
    for (int i = 0; i < seconds; i++) {
      in.now_ms += 1000;
      jk.update(in);
    }
    return jk.output();
  }
  const JkOutput& start(float soc) {
    jk.restore_soc(soc);
    return run();
  }
};

TEST_F(JkLogicTest, FullCurrentInTheMiddle) {
  const auto& o = start(60);
  EXPECT_NEAR(o.soc, 60, 0.1);
  EXPECT_EQ(o.charge_A, 100);
  EXPECT_EQ(o.discharge_A, 100);
  EXPECT_EQ(o.open, JkOpen::None);
}

TEST_F(JkLogicTest, VoltageEnds) {
  JkConfig c;
  EXPECT_EQ(JkLogic::soc_from_voltage(true, 2.80f, c), 0);
  EXPECT_NEAR(JkLogic::soc_from_voltage(true, 3.00f, c), 5, 0.1);
  EXPECT_NEAR(JkLogic::soc_from_voltage(true, 3.45f, c), 95, 0.1);
  EXPECT_EQ(JkLogic::soc_from_voltage(true, 3.50f, c), 100);
  for (bool lfp : {true, false}) {
    c.taper_V = lfp ? 3.45f : 4.10f;
    c.full_V = lfp ? 3.50f : 4.15f;
    for (float v = 2.7f; v < 4.2f; v += 0.001f) {
      EXPECT_GE(JkLogic::soc_from_voltage(lfp, v + 0.001f, c), JkLogic::soc_from_voltage(lfp, v, c));
    }
  }
}

TEST_F(JkLogicTest, ChargeTapersFrom90) {
  cells(3.34f);
  EXPECT_NEAR(start(95).charge_A, 5, 0.1);  // Half of 0.1C
  EXPECT_EQ(jk.output().charge_reason, JkReason::Soc);
}

TEST_F(JkLogicTest, StepToTheTaperTakesAMinute) {
  cells(3.34f);
  in.current_A = 100;
  start(89.99f);
  float before = 100;
  for (int i = 0; i < 70; i++) {
    const float now = run().charge_A;
    EXPECT_GE(now, before - 2);
    before = now;
  }
  EXPECT_LE(before, 10);
}

TEST_F(JkLogicTest, FullStopsAndStartsAgainFrom95) {
  cells(3.45f, 3.51f);
  in.current_A = 2;
  const auto& o = start(98);
  EXPECT_EQ(o.soc, 100);
  EXPECT_EQ(o.charge_A, 0);
  cells(3.36f);
  in.current_A = -20;
  run(300);
  EXPECT_LT(o.soc, 99);
  EXPECT_EQ(o.charge_A, 0);
  run(700);
  EXPECT_LT(o.soc, 95);
  EXPECT_GT(o.charge_A, 0);
}

TEST_F(JkLogicTest, HighVoltageWithLargeCurrentIsNotFull) {
  start(60);
  cells(3.45f, 3.51f);
  in.current_A = 100;
  const auto& o = run();
  EXPECT_LT(o.soc, 61);
  EXPECT_LE(o.charge_A, 2.01f);
  cells(3.45f, 3.53f);
  EXPECT_EQ(run().charge_A, 0);
}

TEST_F(JkLogicTest, DischargeTapersTo5) {
  cells(3.15f);
  EXPECT_NEAR(start(7.5).discharge_A, 50, 1);
}

TEST_F(JkLogicTest, SagIsAllowedForFiveSeconds) {
  start(50);
  cells(2.75f);
  in.current_A = -90;
  EXPECT_GT(run(4).soc, 40);
  EXPECT_EQ(run(4).soc, 0);
  EXPECT_EQ(jk.output().discharge_A, 0);
}

TEST_F(JkLogicTest, DangerousVoltagesLatch) {
  start(50);
  cells(3.30f, 3.71f);
  EXPECT_EQ(run().open, JkOpen::CellHigh);
  EXPECT_EQ(jk.output().charge_A, 0);
  cells(3.30f);
  EXPECT_EQ(run(100).open, JkOpen::CellHigh);
  jk.clear_trip();
  EXPECT_EQ(run().open, JkOpen::None);
  cells(2.49f, 3.0f);
  EXPECT_EQ(run().open, JkOpen::CellLow);
}

TEST_F(JkLogicTest, NmcLimits) {
  nmc();
  cells(3.71f);
  EXPECT_NEAR(start(-1).soc, 50, 0.1);
  cells(4.0f, 4.24f);
  EXPECT_EQ(run().open, JkOpen::None);
  cells(4.0f, 4.26f);
  EXPECT_EQ(run().open, JkOpen::CellHigh);
}

TEST_F(JkLogicTest, SilentBalancer) {
  start(50);
  in.silent_ms = 11000;
  EXPECT_EQ(run().discharge_A, 0);
  EXPECT_EQ(jk.output().charge_reason, JkReason::Silent);
  EXPECT_EQ(jk.output().open, JkOpen::None);
  in.silent_ms = 61000;
  EXPECT_EQ(run().open, JkOpen::Silent);
  in.contactors_closed = false;
  in.silent_ms = 20000;
  EXPECT_NE(run().open, JkOpen::None);
  in.silent_ms = 0;
  EXPECT_EQ(run().open, JkOpen::None);
  EXPECT_EQ(jk.output().charge_A, 100);
}

TEST_F(JkLogicTest, SilentSensor) {
  start(50);
  in.sensor_ms = 11000;
  EXPECT_EQ(run().charge_reason, JkReason::SensorSilent);
  in.sensor_ms = 61000;
  EXPECT_EQ(run().open, JkOpen::SensorSilent);
}

TEST_F(JkLogicTest, IncompleteNeverCloses) {
  in.complete = false;
  EXPECT_EQ(start(50).open, JkOpen::Waiting);
  EXPECT_EQ(jk.output().charge_A, 0);
}

TEST_F(JkLogicTest, IgnoredZeroOpens) {
  cells(3.45f, 3.51f);
  in.current_A = 5;
  start(98);
  EXPECT_EQ(run(50).open, JkOpen::None);
  EXPECT_EQ(run(20).open, JkOpen::Ignored);
  in.current_A = 0;
  EXPECT_EQ(run(100).open, JkOpen::Ignored);
}

TEST_F(JkLogicTest, OwnUseIsAllowed) {
  cells(3.02f);
  in.current_A = -0.8f;
  start(5);
  EXPECT_EQ(run(300).open, JkOpen::None);
}

TEST_F(JkLogicTest, EmptyTriesAgainWithANewSignalAndHourly) {
  cells(3.0f);
  in.current_A = -3;
  start(4);
  EXPECT_EQ(run(70).open, JkOpen::Empty);
  in.contactors_closed = false;
  in.current_A = 0;
  EXPECT_EQ(run(1000).open, JkOpen::Empty);
  in.inverter_alive = false;
  run(5);
  in.inverter_alive = true;
  EXPECT_EQ(run().open, JkOpen::None);
  in.contactors_closed = true;
  EXPECT_EQ(run(110).open, JkOpen::None);
  EXPECT_EQ(run(20).open, JkOpen::Empty);
  in.contactors_closed = false;
  EXPECT_EQ(run(3000).open, JkOpen::Empty);
  EXPECT_EQ(run(601).open, JkOpen::None);
  in.contactors_closed = true;
  in.current_A = 10;
  EXPECT_EQ(run(300).open, JkOpen::None);
}

TEST_F(JkLogicTest, NoInverter) {
  start(50);
  in.inverter_alive = false;
  EXPECT_EQ(run(890).open, JkOpen::None);
  EXPECT_EQ(run(20).open, JkOpen::NoInverter);
  in.contactors_closed = false;
  EXPECT_TRUE(jk.start_inverter(in.now_ms));
  EXPECT_EQ(run(100).open, JkOpen::None);
  EXPECT_EQ(run(30).open, JkOpen::NoInverter);
  in.inverter_alive = true;
  EXPECT_EQ(run().open, JkOpen::None);
}

TEST_F(JkLogicTest, InverterIsNotStartedFromAnEmptyBattery) {
  cells(3.10f);
  start(8);
  EXPECT_FALSE(jk.start_inverter(in.now_ms));
}

TEST_F(JkLogicTest, Imbalance) {
  cells(3.10f, 3.32f);
  start(40);
  EXPECT_EQ(jk.output().discharge_A, 0);
  EXPECT_EQ(jk.output().charge_A, 100);
  jk = JkLogic();
  cells(3.25f, 3.46f);
  start(-1);
  EXPECT_GT(jk.output().soc, 50);
  EXPECT_LE(jk.output().charge_A, 20);
  EXPECT_EQ(jk.output().discharge_A, 100);
  EXPECT_LE(run(301).charge_A, 2.01f);
}

TEST_F(JkLogicTest, UnevenCellsSlowTheChargeThenEndIt) {
  in.current_A = 5;
  start(80);
  cells(3.36f, 3.42f);
  EXPECT_GT(run(25).charge_A, 50);
  const auto& o = run(70);
  EXPECT_NEAR(o.charge_A, 2, 0.01);
  EXPECT_EQ(o.charge_reason, JkReason::Uneven);
  EXPECT_NEAR(o.balance_A, 2, 0.001);
  in.current_A = 2;
  EXPECT_LT(run(1700).soc, 90);
  EXPECT_EQ(run(60).soc, 100);
  EXPECT_EQ(o.charge_A, 0);
  EXPECT_EQ(o.open, JkOpen::None);
}

TEST_F(JkLogicTest, UnevenCellsThatComeTogetherGoOn) {
  in.current_A = 2;
  start(80);
  cells(3.36f, 3.42f);
  run(1000);
  cells(3.39f, 3.415f);
  const auto& o = run(100);
  EXPECT_GT(o.charge_A, 50);
  EXPECT_LT(o.soc, 90);
}

TEST_F(JkLogicTest, UnevenCellsDoNotMatterElsewhere) {
  in.current_A = 5;
  start(20);
  cells(3.10f, 3.25f);  // Low down
  EXPECT_LT(run(3000).soc, 30);
  EXPECT_NE(jk.output().charge_reason, JkReason::Uneven);
  cells(3.36f, 3.42f);
  in.current_A = -5;  // Not charging
  EXPECT_LT(run(3000).soc, 30);
  cells(3.36f, 3.42f);
  in.current_A = 5;
  run(20);
  cells(3.40f, 3.42f);  // Only a moment
  run(5);
  EXPECT_NE(jk.output().charge_reason, JkReason::Uneven);
  nmc();
  cells(3.70f, 3.80f);
  run(3000);
  EXPECT_NE(jk.output().charge_reason, JkReason::Uneven);
}

TEST_F(JkLogicTest, Counting) {
  start(50);
  in.current_A = -100;
  EXPECT_NEAR(run(360).soc, 40, 0.3);
  in.current_A = 100;
  EXPECT_NEAR(run(360).soc, 49.9, 0.3);
}

TEST_F(JkLogicTest, BalancingCurrentRisesOnlyIfItDoesNotHelp) {
  cells(3.38f, 3.42f);
  EXPECT_NEAR(start(90).balance_A, 0.3, 0.001);
  EXPECT_NEAR(run(1790).balance_A, 0.3, 0.001);
  EXPECT_NEAR(run(20).balance_A, 2, 0.001);
  cells(3.41f, 3.42f);
  EXPECT_NEAR(run().balance_A, 0.3, 0.001);
}

// A whole charge with a simple cell: the voltage is that of the table plus the drop.
// With a counter that starts 3 % too high the end takes longer, at the smallest current, but it is reached.
TEST_F(JkLogicTest, WholeChargeReachesFull) {
  for (bool lfp : {true, false}) {
    for (float error : {0.0f, 3.0f}) {
      jk = JkLogic();
      jk.config.has_sensor = true;
      if (!lfp) {
        nmc();
      }
      float real = 70;
      float v = 2.8f;
      in.current_A = 0;
      jk.restore_soc(real + error);
      int s = 0;
      int taper_from = 0;
      float highest = 0;
      for (; s < 10 * 3600 && jk.output().soc < 100; s++) {
        while (JkLogic::soc_from_voltage(lfp, v, jk.config) < real && v < 4.3f) {
          v += 0.0005f;
        }
        cells(v + in.current_A * 0.0005f);
        run();
        highest = std::max(highest, in.max_V);
        taper_from = taper_from == 0 && real >= jk.config.taper_soc ? s : taper_from;
        in.current_A = jk.output().charge_A;
        real = std::min(100.0f, real + in.current_A / 3600);
      }
      const float hours = (s - taper_from) / 3600.0f;
      SCOPED_TRACE(std::string(lfp ? "LFP" : "NMC") + ", error " + std::to_string(error) + ", hours " +
                   std::to_string(hours));
      EXPECT_EQ(jk.output().soc, 100);
      EXPECT_GT(real, 97);
      EXPECT_LT(hours, (lfp ? 4.1f : 2.8f) + error / 2);  // 1 % at 0.02C is half an hour
      EXPECT_LT(highest, jk.config.full_V + 0.03f);
      EXPECT_EQ(jk.output().open, JkOpen::None);
    }
  }
}

TEST_F(JkLogicTest, VoltageTellsTheChargeOnlyAtTheEnds) {
  start(60);
  EXPECT_LT(jk.known_soc(), 0);
  cells(3.50f);
  in.current_A = 5;
  run();
  EXPECT_EQ(jk.known_soc(), 100);
  cells(3.30f);
  in.current_A = -20;
  run();
  EXPECT_LT(jk.known_soc(), 0);
  cells(2.99f);
  run();  // 20 A is a load that hides the voltage at rest
  EXPECT_LT(jk.known_soc(), 0);
  in.current_A = -3;
  run();
  EXPECT_GE(jk.known_soc(), 4);
  EXPECT_LE(jk.known_soc(), 5);
}

TEST_F(JkLogicTest, FullByUnevenCellsIsNoMeasureOfTheCapacity) {
  start(85);
  in.current_A = 5;
  cells(3.36f, 3.42f);
  for (int i = 0; i < 40 * 60 && !jk.full(); i++) {
    run();
    EXPECT_LT(jk.known_soc(), 0);
  }
  EXPECT_TRUE(jk.full());
}

}  // namespace
