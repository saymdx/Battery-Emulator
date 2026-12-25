#include "JK-LOGIC.h"
#include <math.h>

static constexpr float SELF_USE_A = 1.0f;        // What an inverter may take for itself at 0 A
static constexpr float TAPER_FLOOR_C = 0.02f;    // So that the charge ends instead of creeping
static constexpr float SILENT_LIMIT_MS = 10000;  // Then 0 A
static constexpr float SILENT_OPEN_MS = 60000;   // Then open
static constexpr float IGNORED_S = 60;
static constexpr float IDLE_OPEN_S = 15 * 60;
static constexpr float START_S = 120;
static constexpr float RETRY_S = 60 * 60;
static constexpr float OVER_FULL_V = 0.02f;  // Above 100 %: no charge at all, whatever the current
static constexpr float RAMP_S = 60;
static constexpr float SAG_V = 2.70f;
static constexpr float SAG_S = 5;
static constexpr float REST_S = 30 * 60;
static constexpr float KNOWN_BELOW = 40;  // At rest, and for LFP only where the voltage says something
// LFP cells further apart than this while charging near the top
static constexpr float UNEVEN_V = 0.050f;
static constexpr float UNEVEN_OVER_V = 0.030f;
static constexpr float UNEVEN_FROM_V = 3.40f;    // Lower down they are apart anyway
static constexpr float UNEVEN_WAIT_S = 30;       // Then the smallest current
static constexpr float UNEVEN_FULL_S = 30 * 60;  // And if that doesn't help, it counts as full

static float clamp(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static float least(float a, float b) {
  return a < b ? a : b;
}

struct Point {
  float V;
  float soc;
};

float JkLogic::soc_from_voltage(bool lfp, float V, const JkConfig& c) {
  // At rest. The ends come from the settings.
  static const Point LFP[] = {{3.20f, 12},  {3.25f, 20},  {3.28f, 30},  {3.295f, 40}, {3.305f, 50},
                              {3.315f, 60}, {3.325f, 70}, {3.335f, 80}, {3.36f, 90}};
  static const Point NMC[] = {{3.45f, 10}, {3.55f, 20}, {3.60f, 30}, {3.65f, 40}, {3.71f, 50},
                              {3.79f, 60}, {3.88f, 70}, {3.98f, 80}, {4.08f, 90}};
  const Point* table = lfp ? LFP : NMC;
  const int count = lfp ? sizeof(LFP) / sizeof(LFP[0]) : sizeof(NMC) / sizeof(NMC[0]);
  Point last = {c.v0, 0};
  if (V <= last.V) {
    return 0;
  }
  for (int i = -1; i <= count + 1; i++) {
    const Point p = i < 0        ? Point{c.v5, 5}
                    : i < count  ? table[i]
                    : i == count ? Point{c.taper_V, 95}
                                 : Point{c.full_V, 100};
    if (p.V <= last.V) {
      continue;  // A setting reaches into the table
    }
    if (V < p.V) {
      return last.soc + (p.soc - last.soc) * (V - last.V) / (p.V - last.V);
    }
    last = p;
  }
  return 100;
}

void JkLogic::clear_trip() {
  trip_ = JkOpen::None;
  ignored_s_ = 0;
}

bool JkLogic::start_inverter(uint32_t) {
  if (trip_ != JkOpen::None || !soc_known_ || out_.soc <= config.discharge_soc) {
    return false;
  }
  forced_s_ = START_S;
  return true;
}

const JkOutput& JkLogic::update(const JkInput& in) {
  float dt = started_ ? (in.now_ms - last_ms_) / 1000.0f : 0;
  dt = clamp(dt, 0, 5);
  last_ms_ = in.now_ms;
  started_ = true;
  update_soc(in, dt);
  update_contactors(in, dt);
  update_limits(in, dt);
  update_balancing(in, dt);
  return out_;
}

// True once the balancers had their time and the cells are still apart
bool JkLogic::too_uneven(const JkInput& in, bool charging, float dt) {
  const float spread = in.max_V - in.min_V;
  if (!config.lfp || full_ || in.max_V < UNEVEN_FROM_V - 0.04f || (uneven_ && spread < UNEVEN_OVER_V)) {
    uneven_ = false;
    uneven_s_ = 0;
    return false;
  }
  if (!charging) {
    return false;
  }
  if (!uneven_) {
    uneven_s_ = spread > UNEVEN_V && in.max_V >= UNEVEN_FROM_V ? uneven_s_ + dt : 0;
    if (uneven_s_ >= UNEVEN_WAIT_S) {
      uneven_ = true;
      uneven_s_ = 0;
    }
    return false;
  }
  uneven_s_ += dt;
  if (uneven_s_ < UNEVEN_FULL_S) {
    return false;
  }
  uneven_ = false;
  uneven_s_ = 0;
  return spread > UNEVEN_V;
}

void JkLogic::update_soc(const JkInput& in, float dt) {
  known_soc_ = -1;
  if (!in.complete || in.silent_ms > SILENT_LIMIT_MS) {
    return;
  }
  const bool sensor = config.has_sensor && in.sensor_ms <= SILENT_LIMIT_MS;
  const float I = sensor ? in.current_A : 0;
  // What the cell would read without the current: about 50 mV at 1C
  const float drop = I * 0.05f / config.capacity_Ah;
  const float low = soc_from_voltage(config.lfp, in.min_V - drop, config);
  const float high = soc_from_voltage(config.lfp, in.max_V - drop, config);
  // The highest cell decides at the top, the lowest at the bottom
  const float spread = clamp((high - low) / 100, 0, 0.99f);
  const float by_voltage = clamp(low / (1 - spread), 0, 100);

  if (!soc_known_) {
    const bool flat = config.lfp && by_voltage > 15 && by_voltage < 92;  // The voltage says little there
    const bool fits =
        kept_soc_ >= 0 && kept_soc_ <= 100 && fabsf(kept_soc_ - by_voltage) < (config.has_sensor && flat ? 60 : 10);
    out_.soc = fits ? kept_soc_ : by_voltage;
    soc_known_ = true;
  } else if (sensor) {
    out_.soc += I * dt / 36.0f / config.capacity_Ah * (I > 0 ? 0.99f : 1.0f);
    rest_s_ = fabsf(I) < 0.02f * config.capacity_Ah ? rest_s_ + dt : 0;
    const bool readable = !config.lfp || by_voltage < 12 || by_voltage > 95;
    if (rest_s_ > REST_S && readable) {
      out_.soc += clamp(by_voltage - out_.soc, -dt / 30, dt / 30);  // 1 % in 30 s
      known_soc_ = low < KNOWN_BELOW ? low : -1;
    }
    if (low <= 5 && I <= 0 && I > -0.1f * config.capacity_Ah) {
      known_soc_ = low;
    }
  } else if (!full_ || by_voltage < (config.lfp ? 80 : config.recharge_soc)) {
    // Not to jump with every load. A full LFP cell settles far below its full voltage by itself.
    out_.soc += clamp(by_voltage - out_.soc, -dt / 20, dt / 20);
  }

  // Counting may be off, the ends are not
  // With a large current the voltage is reached long before the charge
  const bool uneven = too_uneven(in, !sensor || I > 0, dt);
  const bool charged = in.max_V >= config.full_V && I <= 1.2f * config.taper_C * config.capacity_Ah;
  if (charged && sensor) {
    known_soc_ = 100;
  }
  if (uneven || charged) {
    out_.soc = 100;
    full_ = true;
  } else if (!full_ && out_.soc > 99.5f) {
    out_.soc = 99.5f;  // Not full before a cell says so
  }
  if (full_ && out_.soc <= config.recharge_soc) {
    full_ = false;
  }
  const bool large_load = I < -0.2f * config.capacity_Ah;
  low_s_ = in.min_V < config.v0 ? low_s_ + dt : 0;
  if (in.min_V < SAG_V || low_s_ > SAG_S || (in.min_V < config.v0 && sensor && !large_load)) {
    empty_ = true;
  } else if (empty_ && in.min_V > config.v5 + 0.05f) {
    empty_ = false;
  }
  if (empty_) {
    out_.soc = 0;
  } else if (in.min_V <= config.v5 && !large_load && out_.soc > config.stop_soc) {
    out_.soc = least(out_.soc, soc_from_voltage(config.lfp, in.min_V, config));
  }
  out_.soc = clamp(out_.soc, 0, 100);
}

void JkLogic::update_limits(const JkInput& in, float dt) {
  float charge = in.max_charge_A;
  float discharge = in.max_discharge_A;
  JkReason why_charge = JkReason::None;
  JkReason why_discharge = JkReason::None;
  auto limit = [](float& value, JkReason& reason, float to, JkReason why) {
    if (to < value) {
      value = to;
      reason = why;
    }
  };

  // Charge, by the state of charge and by the highest cell: the smaller one
  const float taper = config.taper_C * config.capacity_Ah;
  const float floor = TAPER_FLOOR_C * config.capacity_Ah;
  const bool tapering = out_.soc >= config.taper_soc || in.max_V >= config.taper_V;
  if (out_.soc >= config.taper_soc) {
    const float part = clamp((100 - out_.soc) / (100 - config.taper_soc), 0, 1);
    limit(charge, why_charge, part * taper > floor ? part * taper : floor, JkReason::Soc);
  }
  if (in.max_V >= config.taper_V) {
    const float part = clamp((config.full_V - in.max_V) / (config.full_V - config.taper_V), 0, 1);
    limit(charge, why_charge, part * taper > floor ? part * taper : floor, JkReason::CellHigh);
  }
  if (in.max_V >= config.full_V + OVER_FULL_V) {
    limit(charge, why_charge, 0, JkReason::CellHigh);
  }
  if (uneven_) {
    limit(charge, why_charge, floor, JkReason::Uneven);
  }
  if (full_) {
    limit(charge, why_charge, 0, JkReason::Full);
  }

  // Discharge
  if (out_.soc < config.discharge_soc) {
    const float part = clamp((out_.soc - config.stop_soc) / (config.discharge_soc - config.stop_soc), 0, 1);
    limit(discharge, why_discharge, part * in.max_discharge_A, JkReason::Soc);
  }
  if (empty_) {
    limit(discharge, why_discharge, 0, JkReason::Empty);
  }

  // Cells far apart
  if (in.complete && (in.max_V - in.min_V) * 1000 > config.imbalance_mV) {
    imbalance_s_ += dt;
    if (out_.soc < 50) {
      limit(discharge, why_discharge, 0, JkReason::Imbalance);
    } else {
      limit(charge, why_charge, imbalance_s_ > 5 * 60 ? least(floor, 0.2f * in.max_charge_A) : 0.2f * in.max_charge_A,
            JkReason::Imbalance);
    }
  } else {
    imbalance_s_ = 0;
  }
  if (in.group_dT_C > 5) {
    limit(charge, why_charge, 0.2f * in.max_charge_A, JkReason::GroupTemperature);
  }

  // From full to the taper in a minute instead of at once. Only for the taper, the rest acts at once.
  if (!ramp_known_ || charge >= charge_ramp_A_ || !tapering || charge <= floor || in.max_V >= config.taper_V ||
      why_charge == JkReason::Imbalance || why_charge == JkReason::GroupTemperature) {
    charge_ramp_A_ = charge;
    ramp_known_ = in.complete;
  } else {
    const float step = in.max_charge_A / RAMP_S * dt;
    charge_ramp_A_ = charge_ramp_A_ - step > charge ? charge_ramp_A_ - step : charge;
    if (charge_ramp_A_ > charge) {
      charge = charge_ramp_A_;
      why_charge = JkReason::Ramp;
    }
  }

  // Nothing at all
  JkReason nothing = JkReason::None;
  if (trip_ != JkOpen::None) {
    nothing = JkReason::Tripped;
  } else if (!in.complete) {
    nothing = JkReason::Waiting;
  } else if (in.silent_ms > SILENT_LIMIT_MS) {
    nothing = JkReason::Silent;
  } else if (config.has_sensor && in.sensor_ms > SILENT_LIMIT_MS) {
    nothing = JkReason::SensorSilent;
  }
  if (nothing != JkReason::None) {
    charge = discharge = 0;
    why_charge = why_discharge = nothing;
  }
  out_.charge_A = charge;
  out_.discharge_A = discharge;
  out_.charge_reason = why_charge;
  out_.discharge_reason = why_discharge;
}

void JkLogic::update_contactors(const JkInput& in, float dt) {
  const bool fresh = in.complete && in.silent_ms <= SILENT_LIMIT_MS;

  // Dangerous: at once, and it stays
  if (fresh && trip_ == JkOpen::None) {
    if (in.max_V > config.trip_high_V()) {
      trip_ = JkOpen::CellHigh;
    } else if (in.min_V < JkConfig::TRIP_LOW_V) {
      trip_ = JkOpen::CellLow;
    }
  }

  const bool empty = soc_known_ && out_.soc <= config.stop_soc;
  const bool sensor = config.has_sensor && in.sensor_ms <= SILENT_LIMIT_MS;

  // The inverter was told 0 A in the last round and before
  const bool charged = out_.charge_A <= 0 && in.current_A > SELF_USE_A;
  const bool discharged = out_.discharge_A <= 0 && in.current_A < -SELF_USE_A;
  ignored_s_ = in.contactors_closed && sensor && (charged || discharged) ? ignored_s_ + dt : 0;
  if (ignored_s_ > IGNORED_S && trip_ == JkOpen::None) {
    ignored_s_ = 0;
    if (discharged && empty) {
      empty_open_ = true;  // Not for good: the sun has to be able to charge it
      retry_s_ = 0;
    } else {
      trip_ = JkOpen::Ignored;
    }
  }

  const bool signal_new = in.inverter_alive && !signal_was_;
  signal_was_ = in.inverter_alive;

  // Nobody there
  const bool was_forced = forced_s_ > 0;
  forced_s_ = forced_s_ > dt ? forced_s_ - dt : 0;
  if (in.inverter_alive || (sensor && fabsf(in.current_A) > 0.2f) || forced_s_ > 0) {
    idle_s_ = 0;
    no_inverter_open_ = false;
  } else {
    idle_s_ = was_forced ? IDLE_OPEN_S : idle_s_ + dt;
    if (idle_s_ >= IDLE_OPEN_S) {
      idle_s_ = IDLE_OPEN_S;
      no_inverter_open_ = true;
    }
  }

  // Empty, and closed again for an inverter to charge it
  if (!empty) {
    empty_open_ = trying_ = false;
  } else {
    if (empty_open_ && in.inverter_alive) {
      retry_s_ += dt;
    }
    if (signal_new ? !in.contactors_closed : empty_open_ && retry_s_ >= RETRY_S) {
      empty_open_ = false;
      trying_ = true;
      empty_wait_s_ = START_S;
      retry_s_ = 0;
    } else if (trying_ && in.contactors_closed && sensor) {
      if (in.current_A > 0.2f) {
        trying_ = false;
      } else if ((empty_wait_s_ -= dt) <= 0) {
        trying_ = false;
        empty_open_ = true;
      }
    }
  }

  if (trip_ != JkOpen::None) {
    out_.open = trip_;
  } else if (!in.complete) {
    out_.open = JkOpen::Waiting;
  } else if (in.silent_ms > SILENT_OPEN_MS) {
    out_.open = JkOpen::Silent;
  } else if (config.has_sensor && in.sensor_ms > SILENT_OPEN_MS) {
    out_.open = JkOpen::SensorSilent;
  } else if (!in.contactors_closed && (!fresh || (config.has_sensor && in.sensor_ms > SILENT_LIMIT_MS))) {
    out_.open = JkOpen::Waiting;  // Not to close on old numbers
  } else if (empty_open_) {
    out_.open = JkOpen::Empty;
  } else if (no_inverter_open_) {
    out_.open = JkOpen::NoInverter;
  } else {
    out_.open = JkOpen::None;
  }
}

void JkLogic::update_balancing(const JkInput& in, float dt) {
  const uint16_t spread = (uint16_t)clamp((in.max_V - in.min_V) * 1000, 0, 65535);
  if (!in.complete || spread <= 20) {
    boost_ = false;
    spread_s_ = 0;
    spread_from_mV_ = spread;
  } else if (spread + 5 < spread_from_mV_) {  // It helps
    spread_from_mV_ = spread;
    spread_s_ = 0;
  } else if (in.max_V >= config.balance_start_V) {
    spread_from_mV_ = spread_from_mV_ == 0 ? spread : spread_from_mV_;
    spread_s_ += dt;
    boost_ = boost_ || spread_s_ > config.balance_wait_min * 60.0f;
  }
  out_.balance_A = in.complete ? (boost_ || uneven_ ? config.balance_high_A : config.balance_A) : 0;
}
