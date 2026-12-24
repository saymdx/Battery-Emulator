#include "CAB500.h"
#ifndef SMALL_FLASH_DEVICE

#include "../battery/BATTERIES.h"
#include "../communication/nvm/comm_nvm.h"
#include "../datalayer/datalayer.h"
#include "../devboard/utils/events.h"
#include "../devboard/utils/logging.h"

static constexpr uint32_t DIAGNOSTIC_REQUEST = 0x68D;
static constexpr uint32_t DIAGNOSTIC_ANSWER = 0x68E;
static constexpr int32_t MAX_PLAUSIBLE_MA = 1100000;  // It measures to 1000 A
static constexpr uint32_t SILENT_MS = 2000;
static constexpr uint16_t SPEEDS[] = {500, 250, 125};  // The factory's first

uint8_t cab500_variant = 0;
bool cab500_reversed = false;
uint16_t cab500_kbps = 500;

static CAN_Speed can_speed(uint16_t kbps) {
  return kbps == 125 ? CAN_Speed::CAN_SPEED_125KBPS
                     : (kbps == 250 ? CAN_Speed::CAN_SPEED_250KBPS : CAN_Speed::CAN_SPEED_500KBPS);
}

Cab500Shunt::Cab500Shunt() : CanShunt(can_speed(cab500_kbps)) {}

void Cab500Shunt::setup() {
  snprintf(datalayer.system.info.shunt_protocol, sizeof(datalayer.system.info.shunt_protocol), "CAB500-%d",
           cab500_variant == 0 ? 9 : cab500_variant);
  // The inverter is given this current instead of what the batteries report
  datalayer.shunt.replaces_battery_current = true;
}

void Cab500Shunt::handle_incoming_can_frame(CAN_frame frame) {
  if (frame.ext_ID) {
    return;
  }
  const uint8_t* d = frame.data.u8;
  if (frame.ID == DIAGNOSTIC_ANSWER && frame.DLC >= 2) {
    reply = d[1];
    if (d[1] == 0x62 && frame.DLC >= 6 && d[2] == 0xF0 && d[3] == 0x12) {
      reply_kbps = (uint16_t)(d[4] << 8 | d[5]);
    }
    return;
  }
  if (frame.ID != 0x3C0u + cab500_variant || frame.DLC < 5) {
    return;
  }
  const uint32_t now = millis();
  heard_ms = now ? now : 1;
  frames++;
  const uint32_t raw = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
  if ((d[4] & 0x01) || raw == 0xFFFFFFFF) {
    return;  // It reports a fault of its own
  }
  int32_t mA = (int32_t)(raw - 0x80000000u);
  if (mA > MAX_PLAUSIBLE_MA || mA < -MAX_PLAUSIBLE_MA) {
    return;
  }
  mA = cab500_reversed ? -mA : mA;
  good_ms = heard_ms;
  datalayer.shunt.measured_amperage_mA = mA;
  sum_mA += mA;
  samples++;
}

void Cab500Shunt::transmit_can(unsigned long currentMillis) {
  if (step != Step::Idle) {
    run_speed_change((uint32_t)currentMillis);
  }
}

void Cab500Shunt::sample(unsigned long currentMillis) {
  const uint32_t now = (uint32_t)currentMillis;
  if (now - window_ms < INTERVAL_1_S) {
    return;
  }
  window_ms = now;
  const bool available = good_ms != 0 && (int32_t)(now - good_ms) < (int32_t)SILENT_MS;
  datalayer.shunt.available = available;
  if (samples > 0) {
    datalayer.shunt.measured_avg1S_amperage_mA = (int32_t)(sum_mA / samples);
    datalayer.shunt.measured_amperage_mA = datalayer.shunt.measured_avg1S_amperage_mA;
    sum_mA = 0;
    samples = 0;
  }
  if (available) {
    clear_event(EVENT_CURRENT_SENSOR_MISSING);
  } else if (step == Step::Idle && now > INTERVAL_10_S) {
    set_event(EVENT_CURRENT_SENSOR_MISSING, 0);
  }
}

// ── Changing its speed ──
// WriteDataByIdentifier 0xF012 with the speed, a pause for it to store that, ECUReset, and reading 0xF012 back

bool Cab500Shunt::change_speed(uint16_t kbps) {
  if (step != Step::Idle || (kbps != 125 && kbps != 250 && kbps != 500)) {
    return false;
  }
  const uint8_t contactors = datalayer.system.status.contactors_engaged;
  if (contactors == 1 || contactors == 3) {
    return false;
  }
  wanted_kbps = kbps;
  candidate = 0;
  state_word = "busy";
  set_bus(SPEEDS[0]);
  go(Step::Find, millis());
  return true;
}

void Cab500Shunt::set_bus(uint16_t kbps) {
  change_can_speed(can_interface, can_speed(kbps));
}

void Cab500Shunt::go(Step next, uint32_t now) {
  step = next;
  step_ms = now;
  frames_before = frames;
}

void Cab500Shunt::finish(const char* word) {
  // Alone on its bus it stays at its new speed, with others the bus goes back to theirs
  const CAN_Speed usual = configured_can_speed(can_interface);
  change_can_speed(can_interface, usual);
  state_word = word;
  step = Step::Idle;
}

void Cab500Shunt::send_diagnostic(uint8_t length, uint8_t service, uint8_t high, uint8_t low, uint16_t value) {
  CAN_frame frame = {.FD = false,
                     .ext_ID = false,
                     .DLC = 8,
                     .ID = DIAGNOSTIC_REQUEST,
                     .data = {length, service, high, low, (uint8_t)(value >> 8), (uint8_t)value, 0, 0}};
  frame.DLC = length + 1;
  reply = 0;
  reply_kbps = 0;
  transmit_can_frame(&frame);
}

void Cab500Shunt::run_speed_change(uint32_t now) {
  const uint32_t waited = now - step_ms;
  switch (step) {
    case Step::Find:
      if (frames != frames_before) {
        send_diagnostic(5, 0x2E, 0xF0, 0x12, wanted_kbps);
        go(Step::Write, now);
      } else if (waited > 1000) {
        if (++candidate >= 3) {
          finish("notfound");
        } else {
          set_bus(SPEEDS[candidate]);
          go(Step::Find, now);
        }
      }
      break;
    case Step::Write:
      if (reply == 0x6E) {
        go(Step::Settle, now);
      } else if (reply == 0x7F || waited > 1000) {
        finish("refused");
      }
      break;
    case Step::Settle:
      if (waited > 1500) {
        send_diagnostic(2, 0x11, 0x01);
        go(Step::Reset, now);
      }
      break;
    case Step::Reset:
      if (reply == 0x51 || waited > 300) {
        set_bus(wanted_kbps);
        go(Step::Reboot, now);
      }
      break;
    case Step::Reboot:
      if (waited > 1500) {
        send_diagnostic(3, 0x22, 0xF0, 0x12);
        go(Step::Verify, now);
      }
      break;
    case Step::Verify:
      if (reply_kbps == wanted_kbps || waited > 1000) {
        const bool done = reply_kbps == wanted_kbps || frames != frames_before;
        if (done) {
          cab500_kbps = wanted_kbps;
          BatteryEmulatorSettingsStore settings;
          settings.saveUInt("CABKBPS", wanted_kbps);
          sensor_speed_changed(can_speed(wanted_kbps));
        }
        finish(done ? "done" : "unverified");
      }
      break;
    default:
      break;
  }
}

#endif  // SMALL_FLASH_DEVICE
