#ifndef THEME_H
#define THEME_H

#include <Arduino.h>

/* The colors of the web pages. They are named --k0 to --k20 and every page refers to them by name,
   so a theme is just another set of values, served as /theme.css and linked by every page. Chosen
   with the three circles on the version card of the main page and kept in the settings. */
#define THEME_COUNT 3

// The blue one, also part of /nav.css so that a page keeps its colors if /theme.css gets lost
#define THEME_DEFAULT_COLORS                                                                                 \
  "--k0:#071425;--k1:#12304F;--k2:#11406B;--k3:#0E2540;--k4:#1D5B94;--k5:#2A6DAB;--k6:#2F6391;--k7:#B4CDE4;" \
  "--k8:#0A1C31;--k9:#4DA3F0;--k10:#8FE3E0;--k11:#8CC4F7;--k12:#7F9BB5;--k13:#163458;--k14:#1D4669;"         \
  "--k15:#D6E8FA;--k16:#B3261E;--k17:#C93A31;--k18:#7D1712;--k19:#FF8A80;--k20:#F2B84B"

extern uint8_t selected_theme;

void load_theme();
// Selects and saves it. False when there is no such theme
bool save_theme(const String& value);
const char* theme_css();

#endif
