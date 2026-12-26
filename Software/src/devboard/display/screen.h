#ifndef SCREEN_H
#define SCREEN_H

#include <stddef.h>
#include <stdint.h>

/* What the 128x64 display shows, in Ukrainian. Numbers in, pixels out, so the host tests can look at every page
   without a display. display.cpp collects the numbers and sends the pixels. */

class ScreenCanvas {
 public:
  static constexpr int WIDTH = 128;
  static constexpr int HEIGHT = 64;
  uint8_t pages[HEIGHT / 8][WIDTH];  // As the display wants it: 8 rows to a byte, the lowest bit on top

  ScreenCanvas() { clear(); }
  void clear();
  void set(int x, int y, bool on = true);
  bool get(int x, int y) const { return pages[y / 8][x] >> (y % 8) & 1; }
  void fill(int x0, int y0, int x1, int y1, bool on = true);
};

struct ScreenBattery {
  uint16_t cell_min_mV = 0;
  uint16_t cell_max_mV = 0;
  int16_t temperature_min_dC = 0;
  int16_t temperature_max_dC = 0;
  uint32_t remaining_Wh = 0;
  uint16_t soh_pptt = 0;
};

struct ScreenData {
  // The installation
  uint8_t soc = 0;      // Percent
  int32_t power_W = 0;  // Positive = charging
  int16_t current_dA = 0;
  uint16_t voltage_dV = 0;
  uint32_t remaining_Wh = 0;
  int32_t minutes = -1;  // Until full, or empty. Negative: not known
  bool waiting_for_charge = false;
  enum class Inverter : uint8_t { None, Talks, Silent } inverter = Inverter::None;
  const char* warning = nullptr;  // 21 characters

  uint8_t batteries = 1;
  ScreenBattery battery[3];

  uint16_t max_charge_dA = 0;
  uint16_t max_discharge_dA = 0;
  uint16_t supply_mV = 0;  // The 12 V, 0: not known
  uint32_t uptime_s = 0;
  char address[16] = "";  // Empty without a network
  uint8_t signal = 0;     // 0 to 4

  // Why it isn't running. Takes the place of the main page
  const char* waits_for = nullptr;   // 18 characters
  const char* waits_note = nullptr;  // 21
  uint32_t waits_s = 0;

  // Closing again by itself. Takes the place of the main page
  bool restart = false;
  bool restart_empty = false;
  const char* restart_reason = nullptr;  // 21
  const char* restart_state = nullptr;   // 18, or the time
  uint16_t restart_left_s = 0;
  uint8_t restart_attempt = 0;  // 0: not counted

  // Takes the whole display
  const char* fault = nullptr;  // 21
  char fault_value[8] = "";     // Digits only
  const char* fault_unit = "";
  bool contactors_open = false;
  uint32_t fault_s = 0;
};

static constexpr int SCREEN_PAGE_S = 5;

// The page for this moment, in the order they take turns
void draw_screen(ScreenCanvas& canvas, const ScreenData& data, uint32_t seconds);

// How bright: against burning in it is dimmed 10 minutes after the start, except for a fault
bool screen_dimmed(const ScreenData& data);

// The length of a text in letters
size_t screen_letters(const char* text);

#endif
