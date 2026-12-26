#include "RADIO-BATTERY.h"
#include <string.h>
#include "../datalayer/datalayer.h"
#include "../devboard/espnow/radio_link.h"
#include "../devboard/safety/auto_restart.h"
#include "../devboard/utils/events.h"
#include "../devboard/utils/millis64.h"
#include "../inverter/INVERTERS.h"

void RadioBattery::setup() {
  strncpy(datalayer.system.info.battery_protocol, Name, 63);
  datalayer.system.info.battery_protocol[63] = '\0';
  // The other board has scaled the SOC already
  datalayer.battery_settings.soc_scaling_active = false;
  radio_link.put_cells_to(datalayer.battery.status.cell_voltages_mV, MAX_AMOUNT_CELLS);
}

void RadioBattery::update_values() {
  RadioInverterData mine = {};
  if (inverter_talks()) {
    mine.flags |= RadioInverterData::INVERTER_TALKS;
  }
  if (!inverter || !inverter->controls_contactor() || inverter->allows_contactor_closing()) {
    mine.flags |= RadioInverterData::MAY_CLOSE;
  }
  if (datalayer.system.info.equipment_stop_active) {
    mine.flags |= RadioInverterData::STOP;
  }
  radio_link.set(mine);

  const uint64_t now = millis64();
  const bool alive = radio_link.alive(now);
  report_radio_link(now);

  auto& info = datalayer.battery.info;
  auto& status = datalayer.battery.status;
  RadioBatteryData data;
  if (!radio_link.get(data)) {
    status.max_charge_power_W = 0;
    status.max_discharge_power_W = 0;
    return;
  }

  info.total_capacity_Wh = data.total_Wh;
  info.max_design_voltage_dV = data.max_design_dV;
  info.min_design_voltage_dV = data.min_design_dV;
  info.max_cell_voltage_mV = data.max_cell_mV;
  info.min_cell_voltage_mV = data.min_cell_mV;
  info.max_cell_voltage_deviation_mV = data.max_cell_deviation_mV;
  info.number_of_cells = data.cells > MAX_AMOUNT_CELLS ? MAX_AMOUNT_CELLS : data.cells;
  info.chemistry = (battery_chemistry_enum)data.chemistry;

  const bool heard = data.flags & RadioBatteryData::HEARD;
  const bool fault = data.flags & RadioBatteryData::FAULT;
  open_ = data.flags & RadioBatteryData::OPEN;
  status.remaining_capacity_Wh = data.remaining_Wh;
  status.real_soc = data.soc_pptt;
  status.soh_pptt = data.soh_pptt;
  status.soh_available = data.flags & RadioBatteryData::SOH_KNOWN;
  status.voltage_dV = data.voltage_dV;
  status.cell_max_voltage_mV = data.cell_max_mV;
  status.cell_min_voltage_mV = data.cell_min_mV;
  status.temperature_max_dC = data.temperature_max_dC;
  status.temperature_min_dC = data.temperature_min_dC;

  // What was said last about these is of no use without the link
  const bool usable = alive && heard && !fault;
  status.current_dA = alive ? data.current_dA : 0;
  status.max_charge_power_W = usable ? data.max_charge_W : 0;
  status.max_discharge_power_W = usable ? data.max_discharge_W : 0;
  status.real_bms_status = !alive || !heard ? BMS_DISCONNECTED : fault ? BMS_FAULT : BMS_ACTIVE;
  datalayer.system.status.battery_allows_contactor_closing = usable;
  if (alive && heard) {
    status.CAN_battery_still_alive = CAN_STILL_ALIVE;
  }

  // Without the link the last word counts, as with the contactors
  set_or_clear_event(EVENT_RADIO_BATTERY_FAULT, fault, data.fault);
}
