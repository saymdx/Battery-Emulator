#include "theme.h"
#include "../../communication/nvm/comm_nvm.h"

uint8_t selected_theme = 0;

static const char* const THEMES[THEME_COUNT] = {
    // Blue
    ":root:root{" THEME_DEFAULT_COLORS "}",
    // Graphite and turquoise
    ":root:root{--k0:#273946;--k1:#364C5D;--k2:#3B5B6D;--k3:#2E4352;--k4:#3B7D90;--k5:#428A9D;--k6:#5C7C8C;--k7:#"
    "C9D7DD;--k8:#233445;--k9:#84CAD7;--k10:#F5CD85;--k11:#A2DBE5;--k12:#9DAFB8;--k13:#3A5162;--k14:#486275;--k15:#"
    "E5EFF1;--k16:#BD4037;--k17:#CE4D42;--k18:#83342F;--k19:#F9BEB5;--k20:#F2B559}",
    // Sage
    ":root:root{--k0:#303C32;--k1:#3F5041;--k2:#47604A;--k3:#37463A;--k4:#547F52;--k5:#5D895A;--k6:#688269;--k7:#"
    "D1DCCF;--k8:#2B372D;--k9:#A0D393;--k10:#F5D088;--k11:#B7E0AE;--k12:#A5B4A4;--k13:#445847;--k14:#536B4D;--k15:#"
    "E9F1E5;--k16:#BD4734;--k17:#CE533F;--k18:#82392C;--k19:#F9C2B3;--k20:#F2BC5C}",
};

void load_theme() {
  BatteryEmulatorSettingsStore settings(true);
  const uint32_t theme = settings.getUInt("THEME", 0);
  selected_theme = theme < THEME_COUNT ? theme : 0;
}

bool save_theme(const String& value) {
  if (value.length() != 1 || value[0] < '0' || value[0] >= '0' + THEME_COUNT) {
    return false;
  }
  selected_theme = value[0] - '0';
  BatteryEmulatorSettingsStore settings;
  settings.saveUInt("THEME", selected_theme);
  return true;
}

const char* theme_css() {
  return THEMES[selected_theme];
}
