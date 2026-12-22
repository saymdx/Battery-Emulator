#ifndef FORD_F150_LIGHTNING_BATTERY_H
#define FORD_F150_LIGHTNING_BATTERY_H

#include "FORD-MACH-E-BATTERY.h"

/* Ford F-150 Lightning. Same BECM protocol as the Mach-E (contactor closing, cell voltages, PIDs, DTCs), with
 * the Lightning's own capacities and voltage limits.
 *
 * Extended range: 96S5P SK On NCM9, ~143 kWh gross / 131 kWh usable, 408 Ah
 * Standard range: 91S4P (some early packs 90S4P), ~107.6 kWh gross / 98 kWh usable, 326 Ah
 *
 * Current (0x07B), SOC (0x24C) and min/max temperature (0x444) follow the signal layout that was correlated
 * against OBD PIDs on a 2022 Extended Range truck: https://github.com/commaai/opendbc/pull/4108
 */
class FordF150LightningBattery : public FordMachEBattery {
 public:
  void setup(void) override;
  void handle_incoming_can_frame(CAN_frame rx_frame) override;
  static constexpr const char* Name = "Ford F-150 Lightning battery";

 protected:
  void update_pack_limits() override;

 private:
  // Gross capacities, since the SOC used is the absolute one and not the one shown to the driver
  static const int CAPACITY_EXTENDED_RANGE_WH = 143000;
  static const int CAPACITY_STANDARD_RANGE_WH = 107600;
  // Pack limits per cell in series
  static const int MAX_DESIGN_CELL_MV = 4200;
  static const int MIN_DESIGN_CELL_MV = 3000;

  // The cells arrive over several frames, so a count seen halfway through must not be taken for a smaller pack
  static const uint8_t STABLE_UPDATES_REQUIRED = 5;
  uint8_t last_cell_count = 0;
  uint8_t stable_updates = 0;
  bool pack_temperatures_received = false;
};

#endif
