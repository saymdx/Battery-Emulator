#ifndef FELICITY_TREX_CAN_H
#define FELICITY_TREX_CAN_H

#include "DEYE-BOS-CAN.h"

class FelicityTRexInverter : public DeyeBOSInverter {
 public:
  FelicityTRexInverter() {
    // Manufacturer string, 8 bytes
    PYLON_42F0 = ext(0x42F0, 'F', 'e', 'l', 'i', 'c', 'i', 't', 'y');
  }
  const char* name() override { return Name; }
  static constexpr const char* Name = "Felicity T-Rex";
};

#endif
