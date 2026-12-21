#ifndef FELICITY_TREX_CAN_H
#define FELICITY_TREX_CAN_H

#include "../datalayer/datalayer.h"
#include "DEYE-BOS-CAN.h"

/* Felicity T-Rex: the Deye BOS HV protocol (0x42xx frames, unchanged), plus a TEST set of
 * informational Pylon-style 11-bit frames once per second, to find out whether the inverter
 * reads SOH, temperature and the manufacturer name from them:
 *   0x355  SOC % (u16), SOH % (u16)
 *   0x356  voltage 0.01 V (u16), current 0.1 A (s16, + = charging), temperature 0.1 degC (s16)
 *   0x35E  manufacturer "FELICITY"
 * No limit frames (0x351, 0x35C) are added: charge/discharge limits still come only from 0x4220.
 */
class FelicityTRexInverter : public DeyeBOSInverter {
 public:
  FelicityTRexInverter() {
    // Manufacturer string, 8 bytes
    PYLON_42F0 = ext(0x42F0, 'F', 'e', 'l', 'i', 'c', 'i', 't', 'y');
  }
  const char* name() override { return Name; }
  static constexpr const char* Name = "Felicity T-Rex";

  void update_values() override {
    DeyeBOSInverter::update_values();

    const uint16_t soc = datalayer.aggregate.reported_soc / 100;
    const uint16_t soh = datalayer.aggregate.soh_pptt / 100;
    put16(FELICITY_355, 0, soc);
    put16(FELICITY_355, 2, soh);

    uint32_t voltage_cV = (uint32_t)datalayer.aggregate.voltage_dV * 10;
    if (voltage_cV > 65535)
      voltage_cV = 65535;
    const int16_t temp_avg_dC =
        (int16_t)(((int32_t)datalayer.aggregate.temperature_min_dC + datalayer.aggregate.temperature_max_dC) / 2);
    put16(FELICITY_356, 0, (uint16_t)voltage_cV);
    put16(FELICITY_356, 2, (uint16_t)(int16_t)datalayer.aggregate.current_dA);
    put16(FELICITY_356, 4, (uint16_t)temp_avg_dC);
  }

  void transmit_can(unsigned long currentMillis) override {
    DeyeBOSInverter::transmit_can(currentMillis);

    if (currentMillis - previousMillis1s >= 1000) {
      previousMillis1s = currentMillis;
      transmit_can_frame(&FELICITY_355);
      transmit_can_frame(&FELICITY_356);
      transmit_can_frame(&FELICITY_35E);
    }
  }

 private:
  static void put16(CAN_frame& f, int i, uint16_t v) {
    f.data.u8[i] = (uint8_t)(v & 0xFF);
    f.data.u8[i + 1] = (uint8_t)(v >> 8);
  }
  static CAN_frame std11(uint32_t id, uint8_t dlc, uint8_t b0 = 0, uint8_t b1 = 0, uint8_t b2 = 0, uint8_t b3 = 0,
                         uint8_t b4 = 0, uint8_t b5 = 0, uint8_t b6 = 0, uint8_t b7 = 0) {
    return CAN_frame{.FD = false, .ext_ID = false, .DLC = dlc, .ID = id, .data = {b0, b1, b2, b3, b4, b5, b6, b7}};
  }

  CAN_frame FELICITY_355 = std11(0x355, 4);
  CAN_frame FELICITY_356 = std11(0x356, 6);
  CAN_frame FELICITY_35E = std11(0x35E, 8, 'F', 'E', 'L', 'I', 'C', 'I', 'T', 'Y');
  unsigned long previousMillis1s = 0;
};

#endif
