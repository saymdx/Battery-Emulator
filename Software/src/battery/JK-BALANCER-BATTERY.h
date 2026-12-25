#ifndef JK_BALANCER_BATTERY_H
#define JK_BALANCER_BATTERY_H
#ifndef SMALL_FLASH_DEVICE

#include <Arduino.h>
#include "../communication/Transmitter.h"
#include "../communication/can/CanReceiver.h"
#include "../communication/can/comm_can.h"
#include "../communication/nvm/comm_nvm.h"
#include "Battery.h"
#include "JK-BALANCERS.h"
#include "JK-CAPACITY.h"
#include "JK-LEVELS.h"
#include "JK-LOGIC.h"

/* A battery of groups of cells in series, each with a JK active balancer (JK-DZ11, JK-DZ08) that measures them. The
   balancers only measure and balance: the state of charge, the allowed currents and when to open the contactors
   come from here (JK-LOGIC). Read over Bluetooth, or over CAN on the balancers that have it. */

// A setting of the battery. Stored as a whole number of hundredths.
struct JkSettingInfo {
  const char* key;
  float JkConfig::* field;
  float lfp;  // Defaults
  float nmc;
  float low;
  float high;
  uint8_t decimals;
};
extern const JkSettingInfo JK_SETTINGS[];
extern const int JK_SETTINGS_COUNT;
extern bool user_selected_jk_can;
void jk_load_settings(BatteryEmulatorSettingsStore& settings);
// The value for the settings page, empty if var isn't one of these settings
String jk_setting_value(const String& var, BatteryEmulatorSettingsStore& settings);
// Stores a value from the settings page. False if the name isn't one of these settings.
bool jk_save_setting(const String& name, const String& value, BatteryEmulatorSettingsStore& settings);

/* Work on the battery, such as a new balancer. First 0 A until nothing flows, only then the contactors open, and they
   stay open, also over a restart, until the user ends it with every balancer there and in order. */
enum class JkService : uint8_t { Off, Stopping, Open };

class JkHtmlRenderer : public BatteryHtmlRenderer {
 public:
  String get_status_html() override;
};

class JkBalancerBattery : public Battery, Transmitter, CanReceiver {
 public:
  static constexpr const char* Name = "JK балансири";

  JkBalancerBattery();
  void setup() override;
  void update_values() override;
  const char* interface_name() override;
  bool contactors_may_close() override { return !contactors_must_open(); }
  bool contactors_must_open() override;
  bool supports_charged_energy() override { return true; }
  BatteryHtmlRenderer& get_status_renderer() override { return renderer; }

  void transmit(unsigned long now) override;
  void receive_can_frame(CAN_frame* frame) override;

  // From the web page
  void user_starts_inverter() { start_wanted = true; }
  void user_clears_trip() { clear_wanted = true; }
  void user_starts_service();
  // Without a current sensor only the user can tell that nothing flows
  const char* user_says_no_current();
  // Before the contactors are open it is called off, afterwards everything has to be in order
  const char* user_ends_service();
  void user_forgets_capacity() { forget_capacity_wanted = true; }
  // Holds the balancers still for a comparison with a multimeter, for 30 minutes at most
  void user_calibrates(bool on);
  // What the multimeter shows on this group. nullptr when taken, otherwise why not.
  const char* user_measured(int index, float volts);
  void user_forgets_measurements();
  String status_json();
  String cell_groups_json() override;
  String advice() override;
  // The user has switched the discharger on this group on or off. nullptr when taken, otherwise why not.
  const char* user_levels(int index, bool on);
  bool leveling() const;
  static const char* user_sets_discharger(float amps);

 private:
  void read_balancers(uint32_t now);
  void publish(uint32_t now);
  void keep_soc(uint32_t now);
  void raise_events();
  void learn_capacity(float dt, float moved_Ah);
  void watch_wires();
  void update_service(float dt);
  bool current_known() const;
  // What is still wrong, a sentence for each. Notes: what doesn't hinder closing the contactors
  String service_problems(const JkPlace* places, const JkReading* readings, String& notes) const;
  float correction(const JkPlace* places, int index) const;
  void compare_groups(uint32_t now);
  // What is to be done with each group, Ah. False: not all of them have been compared yet.
  bool level_plan(const JkPlace* places, float* Ah) const;

  JkHtmlRenderer renderer;
  JkLogic logic;
  JkInput in;
  JkPlace places[JK_BALANCERS];
  JkReading readings[JK_BALANCERS];
  uint32_t good_ms[JK_BALANCERS] = {};  // Heard with all its cells, 0 = never
  uint32_t sensor_ms = 0;
  uint32_t updated_ms = 0;
  uint32_t calibrating_ms = 0;  // Since when, 0 = not
  int balancer_count = 0;
  int cell_count = 0;
  int silent_balancer = 0;  // The one heard longest ago, 1..8
  float pack_V = 0;
  bool seen_complete = false;  // Once, since the start
  bool temperature_known = false;
  bool temperature_missing = false;

  enum class LevelStop : uint8_t { None, Time, Voltage };
  JkLevels levels;
  volatile JkService service = JkService::Off;
  float no_current_s = 0;
  float service_s = 0;
  bool was_full = false;
  JkCapacity capacity;
  float nominal_Ah = 100;  // As the user entered it. The learned one is in logic.config.
  uint8_t wire_s[JK_BALANCERS][JK_CELLS] = {};
  uint32_t bad_wires[JK_BALANCERS] = {};
  volatile uint32_t leveling_ms[JK_BALANCERS] = {};  // The discharger is on this group since then, 0 = isn't
  float leveling_Ah[JK_BALANCERS] = {};              // For so much
  LevelStop level_stop[JK_BALANCERS] = {};           // Why it has to be switched off now

  float charged_Wh = 0;
  float discharged_Wh = 0;
  float discharged_Ah = 0;
  float kept_soc = -1;
  uint32_t kept_ms = 0;

  volatile bool start_wanted = false;
  volatile bool clear_wanted = false;
  volatile bool forget_capacity_wanted = false;
  volatile bool start_refused = false;

  uint32_t asked_ms = 0;
  uint8_t asked = 0;
  uint32_t search_ms = 0;
};

extern bool user_selected_jk_trust_meter;
// The current of the discharger the user evens out the groups with
extern float user_selected_jk_discharger_A;
#endif  // SMALL_FLASH_DEVICE
#endif
