#include "settings_save.h"
#include <Arduino.h>
#include <WiFi.h>
#include <functional>
#include <string>
#include "../../battery/BATTERIES.h"
#include "../../battery/Battery.h"
#ifndef SMALL_FLASH_DEVICE  // Chargers are left out of the small flash devices
#include "../../charger/CHARGERS.h"
#endif  // SMALL_FLASH_DEVICE
#include "../../battery/JK-BALANCER-BATTERY.h"
#include "../../communication/can/comm_can.h"
#include "../../communication/contactorcontrol/comm_contactorcontrol.h"
#include "../../communication/equipmentstopbutton/comm_equipmentstopbutton.h"
#include "../../communication/nvm/comm_nvm.h"
#include "../../datalayer/datalayer.h"
#include "../../datalayer/datalayer_extended.h"
#include "../../inverter/INVERTERS.h"
#include "../../lib/ESP32Async-ESPAsyncWebServer/src/ESPAsyncWebServer.h"
#include "../../shunt/QNHCK2-16.h"
#include "../../shunt/Shunt.h"
#include "../espnow/radio_link.h"
#include "../mqtt/mqtt.h"
#include "../network/ntp.h"
#include "../utils/logging.h"
#include "../wifi/wifi.h"
#include "main_page_html.h"

extern bool settingsUpdated;

void register_save_settings_routes(AsyncWebServer& server) {
  const char* boolSettingNames[] = {
      "DBLBTR",       "CNTCTRL",      "CNTCTRLDBL",     "PWMCNTCTRL",   "PERBMSRESET",   "REMBMSRESET",
      "EXTPRECHARGE", "USBENABLED",   "CANLOGUSB",      "WEBENABLED",   "WIFIAPENABLED", "MQTTENABLED",
      "NOINVDISC",    "HADISC",       "MQTTCELLV",      "GTWRHD",       "DIGITALHVIL",   "PERFPROFILE",
      "INTERLOCKREQ", "SOCESTIMATED", "PYLONOFFSET",    "PYLONORDER",   "DEYEBYD",       "NCCONTACTOR",
      "TRIBTR",       "CNTCTRLTRI",   "ESPNOWENABLED",  "PRIMOGEN24",   "LOWPASSFILTER", "WEBAUTH",
      "SLOWCANINV",   "CHGTAPERSOC",  "MEASURECPUTEMP", "SYSLOGEN",     "PERBMSDEFSOC",  "PERBMSSKIPBAL",
      "INVOFFGRID",   "CHGESTIMATED", "MQTTHEAP",       "HADISCFWU",    "INVACCREB",     "LEAFAUTOOFS",
      "PARHEADROOM",  "VOLVOINSPECT", "DISCHVSTOP",     "TESLABALFULL", "WAITCHARGE",    "AUTORESTART",
      "CUTBMS",
#ifndef SMALL_FLASH_DEVICE
      "CTINVERT",     "CABREV",
#endif  // SMALL_FLASH_DEVICE
#ifdef SDCARD
      "SDLOGENABLED", "CANLOGSD",
#endif  // SDCARD
  };

  const char* uintSettingNames[] = {
      "BATTCVMAX",     "BATTCVMIN",     "MAXPRETIME",    "MAXPREFREQ", "WIFICHANNEL",  "DCHGPOWER",    "CHGPOWER",
      "MQTTPORT",      "SOFAR_ID",      "PYLONSEND",     "INVCELLS",   "INVMODULES",   "INVCELLSPER",  "INVVLEVEL",
      "INVCAPACITY",   "INVBTYPE",      "PRECHGMS",      "PWMFREQ",    "PWMHOLD",      "GTWCOUNTRY",   "GTWMAPREG",
      "GTWCHASSIS",    "GTWPACK",       "LEDMODE",       "GPIOOPT1",   "GPIOOPT2",     "GPIOOPT3",     "INVSUNTYPE",
      "GPIOOPT4",      "GPIOOPT7",      "PYLONBAUD",     "PYLONBRAND", "DALYPWRPCT",   "DALYPWRDV",    "DALYDVSTART",
      "DALYPWRDEG",    "DALYPWR0C",     "GPIOOPT5",      "GPIOOPT6",   "INVICNT",      "FOXESSTYPE",   "FOXESSSUBTYPE",
      "FOXESSMODULES", "CHGTAPERSTART", "CHGTAPERFLOOR", "SYSLOGPORT", "SYSLOGFAC",    "PERBMSRESETH", "WAITSOC",
#ifndef SMALL_FLASH_DEVICE
      "CTVNOM",        "CTANOM",        "QNHIPN",        "QNHVO",      "BMWI3SOCHAVR", "BMWI3ENDCHGW", "BMWI3RAMPMV",
      "CABID",         "JKLINK",
#endif  // SMALL_FLASH_DEVICE
  };

  const char* stringSettingNames[] = {
      "APPASSWORD", "HOSTNAME",    "MQTTSERVER", "MQTTUSER",   "MQTTPASSWORD", "HTTPUSER",
      "HTTPPASS",   "HADISCTOPIC", "SYSLOGIP",   "ESPNOWMACS", "RADIOCODE",
#ifndef SMALL_FLASH_DEVICE
      "GIVSERIAL",
#endif  // SMALL_FLASH_DEVICE
      "NTPSERVER",
  };

  // Balancing strategy of the 1st, 2nd and 3rd Nissan LEAF pack
  const char* leafChgStaRqNames[] = {"CHGSTARQ", "CHGSTARQ2", "CHGSTARQ3"};

  // Handles the form POST from UI to save settings of the common image
  server.on(
      "/saveSettings", HTTP_POST,
      [boolSettingNames, stringSettingNames, uintSettingNames, leafChgStaRqNames](AsyncWebServerRequest* request) {
        BatteryEmulatorSettingsStore settings;
        auto webAuthParam = request->getParam("WEBAUTH", true);
        auto httpUserParam = request->getParam("HTTPUSER", true);
        auto httpPassParam = request->getParam("HTTPPASS", true);
        auto httpPassConfirmParam = request->getParam("HTTPPASSCONFIRM", true);

        bool requestedWebAuth = webAuthParam != nullptr && webAuthParam->value() == "on";
        String requestedHttpUser =
            httpUserParam != nullptr ? httpUserParam->value() : settings.getString("HTTPUSER", "admin");
        String requestedHttpPass = (httpPassParam != nullptr && !httpPassParam->value().isEmpty())
                                       ? httpPassParam->value()
                                       : settings.getString("HTTPPASS");

        String requestedHttpPassConfirm = (httpPassConfirmParam != nullptr && !httpPassConfirmParam->value().isEmpty())
                                              ? httpPassConfirmParam->value()
                                              : requestedHttpPass;

        if (requestedHttpPass != requestedHttpPassConfirm) {
          request->send(400, "text/plain", "Web interface passwords do not match.");
          return;
        }

        if (requestedWebAuth && (requestedHttpUser.isEmpty() || requestedHttpPass.isEmpty())) {
          request->send(400, "text/plain",
                        "Set a username and password before enabling web interface password protection.");
          return;
        }

        // Each battery needs a CAN interface of its own. Inverters, shunts and chargers
        // may share a bus with a battery, so only battery interfaces are compared here.
        // The fake battery sends nothing on the bus, so it is free to share any interface.
        {
          auto paramUInt = [&](const char* name, uint32_t fallback) -> uint32_t {
            auto p = request->getParam(name, true);
            return p != nullptr ? (uint32_t)atoi(p->value().c_str()) : fallback;
          };
          auto paramBool = [&](const char* name) {
            auto p = request->getParam(name, true);
            return p != nullptr && p->value() == "on";
          };
          auto isCan = [](uint32_t interface) {
            return interface >= (uint32_t)comm_interface::CanNative &&
                   interface <= (uint32_t)comm_interface::CanFdAddonMcp2518_2;
          };

          auto batteryType =
              static_cast<BatteryType>(paramUInt("battery", settings.getUInt("BATTTYPE", (int)BatteryType::None)));
          auto inverterType = static_cast<InverterProtocolType>(
              paramUInt("inverter", settings.getUInt("INVTYPE", (int)InverterProtocolType::None)));
          const bool batteryFar = batteryType == BatteryType::RadioLink;
          const bool inverterFar = inverterType == InverterProtocolType::RadioLink;
          if (batteryFar && inverterFar) {
            request->send(400, "text/plain",
                          "Only one of the two can be the other board: the battery on the board at the inverter, the "
                          "inverter on the board at the battery.");
            return;
          }
          if (batteryFar || inverterFar) {
            auto code = request->getParam("RADIOCODE", true);
            const size_t length = code != nullptr ? code->value().length() : settings.getString("RADIOCODE").length();
            if (length < RadioLink::MIN_CODE || length >= sizeof(user_selected_radio_code)) {
              request->send(400, "text/plain",
                            "The radio link needs a code of 8 to 32 letters or digits, the same on both boards.");
              return;
            }
          }
          uint32_t batteryComm[3];
          int batteryCount = 0;
          if (batteryType != BatteryType::None && batteryType != BatteryType::TestFake && !batteryFar) {
            batteryComm[batteryCount++] =
                paramUInt("BATTCOMM", settings.getUInt("BATTCOMM", (int)comm_interface::CanNative));
            if (paramBool("DBLBTR") && battery_supports_double(batteryType)) {
              batteryComm[batteryCount++] =
                  paramUInt("BATT2COMM", settings.getUInt("BATT2COMM", (int)comm_interface::CanNative));
            }
            if (paramBool("TRIBTR") && battery_supports_triple(batteryType)) {
              batteryComm[batteryCount++] =
                  paramUInt("BATT3COMM", settings.getUInt("BATT3COMM", (int)comm_interface::CanNative));
            }
          }
          for (int a = 0; a < batteryCount; a++) {
            for (int b = a + 1; b < batteryCount; b++) {
              if (isCan(batteryComm[a]) && batteryComm[a] == batteryComm[b]) {
                request->send(400, "text/plain",
                              "Multiple batteries are assigned to the same CAN interface. "
                              "Each battery needs its own.");
                return;
              }
            }
          }
          const uint32_t inverterComm =
              paramUInt("INVCOMM", settings.getUInt("INVCOMM", (int)comm_interface::CanNative));
          for (int a = 0; a < batteryCount; a++) {
            if (!battery_fits_inverter(batteryType, inverterType, batteryComm[a] == inverterComm)) {
              request->send(400, "text/plain", OWN_CAN_MESSAGE);
              return;
            }
          }
        }

        int numParams = request->params();
        for (int i = 0; i < numParams; i++) {
          auto p = request->getParam(i);
          if (p->name() == "inverter") {
            auto type = static_cast<InverterProtocolType>(atoi(p->value().c_str()));
            settings.saveUInt("INVTYPE", (int)type);
          } else if (p->name() == "INVCOMM") {
            auto type = static_cast<comm_interface>(atoi(p->value().c_str()));
            settings.saveUInt("INVCOMM", (int)type);
          } else if (p->name() == "battery") {
            auto type = static_cast<BatteryType>(atoi(p->value().c_str()));
            settings.saveUInt("BATTTYPE", (int)type);
          } else if (p->name() == "BATTCHEM") {
            auto type = static_cast<battery_chemistry_enum>(atoi(p->value().c_str()));
            settings.saveUInt("BATTCHEM", (int)type);
          } else if (p->name() == "BATTCOMM") {
            auto type = static_cast<comm_interface>(atoi(p->value().c_str()));
            settings.saveUInt("BATTCOMM", (int)type);
          } else if (p->name() == "BATTPVMAX") {
            auto type = p->value().toFloat() * 10.0f;
            settings.saveUInt("BATTPVMAX", (int)type);
          } else if (p->name() == "BATTPVMIN") {
            auto type = p->value().toFloat() * 10.0f;
            settings.saveUInt("BATTPVMIN", (int)type);
#ifndef SMALL_FLASH_DEVICE
          } else if (p->name() == "charger") {
            auto type = static_cast<ChargerType>(atoi(p->value().c_str()));
            settings.saveUInt("CHGTYPE", (int)type);
          } else if (p->name() == "CHGCOMM") {
            auto type = static_cast<comm_interface>(atoi(p->value().c_str()));
            settings.saveUInt("CHGCOMM", (int)type);
#endif  // SMALL_FLASH_DEVICE
          } else if (p->name() == "EQSTOP") {
            auto type = static_cast<STOP_BUTTON_BEHAVIOR>(atoi(p->value().c_str()));
            settings.saveUInt("EQSTOP", (int)type);
          } else if (p->name() == "BATT2COMM") {
            auto type = static_cast<comm_interface>(atoi(p->value().c_str()));
            settings.saveUInt("BATT2COMM", (int)type);
          } else if (p->name() == "BATT3COMM") {
            auto type = static_cast<comm_interface>(atoi(p->value().c_str()));
            settings.saveUInt("BATT3COMM", (int)type);
          } else if (p->name() == "shunttype") {
            auto type = static_cast<ShuntType>(atoi(p->value().c_str()));
            settings.saveUInt("SHUNTTYPE", (int)type);
          } else if (p->name() == "SHUNTCOMM") {
            auto type = static_cast<comm_interface>(atoi(p->value().c_str()));
            settings.saveUInt("SHUNTCOMM", (int)type);
#ifndef SMALL_FLASH_DEVICE
          } else if (p->name() == "CTOFFSET") {
            // allow negative offsets so save as string
            settings.saveString("CTOFFSET", p->value().c_str());
          } else if (p->name() == "CTATTEN") {
            auto type = static_cast<adc_attenuation_t>(atoi(p->value().c_str()));
            settings.saveUInt("CTATTEN", (int)type);
          } else if (jk_save_setting(p->name(), p->value(), settings)) {
            // Done, it was one of the JK balancer battery's
          } else if (p->name() == "QNHTC") {
            // Entered in mV/°C with two decimals and signed, stored in uV/°C. 0 is off, and removed.
            const int16_t tempco = qnhck_tempco_uV_per_C(p->value().toFloat());
            if (tempco == 0) {
              settings.removeKey("QNHTC");
            } else {
              settings.saveInt("QNHTC", tempco);
            }
#endif  // SMALL_FLASH_DEVICE
          } else if (p->name() == "CPUTEMPOFFSET") {
            // allow negative offsets so save as number
            settings.saveInt("CPUTEMPOFFSET", atoi(p->value().c_str()));
          } else if (p->name() == "SSID") {
            settings.saveString("SSID", p->value().c_str());
            ssid = settings.getString("SSID", "").c_str();
          } else if (p->name() == "PASSWORD") {
            if (!p->value().isEmpty()) {  // blank = keep existing (field is rendered empty)
              settings.saveString("PASSWORD", p->value().c_str());
            }
            password = settings.getString("PASSWORD", "").c_str();
          } else if (p->name() == "MQTTPUBLISHMS") {
            auto interval = atoi(p->value().c_str()) * 1000;  // Convert seconds to milliseconds
            settings.saveUInt("MQTTPUBLISHMS", interval);
          } else if (p->name() == "MQTTTIMEOUT") {
            settings.saveUInt("MQTTTIMEOUT", mqtt_clamp_timeout_ms(atoi(p->value().c_str())));
          }

          for (uint8_t pack = 0; pack < 3; pack++) {
            if (p->name() == leafChgStaRqNames[pack]) {
              // Balancing strategy of a LEAF pack, stored as the CHG_STA_RQ bits themselves. 11b is
              // the charge stop request and is not offered, so anything else falls back to 00b.
              uint8_t request = atoi(p->value().c_str());
              if (request > 2) {
                request = 0;
              }
              settings.saveUInt(leafChgStaRqNames[pack], request);
              // Unlike the other settings this one is taken into use without a reboot, so the
              // reset offered below sends the newly chosen strategy rather than the old one.
              user_selected_LEAF_chg_sta_rq[pack] = request;
            }
          }

          for (auto& uintSetting : uintSettingNames) {
            if (p->name() == uintSetting) {
              auto value = atoi(p->value().c_str());
              settings.saveUInt(uintSetting, value);
            }
          }

          for (auto& stringSetting : stringSettingNames) {
            if (p->name() == stringSetting) {
              // Password fields are rendered blank; an empty value means "keep unchanged".
              const bool isPasswordField =
                  (std::string(stringSetting) == "APPASSWORD" || std::string(stringSetting) == "MQTTPASSWORD" ||
                   std::string(stringSetting) == "HTTPPASS");
              if (isPasswordField && p->value().isEmpty()) {
                continue;  // keep existing stored password
              }
              if (settings.getString(stringSetting) != p->value()) {
                settings.saveString(stringSetting, p->value().c_str());
              }
            }
          }
        }

        for (auto& boolSetting : boolSettingNames) {
          auto p = request->getParam(boolSetting, true);
          // The comparison default must match what the firmware boots with when the
          // key is unset, or saving that state writes nothing and the page keeps
          // disagreeing with the firmware. Only three bools boot true: WIFIAPENABLED,
          // LEAFAUTOOFS and GTWRHD (whose boot fallback is the driver global).
          bool default_value = false;
          if (std::string(boolSetting) == std::string("WIFIAPENABLED") ||
              std::string(boolSetting) == std::string("LEAFAUTOOFS")) {
            default_value = true;
          } else if (std::string(boolSetting) == std::string("GTWRHD")) {
            default_value = user_selected_tesla_GTW_rightHandDrive;
          }
          const bool value = p != nullptr && p->value() == "on";
          if (settings.getBool(boolSetting, default_value) != value) {
            settings.saveBool(boolSetting, value);
          }
        }

#ifndef SMALL_FLASH_DEVICE
        // The QNHCK2-16's automatic calibration is on unless switched off, and only the off
        // state is stored: switching it back on removes the key rather than storing true.
        auto qnhAutoCalParam = request->getParam("QNHAUTOCAL", true);
        if (qnhAutoCalParam != nullptr && qnhAutoCalParam->value() == "on") {
          settings.removeKey("QNHAUTOCAL");
        } else {
          settings.saveBool("QNHAUTOCAL", false);
        }
#endif  // SMALL_FLASH_DEVICE

        // The double/triple battery checkboxes are hidden in the UI for integrations
        // that don't implement parallel batteries. Make sure a previously stored
        // value can't survive a switch to such an integration.
        auto selectedBatteryType = static_cast<BatteryType>(settings.getUInt("BATTTYPE", (int)BatteryType::None));
        if (!battery_supports_double(selectedBatteryType) && settings.getBool("DBLBTR", false)) {
          settings.saveBool("DBLBTR", false);
        }
        if (!battery_supports_triple(selectedBatteryType) && settings.getBool("TRIBTR", false)) {
          settings.saveBool("TRIBTR", false);
        }

        // Same for the shunt types hidden for the selected battery/inverter: "Custom Clamp"
        // outside CHAdeMO, "Using inverter values" with an inverter that provides no shunt.
        auto selectedShuntType = static_cast<ShuntType>(settings.getUInt("SHUNTTYPE", (int)ShuntType::None));
        auto selectedInverterType =
            static_cast<InverterProtocolType>(settings.getUInt("INVTYPE", (int)InverterProtocolType::None));
        if (!shunt_type_supported_by_battery(selectedShuntType, selectedBatteryType) ||
            !shunt_type_supported_by_inverter(selectedShuntType, selectedInverterType)) {
          settings.saveUInt("SHUNTTYPE", (int)ShuntType::None);
        }

        // The page offers a BMS reset when a balancing strategy was changed, since an LBC only
        // reads it while it powers up. Done after every setting is stored so the reset runs
        // against the saved configuration.
        auto bmsResetParam = request->getParam("CHGSTARQRESET", true);
        if (bmsResetParam != nullptr && bmsResetParam->value() == "1") {
          if (periodic_bms_reset || remote_bms_reset) {
            LOG_SET_NEXT_SEVERITY(5);  // notice
            logging.println("BMS reset requested from the settings page.");
            start_bms_reset();
          } else {
            LOG_SET_NEXT_SEVERITY(4);  // warning
            logging.println(
                "BMS reset requested from the settings page, but no BMS reset method is enabled. "
                "The new setting applies at the next BMS power cycle.");
          }
        }

        settingsUpdated = settings.were_settings_updated();
        request->redirect("/settings?page=general");
      });

  server.on("/saveWifi", HTTP_POST, [](AsyncWebServerRequest* request) {
    auto name = request->getParam("SSID", true);
    auto key = request->getParam("PASSWORD", true);
    if (name == nullptr) {
      request->send(400, "text/plain", "Bad Request");
      return;
    }
    static const char* const address_names[] = {"LOCALIP", "GATEWAY", "SUBNET", "DNS"};
    auto fixed = request->getParam("STATICIP", true);
    const bool static_ip = fixed != nullptr && fixed->value() == "on";
    if (static_ip) {
      // A missing or mistyped address would leave the board out of reach. Only the DNS server may be
      // left out: the gateway is used then
      for (const char* address_name : address_names) {
        auto address = request->getParam(address_name, true);
        const bool given = address != nullptr && !address->value().isEmpty();
        IPAddress parsed;
        if (given ? !parsed.fromString(address->value().c_str()) : strcmp(address_name, "DNS") != 0) {
          request->send(400, "text/plain; charset=utf-8",
                        "Для статичної адреси потрібні правильні IP-адреса, шлюз і маска підмережі.");
          return;
        }
      }
    }
    BatteryEmulatorSettingsStore settings;
    settings.saveBool("STATICIP", static_ip);
    for (const char* address_name : address_names) {
      auto address = request->getParam(address_name, true);
      if (address != nullptr) {
        settings.saveString(address_name, address->value().c_str());
      }
    }
    if (static_ip && settings.getString("NTPSERVER").isEmpty() && !ntp_dhcp_server().isEmpty()) {
      // No DHCP from now on, so keep the time server it named
      settings.saveString("NTPSERVER", ntp_dhcp_server().c_str());
    }
    settings.saveString("SSID", name->value().c_str());
    ssid = name->value().c_str();
    if (key != nullptr && !key->value().isEmpty()) {  // blank = keep existing (the field is rendered empty)
      settings.saveString("PASSWORD", key->value().c_str());
      password = key->value().c_str();
    }
    settingsUpdated = settingsUpdated || settings.were_settings_updated();
    request->redirect("/settings");
  });

  server.on("/saveSupport", HTTP_POST, [](AsyncWebServerRequest* request) {
    auto phone = request->getParam("SUPPHONE", true);
    auto show = request->getParam("SUPSHOW", true);
    if (phone == nullptr || !support_phone_valid(phone->value())) {
      request->send(400, "text/plain; charset=utf-8", "Неправильний номер: лише цифри, пробіли, дужки, «-» і «+».");
      return;
    }
    {
      BatteryEmulatorSettingsStore settings;
      settings.saveString("SUPPHONE", phone->value().c_str());
      settings.saveBool("SUPSHOW", show != nullptr && show->value() == "on");
    }
    load_support_phone();
    request->redirect("/settings?page=general");
  });
}
