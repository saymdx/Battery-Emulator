#include "energy_forecast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// An hour counts when at least half of it was seen, so a restart does not cost the whole hour
static constexpr uint32_t MIN_SEEN_MS = 30 * 60 * 1000;
// More charging than this and the sun, or the grid, carried the load
static constexpr uint32_t MAX_CHARGING_MS = 5 * 60 * 1000;
// Below this the battery just stands by. Above it the reading is no load a house has
static constexpr int32_t MIN_LOAD_W = 20;
static constexpr int32_t MAX_LOAD_W = 60000;
// The running hour stands in for the profile on the very first day, once this much of it was seen
static constexpr uint32_t MIN_FIRST_MS = 10 * 60 * 1000;

static uint32_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = y / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (uint32_t)(era * 146097 + (int)doe - 719468);
}

// 01:00 UTC on the last Sunday of a month with 31 days. Day 0, 1970-01-01, was a Thursday
static uint64_t last_sunday_utc(int year, unsigned month) {
  const uint32_t day = days_from_civil(year, month, 31);
  return (uint64_t)(day - (day + 4) % 7) * 86400 + 3600;
}

uint64_t local_time_s(uint64_t utc_s) {
  int year = 1970 + (int)(utc_s / 31556952);  // Average year; off by one at most around New Year
  if (utc_s < (uint64_t)days_from_civil(year, 1, 1) * 86400) {
    year--;
  }
  const bool summer = utc_s >= last_sunday_utc(year, 3) && utc_s < last_sunday_utc(year, 10);
  return utc_s + (summer ? 3 : 2) * 3600;
}

static bool is_weekend(uint32_t local_hour) {
  const uint32_t weekday = (local_hour / 24 + 4) % 7;  // 0 = Sunday
  return weekday == 0 || weekday == 6;
}

void EnergyForecast::clear() {
  for (auto& day : watt) {
    for (uint16_t& w : day) {
      w = UNKNOWN;
    }
  }
  hour_index = 0;
  seen_ms = 0;
  charging_ms = 0;
  discharged_Wms = 0;
}

bool EnergyForecast::finish_hour() {
  if (hour_index == 0 || seen_ms < MIN_SEEN_MS || charging_ms > MAX_CHARGING_MS) {
    return false;
  }
  const int32_t average = (int32_t)(discharged_Wms / seen_ms);
  if (average < MIN_LOAD_W) {
    return false;
  }
  uint16_t& w = watt[is_weekend(hour_index) ? 1 : 0][hour_index % 24];
  w = w == UNKNOWN ? (uint16_t)average : (uint16_t)(w + (average - (int32_t)w) / 3);
  return true;
}

bool EnergyForecast::add(uint64_t utc_s, int32_t power_W, uint32_t dt_ms) {
  const uint32_t hour = (uint32_t)(local_time_s(utc_s) / 3600);
  bool changed = false;
  if (hour != hour_index) {
    changed = finish_hour();
    hour_index = hour;
    seen_ms = 0;
    charging_ms = 0;
    discharged_Wms = 0;
  }
  if (power_W > MAX_LOAD_W || power_W < -MAX_LOAD_W) {
    return changed;
  }
  seen_ms += dt_ms;
  if (power_W >= MIN_LOAD_W) {
    charging_ms += dt_ms;
  } else if (power_W < 0) {
    discharged_Wms += (int64_t)-power_W * dt_ms;
  }
  return changed;
}

bool EnergyForecast::ahead(uint64_t utc_s, Hour (&hours)[HOURS_AHEAD]) const {
  uint32_t sum = 0;
  uint32_t count = 0;
  for (const auto& day : watt) {
    for (const uint16_t w : day) {
      if (w != UNKNOWN) {
        sum += w;
        count++;
      }
    }
  }
  int32_t average = count ? (int32_t)(sum / count) : 0;
  if (count == 0 && seen_ms >= MIN_FIRST_MS && charging_ms <= MAX_CHARGING_MS) {
    average = (int32_t)(discharged_Wms / seen_ms);
  }
  if (average < MIN_LOAD_W) {
    return false;
  }
  const uint32_t now = (uint32_t)(local_time_s(utc_s) / 3600);
  for (int i = 0; i < HOURS_AHEAD; i++) {
    const int kind = is_weekend(now + i) ? 1 : 0;
    const int h = (now + i) % 24;
    uint16_t w = watt[kind][h];
    hours[i].estimated = w == UNKNOWN;
    if (w == UNKNOWN) {
      w = watt[1 - kind][h];
    }
    hours[i].watt = w == UNKNOWN ? (uint16_t)average : w;
  }
  return true;
}

std::string EnergyForecast::save() const {
  std::string text;
  text.reserve(2 * 24 * 4);
  char four[8];
  for (const auto& day : watt) {
    for (const uint16_t w : day) {
      snprintf(four, sizeof(four), "%04X", (unsigned)w);
      text += four;
    }
  }
  return text;
}

void EnergyForecast::load(const char* text) {
  clear();
  if (strlen(text) != 2 * 24 * 4 || strspn(text, "0123456789ABCDEF") != 2 * 24 * 4) {
    return;
  }
  for (auto& day : watt) {
    for (uint16_t& w : day) {
      char four[5] = {text[0], text[1], text[2], text[3], 0};
      w = (uint16_t)strtoul(four, nullptr, 16);
      if (w < MIN_LOAD_W || w > MAX_LOAD_W) {
        w = UNKNOWN;
      }
      text += 4;
    }
  }
}
