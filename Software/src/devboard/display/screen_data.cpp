#include "screen_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../battery/BATTERIES.h"
#include "../../communication/contactorcontrol/comm_contactorcontrol.h"
#include "../../datalayer/battery_aggregate.h"
#include "../../datalayer/datalayer.h"
#include "../../inverter/INVERTERS.h"
#include "../espnow/radio_link.h"
#include "../safety/auto_restart.h"
#include "../safety/safety.h"
#include "../utils/millis64.h"

static constexpr uint64_t RESET_SHOWN_MS = 10 * 60 * 1000;

static EVENTS_ENUM_TYPE first_battery_event(EVENTS_ENUM_TYPE event) {
  const uint8_t number = event_battery_number(event);
  return number > 1 ? (EVENTS_ENUM_TYPE)(event - (number - 1)) : event;
}

const char* screen_event_text(EVENTS_ENUM_TYPE event) {
  switch (event) {
    case EVENT_CAN_BATTERY2_MISSING:
      return "Батарея 2 мовчить";
    case EVENT_CAN_BATTERY3_MISSING:
      return "Батарея 3 мовчить";
    default:
      break;
  }
  switch (first_battery_event(event)) {
    // Faults
    case EVENT_CELL_CRITICAL_UNDER_VOLTAGE:
      return "Комірка розряджена";
    case EVENT_CELL_CRITICAL_OVER_VOLTAGE:
      return "Комірка перезаряджена";
    case EVENT_CELL_DEVIATION_CRITICAL:
      return "Розбіг комірок";
    case EVENT_BATTERY_OVERHEAT:
      return "Батарея перегрілась";
    case EVENT_THERMAL_RUNAWAY:
      return "Пожежна небезпека!";
    case EVENT_WATER_INGRESS:
      return "Вода в батареї";
    case EVENT_HVIL_FAILURE:
      return "Розімкнений HVIL";
    case EVENT_INTERNAL_OPEN_FAULT:
      return "Знято силовий кабель";
    case EVENT_CAN_BATTERY_MISSING:
      return "Батарея мовчить";
    case EVENT_EQUIPMENT_STOP:
      return "Аварійна зупинка";
    case EVENT_ZERO_CHARGE_IGNORED:
      return "Заряд попри 0 А";
    case EVENT_ZERO_DISCHARGE_IGNORED:
      return "Розряд попри 0 А";
    case EVENT_EMPTY_OPEN:
      return "Батарея розряджена";
    case EVENT_RADIO_LINK_LOST:
      return "Нема радіозв'язку";
    case EVENT_RADIO_BATTERY_FAULT:
      return "Аварія біля батареї";
    case EVENT_BATTERY_NEEDS_OWN_CAN:
      return "Конфлікт на шині CAN";
    case EVENT_BATTERY_CHG_DISCHG_STOP_REQ:
      return battery && battery->own_supply_latch() ? "Замало 12 В" : "Батарея просить стоп";
    case EVENT_BATTERY_CHG_STOP_REQ:
    case EVENT_BATTERY_DISCHG_STOP_REQ:
    case EVENT_BYD_CONTACTOR_FORCE_OPEN:
      return "Батарея просить стоп";
    case EVENT_AUTOMATIC_PRECHARGE_FAILURE:
      return "Збій передзаряду";
    case EVENT_GPIO_CONFLICT:
    case EVENT_GPIO_NOT_DEFINED:
      return "Конфлікт контактів";
    case EVENT_STALE_VALUE:
      return "Дані не змінюються";
    // Warnings
    case EVENT_12V_LOW:
      return "12 В: низька напруга";
    case EVENT_CAN_INVERTER_MISSING:
    case EVENT_MODBUS_INVERTER_MISSING:
      return nullptr;  // Has a line of its own
    case EVENT_SOH_LOW:
      return "Батарея зношена";
    case EVENT_CELL_UNDER_VOLTAGE:
    case EVENT_BATTERY_UNDERVOLTAGE:
      return "Низька напруга";
    case EVENT_CELL_OVER_VOLTAGE:
    case EVENT_BATTERY_OVERVOLTAGE:
      return "Висока напруга";
    case EVENT_CELL_DEVIATION_HIGH:
      return "Розбіг комірок";
    case EVENT_BATTERY_TEMP_DEVIATION_HIGH:
      return "Нерівна температура";
    case EVENT_BATTERY_ISOLATION:
      return "Пробій ізоляції!";
    case EVENT_BATTERY_FUSE:
      return "Згорів запобіжник";
    case EVENT_CONTACTOR_WELDED:
      return "Залип контактор!";
    case EVENT_CONTACTOR_OPEN:
      return "Контактор розімкнувся";
    case EVENT_CAN_NATIVE_BUS_ERROR:
    case EVENT_CANMCP2515_BUS_ERROR:
    case EVENT_CANFD_BUS_ERROR:
    case EVENT_CANFD_2_BUS_ERROR:
    case EVENT_CAN_NATIVE_BUFFER_FULL:
    case EVENT_CANMCP2515_BUFFER_FULL:
    case EVENT_CANFD_BUFFER_FULL:
    case EVENT_CANFD_2_BUFFER_FULL:
    case EVENT_CAN_CORRUPTED_WARNING:
      return "Помилки на CAN";
    case EVENT_CANMCP2515_INIT_FAILURE:
    case EVENT_CANMCP2518FD_INIT_FAILURE:
      return "Не працює CAN плати";
    case EVENT_CURRENT_SENSOR_MISSING:
      return "Датчик струму мовчить";
    case EVENT_SOC_UNAVAILABLE:
    case EVENT_SOC_PLAUSIBILITY_ERROR:
      return "Непевний заряд, %";
    case EVENT_SOH_DIFFERENCE:
      return "Різний знос батарей";
    case EVENT_VOLTAGE_DIFFERENCE_BAT2:
    case EVENT_VOLTAGE_DIFFERENCE_BAT3:
      return "Різна напруга батарей";
    case EVENT_JK_CONTACTORS_OPEN:
      return "Контактори розімкнені";
    case EVENT_JK_BALANCER_SILENT:
      return "Балансир мовчить";
    case EVENT_JK_LEVELER_OFF:
      return "Вимкніть розрядник";
    case EVENT_JK_WIRE_RESISTANCE:
      return "Поганий контакт";
    case EVENT_JK_NO_TEMPERATURE:
      return "Нема датчика темп.";
    case EVENT_RECOVERY_START:
    case EVENT_RECOVERY_END:
    case EVENT_PAUSE_BEGIN:
    case EVENT_OTA_ROLLBACK:
    case EVENT_SD_INIT_FAILED:
    case EVENT_INVERTER_REBOOT_DECLINED:
    case EVENT_PERIODIC_BMS_RESET_FAILURE:
      return nullptr;
    case EVENT_RESET_PANIC:
    case EVENT_RESET_INT_WDT:
    case EVENT_RESET_TASK_WDT:
    case EVENT_RESET_WDT:
    case EVENT_RESET_CPU_LOCKUP:
      return "Плата зависала";
    default:
      return "Дивіться «Події»";
  }
}

// The number that belongs to a fault, from the battery it is about
static void add_fault_value(ScreenData& data, EVENTS_ENUM_TYPE event, int16_t event_data) {
  const uint8_t number = event_battery_number(event);
  const DATALAYER_BATTERY_STATUS_TYPE& status = number == 3   ? datalayer.battery3.status
                                                : number == 2 ? datalayer.battery2.status
                                                              : datalayer.battery.status;
  switch (first_battery_event(event)) {
    case EVENT_CELL_CRITICAL_UNDER_VOLTAGE:
      snprintf(data.fault_value, sizeof(data.fault_value), "%.2f", status.cell_min_voltage_mV / 1000.0f);
      data.fault_unit = "В";
      break;
    case EVENT_CELL_CRITICAL_OVER_VOLTAGE:
      snprintf(data.fault_value, sizeof(data.fault_value), "%.2f", status.cell_max_voltage_mV / 1000.0f);
      data.fault_unit = "В";
      break;
    case EVENT_CELL_DEVIATION_CRITICAL:
      snprintf(data.fault_value, sizeof(data.fault_value), "%d", event_data);
      data.fault_unit = "мВ";
      break;
    case EVENT_BATTERY_OVERHEAT:
      snprintf(data.fault_value, sizeof(data.fault_value), "%d", status.temperature_max_dC / 10);
      data.fault_unit = "°C";
      break;
    case EVENT_ZERO_CHARGE_IGNORED:
    case EVENT_ZERO_DISCHARGE_IGNORED:
      snprintf(data.fault_value, sizeof(data.fault_value), "%.1f", abs(event_data) / 10.0f);
      data.fault_unit = "А";
      break;
    case EVENT_EMPTY_OPEN:
      snprintf(data.fault_value, sizeof(data.fault_value), "%u", data.soc);
      data.fault_unit = "%";
      break;
    default:
      break;
  }
}

static void collect_events(ScreenData& data, uint64_t now_ms) {
  // The first fault is the reason, those after it are mostly its consequences. Of the warnings the latest counts
  uint64_t fault_ms = UINT64_MAX;
  uint64_t warning_ms = 0;
  EVENTS_ENUM_TYPE fault = EVENT_NOF_EVENTS;
  for (int i = 0; i < EVENT_NOF_EVENTS; i++) {
    const EVENTS_ENUM_TYPE event = (EVENTS_ENUM_TYPE)i;
    const EVENTS_STRUCT_TYPE* entry = get_event_pointer(event);
    if (entry->state != EVENT_STATE_ACTIVE && entry->state != EVENT_STATE_ACTIVE_LATCHED) {
      continue;
    }
    const EVENTS_LEVEL_TYPE level = get_event_level(event);
    if (level == EVENT_LEVEL_ERROR) {
      if (entry->timestamp < fault_ms) {
        fault_ms = entry->timestamp;
        fault = event;
      }
    } else if (level == EVENT_LEVEL_WARNING) {
      const char* text = screen_event_text(event);
      const bool reset = event >= EVENT_RESET_UNKNOWN && event <= EVENT_RESET_CPU_LOCKUP;
      if (text && entry->timestamp >= warning_ms && !(reset && now_ms - entry->timestamp > RESET_SHOWN_MS)) {
        warning_ms = entry->timestamp;
        data.warning = text;
      }
    }
  }
  if (datalayer.system.status.system_status == FAULT && fault != EVENT_NOF_EVENTS) {
    data.fault = screen_event_text(fault);
    data.fault = data.fault ? data.fault : "Дивіться «Події»";
    add_fault_value(data, fault, get_event_pointer(fault)->data);
  }
}

static void collect_restart(ScreenData& data) {
  const AutoRestart& restart = auto_restart();
  const RestartState state = restart.state();
  if (state == RestartState::Idle || state == RestartState::Trial) {
    return;
  }
  const bool stopped = state == RestartState::Stopped;
  if (restart.waits_for() == RestartWait::Person && !stopped) {
    return;  // Another fault, which is what has to be seen
  }
  static const char* const REASON[] = {"", "Заряд попри 0 А", "Розряд попри 0 А", "Батарея розряджена", "Замало 12 В"};
  data.fault = nullptr;
  data.restart = true;
  data.restart_empty = restart.reason() == OpenReason::Empty;
  data.restart_reason = REASON[(int)restart.reason()];
  data.restart_left_s = restart.seconds_left();
  data.restart_attempt = AutoRestart::limited(restart.reason()) && !stopped ? restart.attempt() : 0;
  switch (restart.waits_for()) {
    case RestartWait::Inverter:
      data.restart_state = "чекаю інвертор";
      break;
    case RestartWait::Cause:
      data.restart_state = "чекаю норми";
      break;
    case RestartWait::Battery:
      data.restart_state = "чекаю батарею";
      break;
    case RestartWait::Supply:
      data.restart_state = "замало 12 В";
      break;
    case RestartWait::Person:
      data.restart_state = "увімкніть самі";
      break;
    default:
      break;
  }
}

static void collect_waiting(ScreenData& data) {
  const auto& status = datalayer.system.status;
  if (!battery) {
    data.waits_for = "НЕМАЄ БАТАРЕЇ";
    data.waits_note = "Виберіть на сторінці";
  } else if (radio_link.role() == RadioRole::AtInverter && !radio_link.alive(millis64())) {
    data.waits_for = "ШУКАЮ ПЛАТУ";
    data.waits_note = "Радіо до батареї";
  } else if (!battery_detected) {
    data.waits_for = "ЧЕКАЮ БАТАРЕЮ";
    data.waits_note = "Батарея мовчить";
  } else if (emulator_pause_request_ON) {
    data.waits_for = "ПАУЗА";
    data.waits_note = "Заряд і розряд 0 А";
  } else if (!status.inverter_allows_contactor_closing) {
    data.waits_for = "ЧЕКАЮ ІНВЕРТОР";
    data.waits_note = "Нема дозволу замкнути";
  } else if (contactor_control_enabled && status.contactors_engaged == 0) {
    data.waits_for = "ЧЕКАЮ БАТАРЕЮ";
    data.waits_note = "Контактори розімкнені";
  } else if (contactor_control_enabled && status.contactors_engaged == 3) {
    data.waits_for = "ЗАМИКАЮ";
    data.waits_note = "Передзаряд";
  }
}

// How long something has been the same
static uint32_t lasting_s(const char* now, const char*& before, uint64_t& since_ms, uint64_t now_ms) {
  if (now != before) {
    before = now;
    since_ms = now_ms;
  }
  return (now_ms - since_ms) / 1000;
}

// The power over the last minute or so, a forecast from the present one would jump about
static int32_t steady_power_W(int32_t power_W, uint64_t now_ms) {
  static float mean_W = 0;
  static uint64_t last_ms = 0;
  const float dt_s = (now_ms - last_ms) / 1000.0f;
  if (last_ms == 0 || dt_s > 30 || (mean_W > 0) != (power_W > 0)) {
    mean_W = power_W;
  } else {
    mean_W += (power_W - mean_W) * dt_s / (60 + dt_s);
  }
  last_ms = now_ms;
  return (int32_t)mean_W;
}

void collect_screen_data(ScreenData& data, uint64_t now_ms) {
  data = ScreenData();
  const auto& all = datalayer.aggregate;
  data.uptime_s = now_ms / 1000;
  data.soc = all.reported_soc / 100;
  data.current_dA = all.current_dA;
  data.voltage_dV = datalayer.battery.status.voltage_dV ? all.voltage_dV : 0;
  data.power_W = (int32_t)all.current_dA * data.voltage_dV / 100;
  data.max_charge_dA = all.max_charge_current_dA;
  data.max_discharge_dA = all.max_discharge_current_dA;
  data.supply_mV = battery && !auto_restart_cuts_supply() ? battery->supply_voltage_mV() : 0;
  data.waiting_for_charge = wait_for_charge_active();
  data.inverter = !inverter          ? ScreenData::Inverter::None
                  : inverter_talks() ? ScreenData::Inverter::Talks
                                     : ScreenData::Inverter::Silent;

  const DATALAYER_BATTERY_TYPE* const packs[3] = {&datalayer.battery, battery2 ? &datalayer.battery2 : nullptr,
                                                  battery3 ? &datalayer.battery3 : nullptr};
  data.batteries = 0;
  uint32_t total_Wh = 0;
  for (const DATALAYER_BATTERY_TYPE* pack : packs) {
    if (!pack) {
      continue;
    }
    ScreenBattery& shown = data.battery[data.batteries++];
    shown.cell_min_mV = pack->status.cell_min_voltage_mV;
    shown.cell_max_mV = pack->status.cell_max_voltage_mV;
    shown.temperature_min_dC = pack->status.temperature_min_dC;
    shown.temperature_max_dC = pack->status.temperature_max_dC;
    shown.remaining_Wh = pack->status.remaining_capacity_Wh;
    shown.soh_pptt = pack->status.soh_pptt;
    data.remaining_Wh += pack->status.reported_remaining_capacity_Wh;
    total_Wh += pack->info.reported_total_capacity_Wh;
  }

  const int32_t power_W = steady_power_W(data.power_W, now_ms);
  const uint32_t to_go_Wh =
      power_W > 0 ? (total_Wh > data.remaining_Wh ? total_Wh - data.remaining_Wh : 0) : data.remaining_Wh;
  if (abs(power_W) >= 20) {
    const uint64_t minutes = (uint64_t)to_go_Wh * 60 / abs(power_W);
    data.minutes = minutes > 100 * 60 ? 100 * 60 : minutes;
  }

  data.contactors_open = contactors_look_open();

  static const char* waited_for = nullptr;
  static const char* fault_before = nullptr;
  static uint64_t waiting_since_ms = 0;
  static uint64_t fault_since_ms = 0;
  collect_events(data, now_ms);
  data.fault_s = lasting_s(data.fault, fault_before, fault_since_ms, now_ms);
  collect_restart(data);
  collect_waiting(data);
  data.waits_s = lasting_s(data.waits_for, waited_for, waiting_since_ms, now_ms);
}
