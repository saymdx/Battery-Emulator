#ifndef JK_BALANCERS_H
#define JK_BALANCERS_H

#include <stdint.h>
#include <mutex>

/* What is known about the JK balancers, whichever way it came in: over Bluetooth (jk_ble.cpp) or over CAN
   (JK-BALANCER-BATTERY.cpp). Written by the task that talks to them, read by the battery and the web page. */

static constexpr int JK_BALANCERS = 8;  // As many as the Bluetooth chip keeps connected at once
static constexpr int JK_CELLS = 24;     // On one balancer

// Kept in the settings memory
struct JkPlace {
  uint8_t address[6];  // Bluetooth
  uint8_t address_type;
  uint8_t used;
  uint8_t cells;     // How many it has to see. 0: not entered yet, the contactors stay open
  uint8_t compared;  // The group was compared with the others when the battery was full...
  int16_t level;     // ...and was this full, hundredths of a percent
  float ratio;       // What a multimeter showed over what the balancer said, 0: not measured
};

struct JkReading {
  bool connected = false;
  uint32_t heard_ms = 0;  // The last set of voltages, 0 = never
  uint32_t seen = 0;      // Bit n: cell n is connected
  uint16_t mV[JK_CELLS] = {};
  bool has_temperature = false;
  int16_t temperature_dC = 0;
  int16_t balance_mA = 0;
  uint16_t wire_mOhm[JK_CELLS] = {};  // Of the balancing wires, 0 = not measured
  uint32_t wire_warning = 0;          // Bit n: too high for the balancer itself

  bool has_settings = false;
  uint8_t set_cells = 0;
  bool balancing_on = false;
  uint16_t max_mA = 0;
  uint16_t start_mV = 0;
  uint32_t bus_address = 0;

  char name[17] = {};
  char model[17] = {};
  int8_t rssi = 0;
  const char* problem = nullptr;  // Why there is no connection, one word for the web page
  int problem_code = 0;
  uint32_t drops = 0;
  const char* refused = nullptr;  // The setting it did not take, one word for the web page
};

struct JkFound {
  uint8_t address[6];
  uint8_t address_type;
  bool is_jk;
  int8_t rssi;
  char name[17];
};
static constexpr int JK_FOUND = 16;

// What the board wants the balancers to be set to
struct JkWanted {
  uint16_t balance_mA = 0;  // 0: leave it
  uint16_t start_mV = 0;    // 0: leave it
  bool balancing_on = true;
  uint8_t write_address = 0;  // Bit n: give balancer n its number as the bus address. Once, on request.
};

struct JkBalancers {
  std::mutex mutex;  // Around everything below. Never hold it while waiting for anything.
  JkPlace places[JK_BALANCERS] = {};
  JkReading readings[JK_BALANCERS];
  JkWanted wanted;
  JkFound found[JK_FOUND] = {};
  int found_count = 0;
  bool search_wanted = false;
  bool searching = false;
  char address_result[80] = {};  // How giving a bus address went
};
extern JkBalancers jk_balancers;

using JkLock = std::lock_guard<std::mutex>;

void jk_load_places();
void jk_save_places();  // Takes the lock itself

// Takes what the search found into the first free place, or the one the balancer already has the name of.
// False: not found, or no place left.
bool jk_add_balancer(int found_index);
void jk_remove_balancer(int index);

// Puts what the search found into this place, instead of the balancer there if there is one. The number of cells stays,
// the comparison with the multimeter goes. False: not found, or it already has another place.
bool jk_replace_balancer(int index, int found_index);

// Gives the balancer another place. One that is there already goes to the place it left.
bool jk_move_balancer(int from, int to);

// Bit n: the balancing wire of cell n has a bad contact, by the balancer or next to the other wires
uint32_t jk_bad_wires(const JkReading& reading);

// The name of the balancer in this place: JK-01, JK-02...
void jk_place_name(int index, char* out, unsigned size);

#endif
