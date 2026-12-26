#include "screen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "screen_fonts.h"

static constexpr uint32_t DIM_AFTER_S = 600;
static constexpr int16_t RESTING_DA = 5;

void ScreenCanvas::clear() {
  memset(pages, 0, sizeof(pages));
}

void ScreenCanvas::set(int x, int y, bool on) {
  if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) {
    return;
  }
  const uint8_t bit = 1 << (y % 8);
  pages[y / 8][x] = on ? pages[y / 8][x] | bit : pages[y / 8][x] & ~bit;
}

void ScreenCanvas::fill(int x0, int y0, int x1, int y1, bool on) {
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      set(x, y, on);
    }
  }
}

// The next letter of a UTF-8 text. Two bytes are enough for Ukrainian
static uint16_t next_letter(const char*& text) {
  const uint8_t first = (uint8_t)*text++;
  if (first < 0x80) {
    return first;
  }
  const uint8_t second = (uint8_t)*text;
  if ((first & 0xE0) != 0xC0 || (second & 0xC0) != 0x80) {
    return '?';
  }
  text++;
  return (first & 0x1F) << 6 | (second & 0x3F);
}

size_t screen_letters(const char* text) {
  size_t letters = 0;
  while (*text) {
    next_letter(text);
    letters++;
  }
  return letters;
}

static const ScreenGlyph* find_glyph(const ScreenFont& font, uint16_t code) {
  int low = 0;
  int high = font.count - 1;
  while (low <= high) {
    const int middle = (low + high) / 2;
    if (font.glyphs[middle].code == code) {
      return &font.glyphs[middle];
    }
    if (font.glyphs[middle].code < code) {
      low = middle + 1;
    } else {
      high = middle - 1;
    }
  }
  return code == '?' ? nullptr : find_glyph(font, '?');
}

static int text_width(const ScreenFont& font, const char* text) {
  int width = 0;
  while (*text) {
    const ScreenGlyph* glyph = find_glyph(font, next_letter(text));
    width += glyph ? glyph->advance : 0;
  }
  return width;
}

enum class Align : uint8_t { Left, Right, Middle };

// On the baseline y. Returns where it ends
static int write(ScreenCanvas& canvas, const ScreenFont& font, int x, int y, const char* text,
                 Align align = Align::Left, bool on = true) {
  if (align != Align::Left) {
    const int width = text_width(font, text);
    x -= align == Align::Right ? width : width / 2;
  }
  while (*text) {
    const ScreenGlyph* glyph = find_glyph(font, next_letter(text));
    if (!glyph) {
      continue;
    }
    const uint8_t* rows = font.rows + glyph->offset;
    for (int row = 0; row < glyph->height; row++) {
      uint16_t bits = *rows++ << 8;
      if (glyph->width > 8) {
        bits |= *rows++;
      }
      for (int column = 0; column < glyph->width; column++) {
        if (bits << column & 0x8000) {
          canvas.set(x + glyph->x + column, y - glyph->y - glyph->height + row, on);
        }
      }
    }
    x += glyph->advance;
  }
  return x;
}

static void write_soc(ScreenCanvas& canvas, uint8_t soc) {
  char text[8];
  snprintf(text, sizeof(text), "%u", soc > 100 ? 100 : soc);
  const int x = write(canvas, font_large, 0, 24, text);
  write(canvas, font_medium, x + 1, 24, "%");
}

static void write_power(ScreenCanvas& canvas, int32_t power_W) {
  char text[12];
  if (abs(power_W) < 50) {
    snprintf(text, sizeof(text), "0");
  } else if (abs(power_W) < 99950) {
    snprintf(text, sizeof(text), "%+.1f", power_W / 1000.0f);
  } else {
    snprintf(text, sizeof(text), "%+d", (int)(power_W / 1000));
  }
  write(canvas, font_text, 128, 21, "кВт", Align::Right);
  write(canvas, font_bold, 107, 21, text, Align::Right);
}

static void write_voltage(ScreenCanvas& canvas, int x, int y, uint16_t voltage_dV, Align align) {
  char text[16];
  snprintf(text, sizeof(text), "%.1f В", voltage_dV / 10.0f);
  write(canvas, font_text, x, y, text, align);
}

static void draw_main(ScreenCanvas& canvas, const ScreenData& data) {
  const bool charging = data.current_dA >= RESTING_DA;
  const bool discharging = data.current_dA <= -RESTING_DA;
  char text[48];

  write_soc(canvas, data.soc);
  write(canvas, font_text, 128, 8, charging ? "ЗАРЯД" : (discharging ? "РОЗРЯД" : "СПОКІЙ"), Align::Right);
  write_power(canvas, data.power_W);

  canvas.fill(0, 26, 127, 32);
  canvas.fill(1, 27, 126, 31, false);
  if (data.soc > 0) {
    canvas.fill(2, 28, 1 + (124 * (data.soc > 100 ? 100 : data.soc) + 50) / 100, 30);
  }

  write_voltage(canvas, 0, 42, data.voltage_dV, Align::Left);
  snprintf(text, sizeof(text), "%.1f А", abs(data.current_dA) / 10.0f);
  write(canvas, font_text, 128, 42, text, Align::Right);

  const int hours = data.minutes / 60;
  if (data.waiting_for_charge && !charging) {
    snprintf(text, sizeof(text), "Чекаю зарядки");
  } else if (data.minutes < 0 || (!charging && !discharging)) {
    snprintf(text, sizeof(text), "Залишок %.1f кВт·г", data.remaining_Wh / 1000.0f);
  } else if (hours >= 100) {
    snprintf(text, sizeof(text), "%s понад 99 год", charging ? "Повна за" : "Вистачить");
  } else if (hours >= 10) {
    snprintf(text, sizeof(text), "%s %d год", charging ? "Повна за" : "Вистачить на", hours);
  } else if (hours > 0) {
    snprintf(text, sizeof(text), "%s %d г %d хв", charging ? "Повна за" : "Вистачить", hours, (int)data.minutes % 60);
  } else {
    snprintf(text, sizeof(text), "%s %d хв", charging ? "Повна за" : "Вистачить на", (int)data.minutes);
  }
  write(canvas, font_text, 0, 52, text);

  if (data.warning) {
    canvas.fill(0, 54, 127, 63);
    write(canvas, font_text, 64, 62, data.warning, Align::Middle, false);
  } else {
    static const char* const INVERTER[] = {"Без інвертора", "Інвертор: на зв'язку", "Інвертор: мовчить"};
    write(canvas, font_text, 0, 62, INVERTER[(int)data.inverter]);
  }
}

static void draw_title(ScreenCanvas& canvas, const char* title, int page, int pages) {
  canvas.fill(0, 0, 127, 10);
  write(canvas, font_text, 3, 8, title, Align::Left, false);
  for (int i = 0; i < pages; i++) {
    const int x = 128 - (pages - i) * 8;
    canvas.fill(x, 3, x + 4, 7, false);
    if (i != page) {
      canvas.fill(x + 1, 4, x + 3, 6);
    }
  }
}

static void draw_row(ScreenCanvas& canvas, int row, const char* name, const char* value) {
  write(canvas, font_text, 0, 21 + row * 10, name);
  write(canvas, font_text, 128, 21 + row * 10, value, Align::Right);
}

static void draw_battery(ScreenCanvas& canvas, const ScreenData& data, int number, int page, int pages) {
  const ScreenBattery& battery = data.battery[number];
  char text[32];
  if (data.batteries > 1) {
    snprintf(text, sizeof(text), "БАТАРЕЯ %d", number + 1);
  } else {
    snprintf(text, sizeof(text), "БАТАРЕЯ");
  }
  draw_title(canvas, text, page, pages);
  snprintf(text, sizeof(text), "%.2f-%.2f В", battery.cell_min_mV / 1000.0f, battery.cell_max_mV / 1000.0f);
  draw_row(canvas, 0, "Комірки", text);
  snprintf(text, sizeof(text), "%d мВ", battery.cell_max_mV - battery.cell_min_mV);
  draw_row(canvas, 1, "Різниця", text);
  const int coldest = (battery.temperature_min_dC + (battery.temperature_min_dC < 0 ? -5 : 5)) / 10;
  const int hottest = (battery.temperature_max_dC + (battery.temperature_max_dC < 0 ? -5 : 5)) / 10;
  // A dash between two numbers would read as a minus with one of them below zero
  snprintf(text, sizeof(text), coldest < 0 || hottest < 0 ? "%d / %d °C" : "%d-%d °C", coldest, hottest);
  draw_row(canvas, 2, "Темп.", text);
  snprintf(text, sizeof(text), "%.1f кВт·г", battery.remaining_Wh / 1000.0f);
  draw_row(canvas, 3, "Залишок", text);
  snprintf(text, sizeof(text), "%d %%", battery.soh_pptt / 100);
  draw_row(canvas, 4, "Стан", text);
}

static void print_long_time(char* text, size_t size, uint32_t seconds) {
  const unsigned minutes = seconds / 60;
  if (minutes < 60) {
    snprintf(text, size, "%u хв", minutes);
  } else if (minutes < 24 * 60) {
    snprintf(text, size, "%u г %u хв", minutes / 60, minutes % 60);
  } else {
    snprintf(text, size, "%u д %u г", minutes / 60 / 24, minutes / 60 % 24);
  }
}

static void draw_system(ScreenCanvas& canvas, const ScreenData& data, int page, int pages) {
  char text[32];
  draw_title(canvas, "СИСТЕМА", page, pages);
  snprintf(text, sizeof(text), "%.1f А", data.max_charge_dA / 10.0f);
  draw_row(canvas, 0, "Макс. заряд", text);
  snprintf(text, sizeof(text), "%.1f А", data.max_discharge_dA / 10.0f);
  draw_row(canvas, 1, "Макс. розряд", text);
  int row = 2;
  if (data.supply_mV > 0) {
    snprintf(text, sizeof(text), "%.1f В", data.supply_mV / 1000.0f);
    draw_row(canvas, row++, "12 В", text);
  }
  print_long_time(text, sizeof(text), data.uptime_s);
  draw_row(canvas, row, "Працює", text);
  write(canvas, font_text, 0, 61, data.address[0] ? data.address : "Немає Wi-Fi");
  for (int bar = 0; data.address[0] && bar < 4; bar++) {
    const int x = 116 + bar * 3;
    canvas.fill(x, bar < data.signal ? 59 - bar * 2 : 60, bar < data.signal ? x + 1 : x, 60);
  }
}

static void print_clock(char* text, size_t size, uint32_t seconds) {
  if (seconds < 6000) {
    snprintf(text, size, "%02u:%02u", (unsigned)seconds / 60, (unsigned)seconds % 60);
  } else {
    print_long_time(text, size, seconds);
  }
}

static void draw_waiting(ScreenCanvas& canvas, const ScreenData& data) {
  char text[32];
  write_soc(canvas, data.soc);
  write_voltage(canvas, 128, 8, data.voltage_dV, Align::Right);
  write_power(canvas, data.power_W);
  canvas.fill(0, 26, 127, 26);
  write(canvas, font_bold, 64, 39, data.waits_for, Align::Middle);
  write(canvas, font_text, 64, 50, data.waits_note ? data.waits_note : "", Align::Middle);
  print_clock(text, sizeof(text), data.waits_s);
  write(canvas, font_text, 64, 61, text, Align::Middle);
}

static void draw_restart(ScreenCanvas& canvas, const ScreenData& data) {
  char text[48];
  canvas.fill(0, 0, 127, 14);
  write(canvas, font_bold, 64, 12, data.restart_empty ? "ЧЕКАЮ ЗАРЯДКИ" : "ПОВТОРНИЙ ЗАПУСК", Align::Middle, false);
  write(canvas, font_text, 64, 26, data.restart_reason ? data.restart_reason : "", Align::Middle);
  if (data.restart_state) {
    write(canvas, font_bold, 64, 43, data.restart_state, Align::Middle);
  } else {
    snprintf(text, sizeof(text), "через %02u:%02u", data.restart_left_s / 60, data.restart_left_s % 60);
    write(canvas, font_bold, 64, 43, text, Align::Middle);
  }
  if (data.restart_attempt > 0) {
    snprintf(text, sizeof(text), "Спроба %u з 5", data.restart_attempt);
  } else {
    snprintf(text, sizeof(text), "Заряд %u %%", data.soc);
  }
  write(canvas, font_text, 64, 58, text, Align::Middle);
}

static void draw_fault(ScreenCanvas& canvas, const ScreenData& data, uint32_t seconds) {
  char text[48];
  char age[24];
  canvas.fill(0, 0, 127, 14);
  write(canvas, font_bold, 64, 12, "! АВАРІЯ !", Align::Middle, false);
  write(canvas, font_text, 64, 25, data.fault, Align::Middle);
  if (data.fault_value[0]) {
    const int width = text_width(font_medium, data.fault_value) + 4 + text_width(font_bold, data.fault_unit);
    const int x = write(canvas, font_medium, 64 - width / 2, 42, data.fault_value);
    write(canvas, font_bold, x + 4, 42, data.fault_unit);
  } else {
    write(canvas, font_text, 64, 39, "Деталі на сторінці", Align::Middle);
  }
  write(canvas, font_text, 64, 53, data.contactors_open ? "Контактори розімкнені" : "Розмикаю контактори",
        Align::Middle);
  print_long_time(age, sizeof(age), data.fault_s);
  snprintf(text, sizeof(text), "%s тому", age);
  // The address in turn, as that is where to look next
  const bool address = data.address[0] && seconds / SCREEN_PAGE_S % 2;
  write(canvas, font_small, 64, 62, address ? data.address : text, Align::Middle);
}

void draw_screen(ScreenCanvas& canvas, const ScreenData& data, uint32_t seconds) {
  canvas.clear();
  if (data.fault) {
    draw_fault(canvas, data, seconds);
    return;
  }
  const int pages = 2 + data.batteries;
  const int page = seconds / SCREEN_PAGE_S % pages;
  if (page == pages - 1) {
    draw_system(canvas, data, page, pages);
  } else if (page > 0) {
    draw_battery(canvas, data, page - 1, page, pages);
  } else if (data.restart) {
    draw_restart(canvas, data);
  } else if (data.waits_for) {
    draw_waiting(canvas, data);
  } else {
    draw_main(canvas, data);
  }
}

bool screen_dimmed(const ScreenData& data) {
  return !data.fault && data.uptime_s >= DIM_AFTER_S;
}
