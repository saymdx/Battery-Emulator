#include "auto_restart.h"
#include <atomic>
#include <cstdlib>
#include "../../battery/BATTERIES.h"
#include "../../communication/contactorcontrol/comm_contactorcontrol.h"
#include "../../datalayer/datalayer.h"
#include "../../inverter/INVERTERS.h"
#include "../espnow/radio_link.h"
#include "../utils/events.h"
#include "../utils/logging.h"
#include "../utils/millis64.h"
#include "safety.h"

bool user_selected_auto_restart = false;
bool user_selected_cut_bms_supply = false;
bool user_selected_wait_for_charge = false;
uint8_t user_selected_wait_soc = 5;

/* ---- The rules ---- */

uint16_t AutoRestart::delay_s() const {
  // The first one with an empty battery gives an inverter that lived on it the time to fall silent
  static constexpr uint16_t EMPTY_S[] = {5 * 60, 15 * 60, 30 * 60, 60 * 60};
  static constexpr uint16_t OTHER_S[] = {60, 5 * 60, 15 * 60, 60 * 60};
  const uint8_t n = attempts_ == 0 ? 0 : (attempts_ > 4 ? 3 : attempts_ - 1);
  return limited(reason_) ? OTHER_S[n] : EMPTY_S[n];
}

void AutoRestart::wait_again(OpenReason reason) {
  if (reason != reason_) {
    attempts_ = 0;
  }
  reason_ = reason;
  by_hand_ = false;
  start_ = false;
  if (attempts_ < UINT8_MAX) {
    attempts_++;
  }
  open_s_ = signal_s_ = quiet_s_ = 0;
  if (limited(reason) && attempts_ > MAX_ATTEMPTS) {
    state_ = RestartState::Stopped;
    left_s_ = 0;
    return;
  }
  state_ = RestartState::Waiting;
  left_s_ = delay_s();
}

const AutoRestartOutput& AutoRestart::update(const AutoRestartInput& in) {
  out_.close = out_.open_empty = false;
  waits_for_ = RestartWait::Nothing;

  if (!in.enabled) {
    *this = AutoRestart();
    return out_;
  }

  if ((state_ == RestartState::Idle || state_ == RestartState::Trial) && in.opened != OpenReason::None) {
    wait_again(in.opened);
  }

  switch (state_) {
    case RestartState::Idle:
      start_ = false;
      break;

    case RestartState::Stopped:
      waits_for_ = RestartWait::Person;
      if (start_ && !in.blocked) {
        attempts_ = 0;
        wait_again(reason_);
        start_ = true;  // Goes on in Waiting in the next second
      } else {
        start_ = false;
      }
      break;

    case RestartState::Waiting: {
      if (open_s_ < UINT16_MAX) {
        open_s_++;
      }
      signal_s_ = !in.inverter_talks ? 0 : (signal_s_ < SIGNAL_S ? signal_s_ + 1 : SIGNAL_S);
      quiet_s_ = in.no_current && in.confirmed_open ? (quiet_s_ < UINT16_MAX ? quiet_s_ + 1 : quiet_s_) : 0;
      // Contactors that the battery's BMS holds would drop out under load
      if (in.cut_supply && reason_ == OpenReason::Empty && open_s_ >= 20 && quiet_s_ >= 10) {
        out_.supply_off = true;
      }
      if (left_s_ > 0) {
        left_s_--;
      }
      if (in.blocked) {
        waits_for_ = RestartWait::Person;
        start_ = false;
        break;
      }
      if (start_) {
        start_ = false;
        by_hand_ = true;
        attempts_ = 1;
        left_s_ = 0;
      }
      if (left_s_ > 0) {
        waits_for_ = RestartWait::Time;
      } else if (reason_ == OpenReason::Empty && !by_hand_ && signal_s_ < SIGNAL_S) {
        waits_for_ = RestartWait::Inverter;
      } else {
        out_.supply_off = false;
        state_ = RestartState::Starting;
        starting_s_ = heard_s_ = 0;
        waits_for_ = RestartWait::Battery;
      }
      break;
    }

    case RestartState::Starting:
      start_ = false;
      starting_s_++;
      heard_s_ = !in.battery_heard ? 0 : (heard_s_ < HEARD_S ? heard_s_ + 1 : HEARD_S);
      if (in.blocked) {
        waits_for_ = RestartWait::Person;
        starting_s_ = 0;
      } else if (heard_s_ < HEARD_S) {
        waits_for_ = RestartWait::Battery;
      } else if (!in.supply_ok) {
        waits_for_ = RestartWait::Supply;
      } else if (!in.cause_gone) {
        waits_for_ = RestartWait::Cause;
      } else {
        out_.close = true;
        state_ = RestartState::Trial;
        closed_s_ = 0;
        charging_s_ = 0;
        charged_ = false;
        break;
      }
      // With an empty battery nothing is left running for long. The others have the energy to wait
      if (reason_ == OpenReason::Empty && starting_s_ >= BATTERY_WITHIN_S) {
        const RestartWait kept = waits_for_;
        wait_again(reason_);
        waits_for_ = kept;
      }
      break;

    case RestartState::Trial:
      start_ = false;
      closed_s_++;
      charging_s_ = !in.charging ? 0 : (charging_s_ < 5 ? charging_s_ + 1 : 5);
      charged_ = charged_ || charging_s_ >= 5;
      if (in.blocked) {
        state_ = RestartState::Idle;  // The fault has opened them
        attempts_ = 0;
      } else if (reason_ == OpenReason::Empty && !charged_ &&
                 closed_s_ >= (by_hand_ ? CHARGE_WITHIN_BY_HAND_S : CHARGE_WITHIN_S)) {
        out_.open_empty = true;
      } else if (closed_s_ >= PROVEN_S) {
        state_ = RestartState::Idle;
        reason_ = OpenReason::None;
        attempts_ = 0;
      }
      break;
  }
  return out_;
}

/* ---- And what they work on ---- */

static constexpr uint16_t WAIT_RELEASE_PPTT = 200;  // Discharging again so much above the limit
static constexpr uint16_t FLOOR_SOC_PPTT = 100;     // At 1 %, or...
static constexpr uint16_t FLOOR_CELL_MV = 50;       // ...so much below the lowest cell voltage, even 1 A is too much
static constexpr uint8_t FLOOR_S = 10;              // For this long
static constexpr uint16_t FLOOR_GRACE_S = 120;      // After closing and after the last charging
static constexpr int16_t CHARGING_DA = 5;           // Above the noise of the current sensors
static constexpr int16_t NO_CURRENT_DA = 5;
static constexpr uint8_t UNHEARD_ALIVE = CAN_STILL_ALIVE / 2;  // What the counter is held at to notice a new frame

static AutoRestart restart;
static std::atomic<bool> start_requested{false};
static bool supply_cut = false;
static bool low_soc = false;
static bool waiting_for_charge = false;
static uint16_t floor_grace_s = FLOOR_GRACE_S;
static uint8_t floor_s = 0;

const AutoRestart& auto_restart() {
  return restart;
}

bool auto_restart_cuts_supply() {
  return supply_cut;
}

void request_auto_restart() {
  start_requested.store(true);
}

void reset_auto_restart() {
  restart = AutoRestart();
  start_requested.store(false);
  low_soc = waiting_for_charge = supply_cut = false;
  floor_grace_s = FLOOR_GRACE_S;
  floor_s = 0;
  hold_bms_power_off(false);
}

static bool active(EVENTS_ENUM_TYPE event) {
  const EVENTS_STATE_TYPE state = get_event_pointer(event)->state;
  return state == EVENT_STATE_ACTIVE || state == EVENT_STATE_ACTIVE_LATCHED;
}

static bool active_in_any_pack(EVENTS_ENUM_TYPE event) {
  return active(event) || active((EVENTS_ENUM_TYPE)(event + 1)) || active((EVENTS_ENUM_TYPE)(event + 2));
}

bool inverter_talks() {
  if (!inverter) {
    return false;
  }
  if (inverter->interface_type() == InverterInterfaceType::Can) {
    return inverter_detected && datalayer.system.status.CAN_inverter_still_alive > 0;
  }
  if (inverter->interface_type() == InverterInterfaceType::Radio) {
    RadioInverterData data;
    return radio_link.get(data) && radio_link.alive(millis64()) && (data.flags & RadioInverterData::INVERTER_TALKS);
  }
  return !active(EVENT_MODBUS_INVERTER_MISSING);
}

bool contactors_look_open() {
  if (contactor_control_enabled) {
    return datalayer.system.status.contactors_engaged == 0 || datalayer.system.status.contactors_engaged == 2;
  }
  return std::abs(datalayer.aggregate.current_dA) < 10 && (!battery || battery->contactors_reported_open());
}

// The first has logic of its own for all of this, for the second the other board does it
static bool applies() {
  return battery && user_selected_battery_type != BatteryType::JkBalancers &&
         user_selected_battery_type != BatteryType::RadioLink;
}

bool wait_for_charge_active() {
  return waiting_for_charge;
}

void update_wait_for_charge() {
  waiting_for_charge = false;
  if (floor_grace_s > 0) {
    floor_grace_s--;
  }
  if (!user_selected_wait_for_charge || !applies() || !battery_detected || datalayer.battery.status.voltage_dV == 0) {
    low_soc = false;
    clear_event(EVENT_WAITING_FOR_CHARGE);
    return;
  }

  const uint16_t soc = datalayer.aggregate.real_soc;
  const uint16_t limit = user_selected_wait_soc * 100;
  low_soc = soc <= limit || (low_soc && soc < limit + WAIT_RELEASE_PPTT);
  waiting_for_charge = low_soc || datalayer.aggregate.reported_soc == 0 || active(EVENT_BATTERY_EMPTY) ||
                       active_in_any_pack(EVENT_CELL_UNDER_VOLTAGE);
  set_or_clear_event(EVENT_WAITING_FOR_CHARGE, waiting_for_charge, soc / 100);
  if (!waiting_for_charge) {
    floor_s = 0;
    return;
  }
  datalayer.battery.status.max_discharge_power_W = 0;

  if (datalayer.aggregate.current_dA >= CHARGING_DA && floor_grace_s < FLOOR_GRACE_S) {
    floor_grace_s = FLOOR_GRACE_S;
  }

  bool at_floor = soc <= FLOOR_SOC_PPTT;
  const DATALAYER_BATTERY_TYPE* const packs[3] = {&datalayer.battery, battery2_detected ? &datalayer.battery2 : nullptr,
                                                  battery3_detected ? &datalayer.battery3 : nullptr};
  for (const DATALAYER_BATTERY_TYPE* pack : packs) {
    at_floor = at_floor || (pack && pack->status.cell_min_voltage_mV + FLOOR_CELL_MV <= pack->info.min_cell_voltage_mV);
  }
  // Recovery charging is for exactly such a battery
  if (!at_floor || floor_grace_s > 0 || datalayer.system.status.system_status == FAULT ||
      datalayer.battery_settings.user_requests_forced_charging_recovery_mode) {
    floor_s = 0;
  } else if (++floor_s >= FLOOR_S) {
    floor_s = 0;
    set_event_latched(EVENT_EMPTY_OPEN, soc / 100);
  }
}

static OpenReason open_reason() {
  if (active(EVENT_EMPTY_OPEN)) {
    return OpenReason::Empty;
  }
  if (active(EVENT_ZERO_DISCHARGE_IGNORED)) {
    // Asked only when they open: the state of charge stands still afterwards
    return waiting_for_charge || datalayer.aggregate.real_soc < 300 ? OpenReason::Empty : OpenReason::DischargeIgnored;
  }
  if (active(EVENT_ZERO_CHARGE_IGNORED)) {
    return OpenReason::ChargeIgnored;
  }
  if (battery->own_supply_latch() && active(EVENT_BATTERY_CHG_DISCHG_STOP_REQ)) {
    return OpenReason::LowSupply;
  }
  return OpenReason::None;
}

static bool ours(EVENTS_ENUM_TYPE event) {
  return event == EVENT_EMPTY_OPEN || event == EVENT_ZERO_DISCHARGE_IGNORED || event == EVENT_ZERO_CHARGE_IGNORED ||
         (event == EVENT_BATTERY_CHG_DISCHG_STOP_REQ && battery->own_supply_latch());
}

static bool other_fault() {
  if (datalayer.system.info.equipment_stop_active) {
    return true;
  }
  for (int i = 0; i < EVENT_NOF_EVENTS; i++) {
    const EVENTS_ENUM_TYPE event = (EVENTS_ENUM_TYPE)i;
    if (active(event) && get_event_level(event) == EVENT_LEVEL_ERROR && !ours(event)) {
      return true;
    }
  }
  return false;
}

template <typename F>
static void each_battery(F f) {
  if (battery) {
    f(*battery, datalayer.battery.status, can_config.battery);
  }
  if (battery2) {
    f(*battery2, datalayer.battery2.status, can_config.battery_double);
  }
  if (battery3) {
    f(*battery3, datalayer.battery3.status, can_config.battery_triple);
  }
}

void auto_restart_tick() {
  if (!applies()) {
    return;
  }
  const RestartState before = restart.state();

  AutoRestartInput in;
  in.enabled = user_selected_auto_restart;
  in.cut_supply = user_selected_cut_bms_supply && bms_power_is_active() &&
                  datalayer.system.status.bms_reset_status == BMS_RESET_IDLE;
  in.opened = open_reason();
  in.blocked = other_fault();
  in.inverter_talks = inverter_talks();
  const int16_t current_dA = datalayer.aggregate.current_dA;
  in.charging = current_dA >= CHARGING_DA;
  in.battery_heard = true;
  each_battery([&in](Battery& pack, DATALAYER_BATTERY_STATUS_TYPE& status, CAN_Interface) {
    in.no_current = in.no_current && std::abs(status.current_dA) < NO_CURRENT_DA;
    in.confirmed_open = in.confirmed_open && pack.contactors_reported_open();
    in.battery_heard = in.battery_heard && status.CAN_battery_still_alive > UNHEARD_ALIVE;
    const uint16_t supply_mV = pack.supply_voltage_mV();
    in.supply_ok = in.supply_ok && (supply_mV == 0 || supply_mV >= pack.supply_to_close_mV());
  });
  if (contactor_control_enabled) {
    in.confirmed_open = in.confirmed_open && datalayer.system.status.contactors_engaged != 1 &&
                        datalayer.system.status.contactors_engaged != 3;
  }
  in.cause_gone = restart.reason() == OpenReason::ChargeIgnored      ? !zero_charge_needed()
                  : restart.reason() == OpenReason::DischargeIgnored ? !zero_discharge_needed()
                                                                     : true;
  if (start_requested.exchange(false)) {
    restart.start_now();
  }

  const AutoRestartOutput& out = restart.update(in);

  supply_cut = out.supply_off;
  hold_bms_power_off(supply_cut);
  if (restart.state() == RestartState::Waiting || restart.state() == RestartState::Starting) {
    const bool expected_silence = out.supply_off || restart.state() == RestartState::Starting;
    each_battery([expected_silence](Battery&, DATALAYER_BATTERY_STATUS_TYPE& status, CAN_Interface interface) {
      // A BMS without supply is no lost battery. Below this value it counts as not heard yet
      if (expected_silence && status.CAN_battery_still_alive < UNHEARD_ALIVE) {
        status.CAN_battery_still_alive = UNHEARD_ALIVE;
      }
      if (expected_silence) {
        ignore_can_errors_for(interface, 5000);
      }
    });
  }
  if (out.supply_off || (before == RestartState::Waiting && restart.state() == RestartState::Starting)) {
    each_battery([](Battery&, DATALAYER_BATTERY_STATUS_TYPE& status, CAN_Interface) {
      status.CAN_battery_still_alive = UNHEARD_ALIVE;  // What it says from here on is new
    });
  }

  if (out.close) {
    logging.printf("Auto restart: closing the contactors, attempt %u\n", restart.attempt());
    each_battery([](Battery& pack, DATALAYER_BATTERY_STATUS_TYPE&, CAN_Interface) { pack.prepare_restart(); });
    clear_latched_event(EVENT_EMPTY_OPEN);
    clear_latched_event(EVENT_ZERO_DISCHARGE_IGNORED);
    clear_latched_event(EVENT_ZERO_CHARGE_IGNORED);
    if (battery->own_supply_latch()) {
      clear_latched_event(EVENT_BATTERY_CHG_DISCHG_STOP_REQ);
    }
    contactors_clear_fault();
    // Longer than the trial, which decides until its end
    floor_grace_s = AutoRestart::CHARGE_WITHIN_BY_HAND_S + FLOOR_S;
  }
  if (out.open_empty) {
    logging.println("Auto restart: no charging, opening the contactors again");
    set_event_latched(EVENT_EMPTY_OPEN, datalayer.aggregate.real_soc / 100);
  }

  /* "Clear all events" would close them at once, with the BMS off or the inverter still charging. The button to start
     is another one, and does it in order. */
  const RestartState state = restart.state();
  if ((state == RestartState::Waiting || state == RestartState::Starting || state == RestartState::Stopped) &&
      open_reason() == OpenReason::None) {
    static constexpr EVENTS_ENUM_TYPE EVENT_OF[] = {EVENT_EMPTY_OPEN, EVENT_ZERO_CHARGE_IGNORED,
                                                    EVENT_ZERO_DISCHARGE_IGNORED, EVENT_EMPTY_OPEN,
                                                    EVENT_BATTERY_CHG_DISCHG_STOP_REQ};
    set_event_latched(EVENT_OF[(int)restart.reason()], 0);
  }
}
