#include "JK-BALANCER-BATTERY.h"
#ifndef SMALL_FLASH_DEVICE

#include <math.h>
#include "../communication/contactorcontrol/comm_contactorcontrol.h"
#include "../communication/jk_ble/jk_ble.h"
#include "../datalayer/battery_aggregate.h"
#include "../datalayer/datalayer.h"
#include "../devboard/safety/safety.h"
#include "../devboard/utils/events.h"
#include "../devboard/utils/logging.h"
#include "../inverter/INVERTERS.h"
#include "../shunt/Shunt.h"

static constexpr uint32_t CALIBRATION_MAX_MS = 30 * 60 * 1000;
static constexpr float CALIBRATION_MAX_MV = 50;  // Per cell. More is a slip of the pen or a broken wire
static constexpr uint32_t FRESH_MS = 5000;
static constexpr uint32_t STARTUP_MS = 90000;  // Eight balancers need a while to connect
static constexpr uint32_t CAN_ASK_MS = 200;
static constexpr uint32_t CAN_SEARCH_MS = 5000;

// ── Settings ──

const JkSettingInfo JK_SETTINGS[] = {
    {"JKAH", &JkConfig::capacity_Ah, 100, 100, 1, 2000, 0},
    {"JKCS", &JkConfig::taper_soc, 90, 90, 50, 99, 0},
    {"JKC0", &JkConfig::taper_C, 0.1f, 0.1f, 0.02f, 1, 2},
    {"JKCV", &JkConfig::taper_V, 3.45f, 4.10f, 3.0f, 4.2f, 2},
    {"JKV100", &JkConfig::full_V, 3.50f, 4.15f, 3.4f, 4.2f, 2},
    {"JKCR", &JkConfig::recharge_soc, 95, 95, 50, 99, 0},
    {"JKDS", &JkConfig::discharge_soc, 10, 10, 6, 50, 0},
    {"JKDE", &JkConfig::stop_soc, 5, 5, 0, 20, 0},
    {"JKV5", &JkConfig::v5, 3.00f, 3.30f, 2.5f, 3.6f, 2},
    {"JKV0", &JkConfig::v0, 2.80f, 3.00f, 2.5f, 3.4f, 2},
    {"JKBV", &JkConfig::balance_start_V, 3.40f, 3.90f, 3.0f, 4.2f, 2},
    {"JKBA", &JkConfig::balance_A, 0.3f, 0.3f, 0.3f, 2, 1},
    {"JKBH", &JkConfig::balance_high_A, 2, 2, 0.3f, 2, 1},
    {"JKBT", &JkConfig::balance_wait_min, 30, 30, 5, 600, 0},
    {"JKBD", &JkConfig::imbalance_mV, 200, 200, 50, 500, 0},
};
const int JK_SETTINGS_COUNT = sizeof(JK_SETTINGS) / sizeof(JK_SETTINGS[0]);

bool user_selected_jk_can = false;
bool user_selected_jk_trust_meter = false;
float user_selected_jk_discharger_A = 1;
static bool service_kept = false;  // It was on at the last restart
static JkConfig user_config;

// Anything but NMC gets the lower voltages of LFP: the other way round would overcharge it
static bool is_lfp(battery_chemistry_enum chemistry) {
  return chemistry != battery_chemistry_enum::NMC;
}

static float stored_value(const JkSettingInfo& s, bool lfp, BatteryEmulatorSettingsStore& settings) {
  const float preset = lfp ? s.lfp : s.nmc;
  const float value = settings.getUInt(s.key, (uint32_t)lroundf(preset * 100)) / 100.0f;
  return value >= s.low - 0.001f && value <= s.high + 0.001f ? value : preset;
}

static bool config_valid(const JkConfig& c) {
  const float highest = c.lfp ? 3.60f : 4.20f;
  return c.taper_V < c.full_V && c.full_V <= highest + 0.001f && c.stop_soc < c.discharge_soc &&
         c.discharge_soc < c.taper_soc && c.v0 < c.v5 && c.v5 < c.taper_V && c.balance_start_V < highest &&
         c.balance_A <= c.balance_high_A;
}

void jk_load_settings(BatteryEmulatorSettingsStore& settings) {
  user_config = JkConfig{};
  user_config.lfp = is_lfp(user_selected_battery_chemistry);
  for (int i = 0; i < JK_SETTINGS_COUNT; i++) {
    user_config.*JK_SETTINGS[i].field = stored_value(JK_SETTINGS[i], user_config.lfp, settings);
  }
  if (!config_valid(user_config)) {  // They contradict each other, such as those of another chemistry
    const float capacity_Ah = user_config.capacity_Ah;
    for (int i = 0; i < JK_SETTINGS_COUNT; i++) {
      user_config.*JK_SETTINGS[i].field = user_config.lfp ? JK_SETTINGS[i].lfp : JK_SETTINGS[i].nmc;
    }
    user_config.capacity_Ah = capacity_Ah;
  }
  user_selected_jk_can = settings.getUInt("JKLINK", 0) == 1;
  user_selected_jk_trust_meter = settings.getBool("JKTRUST", false);
  service_kept = settings.getBool("JKSERVICE", false);
  const uint32_t deciamps = settings.getUInt("JKLEVA", 10);
  user_selected_jk_discharger_A = deciamps >= 1 && deciamps <= 1000 ? deciamps / 10.0f : 1;
}

String jk_setting_value(const String& var, BatteryEmulatorSettingsStore& settings) {
  for (int i = 0; i < JK_SETTINGS_COUNT; i++) {
    if (var == JK_SETTINGS[i].key) {
      // What the board runs on, which after contradictory ones are the defaults
      const bool lfp = is_lfp((battery_chemistry_enum)settings.getUInt("BATTCHEM", (int)battery_chemistry_enum::NCA));
      return String(stored_value(JK_SETTINGS[i], lfp, settings), (unsigned)JK_SETTINGS[i].decimals);
    }
  }
  return String();
}

bool jk_save_setting(const String& name, const String& value, BatteryEmulatorSettingsStore& settings) {
  for (int i = 0; i < JK_SETTINGS_COUNT; i++) {
    if (name == JK_SETTINGS[i].key) {
      const float number = strtof(value.c_str(), nullptr);
      if (number >= JK_SETTINGS[i].low - 0.001f && number <= JK_SETTINGS[i].high + 0.001f) {
        settings.saveUInt(JK_SETTINGS[i].key, (uint32_t)lroundf(number * 100));
      }
      return true;
    }
  }
  return false;
}

// ── The state of charge, kept over a restart ──

struct KeptSoc {
  float soc;
  float charged_Wh;
  float discharged_Wh;
  float discharged_Ah;
};

static bool load_soc(KeptSoc& kept) {
  Preferences prefs;
  prefs.begin("batterySettings", true);
  const bool ok = prefs.isKey("JKSOC") && prefs.getBytes("JKSOC", &kept, sizeof(kept)) == sizeof(kept);
  prefs.end();
  return ok;
}

// ── The capacity, measured by whole cycles ──

struct KeptCapacity {
  float nominal_Ah;  // Learned for this one. Another one in the settings starts it over
  float learned_Ah;
  float measured_Ah;
};

static void save_capacity(const KeptCapacity& kept) {
  Preferences prefs;
  prefs.begin("batterySettings", false);
  prefs.putBytes("JKCAP", &kept, sizeof(kept));
  prefs.end();
}

static bool load_capacity(KeptCapacity& kept) {
  Preferences prefs;
  prefs.begin("batterySettings", true);
  const bool ok = prefs.isKey("JKCAP") && prefs.getBytes("JKCAP", &kept, sizeof(kept)) == sizeof(kept);
  prefs.end();
  return ok && fabsf(kept.nominal_Ah - user_config.capacity_Ah) < 0.01f && kept.learned_Ah >= 0.4f * kept.nominal_Ah &&
         kept.learned_Ah <= 1.3f * kept.nominal_Ah;
}

void JkBalancerBattery::learn_capacity(float dt, float moved_Ah) {
  if (forget_capacity_wanted) {
    forget_capacity_wanted = false;
    capacity = JkCapacity{};
    logic.config.capacity_Ah = nominal_Ah;
    save_capacity({nominal_Ah, 0, 0});
  }
  // A discharger on a group takes its current past the sensor
  const bool trusted = logic.config.has_sensor && in.sensor_ms < FRESH_MS && in.complete && in.silent_ms < FRESH_MS &&
                       dt < FRESH_MS / 1000 && !leveling();
  if (capacity.update(dt, moved_Ah, logic.known_soc(), trusted, nominal_Ah)) {
    logic.config.capacity_Ah = capacity.capacity();
    save_capacity({nominal_Ah, capacity.capacity(), capacity.measured()});
  }
}

// Only what stays: the resistance is measured while balancing and jumps at times
void JkBalancerBattery::watch_wires() {
  static constexpr uint8_t SURE_S = 60;
  for (int i = 0; i < JK_BALANCERS; i++) {
    if (!places[i].used) {
      bad_wires[i] = 0;
      memset(wire_s[i], 0, sizeof(wire_s[i]));
      continue;
    }
    const uint32_t bad = jk_bad_wires(readings[i]);
    for (int c = 0; c < JK_CELLS; c++) {
      uint8_t& s = wire_s[i][c];
      if (bad >> c & 1) {
        s = s < SURE_S ? s + 1 : SURE_S;
      } else {
        s = s > 0 ? s - 1 : 0;
      }
      if (s == SURE_S) {
        bad_wires[i] |= 1UL << c;
      } else if (s == 0) {
        bad_wires[i] &= ~(1UL << c);
      }
    }
  }
}

void JkBalancerBattery::keep_soc(uint32_t now) {
  const float soc = logic.output().soc;
  if (fabsf(soc - kept_soc) < 1 && now - kept_ms < INTERVAL_60_S * 60) {
    return;
  }
  kept_soc = soc;
  kept_ms = now;
  const KeptSoc kept = {soc, charged_Wh, discharged_Wh, discharged_Ah};
  Preferences prefs;
  prefs.begin("batterySettings", false);
  prefs.putBytes("JKSOC", &kept, sizeof(kept));
  prefs.end();
}

// ── The battery ──

JkBalancerBattery::JkBalancerBattery() {
  if (user_selected_jk_can) {
    register_transmitter(this);
    register_can_receiver(this, can_config.battery, CAN_Speed::CAN_SPEED_250KBPS);
  }
}

const char* JkBalancerBattery::interface_name() {
  return user_selected_jk_can ? getCANInterfaceName(can_config.battery) : "Bluetooth";
}

void JkBalancerBattery::setup() {
  strncpy(datalayer.system.info.battery_protocol, Name, 63);
  datalayer.system.info.battery_protocol[63] = '\0';

  logic.config = user_config;
  nominal_Ah = user_config.capacity_Ah;
  KeptCapacity known;
  if (load_capacity(known)) {
    capacity.restore(known.learned_Ah, known.measured_Ah);
    logic.config.capacity_Ah = known.learned_Ah;
  }
  logic.config.has_sensor =
      user_selected_shunt_type == ShuntType::Cab500 || user_selected_shunt_type == ShuntType::Qnhck2_16;
  KeptSoc kept;
  if (load_soc(kept)) {
    logic.restore_soc(kept.soc);
    kept_soc = kept.soc;
    charged_Wh = kept.charged_Wh;
    discharged_Wh = kept.discharged_Wh;
    discharged_Ah = kept.discharged_Ah;
  }

  DATALAYER_BATTERY_INFO_TYPE& info = datalayer.battery.info;
  const bool lfp = logic.config.lfp;
  info.chemistry = lfp ? battery_chemistry_enum::LFP : battery_chemistry_enum::NMC;
  // 100 mV beyond these the safety layer opens the contactors until a restart, as JK-LOGIC does at 3.70/4.25 and 2.50 V
  info.max_cell_voltage_mV = lfp ? 3600 : 4200;
  info.min_cell_voltage_mV = 2600;
  info.max_cell_voltage_deviation_mV = (uint16_t)logic.config.imbalance_mV;
  datalayer.battery.status.real_soc = 5000;  // Unknown for the first seconds, and nothing is allowed then
  charge_taper_soc = false;                  // It has its own

  if (service_kept) {  // The board has just started, so its contactors are open. Others may not be
    service = contactor_control_enabled ? JkService::Open : JkService::Stopping;
  }
  jk_load_places();
  sensor_ms = millis();
#ifdef JK_BLUETOOTH
  if (!user_selected_jk_can) {
    start_jk_bluetooth();
  }
#endif
}

float JkBalancerBattery::correction(const JkPlace* all, int index) const {
  if (user_selected_jk_trust_meter) {
    return all[index].ratio > 0 ? all[index].ratio : 1;
  }
  // Only to make them agree with each other: the first balancer is the measure
  int first = 0;
  while (first < JK_BALANCERS - 1 && !all[first].used) {
    first++;
  }
  return all[index].ratio > 0 && all[first].ratio > 0 ? all[index].ratio / all[first].ratio : 1;
}

void JkBalancerBattery::read_balancers(uint32_t now) {
  {
    JkLock lock(jk_balancers.mutex);
    memcpy(places, jk_balancers.places, sizeof(places));
    for (int i = 0; i < JK_BALANCERS; i++) {
      readings[i] = jk_balancers.readings[i];
    }
  }

  balancer_count = 0;
  cell_count = 0;
  silent_balancer = 0;
  in.complete = true;
  in.silent_ms = 0;
  float low = 10, high = 0, total = 0, coldest = 1000, hottest = -1000;
  bool balancing = false;
  temperature_missing = false;
  DATALAYER_BATTERY_STATUS_TYPE& status = datalayer.battery.status;
  for (int i = 0; i < JK_BALANCERS; i++) {
    const JkPlace& place = places[i];
    const JkReading& r = readings[i];
    if (!place.used) {
      good_ms[i] = 0;
      continue;
    }
    balancer_count++;
    const uint32_t all_cells = (1UL << place.cells) - 1;
    if (place.cells > 0 && place.cells <= JK_CELLS && r.heard_ms != 0 && r.seen == all_cells) {
      good_ms[i] = r.heard_ms;
    }
    if (good_ms[i] == 0 || place.cells == 0) {
      in.complete = false;
      silent_balancer = i + 1;
      continue;
    }
    // Without a new set of all the cells the last one stays, until it is too old
    if (good_ms[i] == r.heard_ms) {
      const float ratio = correction(places, i);
      for (int c = 0; c < place.cells && cell_count + c < MAX_AMOUNT_CELLS; c++) {
        status.cell_voltages_mV[cell_count + c] = (uint16_t)lroundf(r.mV[c] * ratio);
      }
    }
    for (int c = 0; c < place.cells && cell_count + c < MAX_AMOUNT_CELLS; c++) {
      const float V = status.cell_voltages_mV[cell_count + c] / 1000.0f;
      low = V < low ? V : low;
      high = V > high ? V : high;
      total += V;
      status.cell_balancing_status.set(cell_count + c, abs(r.balance_mA) > 50);
    }
    cell_count += place.cells;
    balancing = balancing || abs(r.balance_mA) > 50;
    const uint32_t silent_ms = now - good_ms[i];
    if (silent_ms < 0x80000000 && silent_ms > in.silent_ms) {
      in.silent_ms = silent_ms;
      silent_balancer = in.silent_ms > FRESH_MS ? i + 1 : silent_balancer;
    }
    if (r.has_temperature) {
      coldest = r.temperature_dC < coldest ? r.temperature_dC : coldest;
      hottest = r.temperature_dC > hottest ? r.temperature_dC : hottest;
    } else {
      temperature_missing = true;
    }
  }
  if (balancer_count == 0) {
    in.complete = false;
  }
  if (in.complete) {
    in.min_V = low;
    in.max_V = high;
    pack_V = total;
  }
  temperature_known = hottest > -1000;
  in.group_dT_C = temperature_known ? (hottest - coldest) / 10 : 0;
  if (temperature_known) {
    status.temperature_min_dC = (int16_t)coldest;
    status.temperature_max_dC = (int16_t)hottest;
  } else if (in.complete) {
    status.temperature_min_dC = status.temperature_max_dC = 200;  // No sensors at all: only a warning
  }
  status.balancing_status =
      !in.complete ? BALANCING_STATUS_UNKNOWN : (balancing ? BALANCING_STATUS_ACTIVE : BALANCING_STATUS_READY);
}

static bool inverter_alive() {
  if (user_selected_inverter_offgrid) {
    return true;  // Never talks
  }
  if (!inverter) {
    return false;
  }
  if (inverter->interface_type() == InverterInterfaceType::Can) {
    return inverter_detected && datalayer.system.status.CAN_inverter_still_alive > 0;
  }
  const EVENTS_STATE_TYPE state = get_event_pointer(EVENT_MODBUS_INVERTER_MISSING)->state;
  return state != EVENT_STATE_ACTIVE && state != EVENT_STATE_ACTIVE_LATCHED;
}

void JkBalancerBattery::update_values() {
  const uint32_t now = millis();
  const float dt = updated_ms == 0 ? 0 : (now - updated_ms) / 1000.0f;
  updated_ms = now;
  read_balancers(now);

  if (shunt_replaces_battery_current()) {
    sensor_ms = now;
  }
  in.now_ms = now;
  in.sensor_ms = now - sensor_ms;
  in.current_A = logic.config.has_sensor && in.sensor_ms == 0 ? datalayer.shunt.measured_amperage_mA / 1000.0f : 0;
  in.max_charge_A = datalayer.battery_settings.max_user_set_charge_dA / 10.0f;
  in.max_discharge_A = datalayer.battery_settings.max_user_set_discharge_dA / 10.0f;
  in.inverter_alive = inverter_alive();
  in.contactors_closed = !contactor_control_enabled || datalayer.system.status.contactors_engaged == 1;

  if (clear_wanted) {
    clear_wanted = false;
    logic.clear_trip();
  }
  if (start_wanted) {
    start_wanted = false;
    start_refused = !logic.start_inverter(now);
  }
  const JkOutput& out = logic.update(in);

  const float V = in.complete ? pack_V : 0;
  const float moved_Ah = in.current_A * dt / 3600;
  if (moved_Ah > 0) {
    charged_Wh += moved_Ah * V;
  } else {
    discharged_Wh -= moved_Ah * V;
    discharged_Ah -= moved_Ah;
  }
  update_service(dt);
  learn_capacity(dt, moved_Ah);
  watch_wires();
  compare_groups(now);
  publish(now);
  raise_events();
  if (in.complete) {
    keep_soc(now);
  }

  if (calibrating_ms != 0 && now - calibrating_ms > CALIBRATION_MAX_MS) {
    calibrating_ms = 0;
  }
  JkLock lock(jk_balancers.mutex);
  jk_balancers.wanted.start_mV = (uint16_t)lroundf(logic.config.balance_start_V * 1000);
  jk_balancers.wanted.balance_mA = (uint16_t)lroundf(out.balance_A * 1000);
  jk_balancers.wanted.balancing_on = calibrating_ms == 0 && service == JkService::Off;
}

void JkBalancerBattery::publish(uint32_t now) {
  const JkOutput& out = logic.output();
  const JkConfig& config = logic.config;
  DATALAYER_BATTERY_STATUS_TYPE& status = datalayer.battery.status;
  DATALAYER_BATTERY_INFO_TYPE& info = datalayer.battery.info;

  /* The safety layer stops everything until a restart when the counter runs out. It does not get that far: a
     silent balancer opens the contactors through contactors_must_open(), and they close again when it is back.
     Below CAN_STILL_ALIVE until the first complete set of voltages, so nothing closes before that. */
  seen_complete = seen_complete || in.complete;
  status.CAN_battery_still_alive = seen_complete ? CAN_STILL_ALIVE : CAN_STILL_ALIVE - 1;
  if (!in.complete) {
    status.max_charge_power_W = 0;
    status.max_discharge_power_W = 0;
    return;
  }

  info.number_of_cells = (uint8_t)cell_count;
  // The inverter may take this for the voltage to charge to
  info.max_design_voltage_dV = (uint16_t)lroundf(cell_count * (config.full_V + 0.02f) * 10);
  info.min_design_voltage_dV = (uint16_t)lroundf(cell_count * (config.v0 - 0.1f) * 10);
  info.total_capacity_Wh = (uint32_t)(cell_count * config.capacity_Ah * (config.lfp ? 3.2f : 3.65f));

  status.voltage_dV = (uint16_t)lroundf(pack_V * 10);
  status.current_dA = (int16_t)lroundf(in.current_A * 10);
  status.cell_max_voltage_mV = (uint16_t)lroundf(in.max_V * 1000);
  status.cell_min_voltage_mV = (uint16_t)lroundf(in.min_V * 1000);
  status.real_soc = (uint16_t)lroundf(out.soc * 100);
  status.remaining_capacity_Wh = (uint32_t)(info.total_capacity_Wh * out.soc / 100);
  status.max_charge_power_W = (uint32_t)(out.charge_A * pack_V);
  status.max_discharge_power_W = (uint32_t)(out.discharge_A * pack_V);
  if (service != JkService::Off) {
    status.max_charge_power_W = 0;
    status.max_discharge_power_W = 0;
  }
  status.total_charged_battery_Wh = (int32_t)charged_Wh;
  status.total_discharged_battery_Wh = (int32_t)discharged_Wh;
  const float cycles = discharged_Ah / nominal_Ah;
  // Until the capacity has been measured: 80 % after as many cycles as such cells are usually good for
  const float worn = cycles / (config.lfp ? 6000 : 1500) * 2000;
  status.cycle_count = (uint16_t)(cycles > 65535 ? 65535 : cycles);
  const float health = capacity.capacity() > 0 ? capacity.capacity() / nominal_Ah * 10000 : 10000 - fminf(worn, 5000);
  status.soh_pptt = (uint16_t)fminf(health, 10000);
  status.real_bms_status = in.silent_ms > INTERVAL_10_S ? BMS_DISCONNECTED : BMS_ACTIVE;
}

void JkBalancerBattery::raise_events() {
  if (millis64() < STARTUP_MS) {
    return;
  }
  auto show = [](EVENTS_ENUM_TYPE event, bool on, int16_t data) {
    if (on) {
      set_event(event, data);
    } else {
      clear_event(event);
    }
  };
  const JkOpen open = logic.output().open;
  const bool working = service == JkService::Open;  // Then balancers are disconnected on purpose
  show(EVENT_JK_SERVICE, service != JkService::Off, 0);
  show(EVENT_JK_CONTACTORS_OPEN, open != JkOpen::None && !working, (int16_t)open);
  show(EVENT_JK_BALANCER_SILENT,
       !working && balancer_count > 0 && silent_balancer != 0 && (!in.complete || in.silent_ms > INTERVAL_10_S),
       silent_balancer);
  show(EVENT_JK_NO_TEMPERATURE, in.complete && temperature_missing, 0);

  float Ah[JK_BALANCERS];
  int uneven = 0, stop = 0, wire = 0;
  const bool known = level_plan(places, Ah);
  for (int i = JK_BALANCERS - 1; i >= 0; i--) {
    uneven = known && Ah[i] > 0 && leveling_ms[i] == 0 ? i + 1 : uneven;
    stop = level_stop[i] != LevelStop::None ? i + 1 : stop;
    wire = bad_wires[i] != 0 ? i + 1 : wire;
  }
  show(EVENT_JK_GROUPS_UNEVEN, uneven != 0, uneven);
  show(EVENT_JK_LEVELER_OFF, stop != 0, stop);
  show(EVENT_JK_WIRE_RESISTANCE, wire != 0, wire);
}

// ── Work on the battery ──

bool JkBalancerBattery::current_known() const {
  return logic.config.has_sensor && in.sensor_ms < FRESH_MS;
}

void JkBalancerBattery::update_service(float dt) {
  static constexpr float NO_CURRENT_A = 1;  // An inverter in standby lives on it
  static constexpr float SURE_S = 5;
  if (service != JkService::Stopping) {
    return;
  }
  service_s += dt;
  no_current_s = current_known() && fabsf(in.current_A) < NO_CURRENT_A ? no_current_s + dt : 0;
  const uint8_t engaged = datalayer.system.status.contactors_engaged;
  const bool already_open = contactor_control_enabled && (engaged == 0 || engaged == 2);
  if (already_open || no_current_s >= SURE_S) {
    service = JkService::Open;
  }
}

static void keep_service(bool on) {
  BatteryEmulatorSettingsStore settings;
  settings.saveBool("JKSERVICE", on);
}

void JkBalancerBattery::user_starts_service() {
  if (service != JkService::Off) {
    return;
  }
  no_current_s = service_s = 0;
  service = JkService::Stopping;
  keep_service(true);
}

const char* JkBalancerBattery::user_says_no_current() {
  if (service != JkService::Stopping) {
    return "Режим обслуговування зараз не чекає на це";
  }
  if (current_known()) {
    return "Датчик струму працює: плата сама дочекається нуля";
  }
  service = JkService::Open;
  return nullptr;
}

String JkBalancerBattery::service_problems(const JkPlace* all, const JkReading* read, String& notes) const {
  String problems;
  const uint32_t now = millis();
  int count = 0;
  float low = 10, high = 0;
  auto add = [](String& to, const char* name, const String& what) {
    to += String(to.length() ? "; " : "") + name + ": " + what;
  };
  for (int i = 0; i < JK_BALANCERS; i++) {
    if (!all[i].used) {
      continue;
    }
    count++;
    char name[8];
    jk_place_name(i, name, sizeof(name));
    const JkReading& r = read[i];
    const uint32_t age = now - r.heard_ms;
    const int seen = __builtin_popcount(r.seen);
    if (!r.connected || r.heard_ms == 0 || (age > FRESH_MS && age < 0x80000000)) {
      add(problems, name, "не на зв’язку");
      continue;
    }
    if (all[i].cells == 0) {
      add(problems, name, "впишіть кількість комірок");
      continue;
    }
    if (r.seen != (1UL << all[i].cells) - 1) {
      add(problems, name, String("бачить ") + seen + " комірок, а задано " + (int)all[i].cells);
      continue;
    }
    const float ratio = correction(all, i);
    for (int c = 0; c < all[i].cells; c++) {
      const float V = r.mV[c] * ratio / 1000;
      low = V < low ? V : low;
      high = V > high ? V : high;
      if (V > logic.config.trip_high_V() || V < JkConfig::TRIP_LOW_V) {
        add(problems, name, String("комірка ") + (c + 1) + " має " + String(V, 3) + " В");
      }
    }
    if (!r.has_temperature) {
      add(notes, name, "немає датчика температури");
    }
    if (jk_bad_wires(r) != 0) {
      add(notes, name, "поганий контакт балансувального дроту");
    }
  }
  if (count == 0) {
    problems = "Немає жодного балансира";
  }
  if (high > low && (high - low) * 1000 > logic.config.imbalance_mV) {
    add(notes, "Різниця комірок", String((high - low) * 1000, 0) + " мВ");
  }
  if (logic.config.has_sensor && !current_known()) {
    add(problems, "Датчик струму", "мовчить");
  }
  return problems;
}

const char* JkBalancerBattery::user_ends_service() {
  if (service == JkService::Open) {
    JkPlace all[JK_BALANCERS];
    static JkReading read[JK_BALANCERS];  // Only the web server's task gets here
    {
      JkLock lock(jk_balancers.mutex);
      memcpy(all, jk_balancers.places, sizeof(all));
      for (int i = 0; i < JK_BALANCERS; i++) {
        read[i] = jk_balancers.readings[i];
      }
    }
    String notes;
    if (service_problems(all, read, notes).length()) {
      return "Ще не все гаразд. Що саме, написано вгорі сторінки";
    }
  }
  service = JkService::Off;
  keep_service(false);
  return nullptr;
}

bool JkBalancerBattery::contactors_must_open() {
  if (service == JkService::Open) {
    return true;
  }
  const JkOpen open = logic.output().open;
  if (datalayer.battery_settings.user_requests_forced_charging_recovery_mode &&
      (open == JkOpen::CellLow || open == JkOpen::Empty || open == JkOpen::NoInverter)) {
    return false;  // The user charges a battery that is too low, with a small current and for a limited time
  }
  return open != JkOpen::None;
}

// ── Evening out the groups, which the user does by hand ──

bool JkBalancerBattery::level_plan(const JkPlace* all, float* Ah) const {
  bool there[JK_BALANCERS];
  float level[JK_BALANCERS];
  int count = 0;
  bool known = true;
  for (int i = 0; i < JK_BALANCERS; i++) {
    there[i] = all[i].used && all[i].compared;
    level[i] = all[i].level / 100.0f;
    known = known && (!all[i].used || all[i].compared);
    count += all[i].used;
  }
  jk_level_plan(there, level, logic.config.capacity_Ah, Ah);
  return known && count > 1;
}

bool JkBalancerBattery::leveling() const {
  for (int i = 0; i < JK_BALANCERS; i++) {
    if (leveling_ms[i] != 0) {
      return true;
    }
  }
  return false;
}

void JkBalancerBattery::compare_groups(uint32_t now) {
  for (int i = 0; i < JK_BALANCERS; i++) {
    level_stop[i] = LevelStop::None;
    if (!places[i].used) {
      leveling_ms[i] = 0;
    }
    const uint32_t since = leveling_ms[i];
    if (since == 0) {
      continue;
    }
    if (now - since < 0x80000000 && (now - since) / 3600000.0f * user_selected_jk_discharger_A >= leveling_Ah[i]) {
      level_stop[i] = LevelStop::Time;
    }
    for (int c = 0; c < JK_CELLS; c++) {
      const float V = readings[i].mV[c] / 1000.0f;
      if ((readings[i].seen >> c & 1) && V <= logic.config.v5) {
        level_stop[i] = LevelStop::Voltage;
      }
    }
  }
  const bool became_full = logic.full() && !was_full;
  was_full = logic.full();
  if (leveling() || calibrating_ms != 0) {
    return;  // Nothing to compare while something hangs on one of them
  }
  uint8_t cells[JK_BALANCERS];
  for (int i = 0; i < JK_BALANCERS; i++) {
    cells[i] = places[i].used ? places[i].cells : 0;
  }
  if (cell_count > MAX_AMOUNT_CELLS ||
      !levels.update(logic.config, in, became_full, datalayer.battery.status.cell_voltages_mV, cells)) {
    return;
  }
  bool changed = false;
  {
    JkLock lock(jk_balancers.mutex);
    for (int i = 0; i < JK_BALANCERS; i++) {
      JkPlace& p = jk_balancers.places[i];
      if (!p.used || !cells[i]) {
        continue;
      }
      const int16_t level = (int16_t)lroundf(levels.levels()[i] * 100);
      changed = changed || !p.compared || abs(p.level - level) >= 20;
    }
    for (int i = 0; changed && i < JK_BALANCERS; i++) {
      JkPlace& p = jk_balancers.places[i];
      if (p.used && cells[i]) {
        p.compared = 1;
        p.level = (int16_t)lroundf(levels.levels()[i] * 100);
        places[i].compared = 1;
        places[i].level = p.level;
      }
    }
  }
  if (changed) {
    jk_save_places();
  }
}

const char* JkBalancerBattery::user_levels(int index, bool on) {
  if (index < 0 || index >= JK_BALANCERS) {
    return "Немає такого балансира";
  }
  const uint32_t now = millis();
  if (on) {
    JkPlace all[JK_BALANCERS];
    {
      JkLock lock(jk_balancers.mutex);
      memcpy(all, jk_balancers.places, sizeof(all));
    }
    float Ah[JK_BALANCERS];
    if (!level_plan(all, Ah) || Ah[index] <= 0) {
      return "Цю групу вирівнювати не потрібно";
    }
    if (leveling_ms[index] == 0) {
      leveling_Ah[index] = Ah[index];
      leveling_ms[index] = now ? now : 1;
    }
    return nullptr;
  }
  const uint32_t since = leveling_ms[index];
  if (since == 0) {
    return nullptr;
  }
  // Counted by the time it was on. How it really went shows at the next full charge.
  const float moved_Ah = (now - since) / 3600000.0f * user_selected_jk_discharger_A;
  const float moved =
      (moved_Ah < leveling_Ah[index] ? moved_Ah : leveling_Ah[index]) / logic.config.capacity_Ah * 10000;
  {
    JkLock lock(jk_balancers.mutex);
    jk_balancers.places[index].level -= (int16_t)lroundf(moved);
  }
  leveling_ms[index] = 0;
  jk_save_places();
  return nullptr;
}

const char* JkBalancerBattery::user_sets_discharger(float amps) {
  if (!(amps >= 0.1f && amps <= 100)) {
    return "Струм має бути від 0,1 до 100 А";
  }
  user_selected_jk_discharger_A = lroundf(amps * 10) / 10.0f;
  BatteryEmulatorSettingsStore settings;
  settings.saveUInt("JKLEVA", (uint32_t)lroundf(amps * 10));
  return nullptr;
}

String JkBalancerBattery::advice() {
  if (service != JkService::Off) {
    return "Триває обслуговування батареї, див. сторінку «Балансири»";
  }
  JkPlace all[JK_BALANCERS];
  {
    JkLock lock(jk_balancers.mutex);
    memcpy(all, jk_balancers.places, sizeof(all));
  }
  float Ah[JK_BALANCERS];
  const bool known = level_plan(all, Ah);
  String off, uneven;
  for (int i = 0; i < JK_BALANCERS; i++) {
    char name[8];
    jk_place_name(i, name, sizeof(name));
    if (level_stop[i] != LevelStop::None) {
      off += String(off.length() ? ", " : "") + name;
    } else if (known && Ah[i] > 0 && leveling_ms[i] == 0) {
      uneven += String(uneven.length() ? ", " : "") + name;
    }
  }
  if (off.length()) {
    return String("Вимкніть розрядник: ") + off;
  }
  return uneven.length() ? String("Варто підрозрядити групи: ") + uneven : String();
}

// ── Comparison with a multimeter ──

void JkBalancerBattery::user_calibrates(bool on) {
  const uint32_t now = millis();
  calibrating_ms = on ? (now ? now : 1) : 0;
}

const char* JkBalancerBattery::user_measured(int index, float volts) {
  if (index < 0 || index >= JK_BALANCERS) {
    return "Немає такого балансира";
  }
  if (calibrating_ms == 0) {
    return "Спершу натисніть «Почати»";
  }
  if (fabsf(in.current_A) > 1) {
    return "Через батарею йде струм. Міряти можна лише без нього";
  }
  {
    JkLock lock(jk_balancers.mutex);
    JkPlace& place = jk_balancers.places[index];
    const JkReading& r = jk_balancers.readings[index];
    const uint32_t age = millis() - r.heard_ms;
    if (!place.used || r.heard_ms == 0 || (age > FRESH_MS && age < 0x80000000)) {
      return "Балансир зараз не на зв’язку";
    }
    if (!user_selected_jk_can && (!r.has_settings || r.balancing_on)) {
      return "Балансування ще не вимкнулося, зачекайте кілька секунд";
    }
    float total = 0;
    int cells = 0;
    for (int c = 0; c < JK_CELLS; c++) {
      if (r.seen >> c & 1) {
        total += r.mV[c] / 1000.0f;
        cells++;
      }
    }
    if (cells == 0 || !(fabsf(volts - total) * 1000 / cells <= CALIBRATION_MAX_MV)) {
      return "Різниця понад 50 мВ на комірку. Перевірте, що міряли саме цю групу";
    }
    place.ratio = volts / total;
  }
  jk_save_places();
  return nullptr;
}

void JkBalancerBattery::user_forgets_measurements() {
  {
    JkLock lock(jk_balancers.mutex);
    for (JkPlace& place : jk_balancers.places) {
      place.ratio = 0;
    }
  }
  jk_save_places();
}

// ── Over CAN ──

/* As in the integration of JK active balancers proposed to Battery-Emulator (pull request 3111): the request is one
   byte 0xFF with the bus address 1..15 of the balancer as the ID, it answers with several frames of the same ID. */
void JkBalancerBattery::transmit(unsigned long current) {
  const uint32_t now = (uint32_t)current;
  if (now - asked_ms < CAN_ASK_MS) {
    return;
  }
  asked_ms = now;
  JkLock lock(jk_balancers.mutex);
  if (jk_balancers.search_wanted) {
    jk_balancers.search_wanted = false;
    jk_balancers.searching = true;
    jk_balancers.found_count = 0;
    search_ms = now;
  }
  if (jk_balancers.searching && now - search_ms > CAN_SEARCH_MS) {
    jk_balancers.searching = false;
  }
  for (int i = 0; i < JK_BALANCERS; i++) {
    JkReading& r = jk_balancers.readings[i];
    r.connected = r.heard_ms != 0 && now - r.heard_ms < FRESH_MS;
  }
  for (int i = 0; i < JK_BALANCERS; i++) {
    asked = (asked + 1) % JK_BALANCERS;
    if (jk_balancers.places[asked].used || jk_balancers.searching) {
      CAN_frame request = {.FD = false, .ext_ID = false, .DLC = 1, .ID = (uint32_t)(asked + 1), .data = {0xFF}};
      transmit_can_frame_to_interface(&request, can_config.battery);
      return;
    }
  }
}

void JkBalancerBattery::receive_can_frame(CAN_frame* frame) {
  if (frame->ext_ID || frame->ID < 1 || frame->ID > JK_BALANCERS || frame->DLC < 8) {
    return;
  }
  const uint8_t* d = frame->data.u8;
  const int index = frame->ID - 1;
  auto word_at = [d](int at) {  // Not "word", that is a macro of Arduino
    return (uint16_t)(d[at] << 8 | d[at + 1]);
  };
  static uint32_t collected[JK_BALANCERS] = {};
  static uint8_t cells_seen[JK_BALANCERS] = {};
  JkLock lock(jk_balancers.mutex);
  JkReading& r = jk_balancers.readings[index];
  switch (d[0]) {
    case 1: {
      const int16_t temperature_C = (int16_t)word_at(1);
      r.has_temperature = temperature_C > -50 && temperature_C < 150;
      r.temperature_dC = r.has_temperature ? temperature_C * 10 : 0;
      cells_seen[index] = d[7];
      break;
    }
    case 2:
      r.balance_mA = (int16_t)word_at(6);
      break;
    case 3:
      r.has_settings = true;
      r.max_mA = word_at(3);
      r.balancing_on = d[5] == 1;
      r.set_cells = d[6];
      r.bus_address = frame->ID;
      break;
    case 4:
      for (int i = 0; i < 3; i++) {
        const int cell = d[1] + i;
        const uint16_t mV = word_at(2 + i * 2);
        if (cell < JK_CELLS) {
          r.mV[cell] = mV;
          collected[index] |= mV > 500 ? 1UL << cell : 0;
        }
      }
      if (cells_seen[index] > 0 && __builtin_popcount(collected[index]) >= cells_seen[index]) {
        r.seen = collected[index];
        collected[index] = 0;
        const uint32_t now = millis();
        r.heard_ms = now ? now : 1;
      }
      break;
    default:
      return;
  }
  if (jk_balancers.searching) {
    for (int i = 0; i < jk_balancers.found_count; i++) {
      if (jk_balancers.found[i].address[0] == frame->ID) {
        return;
      }
    }
    if (jk_balancers.found_count < JK_FOUND) {
      JkFound& entry = jk_balancers.found[jk_balancers.found_count++];
      entry = JkFound{};
      entry.address[0] = (uint8_t)frame->ID;
      entry.is_jk = true;
      jk_place_name(index, entry.name, sizeof(entry.name));
    }
  }
}

// ── For the web page ──

static String quoted(const char* text) {
  char out[180];
  size_t n = 0;
  out[n++] = '"';
  for (const char* p = text; *p && n < sizeof(out) - 4; p++) {
    if (*p == '"' || *p == '\\') {
      out[n++] = '\\';
    }
    out[n++] = (uint8_t)*p < 0x20 ? '?' : *p;
  }
  out[n++] = '"';
  out[n] = '\0';
  return String(out);
}

// A name from a balancer may hold anything, half a character included, and has to stay valid JSON
static String quoted_ascii(const char* text) {
  char clean[20];
  size_t n = 0;
  for (; text[n] && n < sizeof(clean) - 1; n++) {
    clean[n] = (uint8_t)text[n] >= 0x20 && (uint8_t)text[n] <= 0x7E ? text[n] : '?';
  }
  clean[n] = '\0';
  return quoted(clean);
}

static const char* yes(bool value) {
  return value ? "true" : "false";
}

String JkBalancerBattery::status_json() {
  static JkPlace all[JK_BALANCERS];  // Only the web server's task gets here
  static JkReading read[JK_BALANCERS];
  static JkFound found[JK_FOUND];
  int found_count;
  bool searching;
  char result[80];
  {
    JkLock lock(jk_balancers.mutex);
    memcpy(all, jk_balancers.places, sizeof(all));
    for (int i = 0; i < JK_BALANCERS; i++) {
      read[i] = jk_balancers.readings[i];
    }
    memcpy(found, jk_balancers.found, sizeof(found));
    found_count = jk_balancers.found_count;
    searching = jk_balancers.searching || jk_balancers.search_wanted;
    memcpy(result, jk_balancers.address_result, sizeof(result));
  }
  const uint32_t now = millis();
  const JkOutput out = logic.output();
  const uint32_t calibrating = calibrating_ms;
  String json;
  json.reserve(8000);
  json += "{\"can\":" + String(yes(user_selected_jk_can)) + ",\"lfp\":" + yes(logic.config.lfp);
  json += ",\"ready\":" + String(yes(in.complete)) + ",\"soc\":" + String(out.soc, 1) + ",\"V\":" + String(pack_V, 1);
  json += ",\"A\":" + String(in.current_A, 1) + ",\"sensor\":" + yes(logic.config.has_sensor) +
          ",\"sensorOk\":" + yes(in.sensor_ms < FRESH_MS);
  json += ",\"min\":" + String(in.min_V, 3) + ",\"max\":" + String(in.max_V, 3);
  json += ",\"chA\":" + String(out.charge_A, 1) + ",\"dsA\":" + String(out.discharge_A, 1) +
          ",\"chWhy\":" + String((int)out.charge_reason) + ",\"dsWhy\":" + String((int)out.discharge_reason);
  json += ",\"tCh\":" + String(temperature_limits[0].charge) + ",\"tDs\":" + String(temperature_limits[0].discharge) +
          ",\"tA\":" + String(temperature_limits[0].small_charge ? logic.config.capacity_Ah * COLD_CHARGE_C : 0, 1);
  json += ",\"open\":" + String((int)out.open) +
          ",\"closed\":" + yes(contactor_control_enabled && datalayer.system.status.contactors_engaged == 1) +
          ",\"gpio\":" + yes(contactor_control_enabled) + ",\"startNo\":" + yes(start_refused);
  if (service != JkService::Off) {
    String notes;
    const String problems = service_problems(all, read, notes);
    const uint8_t engaged = datalayer.system.status.contactors_engaged;
    json += ",\"srv\":{\"on\":" + String((int)service) + ",\"s\":" + String((int)service_s) +
            ",\"known\":" + yes(current_known()) + ",\"off\":" + yes(engaged == 0 || engaged == 2) +
            ",\"bad\":" + quoted(problems.c_str()) + ",\"notes\":" + quoted(notes.c_str()) + "}";
  }
  json += ",\"estop\":" + String(yes(datalayer.system.info.equipment_stop_active));
  json += ",\"cycles\":" + String(discharged_Ah / nominal_Ah, 1);
  json += ",\"cap\":{\"nom\":" + String(nominal_Ah, 0) + ",\"real\":" + String(capacity.capacity(), 1) +
          ",\"last\":" + String(capacity.measured(), 1) + "}";
  json += ",\"cal\":" + String(calibrating ? (CALIBRATION_MAX_MS - (now - calibrating)) / 1000 : 0) +
          ",\"trust\":" + yes(user_selected_jk_trust_meter);
  float Ah[JK_BALANCERS];
  const bool compared = level_plan(all, Ah);
  json += ",\"lev\":{\"known\":" + String(yes(compared)) + ",\"A\":" + String(user_selected_jk_discharger_A, 1) + "}";
  json += ",\"searching\":" + String(yes(searching)) + ",\"result\":" + quoted(result) + ",\"list\":[";
  bool first = true;
  for (int i = 0; i < JK_BALANCERS; i++) {
    if (!all[i].used) {
      continue;
    }
    const JkReading& r = read[i];
    json += first ? "{" : ",{";
    first = false;
    json += "\"n\":" + String(i + 1) + ",\"name\":" + quoted_ascii(r.name) + ",\"model\":" + quoted_ascii(r.model) +
            ",\"want\":" + String(all[i].cells) + ",\"on\":" + yes(r.connected) + ",\"rssi\":" + String(r.rssi) +
            ",\"drops\":" + String(r.drops) + ",\"seen\":" + String(__builtin_popcount(r.seen));
    json += ",\"fits\":" + String(yes(all[i].cells > 0 && r.seen == (1UL << all[i].cells) - 1));
    json += ",\"age\":" + String(r.heard_ms ? (now - r.heard_ms) / 1000 : 0);
    if (r.problem) {
      json += ",\"problem\":" + quoted(r.problem) + ",\"code\":" + String(r.problem_code);
    }
    if (r.refused) {
      json += ",\"refused\":" + quoted(r.refused);
    }
    if (r.has_settings) {
      json += ",\"set\":" + String(r.set_cells) + ",\"bal\":" + yes(r.balancing_on) +
              ",\"maxA\":" + String(r.max_mA / 1000.0f, 1) + ",\"addr\":" + String(r.bus_address);
    }
    if (r.has_temperature) {
      json += ",\"t\":" + String(r.temperature_dC / 10.0f, 1);
    }
    if (compared) {
      json += ",\"lvAh\":" + String(leveling_ms[i] ? leveling_Ah[i] : Ah[i], 2);
      if (leveling_ms[i]) {
        json += ",\"lvS\":" + String((now - leveling_ms[i]) / 1000) + ",\"lvOff\":" + String((int)level_stop[i]);
      }
    }
    json += ",\"balA\":" + String(r.balance_mA / 1000.0f, 2);
    const float ratio = correction(all, i);
    json += ",\"ratio\":" + String(all[i].ratio, 6) + ",\"corr\":" + String(ratio, 6) + ",\"v\":[";
    const int cells = r.heard_ms != 0 && r.seen ? 32 - __builtin_clz(r.seen) : 0;
    for (int c = 0; c < cells; c++) {
      json += (c ? "," : "") + String((r.seen >> c & 1) ? r.mV[c] : 0);
    }
    json += "],\"badW\":" + String(bad_wires[i]) + ",\"mOhm\":[";
    for (int c = 0; c < cells; c++) {
      json += (c ? "," : "") + String((r.seen >> c & 1) ? r.wire_mOhm[c] : 0);
    }
    json += "]}";
  }
  json += "],\"found\":[";
  for (int i = 0; i < found_count; i++) {
    bool added = false;
    for (int p = 0; p < JK_BALANCERS; p++) {
      added = added || (all[p].used && memcmp(all[p].address, found[i].address, 6) == 0);
    }
    json += String(i ? "," : "") + "{\"i\":" + i + ",\"name\":" + quoted_ascii(found[i].name) +
            ",\"rssi\":" + String(found[i].rssi) + ",\"added\":" + yes(added) + "}";
  }
  json += "]}";
  return json;
}

String JkBalancerBattery::cell_groups_json() {
  char text[JK_BALANCERS * 32 + 4] = "[";
  size_t n = 1;
  const uint32_t now = millis();
  JkLock lock(jk_balancers.mutex);
  for (int i = 0; i < JK_BALANCERS; i++) {
    if (!jk_balancers.places[i].used) {
      continue;
    }
    const JkReading& r = jk_balancers.readings[i];
    const uint32_t age = now - r.heard_ms;
    const bool heard = r.heard_ms != 0 && (age < INTERVAL_10_S || age > 0x80000000);
    char name[8];
    char temperature[12] = "null";
    jk_place_name(i, name, sizeof(name));
    if (heard && r.has_temperature) {
      snprintf(temperature, sizeof(temperature), "%.1f", r.temperature_dC / 10.0);
    }
    n += snprintf(text + n, sizeof(text) - n, "%s[\"%s\",%u,%d,%s]", n > 1 ? "," : "", name,
                  (unsigned)jk_balancers.places[i].cells, heard ? 1 : 0, temperature);
  }
  snprintf(text + n, sizeof(text) - n, "]");
  return String(text);
}

String JkHtmlRenderer::get_status_html() {
  return String("<button class='wide go' onclick=\"location.href='/jk'\">Балансири</button>");
}
#endif  // SMALL_FLASH_DEVICE
