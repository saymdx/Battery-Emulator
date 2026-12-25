#include "DISCHARGE-STOP.h"
#include "../datalayer/datalayer.h"
#include "../devboard/utils/events.h"

bool user_selected_inverter_discharge_stop = false;

static constexpr uint8_t FORBIDDEN_S = 3;  // Not for a single odd second
static constexpr uint8_t ALLOWED_S = 60;
static constexpr int16_t IGNORED_DA = 10;  // What an inverter may take for itself
// The safety layer opens the contactors after a minute of being ignored: the highest voltage is reached before that
static constexpr uint8_t IGNORED_S = 10;
static constexpr uint16_t STEP_DV = 5;
static constexpr uint16_t MOST_ABOVE_PACK_DV = 20;
static constexpr uint16_t BELOW_CHARGE_DV = 20;
static constexpr uint16_t EMPTY_PPTT = 1000;  // Stopped below this it is for being empty...
static constexpr uint16_t REFILL_PPTT = 200;  // ...and has to be charged by so much first

uint16_t DischargeStop::cutoff_dV(uint16_t usual_dV, uint16_t charge_dV) {
  const auto& pack = datalayer.aggregate;
  // Until the first battery has sent its voltage there is only a placeholder
  if (!user_selected_inverter_discharge_stop || datalayer.battery.status.voltage_dV == 0) {
    return usual_dV;
  }
  const bool allowed = pack.max_discharge_current_dA > 0 && datalayer.system.status.system_status != FAULT;

  if (!active_) {
    forbidden_s_ = allowed ? 0 : forbidden_s_ + 1;
    if (forbidden_s_ < FORBIDDEN_S) {
      return usual_dV;
    }
    active_ = true;
    stop_dV_ = pack.voltage_dV;
    soc_pptt_ = pack.reported_soc;
    allowed_s_ = ignored_s_ = 0;
    set_event(EVENT_DISCHARGE_STOPPED, (int16_t)(stop_dV_ / 10));
  }

  allowed_s_ = !allowed ? 0 : (allowed_s_ < ALLOWED_S ? allowed_s_ + 1 : ALLOWED_S);
  if (allowed_s_ >= ALLOWED_S && (soc_pptt_ > EMPTY_PPTT || pack.reported_soc >= soc_pptt_ + REFILL_PPTT)) {
    active_ = false;
    forbidden_s_ = 0;
    clear_event(EVENT_DISCHARGE_STOPPED);
    return usual_dV;
  }

  ignored_s_ = pack.current_dA < -IGNORED_DA ? ignored_s_ + 1 : 0;
  if (ignored_s_ >= IGNORED_S) {
    stop_dV_ += STEP_DV;
    ignored_s_ = 0;
  }
  if (stop_dV_ > pack.voltage_dV + MOST_ABOVE_PACK_DV) {
    stop_dV_ = pack.voltage_dV + MOST_ABOVE_PACK_DV;
  }
  if (stop_dV_ + BELOW_CHARGE_DV > charge_dV) {
    stop_dV_ = charge_dV > BELOW_CHARGE_DV ? charge_dV - BELOW_CHARGE_DV : 0;
  }
  return stop_dV_ > usual_dV ? stop_dV_ : usual_dV;
}
