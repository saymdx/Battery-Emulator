#ifndef RADIO_LINK_H
#define RADIO_LINK_H

#include <stddef.h>
#include <stdint.h>
#include <mutex>

/* Two boards joined by radio instead of a CAN cable: one at the battery, one at the inverter.

   The board at the battery runs the whole battery as usual, with all of its protection, and its "inverter" is the
   other board. That one runs the inverter as usual, and its "battery" is the first board. No CAN frames go through the
   air, only what the inverter has to know, twice a second.

   Whoever knows the code of the pair can take part, nobody else: each frame carries a keyed checksum. A recorded frame
   can't be played back later, as each side only takes frames that repeat the number it sent out itself a moment ago,
   and that count upwards.

   This file has no radio in it, espnow.cpp has. */

enum class RadioRole : uint8_t { None, AtBattery, AtInverter };

// What the inverter is to know of the battery, as the board at the battery would tell it itself
struct __attribute__((packed)) RadioBatteryData {
  uint32_t total_Wh;
  uint32_t remaining_Wh;
  uint32_t max_charge_W;
  uint32_t max_discharge_W;
  uint16_t max_design_dV;
  uint16_t min_design_dV;
  uint16_t max_cell_mV;
  uint16_t min_cell_mV;
  uint16_t max_cell_deviation_mV;
  uint16_t voltage_dV;
  int16_t current_dA;
  uint16_t soc_pptt;       // For the inverter
  uint16_t real_soc_pptt;  // To look at
  uint16_t soh_pptt;
  uint16_t cell_max_mV;
  uint16_t cell_min_mV;
  int16_t temperature_max_dC;
  int16_t temperature_min_dC;
  uint16_t fault;  // Number of the event, if there is a fault
  uint8_t cells;
  uint8_t chemistry;
  uint8_t flags;

  static constexpr uint8_t HEARD = 0x01;  // The battery talks to its board
  static constexpr uint8_t FAULT = 0x02;
  static constexpr uint8_t OPEN = 0x04;  // The contactors, as far as known
  static constexpr uint8_t SOH_KNOWN = 0x08;
};

struct __attribute__((packed)) RadioInverterData {
  uint8_t flags;

  static constexpr uint8_t INVERTER_TALKS = 0x01;
  static constexpr uint8_t MAY_CLOSE = 0x02;  // The inverter allows the contactors to close
  static constexpr uint8_t STOP = 0x04;       // The equipment stop is on
};

// SipHash-2-4, a keyed checksum
uint64_t siphash(const uint64_t key[2], const uint8_t* data, size_t length);

class RadioLink {
 public:
  static constexpr size_t MAX_FRAME = 250;
  static constexpr size_t MIN_CODE = 8;
  static constexpr uint32_t SEND_MS = 500;
  static constexpr uint32_t LOST_MS = 10000;  // Older data is no longer good enough for the inverter
  static constexpr uint8_t CELLS_IN_FRAME = 100;

  // Session: a random number, another one after each start
  void begin(RadioRole role, const char* code, uint16_t version, uint32_t session, uint32_t (*random)());

  RadioRole role() const { return role_; }
  bool ready() const { return role_ != RadioRole::None && has_code_; }

  // From the task that runs the battery and the inverter
  void set(const RadioBatteryData& data);
  void set(const RadioInverterData& data);
  // The last data of the other board. False if there was none yet
  bool get(RadioBatteryData& data) const;
  bool get(RadioInverterData& data) const;
  // Frames of the other board that count, not older than LOST_MS
  bool alive(uint64_t now_ms) const;
  bool ever() const;
  uint64_t age_ms(uint64_t now_ms) const;

  // From the radio. Cells go straight to cells_mV, which has room for cells_max.
  void receive(const uint8_t* frame, size_t length, int8_t rssi, uint64_t now_ms);
  void put_cells_to(uint16_t* cells_mV, uint8_t cells_max);
  // The next frame to send, its length or 0. MAX_FRAME bytes
  size_t build(uint8_t* frame);
  size_t build_cells(uint8_t* frame, const uint16_t* cells_mV, uint8_t cells, uint8_t first);

  // For the pages
  bool other_code(uint64_t now_ms) const;     // A board with another code is near
  bool other_version(uint64_t now_ms) const;  // The other board has another firmware
  int8_t rssi() const;

 private:
  void sign(uint8_t* frame, size_t length) const;
  uint64_t signature(const uint8_t* frame, size_t length) const;
  size_t header(uint8_t* frame, uint8_t kind);

  mutable std::mutex mutex_;  // Around everything below
  RadioRole role_ = RadioRole::None;
  bool has_code_ = false;
  uint64_t key_[2] = {0, 0};
  uint32_t (*random_)() = nullptr;
  uint16_t version_ = 0;

  uint32_t session_ = 0;
  uint32_t challenge_ = 0;  // The other board has to repeat it
  uint32_t counter_ = 0;
  uint32_t their_session_ = 0;
  uint32_t their_challenge_ = 0;
  uint32_t their_counter_ = 0;

  RadioBatteryData battery_ = {};
  RadioInverterData inverter_ = {};
  bool filled_ = false;  // Something to send
  bool ever_ = false;
  uint64_t last_ms_ = 0;
  int8_t rssi_ = 0;
  uint16_t* cells_mV_ = nullptr;
  uint8_t cells_max_ = 0;

  bool foreign_ = false;
  uint64_t foreign_ms_ = 0;
  bool different_ = false;
  uint64_t different_ms_ = 0;
};

extern RadioLink radio_link;

/* Finds the channel of the other board. A board in a Wi-Fi network has to stay on the channel of that, the other one
   looks for it: the board at the battery quickly, the one at the inverter slowly, so that they meet also when neither
   is in a network. */
class RadioChannelSearch {
 public:
  static constexpr uint8_t CHANNELS = 13;
  // The channel to change to, or 0. May: nothing else needs the present one
  uint8_t next(RadioRole role, bool may, bool heard, uint8_t channel, uint64_t now_ms);

 private:
  uint64_t since_ms_ = 0;
  bool searching_ = false;
};

// Setting: the same code on both boards, MIN_CODE characters at least
extern char user_selected_radio_code[33];
// The equipment stop of the board at the inverter was on when it was heard last. Saved, for a restart
extern bool radio_remote_stop;

// Before the battery and the inverter are set up: which of the two boards this one is, by the types that are selected
RadioRole selected_radio_role();
void init_radio_link();
// Once a second: raises or clears the event for a lost link
void report_radio_link(uint64_t now_ms);

#endif
