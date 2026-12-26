#ifndef BATTERIES_H
#define BATTERIES_H

#include "../shunt/Shunt.h"
#include "Battery.h"

// Currently initialized objects for primary/secondary/tertiary battery.
// Null value indicates that battery is not configured/initialized
extern Battery* battery;
extern Battery* battery2;
extern Battery* battery3;

void setup_shunt();

void setup_battery(void);
Battery* create_battery(BatteryType type);

// Returns true if the given battery integration can be instantiated a second
// resp. third time to run batteries in parallel. These are the single source of
// truth for double/triple battery support: setup_battery() gates object creation
// on them, and the web UI uses them to decide whether to offer the checkboxes.
// Keep them in sync with the switch statements in setup_battery().
bool battery_supports_double(BatteryType type);
bool battery_supports_triple(BatteryType type);

/* The Volvo and the BYD can't share a CAN bus with an inverter. The T-2CAN has a port for each of the two. The
   T-CAN485 has one bus, so there these batteries work only with the inverter at the other end of the radio link. */
#ifdef HW_LILYGO
static constexpr bool BOARD_HAS_ONE_CAN = true;
#define OWN_CAN_ONE_BUS "true"  // For the settings page
#define OWN_CAN_MESSAGE                                                                                              \
  "This battery cannot share the CAN bus with an inverter. On this board it works only with the radio link: choose " \
  "the inverter board over radio as the inverter."
#else
static constexpr bool BOARD_HAS_ONE_CAN = false;
#define OWN_CAN_ONE_BUS "false"
#define OWN_CAN_MESSAGE "This battery cannot share a CAN port with the inverter. Choose different ports for them."
#endif
bool battery_needs_own_can(BatteryType type);
// same_can: both are set to one CAN interface
bool battery_fits_inverter(BatteryType type, InverterProtocolType inverter_type, bool same_can,
                           bool one_can = BOARD_HAS_ONE_CAN);

// Returns true if the integration writes datalayer.battery.info.total_capacity_Wh
// itself, either from the BMS or from a model specific constant. For those the
// stored "Battery capacity" setting is overwritten by the driver, so the web UI
// hides the row instead of offering an edit that does not stick.
bool battery_detects_capacity(BatteryType type);

// Returns true if the integration uses the "Battery chemistry" setting: either its
// voltage limits switch between LFP and other chemistries, or it cannot know the
// chemistry of the pack behind it (custom BMSes, CHAdeMO/CCS vehicles, the fake
// battery), where the setting is what tells the inverter an LFP pack is LFP. Every
// other integration has a fixed chemistry, so the web UI hides the selector and
// setup_battery() leaves the stored value unused.
bool battery_supports_chemistry_selection(BatteryType type);

bool byd_cell_balance_times_available(uint8_t index);
bool request_byd_cell_balance_times(uint8_t index);
bool set_byd_cell_balance_automation(uint8_t index, bool enabled);
String byd_cell_balance_times_json(uint8_t index);

extern uint16_t user_selected_max_pack_voltage_dV;
extern uint16_t user_selected_min_pack_voltage_dV;
extern uint16_t user_selected_max_cell_voltage_mV;
extern uint16_t user_selected_min_cell_voltage_mV;
extern bool user_selected_use_estimated_SOC;
extern bool user_selected_use_estimated_charge_limits;
extern bool user_selected_LEAF_interlock_mandatory;
extern uint8_t user_selected_LEAF_chg_sta_rq[3];
extern bool user_selected_LEAF_auto_current_offset;
extern bool user_selected_tesla_digital_HVIL;
extern bool user_selected_tesla_balance_when_full;
extern bool user_selected_volvo_inspection_mode;
#ifndef SMALL_FLASH_DEVICE
extern uint8_t user_selected_bmw_i3_soc_havrla;            // 0=disable, 1=auto, 2=enable
extern uint8_t user_selected_bmw_i3_charge_ramp_shift_mV;  // moves the cell voltage charge ramp up (mV)
extern uint16_t user_selected_bmw_i3_end_charge_power_W;   // charge power at the end of the cell voltage ramp
#endif                                                     // SMALL_FLASH_DEVICE
extern uint16_t user_selected_tesla_GTW_country;
extern bool user_selected_tesla_GTW_rightHandDrive;
extern uint16_t user_selected_tesla_GTW_mapRegion;
extern uint16_t user_selected_tesla_GTW_chassisType;
extern uint16_t user_selected_tesla_GTW_packEnergy;
extern uint16_t user_selected_pylon_baudrate;

/* User-selected DALY BMS settings */
extern int user_selected_daly_power_per_percent;
extern int user_selected_daly_power_per_dV;
extern int user_selected_daly_power_per_dV_start;
extern int user_selected_daly_power_per_degree_C;
extern int user_selected_daly_power_at_0_degree_C;

#endif
