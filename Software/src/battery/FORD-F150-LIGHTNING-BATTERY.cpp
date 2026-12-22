#include "FORD-F150-LIGHTNING-BATTERY.h"
#include <cstring>
#include "../datalayer/datalayer.h"

void FordF150LightningBattery::setup(void) {
  FordMachEBattery::setup();
  strncpy(datalayer.system.info.battery_protocol, Name, 63);
  datalayer.system.info.battery_protocol[63] = '\0';
  // Until the number of cells is known: the smaller capacity, and voltage limits that cover every pack
  datalayer.battery.info.total_capacity_Wh = CAPACITY_STANDARD_RANGE_WH;
  datalayer.battery.info.max_design_voltage_dV = 96 * MAX_DESIGN_CELL_MV / 100;
  datalayer.battery.info.min_design_voltage_dV = 90 * MIN_DESIGN_CELL_MV / 100;
}

void FordF150LightningBattery::update_pack_limits() {
  const uint8_t cells = datalayer.battery.info.number_of_cells;

  if (cells != last_cell_count) {
    last_cell_count = cells;
    stable_updates = 0;
    return;
  }
  if (stable_updates < STABLE_UPDATES_REQUIRED) {
    stable_updates++;
    return;
  }

  if (cells == 96) {
    datalayer.battery.info.total_capacity_Wh = CAPACITY_EXTENDED_RANGE_WH;
  } else if (cells == 90 || cells == 91) {
    datalayer.battery.info.total_capacity_Wh = CAPACITY_STANDARD_RANGE_WH;
  } else {
    return;  // Not a known Lightning pack, stay on the limits from setup()
  }
  datalayer.battery.info.max_design_voltage_dV = cells * MAX_DESIGN_CELL_MV / 100;
  datalayer.battery.info.min_design_voltage_dV = cells * MIN_DESIGN_CELL_MV / 100;
}

void FordF150LightningBattery::handle_incoming_can_frame(CAN_frame rx_frame) {
  int16_t temperatures[6];
  memcpy(temperatures, cell_temperature, sizeof(temperatures));

  FordMachEBattery::handle_incoming_can_frame(rx_frame);

  switch (rx_frame.ID) {
    case 0x07B: {
      // 14-bit signed, 0.1 A, positive = discharge. The bits above it are not part of the current.
      int16_t raw = ((rx_frame.data.u8[0] & 0x1F) << 9) | (rx_frame.data.u8[1] << 1) | (rx_frame.data.u8[2] >> 7);
      if (raw & 0x2000) {
        raw -= 0x4000;
      }
      battery_current = raw / 2;  // The Mach-E code expects 0.2 A steps
      break;
    }
    case 0x24C:  // 14-bit SOC in 0.01 %, the top two bits belong to other signals
      battery_soc = ((rx_frame.data.u8[3] & 0x3F) << 8) | rx_frame.data.u8[4];
      break;
    case 0x4A3:  // Also carries the 96th cell. Its temperatures are only used until 0x444 has been seen.
      if (pack_temperatures_received) {
        memcpy(cell_temperature, temperatures, sizeof(temperatures));
      }
      break;
    case 0x444:
      if (rx_frame.data.u8[1] != 0xFF && rx_frame.data.u8[2] != 0xFF) {
        cell_temperature[0] = rx_frame.data.u8[1] - 40;
        for (uint8_t i = 1; i < 6; i++) {
          cell_temperature[i] = rx_frame.data.u8[2] - 40;
        }
        pack_temperatures_received = true;
      }
      break;
    default:
      break;
  }
}
