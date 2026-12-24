#include "JK-BALANCERS.h"
#ifndef SMALL_FLASH_DEVICE
#include <Preferences.h>
#include <stdio.h>
#include <string.h>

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
    JkPlace& p = jk_balancers.places[place];
    p = JkPlace{};
    memcpy(p.address, entry.address, 6);
    p.address_type = entry.address_type;
    p.used = 1;
    jk_balancers.readings[place] = JkReading{};
    strncpy(jk_balancers.readings[place].name, entry.name, sizeof(entry.name) - 1);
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
#endif  // SMALL_FLASH_DEVICE
