#ifndef DISCHARGE_STOP_H
#define DISCHARGE_STOP_H

#include <stdint.h>

/* Some inverters, Deye among them, go on discharging at an allowed current of 0 A but do stop at the discharge cut-off
   voltage. So while discharging is forbidden, the pack voltage of that moment is sent as the cut-off voltage. Under
   load it is a little below the voltage at rest: the inverter goes to standby instead of taking the battery for empty.
   Off unless the user switches it on.

   The method is that of nizmot, https://github.com/nizmot/Battery-Emulator (GPL-3.0), there for Deye over BYD CAN. */
class DischargeStop {
 public:
  // Once a second. Usual_dV: the cut-off voltage otherwise, charge_dV: the voltage to charge to.
  uint16_t cutoff_dV(uint16_t usual_dV, uint16_t charge_dV);
  // Discharging is being stopped: 0 A has to go with the voltage
  bool active() const { return active_; }

 private:
  bool active_ = false;
  uint16_t stop_dV_ = 0;
  uint16_t soc_pptt_ = 0;  // When it was stopped
  uint8_t forbidden_s_ = 0;
  uint8_t allowed_s_ = 0;
  uint8_t ignored_s_ = 0;
};

extern bool user_selected_inverter_discharge_stop;

#endif
