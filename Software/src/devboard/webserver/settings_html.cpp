#include "settings_html.h"
#include <Arduino.h>
#include "../../../src/communication/contactorcontrol/comm_contactorcontrol.h"
#include "../../../src/communication/equipmentstopbutton/comm_equipmentstopbutton.h"
#ifndef SMALL_FLASH_DEVICE  // Chargers are left out of the small flash devices
#include "../../charger/CHARGERS.h"
#endif  // SMALL_FLASH_DEVICE
#include "../../communication/can/comm_can.h"
#include "../../communication/nvm/comm_nvm.h"
#include "../../datalayer/battery_aggregate.h"
#include "../../datalayer/datalayer.h"
#include "../hal/board_config.h"
#include "../mqtt/mqtt.h"
#include "../network/hostname.h"  // default_hostname()
#include "../network/ntp.h"       // ntp_dhcp_server()
#include "html_escape.h"
#include "hw_settings_filter.h"
#include "index_html.h"
#include "main_page_html.h"  // SUPPORT_PHONE_DEFAULT
#include "src/battery/BATTERIES.h"
#include "src/battery/JK-BALANCER-BATTERY.h"
#include "src/inverter/INVERTERS.h"
#include "src/shunt/CAB500.h"
#include "src/shunt/QNHCK2-16.h"
#include "src/shunt/Shunt.h"

#include <algorithm>
#include <map>

extern bool settingsUpdated;

template <typename E>
constexpr auto to_underlying(E e) noexcept {
  return static_cast<std::underlying_type_t<E>>(e);
}

template <typename EnumType>
std::vector<EnumType> enum_values() {
  static_assert(std::is_enum_v<EnumType>, "Template argument must be an enum type.");

  constexpr auto count = to_underlying(EnumType::Highest);
  std::vector<EnumType> values;
  for (int i = 1; i < count; ++i) {
    values.push_back(static_cast<EnumType>(i));
  }
  return values;
}

template <typename EnumType, typename Func>
std::vector<std::pair<String, EnumType>> enum_values_and_names(Func name_for_type,
                                                               const EnumType* noneValue = nullptr) {
  auto values = enum_values<EnumType>();

  std::vector<std::pair<String, EnumType>> pairs;

  for (auto& type : values) {
    auto name = name_for_type(type);
    if (name != nullptr) {
      pairs.push_back(std::pair(String(name), type));
    }
  }

  std::sort(pairs.begin(), pairs.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

  if (noneValue) {
    pairs.insert(pairs.begin(), std::pair(name_for_type(*noneValue), *noneValue));
  }

  return pairs;
}

template <typename TEnum, typename Func>
String options_for_enum_with_none(TEnum selected, Func name_for_type, TEnum noneValue) {
  String options;
  TEnum none = noneValue;
  auto values = enum_values_and_names<TEnum>(name_for_type, &none);
  for (const auto& [name, type] : values) {
    options +=
        ("<option value=\"" + String(static_cast<int>(type)) + "\"" + (selected == type ? " selected" : "") + ">");
    options += name;
    options += "</option>";
  }
  return options;
}

template <typename TEnum, typename Func>
String options_for_enum(TEnum selected, Func name_for_type) {
  String options;
  auto values = enum_values_and_names<TEnum>(name_for_type, nullptr);
  for (const auto& [name, type] : values) {
    if (name[0] == '\0')
      continue;  // Don't show blank options
    options +=
        ("<option value=\"" + String(static_cast<int>(type)) + "\"" + (selected == type ? " selected" : "") + ">");
    options += name;
    options += "</option>";
  }
  return options;
}

#ifdef HW_UNIFIED_S3
// Like options_for_enum_with_none(), with the ports the board config does not
// enable on the integrations that need them, in a data-needs attribute, for the
// note PORT_NOTE_SCRIPT shows under the list while one of them is selected.
template <typename TEnum, typename Func>
String options_for_board(TEnum selected, Func name_for_type, TEnum noneValue) {
  String options;
  TEnum none = noneValue;
  auto values = enum_values_and_names<TEnum>(name_for_type, &none);
  for (const auto& [name, type] : values) {
    options += ("<option value=\"" + String(static_cast<int>(type)) + "\"" + (selected == type ? " selected" : ""));
    const String needs = missing_ports(type);
    if (needs.length()) {
      options += " data-needs=\"" + needs + "\"";
    }
    options += ">";
    options += name;
    options += "</option>";
  }
  return options;
}
#endif

// What the battery and inverter lists offer: a type without a name is left out of them. With
// SELECTED_ONLY the image carries a few integrations only, and picking another would run none at all.
static const char* name_for_offered_battery(BatteryType type) {
#ifdef SELECTED_ONLY
  const auto offered = supported_battery_types();
  if (std::find(offered.begin(), offered.end(), type) == offered.end()) {
    return nullptr;
  }
#endif  // SELECTED_ONLY
  return name_for_battery_type(type);
}

static const char* name_for_offered_inverter(InverterProtocolType type) {
#ifdef SELECTED_ONLY
  const auto offered = supported_inverter_protocols();
  if (std::find(offered.begin(), offered.end(), type) == offered.end()) {
    return nullptr;
  }
#endif  // SELECTED_ONLY
  return name_for_inverter_type(type);
}

template <typename TMap>
String options_from_map(int selected, const TMap& value_name_map) {
  String options;
  for (const auto& [value, name] : value_name_map) {
    options += "<option value=\"" + String(value) + "\"";
    if (selected == value) {
      options += " selected";
    }
    options += ">";
    options += name;
    options += "</option>";
  }
  return options;
}

// Shared IPv4 validation regex for every IP input on the settings page. Injected via the %IPPATTERN%
// placeholder rather than repeated in the HTML template, so it only occupies flash once.
static const char* const IPV4_PATTERN = R"(((25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(25[0-5]|2[0-4]\d|1?\d?\d))";

#ifdef HW_LILYGO2CAN
static const std::map<int, String> led_modes = {{0, "Classic"},     {1, "Energy Flow"},     {2, "Heartbeat"},
                                                {3, "GRB Classic"}, {4, "GRB Energy Flow"}, {5, "GRB Heartbeat"}};
#else
static const std::map<int, String> led_modes = {{0, "Classic"}, {1, "Energy Flow"}, {2, "Heartbeat"}};
#endif

// Periodic BMS reset interval, stored in hours.
static const std::map<int, String> bms_reset_intervals = {{24, "24h"}, {48, "48h"}};

#ifndef SMALL_FLASH_DEVICE
static const std::map<int, String> bmw_i3_soc_havrla_modes = {{0, "Disable (use BMS SOC)"},
                                                              {1, "Auto (use Havrla if &gt;5% difference)"},
                                                              {2, "Enable (always use Havrla)"}};
#endif  // SMALL_FLASH_DEVICE

// Balancing strategy of a LEAF pack, sent to its LBC as CHG_STA_RQ in 0x1F2 while it starts up.
// The key is the two-bit signal value itself, which is what gets stored: 00b (no request), 01b
// (normal charge), 10b (quick charge). 11b (charge stop request) is deliberately not offered.
static const std::map<int, String> leaf_chg_sta_rq = {{0, "Aggressive"}, {1, "Conservative"}, {2, "Off"}};

static const std::map<int, String> tesla_countries = {
    {21843, "US (USA)"},     {17217, "CA (Canada)"},  {18242, "GB (UK & N Ireland)"},
    {17483, "DK (Denmark)"}, {17477, "DE (Germany)"}, {16725, "AU (Australia)"}};

static const std::map<int, String> tesla_mapregion = {
    {8, "ME (Middle East)"}, {2, "NONE"},       {3, "CN (China)"},     {6, "TW (Taiwan)"}, {5, "JP (Japan)"},
    {0, "US (USA)"},         {7, "KR (Korea)"}, {4, "AU (Australia)"}, {1, "EU (Europe)"}};

static const std::map<int, String> tesla_chassis = {{0, "Model S"}, {1, "Model X"}, {2, "Model 3"}, {3, "Model Y"}};

static const std::map<int, String> tesla_pack = {{0, "50 kWh"}, {2, "62 kWh"}, {1, "74 kWh"}, {3, "100 kWh"}};

static const std::map<int, String> sungrow_models = {
    {0, "SBR064 (6.4 kWh, 2 modules)"},  {1, "SBR096 (9.6 kWh, 3 modules)"},  {2, "SBR128 (12.8 kWh, 4 modules)"},
    {3, "SBR160 (16.0 kWh, 5 modules)"}, {4, "SBR192 (19.2 kWh, 6 modules)"}, {5, "SBR224 (22.4 kWh, 7 modules)"},
    {6, "SBR256 (25.6 kWh, 8 modules)"}};

static const std::map<int, String> pylon_models = {{0, "PYLONTECH"}, {1, "PYLON"}, {2, "DEYE"}};

static const std::map<int, String> contactor_modes = {{0, "No Workaround"},
                                                      {1, "Keep contactors always closed"},
                                                      {2, "Lock contactors closed after first close request"}};

const char* name_for_button_type(STOP_BUTTON_BEHAVIOR behavior) {
  switch (behavior) {
    case STOP_BUTTON_BEHAVIOR::LATCHING_SWITCH:
      return "Latching";
    case STOP_BUTTON_BEHAVIOR::MOMENTARY_SWITCH:
      return "Momentary";
    case STOP_BUTTON_BEHAVIOR::NOT_CONNECTED:
      return "Not connected";
    default:
      return nullptr;
  }
}
#ifdef HW_LILYGO2CAN
const char* name_for_gpioopt1(GPIOOPT1 option) {
  switch (option) {
    case GPIOOPT1::DEFAULT_OPT:
      return "WUP1 / WUP2";
#ifndef SMALL_FLASH_DEVICE
    case GPIOOPT1::I2C_DISPLAY_SSD1306:
      return "I2C Display (SSD1306)";
#endif  // SMALL_FLASH_DEVICE
    case GPIOOPT1::ESTOP_BMS_POWER:
      return "E-Stop / BMS Power";
    default:
      return nullptr;
  }
}
#endif
#ifdef HW_LILYGO
const char* name_for_gpioopt2(GPIOOPT2 option) {
  switch (option) {
    case GPIOOPT2::DEFAULT_OPT_BMS_POWER_18:
      return "Pin 18";
    case GPIOOPT2::BMS_POWER_25:
      return "Pin 25";
    default:
      return nullptr;
  }
}
const char* name_for_gpioopt3(GPIOOPT3 option) {
  switch (option) {
    case GPIOOPT3::DEFAULT_SMA_ENABLE_05:
      return "Pin 5";
    case GPIOOPT3::SMA_ENABLE_33:
      return "Pin 33";
    default:
      return nullptr;
  }
}

const char* name_for_gpioopt4(GPIOOPT4 option) {
  switch (option) {
    case GPIOOPT4::DEFAULT_SD_CARD:
      return "µSD Card";
#ifndef SMALL_FLASH_DEVICE
    case GPIOOPT4::I2C_DISPLAY_SSD1306:
      return "I2C Display (SSD1306)";
#endif  // SMALL_FLASH_DEVICE
    default:
      return nullptr;
  }
}

const char* name_for_gpioopt7(GPIOOPT7 option) {
  switch (option) {
    case GPIOOPT7::I2C_DISPLAY_SSD1306:
      return "I2C Display (SSD1306)";
    case GPIOOPT7::CONTACTORS:
      return "Contactors";
    default:
      return nullptr;
  }
}
#endif  // HW_LILYGO

#ifdef HW_STARK
const char* name_for_gpioopt5(GPIOOPT5 option) {
  switch (option) {
    case GPIOOPT5::DEFAULT_BMS_POWER_23:
      return "Pin 23 (BMS POWER)";
    case GPIOOPT5::BMS_POWER_25:
      return "Pin 25 (PRECHARGE)";
    default:
      return nullptr;
  }
}
#endif
#ifdef HW_WAVESHARE
const char* name_for_gpioopt6(GPIOOPT6 option) {
  switch (option) {
    case GPIOOPT6::DEFAULT_STATUS_LED:
      return "Status LED (GPIO2)";
#ifndef SMALL_FLASH_DEVICE
    case GPIOOPT6::I2C_DISPLAY_SSD1306:
      return "I2C Display SSD1306 (GPIO1=SDA, GPIO2=SCL)";
#endif  // SMALL_FLASH_DEVICE
    default:
      return nullptr;
  }
}
#endif

// Special unicode characters
const char* TRUE_CHAR_CODE = "\u2713";   //&#10003; ✓
const char* FALSE_CHAR_CODE = "\u2717";  //&#10007; ✗

// Builds the CSS rules that reveal the .if-dblcapable / .if-tricapable / .if-chemcapable
// blocks only for the battery integrations that actually implement parallel batteries
// resp. use the chemistry setting. Generated from the battery_supports_*() predicates
// so the UI can never drift out of sync with what setup_battery() does with them.
static String capability_css(const char* className, bool (*supported)(BatteryType)) {
  String selectors;

  for (auto& type : enum_values<BatteryType>()) {
    if (!supported(type)) {
      continue;
    }
    if (!selectors.isEmpty()) {
      selectors += ",";
    }
    selectors += "form[data-battery=\"" + String(to_underlying(type)) + "\"] ." + className;
  }

  String css = "form ." + String(className) + " { display: none; }";

  if (!selectors.isEmpty()) {
    css += selectors + " { display: contents; }";
  }

  return css;
}

// Builds the CSS rules that hide a shunt type in the "Shunt:" dropdown unless the battery resp.
// inverter currently picked in the form (data-<attr>) can use it. Generated from the
// shunt_type_supported_by_*() predicates so the UI follows the same rules as the save handler.
template <typename EnumType>
static String shunt_option_css(const char* attr, bool (*supported)(ShuntType, EnumType)) {
  String css;

  for (auto& shunt_type : enum_values<ShuntType>()) {
    String allowed;
    bool restricted = false;
    for (auto& type : enum_values<EnumType>()) {
      if (supported(shunt_type, type)) {
        allowed += ":not([data-" + String(attr) + "=\"" + String(to_underlying(type)) + "\"])";
      } else {
        restricted = true;
      }
    }
    if (restricted) {
      css += "form" + allowed + " select[name=shunttype] option[value=\"" + String(to_underlying(shunt_type)) +
             "\"]{display:none}";
    }
  }

  return css;
}

/* One end of the SOC window in use, with the saved one beside it while something else holds it: a
   remote override (MQTT SET_SCALESOC) until the next reboot, or a battery override (the BYD Atto 3
   lifting the top for a full charge) until that charge has ended. */
static String soc_percentage_text(int32_t in_use, int32_t saved, const char* by) {
  String text(in_use / 100.0f, 1);
  if (in_use != saved) {
    text += " (";
    text += by;
    text += " override, saved " + String(saved / 100.0f, 1) + ")";
  }
  return text;
}

String raw_settings_processor(const String& var, BatteryEmulatorSettingsStore& settings);

String settings_processor(const String& var, BatteryEmulatorSettingsStore& settings) {
  // HTML-ready values (such as select options) are returned here. These don't
  // get any additional escaping.

  if (var == "BATTTYPE") {
#ifdef HW_UNIFIED_S3
    return options_for_board((BatteryType)settings.getUInt("BATTTYPE", (int)BatteryType::None),
                             name_for_offered_battery, BatteryType::None);
#else
    return options_for_enum_with_none((BatteryType)settings.getUInt("BATTTYPE", (int)BatteryType::None),
                                      name_for_offered_battery, BatteryType::None);
#endif
  }
  if (var == "BATTCOMM") {
    return options_for_enum((comm_interface)settings.getUInt("BATTCOMM", (int)comm_interface::CanNative),
                            name_for_comm_interface);
  }
  if (var == "HWCFGCSS") {
#ifdef HW_UNIFIED_S3
    // Battery, inverter, charger and integration settings all describe hardware
    // the emulator cannot reach until a board config names its pins. Hiding them
    // in CSS keeps one copy of the form rather than a second cut-down template.
    if (!board_config.valid) {
      return ".needs-hw { display: none; }";
    }
    return unavailable_settings_css();
#else
    return "";
#endif
  }

  if (var == "IFACEFILTER") {
#ifdef HW_UNIFIED_S3
    // Offer only the interfaces the selected battery or inverter can use: the
    // RS485 transceiver for RS485 and Modbus drivers, the CAN buses for the rest.
    // Runs in the browser so it follows the dropdown before anything is saved.
    // Option values are comm_interface: 1 Modbus and 2 RS485 share the RS485
    // transceiver, 3 and up are CAN buses.
    String rs_batteries, rs_inverters;
    for (int i = 0; i < (int)BatteryType::Highest; i++) {
      if (battery_type_uses_rs485((BatteryType)i)) {
        rs_batteries += (rs_batteries.length() ? "," : "") + String(i);
      }
    }
    for (int i = 0; i < (int)InverterProtocolType::Highest; i++) {
      if (inverter_type_uses_rs485((InverterProtocolType)i)) {
        rs_inverters += (rs_inverters.length() ? "," : "") + String(i);
      }
    }
    // No charger or shunt driver uses RS485 today, so theirs are empty lists and
    // their selectors offer only CAN buses. One that does would need a
    // classification like battery_type_uses_rs485().
    return "function fitIf(t,rs,names){var v=+t.value,wantRs=rs.indexOf(v)>=0;"
           "names.forEach(function(n){var s=document.querySelector('select[name='+n+']');if(!s)return;"
           "var first=null;for(var i=0;i<s.options.length;i++){var o=s.options[i],isRs=(o.value==1||o.value==2),"
           "ok=(v==0)||(isRs==wantRs);o.hidden=o.disabled=!ok;if(ok&&!first)first=o;}"
           "var cur=s.options[s.selectedIndex];if(cur&&cur.disabled&&first){s.value=first.value;"
           "s.dispatchEvent(new Event('change'));}});}"
           "function bindIf(type,rs,names){var t=document.querySelector('select[name='+type+']');if(!t)return;"
           "var f=function(){fitIf(t,rs,names);};t.addEventListener('change',f);f();}"
           "bindIf('battery',[" +
           rs_batteries +
           "],['BATTCOMM','BATT2COMM','BATT3COMM']);"
           "bindIf('inverter',[" +
           rs_inverters +
           "],['INVCOMM']);"
           "bindIf('charger',[],['CHGCOMM']);"
           "bindIf('shunttype',[],['SHUNTCOMM']);";
#else
    return "";
#endif
  }

  if (var == "HWCFGBTN") {
#ifdef HW_UNIFIED_S3
    return "<button onclick=\"window.location.href='/hardware'\">Hardware configuration</button>";
#else
    return "";
#endif
  }

  if (var == "HWCFGNOTICE") {
#ifdef HW_UNIFIED_S3
    if (!board_config.valid) {
      return "<div>"
             "<p>No hardware configuration is loaded, only the network and web interface settings are shown. "
             "<a href=\"/hardware\" style=\"color:#8ab4f8\">Upload a board configuration</a> to unlock the rest.</p>"
             "</div>";
    }
#endif
    return "";
  }

  if (var == "BTRCAPCSS") {
    return capability_css("if-dblcapable", battery_supports_double) +
           capability_css("if-tricapable", battery_supports_triple) +
           capability_css("if-chemcapable", battery_supports_chemistry_selection);
  }
  if (var == "BATTCHEM") {
    return options_for_enum((battery_chemistry_enum)settings.getUInt("BATTCHEM", (int)battery_chemistry_enum::NCA),
                            name_for_chemistry);
  }
  if (var == "INVTYPE") {
#ifdef HW_UNIFIED_S3
    return options_for_board((InverterProtocolType)settings.getUInt("INVTYPE", (int)InverterProtocolType::None),
                             name_for_offered_inverter, InverterProtocolType::None);
#else
    return options_for_enum_with_none(
        (InverterProtocolType)settings.getUInt("INVTYPE", (int)InverterProtocolType::None), name_for_offered_inverter,
        InverterProtocolType::None);
#endif
  }
  if (var == "INVCOMM") {
    return options_for_enum((comm_interface)settings.getUInt("INVCOMM", (int)comm_interface::CanNative),
                            name_for_comm_interface);
  }
#ifndef SMALL_FLASH_DEVICE
  if (var == "CHGTYPE") {
    return options_for_enum_with_none((ChargerType)settings.getUInt("CHGTYPE", (int)ChargerType::None),
                                      name_for_charger_type, ChargerType::None);
  }
  if (var == "CHGCOMM") {
    return options_for_enum((comm_interface)settings.getUInt("CHGCOMM", (int)comm_interface::CanNative),
                            name_for_comm_interface);
  }
#endif  // SMALL_FLASH_DEVICE

  if (var == "SHUNTTYPE") {
    return options_for_enum_with_none((ShuntType)settings.getUInt("SHUNTTYPE", (int)ShuntType::None),
                                      name_for_shunt_type, ShuntType::None);
  }

  if (var == "SHUNTCAPCSS") {
    return shunt_option_css<BatteryType>("battery", shunt_type_supported_by_battery) +
           shunt_option_css<InverterProtocolType>("inverter", shunt_type_supported_by_inverter);
  }

  if (var == "SHUNTCOMM") {
    return options_for_enum((comm_interface)settings.getUInt("SHUNTCOMM", (int)comm_interface::CanNative),
                            name_for_comm_interface);
  }

#ifndef SMALL_FLASH_DEVICE
  if (var == "CTATTEN") {
    return options_for_enum_with_none(
        (adc_attenuation_enum)settings.getUInt("CTATTEN", (int)adc_attenuation_enum::ADC_11db),
        name_for_adc_attenuation, adc_attenuation_enum::ADC_0db);
  }

  if (var == "JKLINK") {
    static constexpr QnhckModelOption links[] = {{0, "Bluetooth"}, {1, "CAN"}};
    return options_from_map(settings.getUInt("JKLINK", 0) == 1 ? 1 : 0, links);
  }

  if (var == "CABID") {
    static constexpr QnhckModelOption variants[] = {{0, "CAB500-9 (0x3C0)"}, {1, "CAB500-1 (0x3C1)"},
                                                    {2, "CAB500-2 (0x3C2)"}, {3, "CAB500-3 (0x3C3)"},
                                                    {4, "CAB500-4 (0x3C4)"}, {5, "CAB500-5 (0x3C5)"}};
    return options_from_map(settings.getUInt("CABID", 0), variants);
  }

  if (var == "QNHIPN") {
    return options_from_map(settings.getUInt("QNHIPN", QNHCK_DEFAULT_RATED_CURRENT_A), QNHCK_RATED_CURRENTS);
  }

  if (var == "QNHVO") {
    return options_from_map(settings.getUInt("QNHVO", QNHCK_DEFAULT_RATED_OUTPUT_MV), QNHCK_RATED_OUTPUTS);
  }

  if (var == "BMWI3SOCHAVR") {
    // Out-of-range values boot as Disable (see init_stored_settings()), so show them that way.
    uint32_t mode = settings.getUInt("BMWI3SOCHAVR", 0);
    return options_from_map(mode > 2 ? 0 : mode, bmw_i3_soc_havrla_modes);
  }

  if (var == "BMWI3ENDCHGW") {
    // Out-of-range values boot as 400 W (see init_stored_settings()), so show them that way.
    uint32_t power_W = settings.getUInt("BMWI3ENDCHGW", 400);
    return String((power_W < 100 || power_W > 5000) ? 400 : power_W);
  }

  if (var == "BMWI3RAMPMV") {
    // Out-of-range values boot as 0 mV (see init_stored_settings()), so show them that way.
    uint32_t shift_mV = settings.getUInt("BMWI3RAMPMV", 0);
    return String(shift_mV > 10 ? 0 : shift_mV);
  }
#endif  // SMALL_FLASH_DEVICE

  if (var == "EQSTOP") {
    return options_for_enum_with_none(
        (STOP_BUTTON_BEHAVIOR)settings.getUInt("EQSTOP", (int)STOP_BUTTON_BEHAVIOR::NOT_CONNECTED),
        name_for_button_type, STOP_BUTTON_BEHAVIOR::NOT_CONNECTED);
  }

  if (var == "BATT2COMM") {
    return options_for_enum((comm_interface)settings.getUInt("BATT2COMM", (int)comm_interface::CanNative),
                            name_for_comm_interface);
  }

  if (var == "BATT3COMM") {
    return options_for_enum((comm_interface)settings.getUInt("BATT3COMM", (int)comm_interface::CanNative),
                            name_for_comm_interface);
  }

  // The GTW keys must render with the same fallbacks init_stored_settings()
  // boots with (the driver globals), or a device that never saved them shows
  // values the firmware is not running.
  if (var == "GTWCOUNTRY") {
    return options_from_map(settings.getUInt("GTWCOUNTRY", user_selected_tesla_GTW_country), tesla_countries);
  }

  if (var == "GTWMAPREG") {
    return options_from_map(settings.getUInt("GTWMAPREG", user_selected_tesla_GTW_mapRegion), tesla_mapregion);
  }

  if (var == "GTWCHASSIS") {
    return options_from_map(settings.getUInt("GTWCHASSIS", user_selected_tesla_GTW_chassisType), tesla_chassis);
  }

  if (var == "GTWPACK") {
    return options_from_map(settings.getUInt("GTWPACK", user_selected_tesla_GTW_packEnergy), tesla_pack);
  }

  // One per pack. Unsaved, the 2nd and 3rd show what their pack is running with, i.e. pack 1's.
  if (var == "CHGSTARQ") {
    return options_from_map(settings.getUInt("CHGSTARQ", user_selected_LEAF_chg_sta_rq[0]), leaf_chg_sta_rq);
  }

  if (var == "CHGSTARQ2") {
    return options_from_map(settings.getUInt("CHGSTARQ2", user_selected_LEAF_chg_sta_rq[1]), leaf_chg_sta_rq);
  }

  if (var == "CHGSTARQ3") {
    return options_from_map(settings.getUInt("CHGSTARQ3", user_selected_LEAF_chg_sta_rq[2]), leaf_chg_sta_rq);
  }

  if (var == "CHGSTARQCANRESET") {
    // Offering to reset the BMS is only honest when the firmware currently running would act on
    // it. These are the same two globals start_bms_reset() checks, and they only take their
    // stored values at boot, so a reset method enabled but not yet rebooted into reads as off.
    return (periodic_bms_reset || remote_bms_reset) ? "1" : "0";
  }

  if (var == "LEDMODE") {
    return options_from_map(settings.getUInt("LEDMODE", 0), led_modes);
  }

  if (var == "PERBMSRESETH") {
    // Missing or unexpected values fall back to the historical 24h interval.
    uint32_t interval = settings.getUInt("PERBMSRESETH", 24);
    if (interval != 24 && interval != 48) {
      interval = 24;
    }
    return options_from_map(interval, bms_reset_intervals);
  }

  if (var == "SUNGROW_MODEL") {
    return options_from_map(settings.getUInt("INVSUNTYPE", 0), sungrow_models);  // Default: SBR064, as boot assumes
  }

  if (var == "PYLON_MODEL") {
    return options_from_map(settings.getUInt("PYLONBRAND", 0), pylon_models);
  }

  if (var == "INVICNT") {
    return options_from_map(settings.getUInt("INVICNT", 0), contactor_modes);
  }

#ifdef HW_LILYGO2CAN
  if (var == "GPIOOPT1") {
    return options_for_enum_with_none((GPIOOPT1)settings.getUInt("GPIOOPT1", (int)GPIOOPT1::I2C_DISPLAY_SSD1306),
                                      name_for_gpioopt1, GPIOOPT1::I2C_DISPLAY_SSD1306);
  }
#endif
#ifdef HW_LILYGO
  if (var == "GPIOOPT2") {
    return options_for_enum_with_none((GPIOOPT2)settings.getUInt("GPIOOPT2", (int)GPIOOPT2::DEFAULT_OPT_BMS_POWER_18),
                                      name_for_gpioopt2, GPIOOPT2::DEFAULT_OPT_BMS_POWER_18);
  }

  if (var == "GPIOOPT3") {
    return options_for_enum_with_none((GPIOOPT3)settings.getUInt("GPIOOPT3", (int)GPIOOPT3::DEFAULT_SMA_ENABLE_05),
                                      name_for_gpioopt3, GPIOOPT3::DEFAULT_SMA_ENABLE_05);
  }

  if (var == "GPIOOPT4") {
    return options_for_enum_with_none((GPIOOPT4)settings.getUInt("GPIOOPT4", (int)GPIOOPT4::DEFAULT_SD_CARD),
                                      name_for_gpioopt4, GPIOOPT4::DEFAULT_SD_CARD);
  }

  if (var == "GPIOOPT7") {
    return options_for_enum_with_none((GPIOOPT7)settings.getUInt("GPIOOPT7", (int)GPIOOPT7::I2C_DISPLAY_SSD1306),
                                      name_for_gpioopt7, GPIOOPT7::I2C_DISPLAY_SSD1306);
  }
#endif  // HW_LILYGO
#ifdef HW_STARK
  if (var == "GPIOOPT5") {
    return options_for_enum_with_none((GPIOOPT5)settings.getUInt("GPIOOPT5", (int)GPIOOPT5::DEFAULT_BMS_POWER_23),
                                      name_for_gpioopt5, GPIOOPT5::DEFAULT_BMS_POWER_23);
  }
#endif
#ifdef HW_WAVESHARE
  if (var == "GPIOOPT6") {
    return options_for_enum_with_none((GPIOOPT6)settings.getUInt("GPIOOPT6", (int)GPIOOPT6::DEFAULT_STATUS_LED),
                                      name_for_gpioopt6, GPIOOPT6::DEFAULT_STATUS_LED);
  }
#endif
  // All other values are wrapped by html_escape to avoid HTML injection.

  return html_escape(raw_settings_processor(var, settings));
}

#ifdef HW_UNIFIED_S3
// Puts the name the board config gave a bus in front of the generic description,
// "CAN_1 (CAN)", so the interface card reads like the dropdowns. Anything with no
// configured port behind it (a battery that brings its own, an ADC sensor) is
// returned as it is.
static String board_named(const char* generic) {
  comm_interface comm;
  if (!interface_for_description(generic, comm)) {
    return generic;
  }
  const char* name = board_config.name_for_interface(comm);
  if (*name == '\0' || strcmp(name, generic) == 0) {
    return generic;
  }
  return String(name) + " (" + generic + ")";
}
#else
static const char* board_named(const char* generic) {
  return generic;
}
#endif  // HW_UNIFIED_S3

String raw_settings_processor(const String& var, BatteryEmulatorSettingsStore& settings) {
  // All of these returned values are raw un-escaped UTF-8 strings.

  if (var == "HOSTNAME") {
    return settings.getString("HOSTNAME");
  }

  if (var == "DEFAULTHOSTNAME") {
    return default_hostname();
  }

  if (var == "BATTERYNUM") {
    if (battery2 || battery3) {
      return " 1";
    }
  }

  if (var == "BATTERYINTF") {
    if (battery) {
      return board_named(battery->interface_name());
    }
  }

  if (var == "SUPPHONE") {
    return settings.getString("SUPPHONE", SUPPORT_PHONE_DEFAULT);
  }

  if (var == "SUPSHOW") {
    return settings.getBool("SUPSHOW", true) ? "checked" : "";
  }

  if (var == "SSID") {
    return settings.getString("SSID");
  }

  if (var == "PASSWORD") {
    return String("");  // never expose the stored password in the served HTML
  }

  if (var == "WEBAUTH") {
    return settings.getBool("WEBAUTH") ? "checked" : "";
  }

  if (var == "HTTPUSER") {
    return settings.getString("HTTPUSER", "admin");
  }

  if (var == "HTTPPASS") {
    return String("");
  }

  if (var == "SAVEDCLASS") {
    if (!settingsUpdated) {
      return "hidden";
    }
  }

  if (var == "BATTERY2CLASS") {
    if (!battery2) {
      return "hidden";
    }
  }

  if (var == "BATTERY2INTF") {
    if (battery2) {
      return board_named(battery2->interface_name());
    }
  }

  if (var == "BATTERY3CLASS") {
    if (!battery3) {
      return "hidden";
    }
  }

  if (var == "BATTERY3INTF") {
    if (battery3) {
      return battery3->interface_name();
    }
  }

  if (var == "INVCLASS") {
    if (!inverter) {
      return "hidden";
    }
  }

  if (var == "INVBIDCLASS") {
    if (!inverter || !inverter->supports_battery_id()) {
      return "hidden";
    }
  }

  if (var == "INVBID") {
    if (inverter && inverter->supports_battery_id()) {
      return String(datalayer.battery_settings.sofar_user_specified_battery_id);
    }
  }

  if (var == "INVINTF") {
    if (inverter) {
      return board_named(inverter->interface_name());
    }
  }

  if (var == "SHUNTINTF") {
    if (shunt) {
      return board_named(shunt->interface_name());
    }
  }

  if (var == "SHUNTCLASS") {
    if (!shunt) {
      return "hidden";
    }
  }

#ifndef SMALL_FLASH_DEVICE
  if (var == "CHARGERCLASS") {
    if (!charger) {
      return "hidden";
    }
  }
#endif  // SMALL_FLASH_DEVICE

  if (var == "DBLBTR") {
    return settings.getBool("DBLBTR") ? "checked" : "";
  }

  if (var == "TRIBTR") {
    return settings.getBool("TRIBTR") ? "checked" : "";
  }

  if (var == "PARHEADROOM") {
    return settings.getBool("PARHEADROOM") ? "checked" : "";
  }

  if (var == "SOCESTIMATED") {
    return settings.getBool("SOCESTIMATED") ? "checked" : "";
  }

  if (var == "CHGESTIMATED") {
    return settings.getBool("CHGESTIMATED") ? "checked" : "";
  }

  if (var == "CNTCTRL") {
    return settings.getBool("CNTCTRL") ? "checked" : "";
  }

  if (var == "LOWPASSFILTER") {
    return settings.getBool("LOWPASSFILTER") ? "checked" : "";
  }

  if (var == "CHGTAPERSOC") {
    if (settings.getBool("CHGESTIMATED")) {
      return "checked";
    }
    if (battery && battery->mandatory_charge_taper()) {
      return "checked";
    }
    return settings.getBool("CHGTAPERSOC") ? "checked" : "";
  }

  if (var == "CHGTAPERMANDATORY") {
    return (battery && battery->mandatory_charge_taper()) ? "disabled" : "";
  }

  if (var == "CHGTAPERMAX") {
    return (battery && battery->mandatory_charge_taper()) ? "85" : "99";
  }

  if (var == "CHGTAPERSTART") {
    uint32_t start = settings.getUInt("CHGTAPERSTART", 95);
    if (battery && battery->mandatory_charge_taper()) {
      if (start > 85) {
        start = 85;
      }
      if (start < 50) {
        start = 50;
      }
    }
    return String(start);
  }

  if (var == "CHGTAPERFLOOR") {
    return String(settings.getUInt("CHGTAPERFLOOR", 400));
  }

  if (var == "SLOWCANINV") {
    return settings.getBool("SLOWCANINV") ? "checked" : "";
  }

  if (var == "NCCONTACTOR") {
    return settings.getBool("NCCONTACTOR") ? "checked" : "";
  }

  if (var == "CNTCTRLDBL") {
    return settings.getBool("CNTCTRLDBL") ? "checked" : "";
  }

  if (var == "CNTCTRLTRI") {
    return settings.getBool("CNTCTRLTRI") ? "checked" : "";
  }

  if (var == "PWMCNTCTRL") {
    return settings.getBool("PWMCNTCTRL") ? "checked" : "";
  }

  if (var == "PERBMSRESET") {
    return settings.getBool("PERBMSRESET") ? "checked" : "";
  }

  if (var == "PERBMSDEFSOC") {
    return settings.getBool("PERBMSDEFSOC") ? "checked" : "";
  }

  if (var == "PERBMSSKIPBAL") {
    return settings.getBool("PERBMSSKIPBAL") ? "checked" : "";
  }

  if (var == "REMBMSRESET") {
    return settings.getBool("REMBMSRESET") ? "checked" : "";
  }

  if (var == "EXTPRECHARGE") {
    return settings.getBool("EXTPRECHARGE") ? "checked" : "";
  }

  if (var == "MEASURECPUTEMP") {
    return settings.getBool("MEASURECPUTEMP") ? "checked" : "";
  }

  if (var == "CPUTEMPOFFSET") {
    return String(settings.getInt("CPUTEMPOFFSET", 0));
  }

  if (var == "MAXPRETIME") {
    return String(settings.getUInt("MAXPRETIME", 15000));
  }

  if (var == "MAXPREFREQ") {
    return String(settings.getUInt("MAXPREFREQ", 34000));
  }

  if (var == "NOINVDISC") {
    return settings.getBool("NOINVDISC") ? "checked" : "";
  }

  if (var == "WIFIAPENABLED") {
    return settings.getBool("WIFIAPENABLED", wifiap_enabled) ? "checked" : "";
  }

  if (var == "APPASSWORD") {
    return String("");
  }

  if (var == "STATICIP") {
    return settings.getBool("STATICIP") ? "checked" : "";
  }

  if (var == "WIFICHANNEL") {
    return String(settings.getUInt("WIFICHANNEL", 0));
  }

  if (var == "CHGPOWER") {
    return String(settings.getUInt("CHGPOWER", 1000));
  }

  if (var == "DCHGPOWER") {
    return String(settings.getUInt("DCHGPOWER", 1000));
  }

  if (var == "LOCALIP") {
    return settings.getString("LOCALIP");
  }

  if (var == "GATEWAY") {
    return settings.getString("GATEWAY");
  }

  if (var == "SUBNET") {
    return settings.getString("SUBNET");
  }

  if (var == "DNS") {
    return settings.getString("DNS");
  }

  // Placeholders for the static IP fields: the addresses currently in use, so pinning an existing DHCP
  // lease is a matter of ticking the checkbox. Empty when there is no station link (AP-only mode) - we
  // have nothing meaningful to suggest and made-up examples would only invite copying them verbatim.
  if (var == "LOCALIPPH") {
    return WiFi.isConnected() ? WiFi.localIP().toString() : String();
  }

  if (var == "GATEWAYPH") {
    return WiFi.isConnected() ? WiFi.gatewayIP().toString() : String();
  }

  if (var == "SUBNETPH") {
    return WiFi.isConnected() ? WiFi.subnetMask().toString() : String();
  }

  if (var == "DNSPH") {
    IPAddress dns = WiFi.dnsIP();
    return (WiFi.isConnected() && dns != IPAddress(0, 0, 0, 0)) ? dns.toString() : String();
  }

  // No timezone or DST setting goes next to the NTP server on purpose: the clock stays UTC, and any
  // local time is for the UI to work out
  if (var == "NTPSERVER") {
    return settings.getString("NTPSERVER");
  }

  // The server in use when the field is left empty
  if (var == "NTPSERVERPH") {
    return ntp_dhcp_server();
  }

  // Emitted once per use so the regex is stored in flash a single time, not once per input field.
  if (var == "IPPATTERN") {
    return IPV4_PATTERN;
  }

  if (var == "PERFPROFILE") {
    return settings.getBool("PERFPROFILE") ? "checked" : "";
  }

  if (var == "CANLOGUSB") {
    return settings.getBool("CANLOGUSB") ? "checked" : "";
  }

  if (var == "USBENABLED") {
    return settings.getBool("USBENABLED") ? "checked" : "";
  }

  if (var == "WEBENABLED") {
    return settings.getBool("WEBENABLED") ? "checked" : "";
  }

#ifdef SDCARD
  if (var == "CANLOGSD") {
    return settings.getBool("CANLOGSD") ? "checked" : "";
  }

  if (var == "SDLOGENABLED") {
    return settings.getBool("SDLOGENABLED") ? "checked" : "";
  }
#endif  // SDCARD
  if (var == "SYSLOGEN") {
    return settings.getBool("SYSLOGEN") ? "checked" : "";
  }
  if (var == "SYSLOGIP") {
    return settings.getString("SYSLOGIP");
  }
  if (var == "SYSLOGPORT") {
    return String(settings.getUInt("SYSLOGPORT", 514));
  }
  if (var == "SYSLOGFAC") {
    return String(settings.getUInt("SYSLOGFAC", 1));
  }
  if (var == "ESPNOWENABLED") {
    return settings.getBool("ESPNOWENABLED") ? "checked" : "";
  }

  if (var == "RADIOCODE") {
    return settings.getString("RADIOCODE");
  }

  if (var == "ESPNOWMACS") {
    return settings.getString("ESPNOWMACS");
  }

  if (var == "MQTTENABLED") {
    return settings.getBool("MQTTENABLED") ? "checked" : "";
  }

  if (var == "MQTTSERVER") {
    return settings.getString("MQTTSERVER");
  }

  if (var == "MQTTPORT") {
    return String(settings.getUInt("MQTTPORT", 1883));
  }

  if (var == "MQTTUSER") {
    return settings.getString("MQTTUSER");
  }

  if (var == "MQTTPASSWORD") {
    return String("");
  }

  if (var == "MQTTTIMEOUT") {
    // Capped like at load: an out-of-range saved value would otherwise block the form submit.
    return String(mqtt_clamp_timeout_ms(settings.getUInt("MQTTTIMEOUT", 2000)));
  }

  if (var == "MQTTPUBLISHMS") {
    return String(settings.getUInt("MQTTPUBLISHMS", 5000) / 1000);
  }

  if (var == "MQTTCELLV") {
    return settings.getBool("MQTTCELLV") ? "checked" : "";
  }

  if (var == "MQTTHEAP") {
    return settings.getBool("MQTTHEAP") ? "checked" : "";
  }

  if (var == "HADISC") {
    return settings.getBool("HADISC") ? "checked" : "";
  }

  if (var == "HADISCFWU") {
    return settings.getBool("HADISCFWU") ? "checked" : "";
  }

  // Not a stored setting: the master switch is on whenever one of the options below it is.
  if (var == "HADISCEN") {
    return (settings.getBool("HADISC") || settings.getBool("HADISCFWU")) ? "checked" : "";
  }

  if (var == "HADISCTOPIC") {
    return settings.getString("HADISCTOPIC", "homeassistant");
  }

  if (var == "MANUAL_BAL_CLASS") {
    if (battery && battery->supports_manual_balancing()) {
      return "";
    } else {
      return "hidden";
    }
  }

  if (var == "BATTPVMAX") {
    return String(static_cast<float>(settings.getUInt("BATTPVMAX", 0)) / 10.0f, 1);
  }

  if (var == "BATTPVMIN") {
    return String(static_cast<float>(settings.getUInt("BATTPVMIN", 0)) / 10.0f, 1);
  }

  if (var == "BATTCVMAX") {
    return String(settings.getUInt("BATTCVMAX", 0));
  }

  if (var == "BATTCVMIN") {
    return String(settings.getUInt("BATTCVMIN", 0));
  }

  if (var == "BATTERY_WH_MAX") {
    return String(datalayer.battery.info.total_capacity_Wh);
  }

  if (var == "BATTERY_WH_CLASS") {
    return battery_detects_capacity(user_selected_battery_type) ? "hidden" : "";
  }

  if (var == "MAX_CHARGE_SPEED") {
    return String(datalayer.battery_settings.max_user_set_charge_dA / 10.0f, 1);
  }

  if (var == "MAX_DISCHARGE_SPEED") {
    return String(datalayer.battery_settings.max_user_set_discharge_dA / 10.0f, 1);
  }

  if (var == "SOC_MAX_PERCENTAGE") {
    // A lifted top is the maximum in use, whatever MQTT may have set beneath it
    return soc_percentage_text(soc_window_top(), datalayer.battery_settings.user_set_max_percentage,
                               datalayer.battery_settings.soc_window_top_lifted ? "battery" : "remote");
  }

  if (var == "SOC_MIN_PERCENTAGE") {
    return soc_percentage_text(datalayer.battery_settings.min_percentage,
                               datalayer.battery_settings.user_set_min_percentage, "remote");
  }

  if (var == "CHARGE_VOLTAGE") {
    return String(datalayer.battery_settings.max_user_set_charge_voltage_dV / 10.0f, 1);
  }

  if (var == "DISCHARGE_VOLTAGE") {
    return String(datalayer.battery_settings.max_user_set_discharge_voltage_dV / 10.0f, 1);
  }

  if (var == "SOC_SCALING_ACTIVE_CLASS") {
    return datalayer.battery_settings.soc_scaling_active ? "active" : "inactive";
  }

  if (var == "VOLTAGE_LIMITS_ACTIVE_CLASS") {
    return datalayer.battery_settings.user_set_voltage_limits_active ? "active" : "inactive";
  }

  // The button names what pressing it does
  if (var == "SOC_SCALING") {
    return datalayer.battery_settings.soc_scaling_active ? "Disable" : "Enable";
  }

  if (var == "MANUAL_BALANCING_CLASS") {
    return datalayer.battery_settings.user_requests_balancing ? "" : "inactiveSoc";
  }

  if (var == "MANUAL_BALANCING") {
    if (datalayer.battery_settings.user_requests_balancing) {
      return TRUE_CHAR_CODE;
    } else {
      return FALSE_CHAR_CODE;
    }
  }

  if (var == "VOLTAGE_LIMITS") {
    return datalayer.battery_settings.user_set_voltage_limits_active ? "Disable" : "Enable";
  }

  if (var == "BALANCING_CLASS") {
    return datalayer.battery_settings.user_requests_balancing ? "active" : "inactive";
  }

  if (var == "BAL_MAX_TIME") {
    return String(datalayer.battery_settings.balancing_max_time_ms / 60000.0f, 1);
  }

  if (var == "BAL_POWER") {
    return String(datalayer.battery_settings.balancing_float_power_W / 1.0f, 0);
  }

  if (var == "BAL_MAX_PACK_VOLTAGE") {
    return String(datalayer.battery_settings.balancing_max_pack_voltage_dV / 10.0f, 0);
  }
  if (var == "BAL_MAX_CELL_VOLTAGE") {
    return String(datalayer.battery_settings.balancing_max_cell_voltage_mV / 1.0f, 0);
  }
  if (var == "BAL_MAX_DEV_CELL_VOLTAGE") {
    return String(datalayer.battery_settings.balancing_max_deviation_cell_voltage_mV / 1.0f, 0);
  }

  if (var == "BMS_RESET_DURATION") {
    return String(datalayer.battery_settings.user_set_bms_reset_duration_ms / 1000.0f, 0);
  }

  if (var == "BMS_RESET_CLASS") {
#ifdef HW_UNIFIED_S3
    // Neither reset method does anything without a bms_power port to cut.
    if (!board_config.has_bms_power()) {
      return "hidden";
    }
#endif
    // The off time and the reset button apply to both reset methods, so they show when either
    // "Periodic BMS Power reset" or "Allow remote BMS Power reset" is enabled, as saved.
    return (settings.getBool("PERBMSRESET") || settings.getBool("REMBMSRESET")) ? "" : "hidden";
  }

#ifndef SMALL_FLASH_DEVICE
  if (var == "CHARGER_CLASS") {
    if (!charger) {
      return "hidden";
    }
  }

  if (var == "CHG_HV_CLASS") {
    if (datalayer.charger.charger_HV_enabled) {
      return "active";
    } else {
      return "inactiveSoc";
    }
  }

  if (var == "CHG_HV") {
    if (datalayer.charger.charger_HV_enabled) {
      return TRUE_CHAR_CODE;
    } else {
      return FALSE_CHAR_CODE;
    }
  }

  if (var == "CHG_AUX12V_CLASS") {
    if (datalayer.charger.charger_aux12V_enabled) {
      return "active";
    } else {
      return "inactiveSoc";
    }
  }

  if (var == "CHG_AUX12V") {
    if (datalayer.charger.charger_aux12V_enabled) {
      return TRUE_CHAR_CODE;
    } else {
      return FALSE_CHAR_CODE;
    }
  }

  if (var == "CHG_VOLTAGE_SETPOINT") {
    return String(datalayer.charger.charger_setpoint_HV_VDC, 1);
  }

  if (var == "CHG_CURRENT_SETPOINT") {
    return String(datalayer.charger.charger_setpoint_HV_IDC, 1);
  }
#endif  // SMALL_FLASH_DEVICE

  if (var == "SOFAR_ID") {
    return String(settings.getUInt("SOFAR_ID", 0));
  }

  if (var == "PYLONSEND") {
    return String(settings.getUInt("PYLONSEND", 0));
  }

  if (var == "PYLONOFFSET") {
    return settings.getBool("PYLONOFFSET") ? "checked" : "";
  }

  if (var == "PYLONORDER") {
    return settings.getBool("PYLONORDER") ? "checked" : "";
  }

  if (var == "PYLONBAUD") {
    return String(settings.getUInt("PYLONBAUD", 500));
  }

  if (var == "INVCELLS") {
    return String(settings.getUInt("INVCELLS", 0));
  }

  if (var == "INVMODULES") {
    return String(settings.getUInt("INVMODULES", 0));
  }

  if (var == "INVCELLSPER") {
    return String(settings.getUInt("INVCELLSPER", 0));
  }

  if (var == "INVVLEVEL") {
    return String(settings.getUInt("INVVLEVEL", 0));
  }

  if (var == "INVCAPACITY") {
    return String(settings.getUInt("INVCAPACITY", 0));
  }

  if (var == "INVBTYPE") {
    return String(settings.getUInt("INVBTYPE", 0));
  }

  if (var == "INVOFFGRID") {
    return settings.getBool("INVOFFGRID") ? "checked" : "";
  }

  if (var == "DEYEBYD") {
    return settings.getBool("DEYEBYD") ? "checked" : "";
  }

  if (var == "WAITCHARGE" || var == "AUTORESTART" || var == "CUTBMS") {
    return settings.getBool(var.c_str()) ? "checked" : "";
  }

  if (var == "WAITSOC") {
    return String(settings.getUInt("WAITSOC", 5));
  }

  if (var == "DISCHVSTOP") {
    return settings.getBool("DISCHVSTOP") ? "checked" : "";
  }

  if (var == "TESLABALFULL") {
    return settings.getBool("TESLABALFULL") ? "checked" : "";
  }

  if (var == "PRIMOGEN24") {
    return settings.getBool("PRIMOGEN24") ? "checked" : "";
  }

  if (var == "INVACCREB") {
    return settings.getBool("INVACCREB") ? "checked" : "";
  }

#ifndef SMALL_FLASH_DEVICE
  if (var == "GIVSERIAL") {
    return settings.getString("GIVSERIAL");
  }
#endif  // SMALL_FLASH_DEVICE

  if (var == "INVWDT") {
    // Not editable: the value comes from the inverter (register 402) and is only kept in NVM so it
    // survives a reboot. "(default)" marks the value we start from when no inverter has changed it.
    String watchdog = String(inverter_modbus_watchdog_timeout_s) + "s";
    if (inverter_modbus_watchdog_timeout_s == MODBUS_INV_WATCHDOG_DEFAULT_S) {
      watchdog += " (default)";
    }
    return watchdog;
  }

  if (var == "PRECHGMS") {
    return String(settings.getUInt("PRECHGMS", 100));
  }

  if (var == "PWMFREQ") {
    return String(settings.getUInt("PWMFREQ", 20000));
  }

  if (var == "PWMHOLD") {
    return String(settings.getUInt("PWMHOLD", 250));
  }

  if (var == "INTERLOCKREQ") {
    return settings.getBool("INTERLOCKREQ") ? "checked" : "";
  }

  if (var == "LEAFAUTOOFS") {
    return settings.getBool("LEAFAUTOOFS", true) ? "checked" : "";
  }

  if (var == "VOLVOINSPECT") {
    return settings.getBool("VOLVOINSPECT") ? "checked" : "";
  }

  if (var == "DIGITALHVIL") {
    return settings.getBool("DIGITALHVIL") ? "checked" : "";
  }

  if (var == "GTWRHD") {
    // Boots true when unset, so it must also render checked when unset.
    return settings.getBool("GTWRHD", user_selected_tesla_GTW_rightHandDrive) ? "checked" : "";
  }

#ifndef SMALL_FLASH_DEVICE
  if (var == "CTOFFSET") {
    return settings.getString("CTOFFSET", "-1.0");
  }

  if (var == "CTVNOM") {
    return String(settings.getUInt("CTVNOM", 40));
  }

  if (var == "CTANOM") {
    return String(settings.getUInt("CTANOM", 100));
  }

  if (var == "CTINVERT") {
    return settings.getBool("CTINVERT") ? "checked" : "";
  }

  if (var == "QNHZERO") {
    // What calibration by hand uses: the stored zero point, or the nominal one. Not the running
    // value, which the automatic calibration may have measured since.
    return qnhck_zero_text(settings.getUInt("QNHZERO", QNHCK_NOMINAL_ZERO_MV));
  }

  if (var == "QNHAUTOCAL") {
    return settings.getBool("QNHAUTOCAL", true) ? "checked" : "";
  }

  if (var == "CABREV") {
    return settings.getBool("CABREV", false) ? "checked" : "";
  }

  if (var == "CABKBPS") {
    return String(cab500_kbps);
  }

  if (var.startsWith("JK")) {
    return jk_setting_value(var, settings);
  }

  if (var == "QNHTC") {
    return String(settings.getInt("QNHTC", 0) / 1000.0f, 2);  // Stored in uV/°C, shown in mV/°C
  }
#endif  // SMALL_FLASH_DEVICE

  if (var == "DALYPWRPCT") {
    return String(settings.getUInt("DALYPWRPCT", 50));
  }

  if (var == "DALYPWRDV") {
    return String(settings.getUInt("DALYPWRDV", 50));
  }

  if (var == "DALYDVSTART") {
    return String(settings.getUInt("DALYDVSTART", 20));
  }

  if (var == "DALYPWRDEG") {
    return String(settings.getUInt("DALYPWRDEG", 60));
  }

  if (var == "DALYPWR0C") {
    return String(settings.getUInt("DALYPWR0C", 800));
  }

  if (var == "FOXESSTYPE") {
    return String(settings.getUInt("FOXESSTYPE", 0));
  }

  if (var == "FOXESSSUBTYPE") {
    return String(settings.getUInt("FOXESSSUBTYPE", 0));
  }

  if (var == "FOXESSMODULES") {
    return String(settings.getUInt("FOXESSMODULES", 0));
  }

  return String();
}

const char* getCANInterfaceName(CAN_Interface interface) {
  switch (interface) {
    case CAN_NATIVE:
      return "CAN";
    case CANFD_NATIVE:
      return "CAN-FD Native";
    case CAN_ADDON_MCP2515:
      return "Add-on CAN via GPIO MCP2515";
    case CANFD_ADDON_MCP2518:
      return "Add-on CAN-FD via GPIO MCP2518";
    case CANFD_ADDON_MCP2518_2:
      return "Add-on CAN-FD #2 via GPIO MCP2518";
    default:
      return "UNKNOWN";
  }
}

#ifndef SMALL_FLASH_DEVICE
String qnhck_zero_text(uint16_t zero_mV) {
  return String(zero_mV / 1000.0f, 3) + (zero_mV == QNHCK_NOMINAL_ZERO_MV ? " V (default)" : " V (calibrated)");
}
#endif  // SMALL_FLASH_DEVICE

#ifdef HW_LILYGO2CAN
#define GPIOOPT1_SETTING \
  R"rawliteral(
    <label for="GPIOOPT1">Configurable port:</label>
    <select id="GPIOOPT1" name="GPIOOPT1">
      %GPIOOPT1%
    </select>
  )rawliteral"
#else
#define GPIOOPT1_SETTING ""
#endif

#ifdef HW_LILYGO
#define GPIOOPT2_SETTING \
  R"rawliteral(
    <label for="GPIOOPT2">BMS Power pin:</label>
    <select id="GPIOOPT2" name="GPIOOPT2">
      %GPIOOPT2%
    </select>
  )rawliteral"
#else
#define GPIOOPT2_SETTING ""
#endif

#ifdef HW_LILYGO
#define GPIOOPT3_SETTING \
  R"rawliteral(
    <label for="GPIOOPT3">SMA enable pin:</label>
    <select id="GPIOOPT3" name="GPIOOPT3">
      %GPIOOPT3%
    </select>
  )rawliteral"
#else
#define GPIOOPT3_SETTING ""
#endif

#ifdef HW_LILYGO
#define GPIOOPT4_SETTING \
  R"rawliteral(
    <label for="GPIOOPT4">µSD Slot:</label>
    <select id="GPIOOPT4" name="GPIOOPT4">
      %GPIOOPT4%
    </select>
  )rawliteral"
#else
#define GPIOOPT4_SETTING ""
#endif

#ifdef HW_LILYGO
#define GPIOOPT7_SETTING \
  R"rawliteral(
    <label for="GPIOOPT7">Pins 32 and 33:</label>
    <select id="GPIOOPT7" name="GPIOOPT7">
      %GPIOOPT7%
    </select>
  )rawliteral"
#else
#define GPIOOPT7_SETTING ""
#endif

#ifdef HW_STARK
#define GPIOOPT5_SETTING \
  R"rawliteral(
    <label for="GPIOOPT5">BMS Power pin:</label>
    <select id="GPIOOPT5" name="GPIOOPT5">
      %GPIOOPT5%
    </select>
  )rawliteral"
#else
#define GPIOOPT5_SETTING ""
#endif

#ifdef HW_WAVESHARE
#define GPIOOPT6_SETTING \
  R"rawliteral(
    <label for="GPIOOPT6">GPIO 1/2 function:</label>
    <select id="GPIOOPT6" name="GPIOOPT6">
      %GPIOOPT6%
    </select>
  )rawliteral"
#else
#define GPIOOPT6_SETTING ""
#endif

#ifdef SDCARD
#define SD_SETTING_HTML \
  R"rawliteral(
        <label>General logging to SD card: </label>
        <input type='checkbox' name='SDLOGENABLED' value='on' %SDLOGENABLED% />

        <label>CAN message logging to SD card: </label>
        <input type='checkbox' name='CANLOGSD' value='on' %CANLOGSD% />
  )rawliteral"
#else
#define SD_SETTING_HTML ""
#endif  // SDCARD

#ifndef SMALL_FLASH_DEVICE
// Chargers: their rows in the Optional components card and their CSS, the card with the
// charger's outputs and setpoints, and the scripts behind that card's Edit buttons
#define CHARGER_SETTINGS_HTML \
  R"rawliteral(
        <label>Charger: </label><select name='charger'>
        %CHGTYPE%
        </select>

        <div class="if-charger">
        <label>Charger interface: </label><select name='CHGCOMM'>
        %CHGCOMM%
        </select>
        </div>)rawliteral"
#define CHARGER_SETTINGS_STYLE \
  R"rawliteral(
    form .if-charger { display: contents; }
    form[data-charger="0"] .if-charger { display: none; }
    )rawliteral"
#define CHARGER_CARD_HTML \
  R"rawliteral(
     <div class="settings-card %CHARGER_CLASS% needs-hw">

      <h4>
        Charger HVDC Enabled: <span class="%CHG_HV_CLASS%">%CHG_HV%</span>
        <button onclick='editChargerHVDCEnabled()'>Edit</button>
      </h4>

      <h4>
        Charger Aux12VDC Enabled: <span class="%CHG_AUX12V_CLASS%">%CHG_AUX12V%</span>
        <button onclick='editChargerAux12vEnabled()'>Edit</button>
      </h4>

      <h4><span>Charger Voltage Setpoint: %CHG_VOLTAGE_SETPOINT% V </span> <button onclick='editChargerSetpointVDC()'>Edit</button></h4>

      <h4><span>Charger Current Setpoint: %CHG_CURRENT_SETPOINT% A</span> <button onclick='editChargerSetpointIDC()'>Edit</button></h4>

      </div>)rawliteral"
#define CHARGER_SETTINGS_SCRIPT \
  R"rawliteral(
          function editChargerHVDCEnabled(){var value=prompt('Enable or disable HV DC output. Enter 1 for enabled, 0 for disabled');if(value!==null){if(value==0||value==1){var xhr=new 
          XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateChargerHvEnabled?value='+value,true);xhr.send();}}else{alert('Invalid value. Please enter 1 or 0');}}

          function editChargerAux12vEnabled(){var value=prompt('Enable or disable low voltage 12v auxiliary DC output. Enter 1 for enabled, 0 for disabled');if(value!==null){if(value==0||value==1){var xhr=new 
          XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateChargerAux12vEnabled?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter 1 or 0');}}}

          function editChargerSetpointVDC(){var value=prompt('Set charging voltage. Input will be validated against inverter and/or charger configuration parameters, but use sensible values like 200 to 420.');
            if(value!==null){if(value>=0&&value<=1000){var xhr=new XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateChargeSetpointV?value='+value,true);xhr.send();}else{
            alert('Invalid value. Please enter a value between 0 and 1000');}}}

          function editChargerSetpointIDC(){var value=prompt('Set charging amperage. Input will be validated against inverter and/or charger configuration parameters, but use sensible values like 6 to 48.');
            if(value!==null){if(value>=0&&value<=1000){var xhr=new           XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateChargeSetpointA?value='+value,true);xhr.send();}else{
              alert('Invalid value. Please enter a value between 0 and 100');}}}

          function editChargerSetpointEndI(){
            var value=prompt('Set amperage that terminates charge as being sufficiently complete. Input will be validated against inverter and/or charger configuration parameters, but use sensible values like 1-5.');
            if(value!==null){if(value>=0&&value<=1000){var xhr=new 
          XMLHttpRequest();xhr.onload=editComplete;xhr.onerror=editError;xhr.open('GET','/updateChargeEndA?value='+value,true);xhr.send();}else{alert('Invalid value. Please enter a value between 0 and 100');}}})rawliteral"

// CHAdeMO CT clamp ("Custom Clamp" shunt type): its rows in the Optional components card and their CSS
#define CTCLAMP_SETTINGS_HTML \
  R"rawliteral(
        <div class="if-ctclamp">
          <label>CT Clamp offset (mV): </label>
          <input type='number' name='CTOFFSET' value="%CTOFFSET%"
          min="-1" max="3000" step="1" />

          <label>CT Clamp nominal voltage (dV): </label>
          <input type='number' name='CTVNOM' value="%CTVNOM%"
          min="0" max="500" step="1" />

          <label>CT Clamp nominal current (A): </label>
          <input type='number' name='CTANOM' value="%CTANOM%"
          min="0" max="200" step="1" />

          <label>ESP32 pin attenuation: </label>
          <select name='CTATTEN'>
          %CTATTEN%
          </select>

          <label>Invert CT current: </label>
          <input type='checkbox' name='CTINVERT' value='on' %CTINVERT% />
          </div>)rawliteral"
#define CTCLAMP_SETTINGS_STYLE \
  R"rawliteral(
    form[data-shunttype="3"] .if-shunt { display: none; }
    form .if-ctclamp { display: none; }
    form[data-shunttype="3"] .if-ctclamp { display: contents; }
    )rawliteral"

// QNHCK2-16 current sensor: its rows in the Optional components card, their CSS, and the script
// behind the manual calibration's Start button
#define QNHCK_SETTINGS_HTML \
  R"rawliteral(
        <div class="if-qnhck">
          <label>Rated current: </label>
          <select name='QNHIPN'>
          %QNHIPN%
          </select>

          <label>Rated output: </label>
          <select name='QNHVO'>
          %QNHVO%
          </select>

          <label>Automatic calibration: </label>
          <input type='checkbox' name='QNHAUTOCAL' value='on' %QNHAUTOCAL% />

          <div class="if-qnhauto">
          <label>Zero point drift (mV/°C): </label>
          <input type='number' name='QNHTC' value='%QNHTC%' min='-5' max='5' step='0.01' />
          </div>

          <div class="if-qnhmanual">
          <label>Manual calibration: </label>
          <span class='settings-value' data-h=qnhzero><span id='qnhzero'>%QNHZERO%</span>
          <button type='button' onclick='calibrateQnhZero()' style='margin:0 0 0 10px;padding:3px 14px'>Start</button></span>
          </div>
        </div>)rawliteral"
#define QNHCK_SETTINGS_STYLE \
  R"rawliteral(
    form[data-shunttype="4"] .if-shunt { display: none; }
    form .if-qnhck { display: none; }
    form[data-shunttype="4"] .if-qnhck { display: contents; }
    form .if-qnhmanual { display: none; }
    form[data-qnhautocal="false"] .if-qnhmanual { display: contents; }
    form .if-qnhauto { display: contents; }
    form[data-qnhautocal="false"] .if-qnhauto { display: none; }
    )rawliteral"
#define QNHCK_SETTINGS_SCRIPT \
  R"rawliteral(

        function calibrateQnhZero(){if(confirm('No current may flow through the sensor while it is measured: open the contactors, or take the clamp off the cable, and wait a few seconds.\n\nMeasure its zero point now?')){var xhr=new XMLHttpRequest();
        xhr.onload=function(){if(this.status==200){document.getElementById('qnhzero').textContent=this.responseText;}alert(this.status==200?'Zero point set to '+this.responseText+'.':this.responseText);};xhr.onerror=editError;xhr.open('POST','/calibrateShuntZero',true);xhr.send();}})rawliteral"

// The JK balancer battery: two rows in the battery card, and cards of its own. "&#37;" is the percent sign, which the
// page's template would take for the start of a value.
#define JK_BATTERY_HTML \
  R"rawliteral(
        <div class="if-jk">
        <label>Зв’язок із балансирами: </label><select name='JKLINK'>
        %JKLINK%
        </select>
        <label>Ємність, А·год</label><input type='number' name='JKAH' value='%JKAH%' min='1' max='2000' step='1' />
        </div>)rawliteral"
#define JK_CARDS_HTML \
  R"rawliteral(
        <div class="if-jk">
        <div class='settings-card'><h3>Балансири</h3><button type='button' class='wide' onclick="location.href='/jk'">Балансири: пошук, комірки, калібрування</button><p>До 8 балансирів, до 24 комірок на кожному. Спершу збережіть налаштування й перезавантажте плату.</p></div>
        <div class='settings-card'><h3>Заряд: зменшення струму</h3><div class='sg'>
        <label>Зменшувати від SOC, &#37;</label><input type='number' name='JKCS' value='%JKCS%' min='50' max='99' step='1' />
        <label>Струм від цього SOC, частка ємності</label><input type='number' name='JKC0' value='%JKC0%' min='0.02' max='1' step='0.01' />
        <label>Зменшувати від напруги комірки, В</label><input type='number' name='JKCV' value='%JKCV%' min='3' max='4.2' step='0.01' />
        <label>100 &#37; = напруга комірки, В</label><input type='number' name='JKV100' value='%JKV100%' min='3.4' max='4.2' step='0.01' />
        <label>Знову заряджати від SOC, &#37;</label><input type='number' name='JKCR' value='%JKCR%' min='50' max='99' step='1' />
        <label>LFP: різниця понад 50 мВ від 3,40 В</label><span class='settings-value'>0,02 ємності, через 30 хв 100 &#37;</span>
        </div></div>
        <div class='settings-card'><h3>Розряд: зменшення струму</h3><div class='sg'>
        <label>Зменшувати від SOC, &#37;</label><input type='number' name='JKDS' value='%JKDS%' min='6' max='50' step='1' />
        <label>Зупинити розряд на SOC, &#37;</label><input type='number' name='JKDE' value='%JKDE%' min='0' max='20' step='1' />
        <label>5 &#37; = напруга комірки, В</label><input type='number' name='JKV5' value='%JKV5%' min='2.5' max='3.6' step='0.01' />
        <label>0 &#37; = напруга комірки, В</label><input type='number' name='JKV0' value='%JKV0%' min='2.5' max='3.4' step='0.01' />
        <label>Просідання під навантаженням</label><span class='settings-value'>до 2,7 В, не довше 5&nbsp;с</span>
        </div></div>
        <div class='settings-card'><h3>Балансування</h3><div class='sg'>
        <label>Починати від напруги, В</label><input type='number' name='JKBV' value='%JKBV%' min='3' max='4.2' step='0.01' />
        <label>Звичайний струм, А</label><input type='number' name='JKBA' value='%JKBA%' min='0.3' max='2' step='0.1' />
        <label>Підвищений струм, А</label><input type='number' name='JKBH' value='%JKBH%' min='0.3' max='2' step='0.1' />
        <label>Підвищити, якщо різниця тримається, хв</label><input type='number' name='JKBT' value='%JKBT%' min='5' max='600' step='5' />
        <label>Завелика різниця, мВ</label><input type='number' name='JKBD' value='%JKBD%' min='50' max='500' step='10' />
        </div></div>
        <div class='settings-card'><h3>Захист: контактори розмикаються</h3><div class='sg'>
        <label>Комірка вища за</label><span class='settings-value' id=jkov>3,70 В, одразу</span>
        <label>Комірка нижча за</label><span class='settings-value'>2,50 В, одразу</span>
        <label>Інвертор не слухає 0&nbsp;А</label><span class='settings-value'>через 1 хв</span>
        <label>Балансир або датчик мовчить</label><span class='settings-value'>10 с – 0 А, 1 хв – розмикання</span>
        <label>Немає ні сигналу інвертора, ні струму</label><span class='settings-value'>через 15 хв</span>
        </div><p>Ці числа лише показані, змінити їх на сторінці не можна.</p></div>
        </div>)rawliteral"
#define JK_SETTINGS_STYLE \
  R"rawliteral(
    form .if-jk, form .if-cab { display: none; }
    form[data-battery="64"] .if-jk, form[data-shunttype="5"] .if-cab { display: contents; }
    form[data-battery="64"] .no-jk, form[data-battery="64"][data-jklink="0"] .no-jkbt { display: none; }
    form[data-battery="64"] select[name=BATTCHEM] option:not([value="2"]):not([value="3"]) { display: none; }
    .sp { gap: 6px; padding: 0; }
    .sp button { flex: 1; padding: 8px 4px; }
    )rawliteral"
#define JK_SETTINGS_SCRIPT \
  R"rawliteral(

        document.addEventListener('DOMContentLoaded',function(){var c=document.querySelector('[name=BATTCHEM]'),b=document.querySelector('[name=battery]');if(!c||!b)return;
        function limit(){document.getElementById('jkov').textContent=c.value=='2'?'4,25 В, одразу':'3,70 В, одразу';}
        c.addEventListener('change',function(){if(b.value!='64')return;var n=c.value=='2',v=n?{JKCS:'90',JKCV:'4.10',JKV100:'4.15',JKV5:'3.30',JKV0:'3.00',JKBV:'3.90'}:{JKCS:'90',JKCV:'3.45',JKV100:'3.50',JKV5:'3.00',JKV0:'2.80',JKBV:'3.40'};
        for(var k in v)document.querySelector('[name='+k+']').value=v[k];limit();});
        function jk(){if(b.value=='64'&&c.value!='2'&&c.value!='3'){c.value='3';c.dispatchEvent(new Event('change'));}}
        b.addEventListener('change',jk);jk();limit();});
        function cabSpeed(k){if(!confirm('Змінити швидкість датчика на '+k+' кбіт/с? Контактори мають бути розімкнені.'))return;var o=document.getElementById('cabstate');
        fetch('/cab500Speed?kbps='+k,{method:'POST'}).then(function(r){return r.text().then(function(t){if(!r.ok){alert(t);return;}o.textContent='Змінюю…';
        var w=setInterval(function(){fetch('/cab500Speed').then(function(r){return r.text();}).then(function(t){if(t!='busy'){clearInterval(w);o.textContent={done:'Готово, '+k+' кбіт/с',notfound:'Датчик не знайдено на жодній швидкості',refused:'Датчик не прийняв команду',unverified:'Датчик не відповів після зміни'}[t]||t;}});},1000);});}).catch(editError);})rawliteral"
#define CAB500_SETTINGS_HTML \
  R"rawliteral(
        <div class="if-cab">
        <label>Варіант датчика: </label><select name='CABID'>
        %CABID%
        </select>
        <label>Змінити напрямок струму: </label>
        <input type='checkbox' name='CABREV' value='on' %CABREV% />
        <label>Швидкість CAN датчика, зараз %CABKBPS%</label>
        <span class='settings-value sp' data-h=cabspeed><button type='button' onclick='cabSpeed(125)'>125</button><button type='button' onclick='cabSpeed(250)'>250</button><button type='button' onclick='cabSpeed(500)'>500</button></span>
        <label></label><span class='settings-value' id='cabstate'></span>
        </div>)rawliteral"
#else
#define CHARGER_SETTINGS_HTML ""
#define CHARGER_SETTINGS_STYLE ""
#define CHARGER_CARD_HTML ""
#define CHARGER_SETTINGS_SCRIPT ""
#define CTCLAMP_SETTINGS_HTML ""
#define CTCLAMP_SETTINGS_STYLE ""
#define QNHCK_SETTINGS_HTML ""
#define QNHCK_SETTINGS_STYLE ""
#define QNHCK_SETTINGS_SCRIPT ""
#define JK_BATTERY_HTML ""
#define JK_CARDS_HTML ""
#define JK_SETTINGS_STYLE ""
#define JK_SETTINGS_SCRIPT ""
#define CAB500_SETTINGS_HTML ""
#endif  // SMALL_FLASH_DEVICE

// What check_temperature_limits() in safety.cpp does
#define TEMPERATURE_CARD_HTML \
  R"rawliteral(
        <div class='settings-card needs-hw no-radio'><h3>Температури</h3><table class='tt'><tr><th>Батарея<th>Заряд<th>Розряд</tr><tr><td>нижче 5 °C<td>0 А<td>0 А</tr><tr><td>5–10 °C<td>0,05 ємності<td>50 &#37;</tr><tr><td>10–15 °C<td>50 &#37;<td>50 &#37;</tr><tr><td>15–35 °C<td>повний<td>повний</tr><tr><td>35–45 °C<td>20 &#37;<td>повний</tr><tr><td>45–50 °C<td>0 А<td>спадає до 0</tr><tr><td>понад 50 °C<td colspan=2>контактори розмикаються</tr></table><p>0,05 ємності: 5 А для 100 А·год. Відсотки: частка найбільшого струму з налаштувань. Однаково для всіх батарей. Якщо сама батарея дозволяє менше, діє менше.</p></div>
        <div class='settings-card needs-hw no-radio'><h3>Комірки LFP</h3><table class='tt'><tr><th>Коли<th>Що дозволено</tr><tr><td>комірка 3,45–3,50 В<td>заряд спадає до найменшого</tr><tr><td>розбіг понад 50 мВ під кінець заряду<td>найменший заряд</tr><tr><td>розбіг понад 200 мВ, заряду понад 50 &#37;<td>заряд 20 &#37;, за 5 хв найменший</tr><tr><td>розбіг понад 200 мВ, заряду менше 50 &#37;<td>розряд 0 А</tr><tr><td>різниця температур понад 5 °C<td>заряд 20 &#37;</tr><tr><td>залишок 10–5 &#37;<td>розряд спадає до 0&nbsp;А</tr></table><p>Діє само для всіх батарей LFP. Найменший заряд: 0,02 ємності, 2 А для 100 А·год. Балансири JK мають власні налаштування.</p></div>
        )rawliteral"

#ifndef SMALL_FLASH_DEVICE
// BMW i3 SOC Havrla selector, end-of-charge power and charge ramp shift, left out on small flash devices together with the calculation
#define BMWI3_SOCHAVR_SETTING_HTML \
  R"rawliteral(
        <div class="if-bmw-i3">
          <label for='BMWI3SOCHAVR'>SOC Havrla: </label>
          <select name='BMWI3SOCHAVR' id='BMWI3SOCHAVR'
            title="Voltage-based SOC with internal resistance correction">
          %BMWI3SOCHAVR%
          </select>
        </div>
        <div class="if-bmw-i3">
          <label for='BMWI3ENDCHGW'>End-of-charge power, watt: </label>
          <input type='number' name='BMWI3ENDCHGW' id='BMWI3ENDCHGW' value="%BMWI3ENDCHGW%"
            min="100" max="5000" step="1"
            title="Charge power the highest cell voltage ramp ends at near full (about 400 W = 1 A)" />
        </div>
        <div class="if-bmw-i3">
          <label for='BMWI3RAMPMV'>Charge ramp shift, mV: </label>
          <input type='number' name='BMWI3RAMPMV' id='BMWI3RAMPMV' value="%BMWI3RAMPMV%"
            min="0" max="10" step="1"
            title="Moves the highest cell voltage charge ramp up so full power is kept longer. The ramp end never goes above the max cell voltage - 10 mV" />
        </div>
)rawliteral"
#else
#define BMWI3_SOCHAVR_SETTING_HTML ""
#endif  // SMALL_FLASH_DEVICE

#ifndef SMALL_FLASH_DEVICE
// GivEnergy LV battery serial, left out on small flash devices together with the protocol
#define GIVENERGY_LV_SETTING_HTML \
  R"rawliteral(
        <div class="if-givenergy">
        <label>GivEnergy, battery serial: </label>
        <input type='text' name='GIVSERIAL' value="%GIVSERIAL%" pattern="[A-Za-z0-9]{10}"
        placeholder="EM2026G001" />
        </div>
)rawliteral"
#else
#define GIVENERGY_LV_SETTING_HTML ""
#endif  // SMALL_FLASH_DEVICE

#define SYSLOG_SETTING_HTML \
  R"rawliteral(
        <label>General logging to syslog server: </label>
        <input type='checkbox' name='SYSLOGEN' value='on' %SYSLOGEN% />

        <div class='if-syslogen'>
        <label>Syslog server: </label>
        <input type='text' name='SYSLOGIP' value="%SYSLOGIP%"
        pattern="[A-Za-z0-9.\-]+"
        title="Hostname (letters, numbers, '.', '-')" />
        <label>Syslog UDP port: </label>
        <input type='number' name='SYSLOGPORT' value="%SYSLOGPORT%"
              min="1" max="65535" step="1" />
        <label>Syslog facility: </label>
        <input type='number' name='SYSLOGFAC' value="%SYSLOGFAC%"
              min="0" max="23" step="1" />
        </div>
  )rawliteral"

#ifdef HW_UNIFIED_S3
// While the selected battery or inverter needs ports the board config does not
// enable (the data-needs attribute options_for_board() gives its option), a note
// under its list names them, with a link to the Hardware configuration page. It
// looks like a help text, tinted to stand out. help.js moves the list into a
// wrapper and expects an open help text right after that wrapper, so the note
// goes below the help text.
#define PORT_NOTE_SCRIPT \
  R"rawliteral(
          ['battery', 'inverter'].forEach(function(name) {
            var s = document.querySelector('select[name=' + name + ']');
            if (!s) return;
            var note = document.createElement('div'), at = s.parentNode.className == 'hw' ? s.parentNode : s;
            note.style.cssText = 'grid-column:1/-1;margin:0 0 6px;padding:8px 10px;border-radius:8px;' +
              'background:#4d3d14;color:#ffe8a8;font-size:.9em;line-height:1.4;text-align:left';
            if (at.nextElementSibling && at.nextElementSibling.className == 'hb') at = at.nextElementSibling;
            at.after(note);
            function show() {
              var o = s.options[s.selectedIndex], ports = o && o.dataset.needs ? o.dataset.needs.split(' ') : [];
              note.style.display = ports.length ? '' : 'none';
              note.textContent = '';
              if (!ports.length) return;
              note.append(o.textContent + ' needs the ');
              ports.forEach(function(p, i) {
                var c = document.createElement('code');
                c.textContent = p;
                if (i) note.append(i < ports.length - 1 ? ', ' : ' and ');
                note.append(c);
              });
              var a = document.createElement('a');
              a.href = '/hardware';
              a.textContent = 'Hardware configuration';
              a.style.color = '#ffd54f';
              note.append(ports.length > 1 ? ' ports. Enable them in the ' : ' port. Enable it in the ', a, '.');
            }
            s.addEventListener('change', show);
            show();
          });
)rawliteral"
#else
#define PORT_NOTE_SCRIPT ""
#endif

#include "settings_page_html.h"

const char settings_html[] = INDEX_HTML_HEADER HELP_SCRIPT COMMON_JAVASCRIPT SETTINGS_STYLE SETTINGS_HTML_BODY
    SETTINGS_HTML_SCRIPTS INDEX_HTML_FOOTER;
