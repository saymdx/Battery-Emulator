#include "JK-BALANCERS.h"
#ifndef SMALL_FLASH_DEVICE
#include <Preferences.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

JkBalancers jk_balancers;

static const char* const PLACES_KEY = "JKPLACES";  // Together with the other settings, so a factory reset clears it

void jk_load_places() {
  JkPlace saved[JK_BALANCERS] = {};
  Preferences prefs;
  prefs.begin("batterySettings", true);
  const bool ok = prefs.isKey(PLACES_KEY) && prefs.getBytes(PLACES_KEY, saved, sizeof(saved)) == sizeof(saved);
  prefs.end();
  if (ok) {
    JkLock lock(jk_balancers.mutex);
    memcpy(jk_balancers.places, saved, sizeof(saved));
  }
}

void jk_save_places() {
  JkPlace saved[JK_BALANCERS];
  {
    JkLock lock(jk_balancers.mutex);
    memcpy(saved, jk_balancers.places, sizeof(saved));
  }
  Preferences prefs;
  prefs.begin("batterySettings", false);
  prefs.putBytes(PLACES_KEY, saved, sizeof(saved));
  prefs.end();
}

void jk_place_name(int index, char* out, unsigned size) {
  snprintf(out, size, "JK-%02d", index + 1);
}

static void put_into(int place, const JkFound& entry) {  // With the lock held
  JkPlace& p = jk_balancers.places[place];
  const JkPlace old = p;  // The cells stay the same, and so does how full they are
  p = JkPlace{};
  memcpy(p.address, entry.address, 6);
  p.address_type = entry.address_type;
  p.used = 1;
  p.cells = old.cells;
  p.compared = old.compared;
  p.level = old.level;
  jk_balancers.readings[place] = JkReading{};
  strncpy(jk_balancers.readings[place].name, entry.name, sizeof(entry.name) - 1);
}

bool jk_add_balancer(int found_index) {
  {
    JkLock lock(jk_balancers.mutex);
    if (found_index < 0 || found_index >= jk_balancers.found_count) {
      return false;
    }
    const JkFound& entry = jk_balancers.found[found_index];
    int place = -1;
    for (int i = JK_BALANCERS - 1; i >= 0; i--) {
      if (!jk_balancers.places[i].used) {
        place = i;
      } else if (memcmp(jk_balancers.places[i].address, entry.address, 6) == 0) {
        return true;  // Already there
      }
    }
    if (place < 0) {
      return false;
    }
    for (int i = 0; i < JK_BALANCERS; i++) {
      char name[8];
      jk_place_name(i, name, sizeof(name));
      if (!jk_balancers.places[i].used && strcmp(entry.name, name) == 0) {
        place = i;
      }
    }
    put_into(place, entry);
  }
  jk_save_places();
  return true;
}

void jk_remove_balancer(int index) {
  if (index < 0 || index >= JK_BALANCERS) {
    return;
  }
  {
    JkLock lock(jk_balancers.mutex);
    jk_balancers.places[index] = JkPlace{};
    jk_balancers.readings[index] = JkReading{};
  }
  jk_save_places();
}

bool jk_replace_balancer(int index, int found_index) {
  if (index < 0 || index >= JK_BALANCERS) {
    return false;
  }
  {
    JkLock lock(jk_balancers.mutex);
    if (found_index < 0 || found_index >= jk_balancers.found_count) {
      return false;
    }
    const JkFound& entry = jk_balancers.found[found_index];
    for (const JkPlace& p : jk_balancers.places) {
      if (p.used && memcmp(p.address, entry.address, 6) == 0) {
        return false;
      }
    }
    put_into(index, entry);
  }
  jk_save_places();
  return true;
}

bool jk_move_balancer(int from, int to) {
  if (from < 0 || from >= JK_BALANCERS || to < 0 || to >= JK_BALANCERS) {
    return false;
  }
  {
    JkLock lock(jk_balancers.mutex);
    const JkPlace moved = jk_balancers.places[from];
    if (!moved.used) {
      return false;
    }
    jk_balancers.places[from] = jk_balancers.places[to];
    jk_balancers.places[to] = moved;
    jk_balancers.readings[from] = JkReading{};
    jk_balancers.readings[to] = JkReading{};
  }
  jk_save_places();
  return true;
}
#endif  // SMALL_FLASH_DEVICE

uint32_t jk_bad_wires(const JkReading& r) {
  // What is normal depends on the model, so the wires are compared with each other
  static constexpr int ENOUGH = 4;
  static constexpr uint16_t HIGHER_MOHM = 100;
  uint16_t sorted[JK_CELLS];
  int count = 0;
  for (int c = 0; c < JK_CELLS; c++) {
    if ((r.seen >> c & 1) && r.wire_mOhm[c] > 0) {
      sorted[count++] = r.wire_mOhm[c];
    }
  }
  uint32_t bad = r.wire_warning & r.seen;
  if (count < ENOUGH) {
    return bad;
  }
  std::sort(sorted, sorted + count);
  const uint32_t usual = sorted[(count - 1) / 2];
  for (int c = 0; c < JK_CELLS; c++) {
    const uint32_t mOhm = r.wire_mOhm[c];
    if ((r.seen >> c & 1) && mOhm > usual * 2 && mOhm > usual + HIGHER_MOHM) {
      bad |= 1UL << c;
    }
  }
  return bad;
}
