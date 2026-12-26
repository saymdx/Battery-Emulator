#ifndef LFP_LIMITS_H
#define LFP_LIMITS_H

#include <stdint.h>

/* What the cells of an LFP pack leave of its currents, on top of what its BMS and the temperature allow. The state of
   charge an LFP battery reports is often off, the cells are not. Numbers in, numbers out, once a second.
   The JK balancer battery has the same rules, and more of them, in JK-LOGIC. */

struct LfpInput {
  uint16_t max_mV = 0;
  uint16_t min_mV = 0;
  uint16_t soc_pptt = 5000;  // The real one
  int16_t current_dA = 0;    // Positive = charging
  int16_t spread_dC = 0;     // Between the warmest and the coldest sensor
};

// Also the data of EVENT_LFP_LIMITS_CURRENT
enum class LfpReason : uint8_t {
  None = 0,
  CellHigh = 1,
  Uneven = 2,       // Nearly full, and the cells drift apart
  Imbalance = 3,    // Far apart, wherever
  Temperature = 4,  // Parts of the pack are much warmer than others
  NearlyEmpty = 5,
};

class LfpLimits {
 public:
  static constexpr uint16_t TAPER_FROM_MV = 3450;
  static constexpr uint16_t TAPER_TO_MV = 3500;
  static constexpr uint16_t UNEVEN_FROM_MV = 3400;  // Lower down they are apart anyway
  static constexpr uint16_t UNEVEN_MV = 50;
  static constexpr uint16_t UNEVEN_OVER_MV = 30;
  static constexpr uint8_t UNEVEN_WAIT_S = 30;
  static constexpr uint16_t IMBALANCE_MV = 200;
  static constexpr uint16_t IMBALANCE_OVER_MV = 150;
  static constexpr uint8_t IMBALANCE_WAIT_S = 5;  // Longer than a short load
  static constexpr uint16_t IMBALANCE_LONG_S = 5 * 60;
  static constexpr int16_t SPREAD_DC = 50;
  static constexpr int16_t SPREAD_OVER_DC = 40;
  static constexpr uint8_t REDUCED = 20;
  static constexpr uint16_t DISCHARGE_FULL_PPTT = 1000;
  static constexpr uint16_t DISCHARGE_STOP_PPTT = 500;
  static constexpr float SMALLEST_C =
      0.02f;  // The charge goes on with this, so that the battery gets full and balances

  void update(const LfpInput& in);

  // In percent of the largest current the user has set. Charging: 0 is the smallest current, not 0 A.
  uint8_t charge() const { return charge_; }
  uint8_t discharge() const { return discharge_; }
  // 0 A, and not only because the battery is nearly empty
  bool no_discharge() const { return imbalance_ && low_; }
  LfpReason reason() const { return reason_; }

 private:
  uint8_t charge_ = 100;
  uint8_t discharge_ = 100;
  uint8_t cells_discharge_ = 100;
  LfpReason reason_ = LfpReason::None;
  bool uneven_ = false;
  uint8_t uneven_s_ = 0;
  bool imbalance_ = false;
  bool low_ = false;
  uint16_t imbalance_s_ = 0;
  bool spread_ = false;
};

#endif
