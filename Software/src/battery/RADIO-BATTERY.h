#ifndef RADIO_BATTERY_H
#define RADIO_BATTERY_H

#include "Battery.h"

/* The battery of the board at the inverter: another board, joined by radio, see radio_link.h. That one has the real
   battery and protects it, this one hands on to the inverter what it is told. */
class RadioBattery : public Battery {
 public:
  static constexpr const char* Name = "Battery board over radio";

  void setup() override;
  void update_values() override;
  const char* interface_name() override { return "Radio"; }
  bool contactors_reported_open() override { return open_; }

 private:
  bool open_ = true;
};

#endif
