#ifndef RADIO_INVERTER_H
#define RADIO_INVERTER_H

#include <stdint.h>
#include "InverterProtocol.h"

/* The inverter of the board at the battery: another board, joined by radio, see radio_link.h. That one talks to the
   real inverter. This one goes on protecting its battery whether the other one is heard or not. */
class RadioInverter : public InverterProtocol {
 public:
  static constexpr const char* Name = "Inverter board over radio";
  // So long the contactors wait for the other board after a start. It may have its 12 V from an inverter that needs
  // the battery to start, so not for ever
  static constexpr uint32_t WAIT_MS = 30000;

  const char* name() override { return Name; }
  bool setup() override;
  const char* interface_name() override { return "Radio"; }
  InverterInterfaceType interface_type() override { return InverterInterfaceType::Radio; }
  void update_values() override;
  bool controls_contactor() override { return true; }
  bool allows_contactor_closing() override { return may_close_; }

 private:
  void follow_stop(bool heard, bool stop);

  bool may_close_ = false;
};

#endif
