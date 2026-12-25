#ifndef JK_LOGIC_H
#define JK_LOGIC_H

#include <stdint.h>

/* The part of the JK balancer battery that decides: state of charge, allowed currents, contactors and
   how hard to balance. Numbers in, numbers out, so the host tests can run it without a board. */

struct JkConfig {
  bool lfp = true;
  float capacity_Ah = 100;
  float taper_soc = 90;      // Full charge current up to here
  float taper_C = 0.1f;      // Then this share of the capacity, falling to nothing at 100 %
  float taper_V = 3.45f;     // The same by the highest cell...
  float full_V = 3.50f;      // ...which is 100 % at this voltage
  float recharge_soc = 95;   // Charges again from here once it was full
  float discharge_soc = 10;  // Full discharge current down to here
  float stop_soc = 5;        // Nothing below
  float v5 = 3.00f;          // Lowest cell at 5 % and at 0 %, without a large load
  float v0 = 2.80f;
  float imbalance_mV = 200;
  float balance_A = 0.3f;
  float balance_high_A = 2.0f;
  float balance_wait_min = 30;
  float balance_start_V = 3.40f;  // The balancers do nothing below
  bool has_sensor = false;        // A current sensor is configured
  float trip_high_V() const { return lfp ? 3.70f : 4.25f; }
  static constexpr float TRIP_LOW_V = 2.50f;
};

struct JkInput {
  uint32_t now_ms = 0;
  bool complete = false;   // Every balancer has sent all the cells it should have
  uint32_t silent_ms = 0;  // Since the balancer heard longest ago
  uint32_t sensor_ms = 0;  // Since the current sensor was heard
  float min_V = 0;
  float max_V = 0;
  float current_A = 0;     // Positive = charging. 0 without a sensor
  float group_dT_C = 0;    // Between the warmest and the coldest group
  float max_charge_A = 0;  // The user's
  float max_discharge_A = 0;
  bool inverter_alive = false;
  bool contactors_closed = false;
};

enum class JkReason : uint8_t {
  None,
  Waiting,  // Not all the balancers or cells are there yet
  Silent,   // A balancer stopped sending
  SensorSilent,
  Soc,
  CellHigh,
  Full,
  Empty,
  Imbalance,
  GroupTemperature,
  Ramp,
  Tripped,
  Uneven,  // Nearly full LFP cells drift apart: slowly, so that the balancers can keep up
};

enum class JkOpen : uint8_t {
  None,
  Waiting,
  CellHigh,  // Stays open until the user allows it
  CellLow,   // The same
  Ignored,   // The inverter doesn't keep to 0 A. The same, but an empty battery counts as Empty
  Silent,    // Closes again by itself when the data is back
  SensorSilent,
  NoInverter,  // Neither a signal nor a current. Closes when a signal appears
  Empty,       // Tries again with a new signal or once an hour: the charging has to start in 2 minutes
};

struct JkOutput {
  float soc = 0;
  float charge_A = 0;
  float discharge_A = 0;
  JkReason charge_reason = JkReason::Waiting;
  JkReason discharge_reason = JkReason::Waiting;
  JkOpen open = JkOpen::Waiting;  // None: the contactors may be closed
  float balance_A = 0;            // 0: leave it as it is
};

class JkLogic {
 public:
  JkConfig config;

  // Once a second
  const JkOutput& update(const JkInput& in);
  const JkOutput& output() const { return out_; }
  bool full() const { return full_; }
  // The state of charge when the voltage alone tells it at this moment, otherwise negative
  float known_soc() const { return known_soc_; }

  // The state of charge kept from before a restart. Taken only if the voltages don't contradict it.
  void restore_soc(float soc) { kept_soc_ = soc; }
  // The user has looked at the battery and allows the contactors again
  void clear_trip();
  // Closes for 2 minutes without a signal, so that an inverter living on the battery can start
  bool start_inverter(uint32_t now_ms);

  static float soc_from_voltage(bool lfp, float cell_V, const JkConfig& config);

 private:
  void update_soc(const JkInput& in, float dt_s);
  bool too_uneven(const JkInput& in, bool charging, float dt_s);
  void update_limits(const JkInput& in, float dt_s);
  void update_contactors(const JkInput& in, float dt_s);
  void update_balancing(const JkInput& in, float dt_s);

  JkOutput out_;
  uint32_t last_ms_ = 0;
  bool started_ = false;
  bool soc_known_ = false;
  float kept_soc_ = -1;
  float rest_s_ = 0;
  float known_soc_ = -1;
  bool full_ = false;
  bool uneven_ = false;
  float uneven_s_ = 0;
  bool empty_ = false;
  float low_s_ = 0;
  float imbalance_s_ = 0;
  float charge_ramp_A_ = 0;
  bool ramp_known_ = false;
  float ignored_s_ = 0;
  JkOpen trip_ = JkOpen::None;
  float idle_s_ = 0;
  bool no_inverter_open_ = false;
  float empty_wait_s_ = 0;
  bool empty_open_ = false;
  bool trying_ = false;
  float retry_s_ = 0;
  bool signal_was_ = false;
  float forced_s_ = 0;
  float spread_s_ = 0;
  uint16_t spread_from_mV_ = 0;
  bool boost_ = false;
};

#endif
