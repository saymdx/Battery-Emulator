#ifndef CAB500_H
#define CAB500_H

#ifndef SMALL_FLASH_DEVICE  // Left out of the small flash devices

#include "Shunt.h"

/* LEM CAB 500-C current sensor on CAN. It sends its current every 10 ms by itself, in the frame its variant says:
   0x3C1..0x3C5 for a CAB500-1..-5, 0x3C0 for a -9. Leaves the factory at 500 kbit/s, which a diagnostic command
   changes. */

extern uint8_t cab500_variant;  // Last digit of the frame ID, from the settings
extern bool cab500_reversed;
extern uint16_t cab500_kbps;  // What the sensor is set to

class Cab500Shunt : public CanShunt {
 public:
  static constexpr const char* Name = "CAB500";

  Cab500Shunt();
  void setup() override;
  void transmit_can(unsigned long currentMillis) override;
  void sample(unsigned long currentMillis) override;
  void handle_incoming_can_frame(CAN_frame rx_frame) override;

  // Finds the sensor at any speed and sets it to this one. The contactors have to be open. False: not now.
  bool change_speed(uint16_t kbps);
  // One word for the web page
  const char* speed_state() const { return state_word; }

 private:
  enum class Step : uint8_t { Idle, Find, Write, Settle, Reset, Reboot, Verify };
  void go(Step next, uint32_t now);
  void finish(const char* word);
  void send_diagnostic(uint8_t length, uint8_t service, uint8_t high = 0, uint8_t low = 0, uint16_t value = 0);
  void run_speed_change(uint32_t now);
  void set_bus(uint16_t kbps);

  uint32_t heard_ms = 0;   // 0 = never
  uint32_t good_ms = 0;    // With a valid current
  uint32_t window_ms = 0;  // The mean of a second is published
  int64_t sum_mA = 0;
  uint32_t samples = 0;

  Step step = Step::Idle;
  uint32_t step_ms = 0;
  uint32_t frames = 0;
  uint32_t frames_before = 0;
  uint8_t candidate = 0;
  uint16_t wanted_kbps = 0;
  uint8_t reply = 0;
  uint16_t reply_kbps = 0;
  const char* state_word = "";
};

#endif  // SMALL_FLASH_DEVICE
#endif
