#include "main_page_html.h"
#include <WiFi.h>
#include <esp_random.h>
#include <algorithm>
#include <atomic>
#include <new>
#include "../../battery/BATTERIES.h"
#include "../../battery/Battery.h"
#ifndef SMALL_FLASH_DEVICE  // Chargers are left out of the small flash devices
#include "../../charger/CHARGERS.h"
#endif  // SMALL_FLASH_DEVICE
#include "../../communication/contactorcontrol/comm_contactorcontrol.h"
#include "../../communication/nvm/comm_nvm.h"
#include "../../datalayer/battery_aggregate.h"
#include "../../datalayer/datalayer.h"
#include "../../datalayer/datalayer_extended.h"
#include "../../inverter/INVERTERS.h"
#include "../../shunt/Shunt.h"
#include "../display/screen_data.h"
#include "../espnow/radio_link.h"
#include "../hal/board_config.h"
#include "../hal/hal.h"
#include "../network/hostname.h"
#include "../network/network_status.h"
#include "../safety/auto_restart.h"
#include "../safety/safety.h"
#include "../utils/energy_forecast.h"
#include "../utils/events.h"
#include "../utils/millis64.h"
#include "../utils/system_clock.h"
#include "../utils/types.h"
#include "../utils/version.h"
#include "../wifi/wifi.h"
#include "checked_html.h"
#include "html_escape.h"
#include "index_html.h"
#include "theme.h"
#include "webserver.h"

std::string support_phone = SUPPORT_PHONE_DEFAULT;
bool support_phone_shown = true;

void load_support_phone() {
  BatteryEmulatorSettingsStore settings(true);
  support_phone = settings.getString("SUPPHONE", SUPPORT_PHONE_DEFAULT).c_str();
  support_phone_shown = settings.getBool("SUPSHOW", true);
}

bool support_phone_valid(const String& phone) {
  if (phone.length() > 24) {
    return false;
  }
  for (size_t i = 0; i < phone.length(); i++) {
    const char c = phone[i];
    if (!((c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '(' || c == ')' || (c == '+' && i == 0))) {
      return false;
    }
  }
  return true;
}

/* One battery card's worth of numbers, filled either from a single pack or from the aggregate,
   so the three (four) cards on the main page all go through the same renderer. */
struct BatteryCardView {
  uint32_t total_capacity_Wh;
  uint32_t reported_total_capacity_Wh;
  uint32_t remaining_capacity_Wh;
  uint32_t reported_remaining_capacity_Wh;
  uint32_t max_charge_power_W;
  uint32_t max_discharge_power_W;
  int32_t active_power_W;
  uint16_t real_soc;
  uint16_t reported_soc;
  uint16_t soh_pptt;
  bool soh_available;
  uint16_t voltage_dV;
  uint16_t max_charge_current_dA;
  uint16_t max_discharge_current_dA;
  uint16_t cell_max_voltage_mV;
  uint16_t cell_min_voltage_mV;
  uint16_t max_cell_voltage_deviation_mV;
  int16_t current_dA;
  int16_t temperature_max_dC;
  int16_t temperature_min_dC;
};

/* A Tesla pack sends no SOH. The driver calculates one, and while it can't, 99 % goes to the inverter
   with soh_available left true. Here that would look like a reading. */
static bool soh_known(const DATALAYER_BATTERY_TYPE& pack) {
  if (user_selected_battery_type == BatteryType::TeslaModel3Y ||
      user_selected_battery_type == BatteryType::TeslaModelSX) {
    if (&pack == &datalayer.battery) {
      return datalayer_extended.tesla.soh_estimate_known;
    }
    if (&pack == &datalayer.battery2) {
      return datalayer_extended.tesla_2.soh_estimate_known;
    }
  }
  return pack.status.soh_available;
}

static void fill_card_view(BatteryCardView& v, const DATALAYER_BATTERY_TYPE& pack) {
  v.total_capacity_Wh = pack.info.total_capacity_Wh;
  v.reported_total_capacity_Wh = pack.info.reported_total_capacity_Wh;
  v.remaining_capacity_Wh = pack.status.remaining_capacity_Wh;
  v.reported_remaining_capacity_Wh = pack.status.reported_remaining_capacity_Wh;
  /* What this pack's BMS asked for, not what the system settled on. Only the system limits
     are ever converted to a current, so derive this pack's from its own voltage. */
  v.max_charge_power_W = pack.status.bms_max_charge_power_W;
  v.max_discharge_power_W = pack.status.bms_max_discharge_power_W;
  v.max_charge_current_dA = 0;
  v.max_discharge_current_dA = 0;
  if (pack.status.voltage_dV > 10) {
    v.max_charge_current_dA = power_W_to_current_dA(v.max_charge_power_W, pack.status.voltage_dV);
    v.max_discharge_current_dA = power_W_to_current_dA(v.max_discharge_power_W, pack.status.voltage_dV);
  }
  v.active_power_W = pack_power_W(pack.status);
  v.real_soc = pack.status.real_soc;
  v.reported_soc = pack.status.reported_soc;
  v.soh_pptt = pack.status.soh_pptt;
  v.soh_available = soh_known(pack);
  v.voltage_dV = pack.status.voltage_dV;
  v.cell_max_voltage_mV = pack.status.cell_max_voltage_mV;
  v.cell_min_voltage_mV = pack.status.cell_min_voltage_mV;
  v.max_cell_voltage_deviation_mV = pack.info.max_cell_voltage_deviation_mV;
  v.current_dA = pack_current_dA(pack.status);
  v.temperature_max_dC = pack.status.temperature_max_dC;
  v.temperature_min_dC = pack.status.temperature_min_dC;
}

static void fill_card_view_aggregate(BatteryCardView& v) {
  const DATALAYER_AGGREGATE_TYPE& a = datalayer.aggregate;
  v.total_capacity_Wh = a.total_capacity_Wh;
  v.reported_total_capacity_Wh = a.reported_total_capacity_Wh;
  v.remaining_capacity_Wh = a.remaining_capacity_Wh;
  v.reported_remaining_capacity_Wh = a.reported_remaining_capacity_Wh;
  v.max_charge_power_W = a.max_charge_power_W;
  v.max_discharge_power_W = a.max_discharge_power_W;
  v.active_power_W = a.active_power_W;
  v.real_soc = a.real_soc;
  v.reported_soc = a.reported_soc;
  v.soh_pptt = a.soh_pptt;
  // The lowest one: with one pack known, the 99 % of the other is above it
  v.soh_available = a.soh_available && (soh_known(datalayer.battery) || soh_known(datalayer.battery2));
  v.voltage_dV = a.voltage_dV;
  v.max_charge_current_dA = a.max_charge_current_dA;
  v.max_discharge_current_dA = a.max_discharge_current_dA;
  v.cell_max_voltage_mV = a.cell_max_voltage_mV;
  v.cell_min_voltage_mV = a.cell_min_voltage_mV;
  v.max_cell_voltage_deviation_mV = datalayer.battery.info.max_cell_voltage_deviation_mV;
  v.current_dA = a.current_dA;
  v.temperature_max_dC = a.temperature_max_dC;
  v.temperature_min_dC = a.temperature_min_dC;
}

/* The look of the main card, as a class of the page's style: yellow on a warning, red on a fault */
static const char* emulator_status_class() {
  switch (get_emulator_status()) {
    case EMULATOR_STATUS::STATUS_WARNING:
      return "w";
    case EMULATOR_STATUS::STATUS_ERROR:
      return "e";
    case EMULATOR_STATUS::STATUS_UPDATING:
      return "u";
    default:
      return "";
  }
}

/* The main page is split in two. Its styles, buttons and scripts never change, so they are sent
   straight from flash when the page is opened and never rebuilt. Only the live part in between -
   the status blocks and the battery cards - is rendered per request, both into the page and on
   its own for /live, which the page polls instead of reloading itself.

   The live part is rendered into one buffer reserved up front. Arduino's String grows by
   reallocating, so appending a few hundred pieces onto an empty String is a few hundred chances
   to ask a heap that has been up for weeks for an ever larger contiguous block - and when one of
   those fails, concat() drops the append and returns silently, leaving a page with elements
   missing. Reserving turns those chances into one, and that one is checked. Three packs come to
   roughly 9 kB, so this is headroom rather than a land grab. The buffer is sent as it is, with
   no second copy of it on the way out (see MainPageResponse). */
static constexpr size_t LIVE_RESERVE_BYTES = 12288;

/* Differs on every boot, so a page left open can tell that the emulator restarted - after a
   reboot or an OTA update - and reload itself to pick up the page of the running firmware. Drawn
   on first use rather than at startup, when the radio that seeds the RNG may not be up yet. */
static uint32_t boot_id() {
  static uint32_t id = 0;
  if (id == 0) {
    id = esp_random() | 1;
  }
  return id;
}

/* ---- Wording of the live part. The page is Ukrainian; what it shows comes from the datalayer ---- */

static String two_digits(uint32_t value) {
  char buffer[8];
  snprintf(buffer, sizeof(buffer), "%02lu", (unsigned long)value);
  return buffer;
}

// 43 -> "00:00:43", and "3 д 00:02:43" from one day on. The page keeps it ticking between polls.
static String uptime_clock(uint32_t seconds) {
  String text;
  if (seconds >= 86400) {
    text += String((unsigned long)(seconds / 86400)) + " д ";
  }
  return text + two_digits(seconds / 3600 % 24) + ":" + two_digits(seconds / 60 % 60) + ":" + two_digits(seconds % 60);
}

// Watts below 1 kW, kilowatts from there on
static String power_text(float watt, const char* suffix = "") {
  if (watt >= 1000.0f || watt <= -1000.0f) {
    return String(watt / 1000.0f, 1) + " кВт" + suffix;
  }
  return String(watt, 0) + " Вт" + suffix;
}

// The measured power, in whole watts up to 10 kW: rounded to 0.1 kW it would hardly seem to move
static String live_power_text(int32_t watt) {
  return watt > -10000 && watt < 10000 ? String((int)watt) + " Вт" : power_text(watt);
}

static String kwh_text(uint32_t wh) {
  return String(wh / 1000.0f, 1);
}

static String row(const char* name, const String& value, const char* css = "") {
  return String("<div class='r ") + css + "'><span>" + name + "</span><b>" + value + "</b></div>";
}

static String tick_mark(bool ok) {
  return ok ? String("✓") : String("<i class=bad>✗</i>");
}

static const char* battery_activity(int32_t current_dA) {
  return current_dA == 0 ? "Батарея в очікуванні" : (current_dA < 0 ? "Розряд батареї" : "Заряд батареї");
}

// Who sets the limit right now. Kept in step with get_charging_status_text() by asking it.
static const char* limiting_factor_text(int32_t current_dA) {
  const char* status = get_charging_status_text(current_dA, datalayer.battery_settings.inverter_limits_charge,
                                                datalayer.battery_settings.inverter_limits_discharge,
                                                datalayer.battery_settings.user_settings_limit_charge,
                                                datalayer.battery_settings.user_settings_limit_discharge);
  if (strstr(status, "(Inverter")) {
    return " (обмежує інвертор)";
  }
  if (strstr(status, "(Settings")) {
    return " (обмежують налаштування)";
  }
  if (strstr(status, "(Battery")) {
    return " (обмежує батарея)";
  }
  return "";
}

static const char* limit_source(bool remote, bool manual) {
  return remote ? "(дистанційно)" : (manual ? "(вручну)" : "(BMS)");
}

/* Where the needle of a gauge points: -90 is the discharge limit, 0 is idle, 90 is the charge
   limit. A limit of zero gives no scale of its own, so a fixed one is used: otherwise the few
   hundred mA a paused system draws would throw the needle against the stop. */
static int needle_angle(float value, float discharge_limit, float charge_limit, float fallback) {
  float limit = value < 0 ? discharge_limit : charge_limit;
  if (limit < fallback / 10) {
    limit = fallback;
  }
  const float angle = value / limit * 90.0f;
  return (int)(angle > 90 ? 90 : (angle < -90 ? -90 : angle));
}

// The page script draws the dial from these attributes, so the arc itself is not sent with every poll
static String gauge(const char* id, const String& name, int angle, const String& value, const String& discharge_limit,
                    const String& charge_limit, bool stopped) {
  return String("<div class=g><span>") + name + "</span><div class=d id=" + id + " data-a='" + String(angle) +
         "'></div><b>" + value + "</b><div class='lim" + (stopped ? " bad" : "") + "'><span>Розряд<b>до " +
         discharge_limit + "</b></span><span>Заряд<b>до " + charge_limit + "</b></span></div></div>";
}

// All cells read so far, in mV; the page script draws the bars. The box opens the Cellmonitor page.
static void append_cells(CheckedHtml& content, const BatteryCardView& v, const DATALAYER_BATTERY_TYPE& pack,
                         uint8_t pack_number) {
  const uint16_t delta = v.cell_max_voltage_mV - v.cell_min_voltage_mV;
  content += "<a class=c href='/cellmonitor?battery=" + String((int)pack_number) +
             "'><span>Елементи мін / макс (різниця)</span><b>" + String((int)v.cell_min_voltage_mV) + " / " +
             String((int)v.cell_max_voltage_mV) + " мВ <i" +
             (delta > v.max_cell_voltage_deviation_mV ? " class=bad>(" : ">(") + String((int)delta) + " мВ)</i></b>";
  content += "<div class=m data-c='";
  bool first = true;
  for (uint16_t i = 0; i < pack.info.number_of_cells && i < MAX_AMOUNT_CELLS; i++) {
    if (pack.status.cell_voltages_mV[i] == 0) {
      continue;
    }
    char cell[8];
    snprintf(cell, sizeof(cell), first ? "%u" : ",%u", (unsigned)pack.status.cell_voltages_mV[i]);
    content += cell;
    first = false;
  }
#ifndef SMALL_FLASH_DEVICE
  if (pack_number == 1 && battery) {
    const String groups = battery->cell_groups_json();
    if (groups.length() > 0) {
      content += "' data-g='" + groups;
    }
  }
#endif  // SMALL_FLASH_DEVICE
  content += "'></div></a>";
}

static const DATALAYER_BATTERY_TYPE& pack_data(uint8_t pack_number) {
  return pack_number == 3 ? datalayer.battery3 : (pack_number == 2 ? datalayer.battery2 : datalayer.battery);
}

// Appears only for integrations that report it
static void append_bms_status(CheckedHtml& content) {
  if (!battery || !battery->supports_real_BMS_status()) {
    return;
  }
  const char* text = "??";
  switch (datalayer.battery.status.real_bms_status) {
    case BMS_ACTIVE:
      text = "OK";
      break;
    case BMS_FAULT:
      text = "ПОМИЛКА";
      break;
    case BMS_DISCONNECTED:
      text = "ВІД'ЄДНАНО";
      break;
    case BMS_STANDBY:
      text = "ОЧІКУВАННЯ";
      break;
    default:
      break;
  }
  content += row("Стан BMS", text);
}

/* SOC as a filled battery and SOH, on top of every battery card. real_soc is shown below when the
   SOC the inverter sees is a rescaled one. */
static void append_soc(CheckedHtml& content, const BatteryCardView& v, uint16_t soc, bool scaled) {
  content += "<div class=s><div><div class=h><span>SOC</span><b>" + String(soc / 100.0f, 2) +
             "%</b></div><div class=b><i style='width:" + String((int)(soc > 10000 ? 100 : soc / 100)) +
             "%'></i></div>";
  if (scaled) {
    content += "<span>Реальний: " + String(v.real_soc / 100.0f, 2) + "%</span>";
  }
  // Unknown until the integration has decoded one, rather than the default shown as if it had been read
  content += "</div><div class=v><span>SOH</span><b>" +
             (v.soh_available ? String(v.soh_pptt / 100.0f, 2) + "%" : String("—")) + "</b></div></div>";
}

static int power_angle(const BatteryCardView& v) {
  return needle_angle(v.active_power_W, v.max_discharge_power_W, v.max_charge_power_W, 4000.0f);
}

static int current_angle(const BatteryCardView& v) {
  return needle_angle(v.current_dA, v.max_discharge_current_dA, v.max_charge_current_dA, 100.0f);
}

/* How long the battery lasts. Only the numbers are sent: the energy left, the time, and the average
   power expected in each hour from the running one on, negative where it is a guess. The page script
   walks along them and draws the chart (fc() in main_page_end). */
static void append_forecast(CheckedHtml& content, uint32_t remaining_Wh) {
  static EnergyForecast::Hour hours[EnergyForecast::HOURS_AHEAD];  // Only the web server's task gets here
  const uint64_t now = clock_utc_s();
  if (!clock_valid || !energy_forecast.ahead(now, hours)) {
    content += "<div class=a><span>Прогноз роботи від батареї</span><b>";
    content += clock_valid ? "збираю дані" : "чекаю точний час";
    content += "</b></div>";
    return;
  }
  char text[80];  // The longest is the one just below
  snprintf(text, sizeof(text), "<div class=a data-e='%lu' data-t='%lu' data-w='", (unsigned long)remaining_Wh,
           (unsigned long)now);
  content += text;
  for (int i = 0; i < EnergyForecast::HOURS_AHEAD; i++) {
    snprintf(text, sizeof(text), "%s%s%u", i ? "," : "", hours[i].estimated ? "-" : "", (unsigned)hours[i].watt);
    content += text;
  }
  content += "'></div>";
}

/* One battery card. pack_number 0 is the combined card of several packs and 1-3 are the packs; system
   marks the card that speaks for the installation, which is the battery itself when there is only one.

   The system card carries exactly what leaves for the inverter: the scaled SOC and capacity, and the
   limits the inverter is actually given along with what is setting them. The combined card leaves the
   cells and temperatures to the cards of the packs right below it.

   The card of one pack of several looks the same but carries only that pack: real SOC and capacity
   with no scaling, since the SOC window is a system-wide setting, and the limits its own BMS asked
   for. A zero there is a limit like any other: that BMS allows nothing right now. */
static void render_battery_card(CheckedHtml& content, const BatteryCardView& v, uint8_t pack_number, bool system) {
  const bool scaled = system && datalayer.battery_settings.soc_scaling_active;
  const bool stopped = system && datalayer.system.info.equipment_stop_active;

  if (system) {
    content += "<div class='k bat ";
    content += emulator_status_class();
    content += "'>";
  } else {
    content += datalayer.system.status.system_status == FAULT ? "<div class='k pk e'>" : "<div class='k pk'>";
    content += "<h2>Батарея " + String((int)pack_number) + "</h2>";
  }
  append_soc(content, v, scaled ? v.reported_soc : v.real_soc, scaled);

  String title = "Струм";
  String discharge_limit = String(v.max_discharge_current_dA / 10.0f, 1) + " А";
  String charge_limit = String(v.max_charge_current_dA / 10.0f, 1) + " А";
  if (system && !stopped) {
    const char* charge_source = limit_source(datalayer.battery_settings.remote_settings_limit_charge,
                                             datalayer.battery_settings.user_settings_limit_charge);
    const char* discharge_source = limit_source(datalayer.battery_settings.remote_settings_limit_discharge,
                                                datalayer.battery_settings.user_settings_limit_discharge);
    // One source for both directions goes in the title, two different ones go by their limits
    if (strcmp(charge_source, discharge_source) == 0) {
      title += String(" ") + charge_source;
    } else {
      discharge_limit += String("<i>") + discharge_source + "</i>";
      charge_limit += String("<i>") + charge_source + "</i>";
    }
  }
  char power_id[4] = "p0";
  char current_id[4] = "i0";
  power_id[1] += pack_number;
  current_id[1] += pack_number;
  content += "<div class=gs>";
  content += gauge(power_id, "Потужність", power_angle(v), live_power_text(v.active_power_W),
                   power_text(v.max_discharge_power_W), power_text(v.max_charge_power_W), stopped);
  content += gauge(current_id, title, current_angle(v), String(v.current_dA / 10.0f, 1) + " А", discharge_limit,
                   charge_limit, stopped);
  content +=
      "</div><div class=t><div class=v><span>Напруга</span><b>" + String(v.voltage_dV / 10.0f, 1) + " В</b></div>";
  if (pack_number != 0) {
    content += "<div class=v><span>Температура мін / макс</span><b>" + String(v.temperature_min_dC / 10.0f, 1) + " / " +
               String(v.temperature_max_dC / 10.0f, 1) + " °C</b></div>";
  }
  content += "</div><div class='v q'><span>Ємність: залишок / повна</span><b>" +
             kwh_text(scaled ? v.reported_remaining_capacity_Wh : v.remaining_capacity_Wh) + " / " +
             kwh_text(scaled ? v.reported_total_capacity_Wh : v.total_capacity_Wh) + " кВт·год</b>";
  if (scaled) {
    content += "<span>Реальна: " + kwh_text(v.remaining_capacity_Wh) + " / " + kwh_text(v.total_capacity_Wh) +
               " кВт·год</span>";
  }
  content += "</div>";
  if (system) {
    append_forecast(content, scaled ? v.reported_remaining_capacity_Wh : v.remaining_capacity_Wh);
  }
  if (pack_number != 0) {
    append_cells(content, v, pack_data(pack_number), pack_number);
  }
  if (pack_number == 1) {
    append_bms_status(content);
    const String advice = battery ? battery->advice() : String();
    if (advice.length() > 0) {
      if (user_selected_battery_type == BatteryType::JkBalancers) {
        content += "<a class=adv href='/jk'>" + advice + "</a>";
      } else {
        content += "<span class=adv>" + advice + "</span>";
      }
    }
  }
  content += "<p>";
  content += battery_activity(v.current_dA);
  if (system) {
    content += limiting_factor_text(v.current_dA);
  }
  content += "</p></div>";
}

/* State of the contactors of pack 2 or 3: what was commanded when they are driven by PWM, else the
   level read back from the pin, which shows an overloaded output. */
static void append_extra_contactor(CheckedHtml& content, const char* name, bool engaged, gpio_num_t pin) {
  if (!pwm_contactor_control) {
    if (pin == GPIO_NUM_NC) {
      return;
    }
    engaged = digitalRead(pin) == HIGH;
  }
  content += row(name, engaged ? "Замкнено" : "<i class=bad>Розімкнено</i>");
}

static void append_support(CheckedHtml& content) {
  if (!support_phone_shown || support_phone.empty()) {
    return;
  }
  // tel: takes digits and a leading plus only. A Ukrainian number typed as 0XX... gets its +38
  String digits;
  for (char c : support_phone) {
    if ((c >= '0' && c <= '9') || (c == '+' && digits.length() == 0)) {
      digits += c;
    }
  }
  content += "<a class=sup href='tel:";
  content += (digits.length() == 10 && support_phone[0] == '0') ? "+38" : "";
  content += digits;
  content += "'><span>Техпідтримка</span><b>" + html_escape(support_phone.c_str()) + "</b></a>";
}

static void append_network(CheckedHtml& content) {
  content += "<div class=n>";
  if (network_connected()) {
    content += "<span>" + html_escape(ssid.empty() ? active_hostname().c_str() : ssid.c_str()) + "</span><span>" +
               WiFi.localIP().toString() + "</span>";
  } else if (!ssid.empty()) {
    content += "<span>" + html_escape(ssid.c_str()) + "</span><span>Не підключено</span>";
  } else {
    content += "<span>Домашній Wi-Fi</span><span>Не налаштовано</span>";
  }
  content += "</div>";
  if (ap_active) {
    content += "<div class=n><span>Точка доступу плати</span><span>" + WiFi.softAPIP().toString() + "</span></div>";
  }
}

// Only while "Performance profiling" is on in the settings; meant for developers
static void append_performance(CheckedHtml& content) {
  if (!datalayer.system.info.performance_measurement_active) {
    return;
  }
  content += row("Вільна пам'ять", String(ESP.getFreeHeap()) + " / " + String(ESP.getMaxAllocHeap()));
  FlashMode_t mode = ESP.getFlashChipMode();
  content += row("Flash", String(mode == FM_QIO    ? "QIO"
                                 : mode == FM_QOUT ? "QOUT"
                                 : mode == FM_DIO  ? "DIO"
                                 : mode == FM_DOUT ? "DOUT"
                                                   : "?") +
                              ", " + String(ESP.getFlashChipSize() / (1024 * 1024)) + " MB");
  content += row("Core task max", String(datalayer.system.status.core_task_max_us) + " us");
  content += row("Core task 10 s", String(datalayer.system.status.core_task_10s_max_us) + " us");
  content += row("MQTT 10 s", String(datalayer.system.status.mqtt_task_10s_max_us) + " us");
  content += row("WIFI 10 s", String(datalayer.system.status.wifi_task_10s_max_us) + " us");
  content += row("10ms", String(datalayer.system.status.time_snap_10ms_us) + " us");
  content += row("Values", String(datalayer.system.status.time_snap_values_us) + " us");
  content += row("CAN/serial RX", String(datalayer.system.status.time_snap_comm_us) + " us");
  content += row("CAN TX", String(datalayer.system.status.time_snap_cantx_us) + " us");
}

static void append_status_card(CheckedHtml& content) {
  content += "<div class='k y";
  content += (datalayer.system.status.system_status == FAULT) ? " e'>" : "'>";

  switch (datalayer.system.status.system_status) {
    case ACTIVE:
      content += row("Стан системи", "OK");
      break;
    case UPDATING:
      content += row("Стан системи", "ОНОВЛЕННЯ");
      break;
    case FAULT:
      content += row("Стан системи", "ПОМИЛКА");
      content += "<button onclick='Events()'>Показати причину</button>";
      break;
    case INACTIVE:
      content += row("Стан системи", "НЕ АКТИВНА");
      break;
    case STANDBY:
      content += row("Стан системи", "ОЧІКУВАННЯ");
      break;
    default:
      content += row("Стан системи", "?");
      break;
  }

  switch (emulator_pause_status) {
    case NORMAL:
      content += row("Стан роботи", "працює");
      break;
    case PAUSING:
      content += row("Стан роботи", "<i class=bad>стає на паузу</i>");
      break;
    case PAUSED:
      content += row("Стан роботи", "<i class=bad>ПАУЗА</i>");
      break;
    case RESUMING:
      content += row("Стан роботи", "<i class=bad>відновлюється</i>");
      break;
    default:
      content += row("Стан роботи", "<i class=bad>?</i>");
      break;
  }

  content += row("Дозвіл плати на контактори", tick_mark(datalayer.system.status.system_status != FAULT));
  content +=
      row("Дозвіл інвертора на контактори", tick_mark(datalayer.system.status.inverter_allows_contactor_closing));
  if (battery2) {
    const bool allowed = datalayer.system.status.battery2_allowed_contactor_closing;
    content += row("Батарея 2 може приєднатися", tick_mark(allowed) + (allowed ? "" : " різниця напруг"));
  }
  if (battery3) {
    const bool allowed = datalayer.system.status.battery3_allowed_contactor_closing;
    content += row("Батарея 3 може приєднатися", tick_mark(allowed) + (allowed ? "" : " різниця напруг"));
  }

  if (contactor_control_enabled) {
    switch (datalayer.system.status.contactors_engaged) {
      case 0:
        content += row("Контактори", "<i class=bad>Розімкнено</i>");
        break;
      case 1:
        content += row("Контактори", pwm_contactor_control ? "Замкнено (економ)" : "Замкнено");
        break;
      case 2:
        content += row("Контактори", "<i class=bad>Розімкнено через помилку</i>");
        // Says what to do now, so it is shown outright and works offline too
        content +=
            "<p>Плата надто довго була в критичній помилці. Знайдіть причину на сторінці «Журнал подій». Щоб "
            "продовжити роботу, перезавантажте плату!</p>";
        break;
      case 3:
        content += row("Контактори", "Передзаряд");
        break;
      default:
        break;
    }
    if (contactor_control_enabled_double_battery && battery2) {
      append_extra_contactor(content, "Контактор батареї 2", datalayer.system.status.contactors_battery2_engaged,
                             esp32hal->SECOND_BATTERY_CONTACTORS_PIN());
    }
    if (contactor_control_enabled_triple_battery && battery3) {
      append_extra_contactor(content, "Контактор батареї 3", datalayer.system.status.contactors_battery3_engaged,
                             esp32hal->TRIPLE_BATTERY_CONTACTORS_PIN());
    }
  }

  if (clock_valid) {
    // Unix seconds, UTC as all time in Battery Emulator; the page script shows them in the browser's
    // time zone and keeps them ticking. %lu: they fit in 32 bits until 2106.
    char clock[96];
    snprintf(clock, sizeof(clock), "<div class=r><span>Годинник</span><b id=utc data-t='%lu'></b></div>",
             (unsigned long)clock_utc_s());
    content += clock;
  }
  content += "</div>";
}

#ifndef SMALL_FLASH_DEVICE
static void append_charger_card(CheckedHtml& content) {
  if (!charger) {
    return;
  }
  content += "<div class='k y'><h2>Зарядний пристрій</h2>";
  content += row("Висока напруга", tick_mark(datalayer.charger.charger_HV_enabled));
  content += row("Допоміжні 12 В", tick_mark(datalayer.charger.charger_aux12V_enabled));
  content += row("Вихідна потужність", power_text(charger->outputPowerDC()));
  if (charger->efficiencySupported()) {
    content += row("ККД", String(charger->efficiency()) + "%");
  }
  content += row("Вихід HVDC",
                 String(charger->HVDC_output_voltage(), 2) + " В, " + String(charger->HVDC_output_current(), 2) + " А");
  content += row("Вихід LVDC",
                 String(charger->LVDC_output_voltage(), 2) + " В, " + String(charger->LVDC_output_current(), 2) + " А");
  content +=
      row("Вхід AC", String(charger->AC_input_voltage(), 2) + " В, " + String(charger->AC_input_current(), 2) + " А");
  content += "</div>";
}
#endif  // SMALL_FLASH_DEVICE

/* The name without what is plain anyway, to fit next to the version on a narrow phone:
   "Volvo / Polestar 69/78kWh SPA battery" -> "Volvo / Polestar 69/78", "... Mach-E battery" -> "... Mach-E" */
static String short_battery_name(const char* full) {
  String name = full;
  int end = name.indexOf("kWh SPA");
  if (end < 0 && name.endsWith(" battery")) {
    end = name.length() - strlen(" battery");
  }
  return end > 0 ? name.substring(0, end) : name;
}

// The small print at the bottom: which board this is and what it talks to. The version stands next to
// it and never changes, so it is in main_page_end, along with the card that opens from it.
static void append_info_card(CheckedHtml& content) {
  content += "<div class=inf><span>";
#if defined(HW_LILYGO)
  content += "LilyGo T-CAN485";
#elif defined(HW_LILYGO2CAN)
  content += "LilyGo T-2CAN";
#else
  content += html_escape(esp32hal->name());
#endif
  content += "</span>";
  if (inverter) {
    content += "<span>";
    content += inverter->name();
    content += " ";
    content += datalayer.system.info.inverter_brand;
    content += "</span>";
  }
  if (battery) {
    content += "<span>";
    content += short_battery_name(datalayer.system.info.battery_protocol);
    content += battery3 ? " ③" : (battery2 ? " ②" : "");
    content += datalayer.battery.info.chemistry == battery_chemistry_enum::LFP ? " (LFP)" : "";
    content += "</span>";
  }
  if (user_selected_shunt_type != ShuntType::None) {
    content += "<span>вимірювання: ";
    content += datalayer.system.info.shunt_protocol;
#ifndef SMALL_FLASH_DEVICE
    if (user_selected_shunt_type == ShuntType::Qnhck2_16 || user_selected_shunt_type == ShuntType::Cab500) {
      // Whether its reading is what the inverter gets: running, calibrated and within range
      content += " " + tick_mark(datalayer.shunt.available);
    }
#endif  // SMALL_FLASH_DEVICE
    content += "</span>";
  }
#ifndef SMALL_FLASH_DEVICE
  if (charger) {
    content += "<span>зарядний пристрій: ";
    content += charger->name();
    content += "</span>";
  }
#endif  // SMALL_FLASH_DEVICE
  if (datalayer.system.info.CPU_measurement_enabled) {
    content += "<span>процесор " + String(datalayer.system.info.CPU_temperature, 1) + " °C</span>";
  }
  append_performance(content);
  content += "</div>";
}

/* Only while the contactors wait to close again, or the battery for a charge. Another fault has its own place on the
   page, and the button would do nothing then. */
static void append_auto_restart(CheckedHtml& content) {
  const AutoRestart& restart = auto_restart();
  const RestartState state = restart.state();
  const bool open = state == RestartState::Waiting || state == RestartState::Starting || state == RestartState::Stopped;
  if (!open && !wait_for_charge_active()) {
    return;
  }
  content += "<div class='k ar'>";
  if (!open) {
    content += "<h2>Чекаю зарядки</h2><span>Розряд 0 А. Інвертор може брати до 1 А для себе.</span></div>";
    return;
  }
  static const char* const REASON[] = {"", "Інвертор заряджав попри 0 А", "Інвертор розряджав попри 0 А",
                                       "Батарея розряджена", "Замало 12 В для контакторів"};
  static const char* const WAITS[] = {"Замикаю",
                                      "",
                                      "Чекаю сигнал інвертора",
                                      "Чекаю, доки показники стануть нормальні",
                                      "Чекаю дані батареї",
                                      "Чекаю 12 В",
                                      "Автоматичні спроби закінчились"};
  content += "<h2>Контактори розімкнені</h2><span>";
  content += REASON[(int)restart.reason()];
  if (AutoRestart::limited(restart.reason()) && state != RestartState::Stopped) {
    content += ". Спроба " + String((int)restart.attempt()) + " з " + String((int)AutoRestart::MAX_ATTEMPTS);
  }
  content += "</span><b>";
  const bool other_fault = restart.waits_for() == RestartWait::Person && state != RestartState::Stopped;
  if (other_fault) {
    content += "Спершу усуньте іншу аварію, вона на сторінці «Події»";
  } else if (restart.waits_for() == RestartWait::Time) {
    char text[64];
    snprintf(text, sizeof(text), "Наступна спроба через %02u:%02u", restart.seconds_left() / 60,
             restart.seconds_left() % 60);
    content += text;
  } else {
    content += WAITS[(int)restart.waits_for()];
  }
  content += "</b>";
  if (auto_restart_cuts_supply()) {
    content += "<span>Живлення BMS вимкнено, щоб берегти 12 В</span>";
  }
  if (!other_fault && state != RestartState::Starting) {
    content += "<button onclick='restartNow()'>Запустити зараз</button>";
  }
  content += "</div>";
}

// The other board of a radio link
static void append_radio_link(CheckedHtml& content) {
  const RadioRole role = radio_link.role();
  if (role == RadioRole::None) {
    return;
  }
  const uint64_t now = millis64();
  const bool alive = radio_link.alive(now);
  const bool at_inverter = role == RadioRole::AtInverter;
  content += alive ? "<div class=k>" : "<div class='k e'>";
  content += at_inverter ? "<h2>Плата біля батареї</h2>" : "<h2>Плата біля інвертора</h2>";
  char text[64];
  if (alive) {
    const int rssi = radio_link.rssi();
    snprintf(text, sizeof(text), "%s, %d&nbsp;дБм", rssi > -67 ? "добре" : rssi > -80 ? "середнє" : "слабке", rssi);
    content += row("Радіо", text);
  } else if (radio_link.ever()) {
    snprintf(text, sizeof(text), "немає %lu с", (unsigned long)(radio_link.age_ms(now) / 1000));
    content += row("Радіозв'язок", text);
  } else {
    content += row("Радіозв'язок", "шукаю плату");
  }

  if (at_inverter) {
    RadioBatteryData data;
    if (radio_link.get(data)) {
      if (alive) {
        content += row("Реальний заряд", String(data.real_soc_pptt / 100.0f, 1) + " %");
      }
      if (data.flags & RadioBatteryData::FAULT) {
        // The numbers of the events are only the same with the same firmware
        const char* reason = data.fault < EVENT_NOF_EVENTS && !radio_link.other_version(now)
                                 ? screen_event_text((EVENTS_ENUM_TYPE)data.fault)
                                 : nullptr;
        content += row("Аварія на тій платі", reason ? reason : "причина в її «Подіях»");
      }
    }
  } else {
    if (alive) {
      content += row("Інвертор на зв'язку", tick_mark(inverter_talks()));
    }
    if (datalayer.system.info.equipment_stop_far) {
      content += "<p>На тій платі натиснуто аварійну зупинку. Зніміть її там.</p>";
    }
  }

  if (!radio_link.ready()) {
    content += "<p>Впишіть у налаштуваннях однаковий код на обох платах, від 8 символів.</p>";
  } else if (!alive && radio_link.other_code(now)) {
    content += "<p>Поруч є плата з іншим кодом. Код має бути однаковий.</p>";
  } else if (radio_link.other_version(now)) {
    content += "<p>На платах різні прошивки. Поставте однакову.</p>";
  } else if (!alive && at_inverter) {
    content += "<p>Інвертору передаю 0 А, доки зв'язок не повернеться.</p>";
  } else if (!alive) {
    content += "<p>Батарею захищаю далі сам.</p>";
  }
  content += "</div>";
}

static bool render_live(CheckedHtml& content) {
  if (!content.reserve(LIVE_RESERVE_BYTES)) {
    return false;
  }
  /* What the fixed part of the page needs from this render: which button of each pair to show,
     and which boot served it. */
  char state[96];
  snprintf(state, sizeof(state), "<i id='S' hidden data-b='%08lx' data-p='%d' data-e='%d' data-k='%u'></i>",
           (unsigned long)boot_id(), emulator_pause_request_ON ? 1 : 0,
           datalayer.system.info.equipment_stop_active ? 1 : 0, (unsigned)selected_theme);
  content += state;

  append_support(content);

  const uint32_t uptime_s = (uint32_t)(millis64() / 1000);
  content += "<div class='k top'><span>Час роботи</span><h1 id=up data-t='" + String((unsigned long)uptime_s) + "'>" +
             uptime_clock(uptime_s) + "</h1>";
  append_network(content);
  content += "</div>";

#ifdef HW_UNIFIED_S3
  // Without a board config there is no battery, inverter, charger or contactor to report on, so
  // that is the whole live part until one loads. send_main_page() picks the buttons that fit.
  if (!board_config.valid) {
    return content.good();
  }
#endif  // HW_UNIFIED_S3

  if (battery) {
    append_auto_restart(content);
    BatteryCardView view;
    content += datalayer.system.info.configured_batteries > 1 ? "<div class='bats two'>" : "<div class=bats>";
    fill_card_view_aggregate(view);
    if (datalayer.system.info.configured_batteries > 1) {
      // The whole installation on top, then the packs
      render_battery_card(content, view, 0, true);
      content += "<div class=ps>";
      fill_card_view(view, datalayer.battery);
      render_battery_card(content, view, 1, false);
      fill_card_view(view, datalayer.battery2);
      render_battery_card(content, view, 2, false);
      if (battery3) {
        fill_card_view(view, datalayer.battery3);
        render_battery_card(content, view, 3, false);
      }
      content += "</div>";
    } else {
      /* The pack and the installation are the same thing, so read the aggregate: it is what the
         inverter is given, and it already holds this pack's scaled figures. */
      render_battery_card(content, view, 1, true);
    }
    content += "</div>";
  }

  content += "<div class=st>";
  append_status_card(content);
  append_radio_link(content);
#ifndef SMALL_FLASH_DEVICE
  append_charger_card(content);
#endif  // SMALL_FLASH_DEVICE
  content += "</div>";
  append_info_card(content);
  return content.good();
}

/* How often the needles are asked for in between two full updates. The T-CAN485 has little memory to
   spare, so it is asked half as often. */
#ifdef SMALL_FLASH_DEVICE
#define GAUGE_POLL_MS "2000"
#else
#define GAUGE_POLL_MS "1000"
#endif  // SMALL_FLASH_DEVICE

/* The fixed part of the main page, around the live part. The styles come before it; the buttons and
   the scripts after it. The buttons whose label follows the emulator's state come in pairs, both
   hidden until the script shows the right one from the live part's state.

   #pg is one grid. #live has no box of its own (display:contents), so the cards in it and the fixed
   buttons take their places in the same grid by name: one column on a phone held upright, two when
   it lies on its side. */
static const char main_page_head[] =
    INDEX_HTML_NAV_LINK R"html(<style>body{max-width:940px;padding:8px 12px 12px;box-sizing:border-box}
#pg{display:grid;grid-template-columns:minmax(0,1fr);grid-template-areas:'sup' 'note' 'top' 'act' 'ar' 'bat' 'st' 'nav' 'inf' 'ab'}
#live{display:contents}#live>*{transition:opacity .2s;-webkit-tap-highlight-color:transparent}#live.dim>*{opacity:.5}
#pg span{color:var(--k7);font-size:14px;line-height:17px}#pg i{font-style:normal}#pg .adv{display:block;color:var(--k11);font-size:15px;line-height:20px;padding:8px 0}#pg .bad,#pg .bad b,#pg .bad span{color:var(--k19)}
.sup{grid-area:sup;min-height:44px;margin-bottom:6px;display:flex;align-items:center;justify-content:center;gap:10px;text-decoration:none;font-size:19px}
#pg .sup span{font-size:16px}
#note{grid-area:note;color:var(--k20);font-weight:700;padding:0 0 10px}
.k{background:var(--k1);border-radius:28px;padding:16px 20px;margin-bottom:10px;border:1px solid transparent;display:flex;flex-direction:column;gap:8px;min-width:0}
.k h2{margin:0}.k p{margin:0;padding-top:9px;border-top:1px solid var(--k6);font-size:16px;font-weight:700}
.top{grid-area:top;gap:2px}.top h1{margin:0 0 6px;font-size:34px;line-height:38px;font-variant-numeric:tabular-nums}
.n{display:flex;justify-content:space-between;gap:12px;padding-top:10px;border-top:1px solid var(--k6);margin-top:4px}
#pg .n span{font-size:16px;line-height:20px;font-weight:700;color:#fff;overflow-wrap:anywhere}#pg .n span+span{white-space:nowrap}
.act{grid-area:act;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;margin-bottom:10px}#pg .act button,#pg .nav button{padding:5px 3px;font-size:13px;line-height:16px;border-radius:12px;min-width:0}
.ar{grid-area:ar}.bats{grid-area:bat;min-width:0}.st{grid-area:st;display:flex;flex-direction:column;min-width:0}
.bat{background:var(--k2);padding:14px 18px}#pg .w{background:#5C4300;border-color:var(--k20)}#pg .e{background:var(--k18);border-color:var(--k19)}#pg .u{background:#2B35AF}
.s{display:grid;grid-template-columns:minmax(0,2fr) minmax(0,1fr);gap:16px;align-items:start}
.h{display:flex;justify-content:space-between;align-items:baseline}.h b{font-size:26px;line-height:30px}
.b{height:24px;box-sizing:border-box;border:2px solid #fff;border-radius:7px;padding:2px;margin:4px 7px 4px 0;position:relative}
.b:after{content:'';position:absolute;right:-7px;top:5px;width:4px;height:10px;border-radius:0 3px 3px 0;background:#fff}
.b i{display:block;height:100%;border-radius:3px;background:var(--k9)}
.v{display:flex;flex-direction:column}.v b,.c>b{font-size:18px;line-height:22px}.s .v b{font-size:26px;line-height:32px}.s .v{padding-top:12px}
.gs{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:18px;padding:9px 0;border:solid var(--k6);border-width:1px 0}
.g{display:flex;flex-direction:column;align-items:center;min-width:0}.g>b{font-size:21px;line-height:25px;font-variant-numeric:tabular-nums}
.d{width:100%;max-width:150px;aspect-ratio:160/92}.d svg{width:100%;height:100%;display:block}
.lim{width:100%;display:flex;justify-content:space-between;gap:6px;margin-top:4px}.lim span{text-align:left}.lim span+span{text-align:right}
#pg .lim span{font-size:13px;line-height:16px;color:var(--k11)}#pg .lim span+span{color:var(--k10)}.lim b{display:block;color:#fff;white-space:nowrap}.lim b i{display:block}
.t{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}.t .v:only-child{grid-column:span 2}
.c{display:flex;flex-direction:column;gap:3px;padding-top:8px;border-top:1px solid var(--k6);text-decoration:none}
.m{display:flex;align-items:flex-end;gap:1px;height:56px}.m:empty{display:none}.m i{flex:1;min-width:0;background:var(--k9)}.m .z{background:var(--k5)}.m .x{background:#fff}
.pk{padding:14px 18px}.pk h2{text-align:center}
.ps{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:0 10px}
.r{display:flex;justify-content:space-between;align-items:baseline;gap:12px;text-align:left}.r b{text-align:right;font-size:16px}
.y{background:var(--k3);flex-grow:1;justify-content:center}#pg .y .r span{font-size:16px;line-height:20px;color:#fff}
.nav{grid-area:nav;display:flex;flex-wrap:wrap;gap:6px;margin-bottom:6px}.nav button{flex:1 1 30%}
.inf{grid-area:inf;text-align:left;padding:4px 166px 4px 6px;align-self:center;min-width:0}#pg .inf>span{display:block;font-size:12px;line-height:18px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}#pg .inf>span:first-child{color:#fff;font-weight:700}
.vb{grid-area:inf;justify-self:end;align-self:center;display:flex;align-items:center;gap:8px;text-align:left;border-radius:14px;padding:8px 10px;background:var(--k1);box-shadow:inset 0 0 0 1px var(--k6)}.vb svg{width:36px;height:21px}#pg .vb span{font-size:11px;line-height:14px}.vb b{display:block;font-size:15px;line-height:18px;color:#fff;white-space:nowrap}
#ab{grid-area:ab;background:var(--k3);margin-top:8px}.li{display:flex;align-items:center;gap:10px;text-align:left}.li svg,.fl{flex:none;width:18px;height:18px}.li .fl{height:12px;border-radius:2px;background:linear-gradient(#0057B7 50%,#FFD700 50%)}.li:first-child svg{width:44px;height:26px}.li b,.li b+span{display:block}.li b{font-size:18px;line-height:23px}.tp{border-top:1px solid var(--k6);padding-top:4px;align-items:center}#pg .sm{font-size:12px}#ab [data-u='']{display:none}
.th{display:flex}.th button{width:44px;padding:0;background:none!important;display:grid;place-items:center}.th i{width:24px;height:24px;border-radius:50%;box-sizing:border-box;border:2px solid rgba(255,255,255,.35)}.th [aria-pressed=true] i{border:3px solid #fff}
.a{border-top:1px solid var(--k6);padding-top:9px;display:flex;flex-direction:column;gap:6px;min-width:0}.a:empty{display:none}.fh{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}.fh b{font-size:21px;line-height:26px;white-space:nowrap}.a svg{display:block;width:100%}.a text{font-size:11px;fill:var(--k7)}.a .z{font-size:13px;font-weight:700;fill:#fff}
@media(min-width:700px) and (orientation:landscape){
#pg{grid-template-columns:250px minmax(0,1fr);grid-template-rows:auto auto auto auto auto 1fr auto auto auto;column-gap:8px;grid-template-areas:'note note' 'ar ar' 'sup bat' 'top bat' 'act bat' 'st bat' 'ps ps' 'nav nav' 'inf inf' 'ab ab'}
.k{border-radius:22px;padding:10px 16px;margin-bottom:8px;gap:5px}.sup{min-height:30px;margin-bottom:6px;font-size:17px}#pg .sup span{font-size:14px}
.top h1{font-size:28px;line-height:32px;margin:0}.n{padding-top:5px;margin-top:2px}#pg .n span{font-size:14px;line-height:18px}
.act{gap:6px;margin-bottom:8px}#pg .y .r span,.y .r b{font-size:14px;line-height:18px}
.bats{display:contents}.bat{grid-area:bat;display:grid;grid-template-columns:minmax(0,3fr) minmax(0,4fr);grid-template-areas:'s g' 't g' 'q g' 'a a' 'c c' 'r r' 'p p';align-content:space-between;gap:6px 18px}
.s{grid-area:s;gap:10px}.gs{grid-area:g;border-width:0 0 0 1px;padding:0 0 0 14px;gap:14px;align-content:center}.bat .t{grid-area:t;grid-template-columns:auto auto;justify-content:space-around}.q{grid-area:q}.bat .c{grid-area:c;padding-top:6px;flex-flow:row wrap;justify-content:space-between;align-items:center}.bat .m{flex:0 0 100%}.bat>.r{grid-area:r}.bat>p{grid-area:p;padding-top:6px;font-size:15px}
.h b,.s .v b{font-size:20px;line-height:24px}.s .v{padding-top:0}.v b,.c>b{font-size:16px;line-height:20px}.bat .v span{font-size:13px;line-height:16px}.m{height:20px}.a{grid-area:a;flex-direction:row;gap:14px;padding-top:6px;align-items:center;justify-content:center}.fh{grid-template-columns:auto;flex:none;width:124px;gap:3px}.fh b{font-size:17px;line-height:21px}.a .ch{flex:1;min-width:0}.ps{grid-area:ps;gap:0 8px}#pg .bat .lim span{font-size:11.5px}.two .bat{align-content:space-evenly;grid-template-columns:minmax(0,2fr) minmax(0,3fr)}.two .bat .d{max-width:180px}.two .bat .g>b{font-size:24px;line-height:28px}.pk .gs{border-width:1px 0;padding:6px 0;gap:10px}.pk .t{grid-template-columns:auto auto;justify-content:space-around}
.ps>:nth-child(3),.ps>:nth-last-child(3),.ps>:nth-child(2):nth-last-child(2){padding:10px 12px}.pk:nth-last-child(n+3) .lim span,.pk:nth-last-child(n+3)~.pk .lim span{font-size:11px!important}.pk .m{height:40px}
.nav{flex-wrap:nowrap}#ab{width:400px;justify-self:end}.nav button{flex:1 1 0}}
@media(prefers-reduced-motion:reduce){#pg *{transition:none!important}}
</style><div id=pg><div id=note hidden></div><div id=live>)html";

// Pause and the contactors, right below the first card. Each asks first, except for resuming.
static const char main_page_actions[] =
    R"html(</div><div class=act><button id='P0' hidden onclick="if(confirm('Поставити заряд і розряд на паузу? Максимальний заряд і розряд стане нульовим, енергія не йтиме.'))PauseBattery(true)">Пауза заряду<br>і розряду</button><button id='P1' hidden onclick='PauseBattery(false)'>Відновити заряд<br>і розряд</button><button id='E0' class=red hidden onclick="if(confirm('Плата спробує розімкнути контактори батареї. Точно?'))estop(true)">Розімкнути<br>контактори</button><button id='E1' class=go hidden onclick="if(confirm('Плата спробує замкнути контактори й дозволить передачу енергії. Точно?'))estop(false)">Замкнути<br>контактори</button></div><nav class=nav><button onclick="location='/advanced'">Дані<br>батареї</button><button onclick='Events()'>Журнал<br>подій</button><button onclick="location='/settings'">Налаштування<br>плати</button><button onclick="location='/canreplay'">Інструменти<br>CAN</button>)html";
#ifdef HW_UNIFIED_S3
/* Stands in for main_page_actions (and the log button) while no board config is loaded. Only what
   makes sense without hardware: configuring it, network settings, OTA and a reboot. The style hides
   the pairs the page script looks up. Whether a config is loaded only changes across a reboot, which
   reloads the page, so this is picked once when the page is opened. */
static const char main_page_actions_unconfigured[] =
    R"html(</div><style>#P0,#P1,#E0,#E1{display:none!important}</style><i id=P0></i><i id=P1></i><i id=E0></i><i id=E1></i><nav class=nav><button onclick="location='/hardware'">Обладнання</button><button onclick="location='/settings'">Налаштування</button><button onclick="location='/update'">Оновлення прошивки</button><button onclick='Events()'>Журнал<br>подій</button>)html";
#endif  // HW_UNIFIED_S3
static const char main_page_log_button[] = "<button onclick=\"location='/log'\">Журнал<br>роботи</button>";
static const char main_page_more_buttons[] = "<button onclick='askReboot()'>Перезапуск<br>плати</button>";
static const char main_page_logout_button[] = "<button onclick=\"location='/logout'\">Вийти</button>";

/* The page script polls /live and swaps it in, instead of reloading the whole page:
   - A hidden tab does not poll at all; it catches up the moment it is shown again.
   - A failed poll keeps what is on screen and retries in 5 s. From the second failure in a row
     the data is dimmed and the reason shown, so stale numbers never pass for fresh ones.
   - A 403 means the request was refused (password protection off, not from the local network),
     which retrying does not change. Polling stops at once and the reason is shown; showing the
     tab again does not restart it, only a tap or click on the live part or the note does.
   - A poll answered by a different boot means the emulator restarted (reboot, OTA update), so
     the page reloads to get the page of the firmware now running. Rebooting from this page just
     keeps polling until that happens, instead of navigating away after a fixed delay.
   - Pause and the contactor buttons refresh the live part right away instead of reloading.
   - A tap or click on the live part (or on the note above it) refreshes it at once. Not when it
     lands on a link, a button or a help text of its own, or ends a text selection, and not within
     1 s of the last request, so tapping away cannot hammer the emulator.
   - deco() draws what the live part only describes: the gauges, whose needles start from where they
     pointed before the swap and swing to the new angle, and the cell bars. The bars stand around
     half height, and their scale does not go finer than 150 mV: 20 mV between cells looks like the
     nothing it is, and only from about 100 mV on it catches the eye.
   - now() moves the needles in between two polls, by asking /now for them alone. It stays quiet
     while a poll is out or failing.
   - fc() draws the forecast: it walks along the expected hours until the energy is used up.
   - The uptime and the emulator's clock tick on by the browser's clock until the next poll.
   Plain ES5, so a browser too old for fetch() still parses it and falls back to reloading. The
   page does without COMMON_JAVASCRIPT: its reboot() would navigate away after a fixed delay. */
static const char main_page_end[] =
    R"html(</nav><button class=vb aria-expanded=false aria-controls=ab onclick='about(this)'><svg viewBox='0 0 44 26'><rect x=1 y=1 width=38 height=24 rx=5 fill=none stroke=#fff stroke-width=2 /><path d='M40 8h2a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2h-2z' fill=#fff /><path d='M3 13V6a3 3 0 0 1 3-3h28a3 3 0 0 1 3 3v7z' fill=#0057B7 /><path d='M3 13v7a3 3 0 0 0 3 3h28a3 3 0 0 0 3-3v-7z' fill=#FFD700 /></svg><span><b>)html" BUILD_VERSION_SHORT
    R"html(</b>UI Lite mod)html" BUILD_VERSION_NOTE R"html(</span></button>
<div class=k id=ab hidden><div class=li><svg viewBox='0 0 44 26'><rect x=1 y=1 width=38 height=24 rx=5 fill=none stroke=#fff stroke-width=2 /><path d='M40 8h2a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2h-2z' fill=#fff /><path d='M3 13V6a3 3 0 0 1 3-3h28a3 3 0 0 1 3 3v7z' fill=#0057B7 /><path d='M3 13v7a3 3 0 0 0 3 3h28a3 3 0 0 0 3-3v-7z' fill=#FFD700 /></svg><div><b>Battery Emulator )html" BUILD_VERSION_SHORT
    R"html(</b><span>UI Lite mod)html" BUILD_VERSION_NOTE
    R"html(</span></div></div><div class=li><i class=fl></i><span>Українською мовою</span></div><div class=li><svg viewBox='0 0 16 16' fill=#fff><path d='M14.5 1.5c-3 1-6 4-7.5 6.5l1.5 1.5c2.5-1.5 5-5 6-8zM6 9c-2 0-3 1.2-3 2.8 0 1-.6 1.7-1.5 2 2.5 1 6 .4 6-2.6z'/></svg><span>Свій інтерфейс, теми, прогноз батареї</span></div><div class=li><svg viewBox='0 0 16 16' fill=#fff><path d='M14.5 1.5C8 1.5 4 5 3.5 10.5L1.5 14l1 .7L4.7 11.5C10 12 13 9.5 13.5 6H10l4-1.5z'/></svg><span>Лише вибрані батареї та інвертори</span></div><div class='r tp'><span>Колір</span><div class=th role=group aria-label='Колір'><button onclick='theme(0)' aria-label='Синій'><i style='background:#1D5B94'></i></button><button onclick='theme(1)' aria-label='Бірюзовий'><i style='background:#428A9D'></i></button><button onclick='theme(2)' aria-label='Зелений'><i style='background:#5D895A'></i></button></div></div><div class=r><span>Збірка</span><b>)html" BUILD_COMMIT
    R"html(</b></div><button data-u=')html" BUILD_URL
    R"html(' onclick='window.open(this.getAttribute("data-u"))'>Файли та код версії</button><span class=sm>На основі Battery Emulator від dalathegreat<br>Ліцензія GPL-3.0</span></div></div>
<script>var V=)html" GAUGE_POLL_MS R"html(;
function Events(){location='/events'}
function g(i){return document.getElementById(i)}
function send(u,f){var x=new XMLHttpRequest();x.onload=function(){if(f)f();tick()};x.open('GET',u,true);x.send()}
function PauseBattery(p){send('/pause?value='+p)}
function estop(s){send('/equipmentStop?value='+s)}
function restartNow(){if(confirm('Замкнути контактори зараз?'))send('/autoRestart?value=1')}
function askReboot(){if(confirm('Точно перезавантажити плату? Якщо плата керує контакторами, під час перезавантаження вони розімкнуться!'))send('/reboot',function(){R=1})}
var L=g('live'),N=g('note'),T,B,F=0,R=0,Q=0,M=0,X=0,O=0,U=0,A={};
function z(n){return(n<10?'0':'')+n}
function clk(){var u=g('utc'),p=g('up'),d,s;if(u){d=new Date(+new Date+O);u.textContent=z(d.getDate())+'.'+z(d.getMonth()+1)+'.'+d.getFullYear()+' '+z(d.getHours())+':'+z(d.getMinutes())+':'+z(d.getSeconds())}
if(p){s=Math.floor((new Date-U)/1000);p.textContent=(s>=86400?Math.floor(s/86400)+' д ':'')+z(Math.floor(s/3600)%24)+':'+z(Math.floor(s/60)%60)+':'+z(s%60)}}
function deco(){var G,n,s,i,j,e,a,c,w,o,h,q=document.querySelectorAll('.d');
for(i=0;i<q.length;i++){e=q[i];a=+e.getAttribute('data-a');w=A[e.id]||0;A[e.id]=a;
e.innerHTML='<svg viewBox="0 0 160 92"><g fill="none" stroke-width="10"><path d="M18 82A62 62 0 0 1 78 20" stroke="var(--k9)"/><path d="M82 20A62 62 0 0 1 142 82" stroke="var(--k10)"/></g><g fill="#fff"><path style="transform-origin:80px 82px" d="M77 82L78.5 44H73L80 29L87 44H81.5L83 82Z"/><circle cx="80" cy="82" r="7"/></g></svg>';
o=e.querySelector('[style]').style;o.transform='rotate('+w+'deg)';e.getBoundingClientRect();o.transition='transform .8s ease';o.transform='rotate('+a+'deg)'}
fc();q=document.querySelectorAll('.m');
for(i=0;i<q.length;i++){c=q[i].getAttribute('data-c');if(!c)continue;c=c.split(',').map(Number);a=Math.min.apply(0,c);w=Math.max.apply(0,c);o=Math.max(150,w-a);h='';G={};n=0;JSON.parse(q[i].getAttribute('data-g')||'[]').forEach(function(x,k){G[n]=k%2+1;n+=x[1]});n=n==c.length;s=1;
for(j=0;j<c.length;j++){e=n&&G[j];if(e)s=e;h+='<i'+(w>a&&(c[j]==a||c[j]==w)?' class=x':s>1?' class=z':'')+' style="'+(e&&j?'margin-left:3px;':'')+'height:'+Math.round((57+(c[j]-(a+w)/2)*82/o)*10)/10+'%"></i>'}q[i].innerHTML=h}}
function when(d){var n=new Date(+new Date+O),h=z(d.getHours())+':'+z(d.getMinutes());return d.toDateString()==n.toDateString()?h:['нд','пн','вт','ср','чт','пт','сб'][d.getDay()]+' '+h}
function fc(){var e=document.querySelector('.a[data-w]'),w,p,s0,h,E,n,i,q,v,mx=0,sum=0,W,H,C,B,X,Y,o='',ln,end,sp,t0,d,lx;if(!e)return;
w=e.getAttribute('data-w').split(',');E=E0=+e.getAttribute('data-e');t0=+e.getAttribute('data-t');s0=t0%3600/3600;h=s0;p=[[h,E]];
while(h<w.length&&E>1){v=Math.abs(w[Math.floor(h)]);n=Math.min(Math.floor(h)+1,h+E/v);E-=v*(n-h);if(n-h<1e-6)E=0;h=n;p.push([h,Math.max(0,E)])}
end=E>1?0:h;h-=s0;sp=Math.min(Math.max((end||w.length)-s0+h*.07,6),w.length-s0);d=new Date(Math.round((t0+h*3600)/300)*300000);n=Math.round(h*12)*5;
e.innerHTML='<div class=fh>'+(end?'<div class=v><span>Вистачить до</span><b>'+when(d)+'</b></div>':'')+'<div class=v'+(end?'><span>Це ще':' style="grid-column:1/-1"><span>Вистачить на')+'</span><b'+(end&&h<2?' style="color:var(--k20)"':'')+'>'+(!end?'понад 3 доби':'≈ '+(n>=2880?Math.floor(n/1440)+' д '+Math.floor(n%1440/60)+' год':(n>=60?Math.floor(n/60)+' год ':'')+n%60+' хв'))+'</b></div></div><div class=ch></div>';
e=e.lastChild;W=e.clientWidth||308;H=window.matchMedia&&matchMedia('(min-width:700px) and (orientation:landscape)').matches?78:104;B=H-15;C=18;
X=function(x){return((x-s0)/sp*W).toFixed(1)};Y=function(x){return(B-(B-C-4)*x/(E0||1)).toFixed(1)};
for(i=0;i<s0+sp&&i<w.length;i++){v=Math.abs(w[i]);mx=Math.max(mx,v);sum+=v}sum/=i;
for(i=0;i<s0+sp&&i<w.length;i++){v=Math.abs(w[i]);q=Math.max(i,s0);n=v/mx*(B-C)*.62;o+='<rect x="'+(+X(q)+.5)+'" y="'+(B-n).toFixed(1)+'" width="'+Math.max(.5,X(Math.min(i+1,s0+sp))-X(q)-1).toFixed(1)+'" height="'+n.toFixed(1)+'" rx="1.5" style="fill:var('+(v>sum*1.25?'--k20':'--k9')+')" opacity="'+(end&&i>=end?.2:w[i]<0?.45:.9)+'"/>'}
ln=p.map(function(a){return X(a[0])+','+Y(a[1])}).join(' ');
o+='<polygon points="0,'+B+' '+ln+' '+X(p[p.length-1][0])+','+B+'" fill="#fff" opacity=".13"/><polyline points="'+ln+'" fill="none" stroke="#fff" stroke-width="2.2" stroke-linejoin="round"/><path d="M0 '+B+'H'+W+'" style="stroke:var(--k6)"/><text x="0" y="'+(H-2)+'">зараз</text>';lx=36;
for(i=1;i<s0+sp;i++){v=new Date((t0-t0%3600+i*3600)*1000).getHours();q=+X(i);
if((v==1||v==13)&&q>8&&q<W-8)o+='<g transform="translate('+q+',9)">'+(v==1?'<path d="M4-5a5.5 5.5 0 1 0 2.5 7.5A4.5 4.5 0 0 1 4-5z" style="fill:var(--k7)"/>':'<g stroke="#F2D27A" stroke-width="1.4" stroke-linecap="round"><circle r="2.8" fill="#F2D27A"/><path d="M0-5v-2M0 5v2M-5 0h-2M5 0h2M3.5-3.5l1.5-1.5M-3.5 3.5l-1.5 1.5M3.5 3.5l1.5 1.5M-3.5-3.5l-1.5-1.5"/></g>')+'</g>';
if(v%6==0&&q-lx>16&&q<W-8&&(!end||Math.abs(q-Math.min(X(end),W-18))>30)){o+='<text x="'+q+'" y="'+(H-2)+'" text-anchor="middle">'+v+'</text>';lx=q}}
if(end){q=+X(end);o+='<path d="M'+q+' '+C+'V'+B+'" stroke="#fff" stroke-dasharray="2 3"/><circle cx="'+q+'" cy="'+B+'" r="4.5" fill="#fff"/>'+(q>70?'<text class=z x="'+Math.min(q,W-18)+'" y="'+(H-2)+'" text-anchor="middle">'+z(d.getHours())+':'+z(d.getMinutes())+'</text>':'')}
e.innerHTML='<svg viewBox="0 0 '+W+' '+H+'" role=img aria-label="Прогноз заряду">'+o+'</svg>'}
var E0=0,J=0;
function now(){if(document.hidden||X||Q||J||F||!window.fetch)return;J=1;setTimeout(function(){J=0},8000);
fetch('/now',{cache:'no-store'}).then(function(r){return r.ok?r.text():''}).then(function(h){J=0;if(Q)return;h.split('\n').forEach(function(l){l=l.split('|');var e=l[2]&&g(l[0]),n=e&&e.querySelector('[style]');
if(n){A[l[0]]=+l[1];n.style.transform='rotate('+(+l[1])+'deg)';e.nextElementSibling.textContent=l[2]}})},function(){J=0})}
function about(b){var a=g('ab');a.hidden=!a.hidden;b.setAttribute('aria-expanded',!a.hidden);if(!a.hidden)a.scrollIntoView({block:'nearest'})}
function mark(k){for(var i=0,b=document.querySelectorAll('.th button');i<b.length;i++)b[i].setAttribute('aria-pressed',i==k)}
function theme(k){send('/theme?value='+k,function(){var l=document.querySelector('link[href^="/theme.css"]');if(l)l.href='/theme.css?'+k+(+new Date)})}
function state(){var s=g('S'),u=g('utc'),p=g('up');if(u)O=u.getAttribute('data-t')*1000-new Date;if(p)U=new Date-p.getAttribute('data-t')*1000;clk();deco();if(!s)return'';mark(s.getAttribute('data-k'));p=s.getAttribute('data-p')=='1';var e=s.getAttribute('data-e')=='1';
g('P0').hidden=p;g('P1').hidden=!p;g('E0').hidden=e;g('E1').hidden=!e;return s.getAttribute('data-b')}
function later(ms){clearTimeout(T);T=setTimeout(tick,ms)}
function tick(){clearTimeout(T);if(document.hidden||X)return;if(Q){Q=2;return}
if(!window.fetch)return location.reload();
Q=1;M=+new Date;var a=window.AbortController?new AbortController():0,w=a&&setTimeout(function(){a.abort()},8000);
function end(ms){clearTimeout(w);var q=Q;Q=0;if(!X)later(q>1?0:ms>0?ms:5000)}
fetch('/live',{cache:'no-store',signal:a?a.signal:undefined})
.then(function(r){return r.text().then(function(h){X=r.status==403;if(!r.ok)throw h;return h})})
.then(function(h){L.innerHTML=h;var b=state();if(B&&b&&b!=B)location.reload();
B=b||B;F=0;L.className='';N.hidden=true;return R?3000:5000},
function(m){if(++F>1||X){L.className='dim';N.hidden=false;
N.textContent=X?'Доступ дозволено лише з домашньої мережі.':(R?'Плата перезавантажується.':'Немає зв’язку з платою.')+' Пробую ще раз...'}
return 5000}).then(end,end)}
L.onclick=N.onclick=function(e){var t=e.target;if(t.closest&&t.closest('a,button,[onclick],.hb')||String(getSelection())||new Date-M<1000)return;
F=F||1;X=0;tick()};
document.addEventListener('visibilitychange',tick);
B=state();later(5000);setInterval(clk,1000);setInterval(now,V);window.addEventListener('resize',fc);
</script>)html" INDEX_HTML_FOOTER;

// Shown in place of the live part when there is not enough memory to render it. The page retries
// on its own, and fills in as soon as a render succeeds.
static const char main_page_low_memory[] =
    "<div class='k top'>Зараз замало вільної пам'яті. За кілька секунд сторінка спробує ще раз.</div>";

namespace {
// Only one /live answer is out at a time; see send_main_page().
std::atomic<bool> live_busy{false};

/* Sends the page as a few pieces back to back: the fixed ones straight from flash, the live part
   from the buffer it was rendered into. Unlike the template engine, which copied everything
   after the first TCP segment into a cache of its own, nothing is held twice. */
class MainPageResponse : public AsyncAbstractResponse {
 public:
  explicit MainPageResponse(bool holds_live_slot) : AsyncAbstractResponse(nullptr), holds_live_slot(holds_live_slot) {
    _code = 200;
    _contentType = "text/html";
  }
  ~MainPageResponse() override {
    if (holds_live_slot) {
      live_busy.store(false);
    }
  }

  // The text must stay valid and unchanged until the response is gone.
  void add(const char* text, size_t length) {
    if (length > 0 && count < MAX_PARTS) {
      parts[count] = text;
      lengths[count] = length;
      count++;
      _contentLength += length;
    }
  }

  bool _sourceValid() const override { return true; }

  size_t _fillBuffer(uint8_t* data, size_t len) override {
    size_t written = 0;
    while (written < len && part < count) {
      const size_t n = std::min(len - written, lengths[part] - offset);
      memcpy(data + written, parts[part] + offset, n);
      written += n;
      offset += n;
      if (offset == lengths[part]) {
        part++;
        offset = 0;
      }
    }
    return written;
  }

  String live;

 private:
  static constexpr uint8_t MAX_PARTS = 8;
  const char* parts[MAX_PARTS] = {};
  size_t lengths[MAX_PARTS] = {};
  uint8_t count = 0;
  uint8_t part = 0;
  size_t offset = 0;
  bool holds_live_slot;
};
}  // namespace

template <size_t N>
static void add_part(MainPageResponse* page, const char (&text)[N]) {
  page->add(text, N - 1);
}

static void send_unavailable(AsyncWebServerRequest* request, const char* reason) {
  AsyncWebServerResponse* response = request->beginResponse(503, "text/plain", reason);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void send_main_page(AsyncWebServerRequest* request, bool live_only) {
  /* A poll that finds another page's answer still going out is turned away: it keeps what it
     shows and asks again in a few seconds. That bounds the heap the polls can take however many
     pages are open. Opening the page is never turned away. */
  if (live_only && live_busy.exchange(true)) {
    send_unavailable(request, "Emulator busy.");
    return;
  }
  MainPageResponse* page = new (std::nothrow) MainPageResponse(live_only);
  if (!page) {
    if (live_only) {
      live_busy.store(false);
    }
    send_unavailable(request, "Not enough free memory to update right now.");
    return;
  }

  CheckedHtml live;
  const bool rendered = render_live(live);
  if (rendered) {
    page->live = live.take();
  }

  if (live_only) {
    if (!rendered) {
      delete page;  // frees the slot
      send_unavailable(request, "Not enough free memory to update right now.");
      return;
    }
    page->add(page->live.c_str(), page->live.length());
    page->addHeader("Cache-Control", "no-store");
  } else {
    page->add(index_html_header, strlen(index_html_header));
    add_part(page, main_page_head);
    if (rendered) {
      page->add(page->live.c_str(), page->live.length());
    } else {
      add_part(page, main_page_low_memory);
    }
#ifdef HW_UNIFIED_S3
    if (!board_config.valid) {
      add_part(page, main_page_actions_unconfigured);
    } else
#endif  // HW_UNIFIED_S3
    {
      add_part(page, main_page_actions);
      if (datalayer.system.info.web_logging_active
#ifdef SDCARD
          || datalayer.system.info.SD_logging_active
#endif
      ) {
        add_part(page, main_page_log_button);
      }
    }
    add_part(page, main_page_more_buttons);
    if (webserver_auth) {
      add_part(page, main_page_logout_button);
    }
    add_part(page, main_page_end);
  }
  request->send(page);
}

void send_gauges_now(AsyncWebServerRequest* request) {
  String text;
#ifdef HW_UNIFIED_S3
  if (!board_config.valid) {
    request->send(200, "text/plain", text);
    return;
  }
#endif  // HW_UNIFIED_S3
  const int packs = battery ? datalayer.system.info.configured_batteries : 0;
  text.reserve(200);
  BatteryCardView view;
  // The same cards as in render_live(): one pack speaks for the installation, several come after it
  for (int card = packs > 1 ? 0 : 1; card <= packs; card++) {
    if (card == 0 || packs == 1) {
      fill_card_view_aggregate(view);
    } else {
      fill_card_view(view, pack_data(card));
    }
    text += "p" + String(card) + "|" + String(power_angle(view)) + "|" + live_power_text(view.active_power_W) + "\ni" +
            String(card) + "|" + String(current_angle(view)) + "|" + String(view.current_dA / 10.0f, 1) + " А\n";
  }
  AsyncWebServerResponse* response = request->beginResponse(200, "text/plain", text);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}
