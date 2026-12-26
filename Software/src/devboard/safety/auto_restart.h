#ifndef AUTO_RESTART_H
#define AUTO_RESTART_H

#include <stdint.h>

/* Closes the contactors again by itself after they were opened to protect the battery from an inverter that didn't
   keep to 0 A, or to save an empty battery. Never after anything that somebody has to look at first: every other
   fault, and the equipment stop, blocks it.

   With an empty battery it waits until the inverter talks, which it does as soon as there is sun or grid, closes, and
   expects a charge current within two minutes. Meanwhile the supply of the battery's BMS can be cut by a relay on the
   BMS power output, so that a small 12 V battery only has to feed this board. */

enum class OpenReason : uint8_t {
  None,
  ChargeIgnored,     // Charged against 0 A
  DischargeIgnored,  // Discharged against 0 A, but the battery isn't empty: too cold or too hot
  Empty,
  LowSupply,  // The BMS had too little of its 12 V
};

enum class RestartState : uint8_t {
  Idle,      // Nothing to do
  Waiting,   // Open
  Starting,  // Open, and the battery has to show that it is alive
  Trial,     // Closed again, and watched
  Stopped,   // Tried often enough. A person has to start it
};

enum class RestartWait : uint8_t { Nothing, Time, Inverter, Cause, Battery, Supply, Person };

// Once a second
struct AutoRestartInput {
  bool enabled = false;
  bool cut_supply = false;               // The relay is there and may be used
  OpenReason opened = OpenReason::None;  // Why they are open now
  bool blocked = false;                  // Something else keeps them open
  bool cause_gone = true;                // Nothing would open them again at once
  bool inverter_talks = false;
  bool charging = false;
  bool no_current = true;
  bool confirmed_open = true;  // By the battery, where it tells
  bool battery_heard = false;  // In this second
  bool supply_ok = true;
};

struct AutoRestartOutput {
  bool close = false;       // Now, for this second only
  bool open_empty = false;  // Now: closed for a charge that didn't come
  bool supply_off = false;
};

class AutoRestart {
 public:
  static constexpr uint8_t MAX_ATTEMPTS = 5;
  static constexpr uint16_t SIGNAL_S = 60;
  static constexpr uint16_t CHARGE_WITHIN_S = 120;
  static constexpr uint16_t CHARGE_WITHIN_BY_HAND_S = 300;  // An inverter without any power has to boot first
  static constexpr uint16_t PROVEN_S = 600;
  static constexpr uint16_t BATTERY_WITHIN_S = 180;
  static constexpr uint16_t HEARD_S = 10;

  const AutoRestartOutput& update(const AutoRestartInput& in);
  void start_now() { start_ = true; }

  RestartState state() const { return state_; }
  RestartWait waits_for() const { return waits_for_; }
  OpenReason reason() const { return reason_; }
  uint16_t seconds_left() const { return left_s_; }
  uint8_t attempt() const { return attempts_; }
  static bool limited(OpenReason reason) { return reason != OpenReason::Empty; }

 private:
  void wait_again(OpenReason reason);
  uint16_t delay_s() const;

  AutoRestartOutput out_;
  RestartState state_ = RestartState::Idle;
  RestartWait waits_for_ = RestartWait::Nothing;
  OpenReason reason_ = OpenReason::None;
  bool start_ = false;
  bool by_hand_ = false;
  bool charged_ = false;
  uint8_t attempts_ = 0;  // Since it last went well, the coming one included
  uint16_t left_s_ = 0;
  uint16_t open_s_ = 0;
  uint16_t signal_s_ = 0;
  uint16_t quiet_s_ = 0;
  uint16_t starting_s_ = 0;
  uint16_t heard_s_ = 0;
  uint16_t closed_s_ = 0;
  uint8_t charging_s_ = 0;
};

// Settings
extern bool user_selected_auto_restart;
extern bool user_selected_cut_bms_supply;  // While waiting with an empty battery
extern bool user_selected_wait_for_charge;
extern uint8_t user_selected_wait_soc;  // In percent, real

/* What to do with a nearly empty battery, before the zero current checks: 0 A discharge, while the inverter may take
   up to 1 A for itself. True while that applies. */
bool wait_for_charge_active();
void update_wait_for_charge();

// Once a second after all the safety checks
void auto_restart_tick();
// From the web server
void request_auto_restart();
// The state of it, for the display and the main page
const AutoRestart& auto_restart();
// The BMS has no supply at the moment, so what it said last is old
bool auto_restart_cuts_supply();
// For the tests
void reset_auto_restart();

// Whether the inverter has been heard lately
bool inverter_talks();
// As far as the board or the battery can tell
bool contactors_look_open();

#endif
