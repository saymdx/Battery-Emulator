#include "lfp_limits.h"

// Less at once. More by 1 % a second: the cells recover as soon as the current falls, it would swing otherwise
static uint8_t slowly_up(uint8_t from, uint8_t to) {
  return to > from ? from + 1 : to;
}

void LfpLimits::update(const LfpInput& in) {
  if (in.min_mV == 0 || in.max_mV < in.min_mV) {
    *this = LfpLimits();  // The cells aren't known
    return;
  }
  const uint16_t apart_mV = in.max_mV - in.min_mV;
  uint8_t charge = 100;
  LfpReason reason = LfpReason::None;
  auto limit = [&charge, &reason](uint8_t to, LfpReason why) {
    if (to < charge) {
      charge = to;
      reason = why;
    }
  };

  if (in.max_mV >= TAPER_TO_MV) {
    limit(0, LfpReason::CellHigh);
  } else if (in.max_mV > TAPER_FROM_MV) {
    limit((TAPER_TO_MV - in.max_mV) * 100 / (TAPER_TO_MV - TAPER_FROM_MV), LfpReason::CellHigh);
  }

  if (uneven_) {
    uneven_ = apart_mV >= UNEVEN_OVER_MV && in.max_mV >= UNEVEN_FROM_MV - 40;
  } else if (apart_mV > UNEVEN_MV && in.max_mV >= UNEVEN_FROM_MV && in.current_dA > 0) {
    uneven_ = ++uneven_s_ >= UNEVEN_WAIT_S;
  } else {
    uneven_s_ = 0;
  }
  if (uneven_) {
    uneven_s_ = 0;
    limit(0, LfpReason::Uneven);
  }

  if (apart_mV > (imbalance_ ? IMBALANCE_OVER_MV : IMBALANCE_MV)) {
    if (imbalance_s_ < IMBALANCE_LONG_S) {
      imbalance_s_++;
    }
    imbalance_ = imbalance_ || imbalance_s_ >= IMBALANCE_WAIT_S;
  } else {
    imbalance_ = false;
    imbalance_s_ = 0;
  }
  low_ = in.soc_pptt < 5000;
  if (imbalance_ && !low_) {
    limit(imbalance_s_ >= IMBALANCE_LONG_S ? 0 : REDUCED, LfpReason::Imbalance);
  }

  spread_ = in.spread_dC > (spread_ ? SPREAD_OVER_DC : SPREAD_DC);
  if (spread_) {
    limit(REDUCED, LfpReason::Temperature);
  }

  charge_ = slowly_up(charge_, charge);
  cells_discharge_ = slowly_up(cells_discharge_, no_discharge() ? 0 : 100);

  discharge_ = 100;
  if (in.soc_pptt <= DISCHARGE_STOP_PPTT) {
    discharge_ = 0;
  } else if (in.soc_pptt < DISCHARGE_FULL_PPTT) {
    discharge_ = (in.soc_pptt - DISCHARGE_STOP_PPTT) * 100 / (DISCHARGE_FULL_PPTT - DISCHARGE_STOP_PPTT);
  }
  if (discharge_ < 100 && reason == LfpReason::None) {
    reason = LfpReason::NearlyEmpty;
  }
  if (cells_discharge_ < discharge_) {
    discharge_ = cells_discharge_;
  }
  if (no_discharge()) {
    reason = LfpReason::Imbalance;
  }
  reason_ = reason;
}
