#include "RADIO-INVERTER.h"
#include <string.h>
#include "../battery/BATTERIES.h"
#include "../communication/contactorcontrol/comm_contactorcontrol.h"
#include "../communication/nvm/comm_nvm.h"
#include "../datalayer/datalayer.h"
#include "../devboard/espnow/radio_link.h"
#include "../devboard/safety/auto_restart.h"
#include "../devboard/safety/safety.h"
#include "../devboard/utils/events.h"
#include "../devboard/utils/logging.h"
#include "../devboard/utils/millis64.h"
#include "INVERTERS.h"

bool RadioInverter::setup() {
  if (radio_remote_stop) {
    // Still pressed over there, for all this board knows
    setBatteryPause(true, false, EquipmentStop::STOP, false);
  }
  return true;
}

void RadioInverter::follow_stop(bool heard, bool stop) {
  const bool stopped = datalayer.system.info.equipment_stop_far;
  if (heard && stop != stopped) {
    logging.printf("Radio: equipment stop on the board at the inverter %s\n", stop ? "pressed" : "released");
    setBatteryPause(stop, false, stop ? EquipmentStop::STOP : EquipmentStop::RESUME, false);
  }
  // Without the link it can be released on this board
  if (datalayer.system.info.equipment_stop_far != radio_remote_stop) {
    store_settings_radio_stop(datalayer.system.info.equipment_stop_far);
  }
}

// The most recent one that opens the contactors
static uint16_t active_fault() {
  uint16_t fault = EVENT_NOF_EVENTS;
  uint64_t latest = 0;
  for (int i = 0; i < EVENT_NOF_EVENTS; i++) {
    const EVENTS_ENUM_TYPE event = (EVENTS_ENUM_TYPE)i;
    const EVENTS_STRUCT_TYPE* entry = get_event_pointer(event);
    if ((entry->state == EVENT_STATE_ACTIVE || entry->state == EVENT_STATE_ACTIVE_LATCHED) &&
        get_event_level(event) == EVENT_LEVEL_ERROR && entry->timestamp >= latest) {
      latest = entry->timestamp;
      fault = i;
    }
  }
  return fault;
}

void RadioInverter::update_values() {
  const auto& all = datalayer.aggregate;
  const auto& info = datalayer.battery.info;
  RadioBatteryData data = {};
  data.total_Wh = all.reported_total_capacity_Wh;
  data.remaining_Wh = all.reported_remaining_capacity_Wh;
  data.max_charge_W = all.max_charge_power_W;
  data.max_discharge_W = all.max_discharge_power_W;
  data.max_design_dV = all.max_design_voltage_dV;
  data.min_design_dV = all.min_design_voltage_dV;
  data.max_cell_mV = info.max_cell_voltage_mV;
  data.min_cell_mV = info.min_cell_voltage_mV;
  data.max_cell_deviation_mV = info.max_cell_voltage_deviation_mV;
  data.voltage_dV = datalayer.battery.status.voltage_dV ? all.voltage_dV : 0;
  data.current_dA = all.current_dA;
  data.soc_pptt = all.reported_soc;
  data.real_soc_pptt = all.real_soc;
  data.soh_pptt = all.soh_pptt;
  data.cell_max_mV = all.cell_max_voltage_mV;
  data.cell_min_mV = all.cell_min_voltage_mV;
  data.temperature_max_dC = all.temperature_max_dC;
  data.temperature_min_dC = all.temperature_min_dC;
  data.cells = info.number_of_cells;
  data.chemistry = (uint8_t)info.chemistry;
  data.fault = EVENT_NOF_EVENTS;
  if (battery_detected && datalayer.battery.status.CAN_battery_still_alive > 0) {
    data.flags |= RadioBatteryData::HEARD;
  }
  if (datalayer.system.status.system_status == FAULT) {
    data.flags |= RadioBatteryData::FAULT;
    data.fault = active_fault();
  }
  if (contactors_look_open()) {
    data.flags |= RadioBatteryData::OPEN;
  }
  if (all.soh_available) {
    data.flags |= RadioBatteryData::SOH_KNOWN;
  }
  radio_link.set(data);

  const uint64_t now = millis64();
  report_radio_link(now);
  RadioInverterData theirs;
  const bool ever = radio_link.get(theirs);
  // Without the link the last word counts: the contactors don't open under load because the other board has no power
  may_close_ = ever ? (theirs.flags & RadioInverterData::MAY_CLOSE) != 0 : now >= WAIT_MS;
  follow_stop(ever && radio_link.alive(now), theirs.flags & RadioInverterData::STOP);
}
