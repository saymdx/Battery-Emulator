#include "JK-LEVELS.h"

struct LevelPoint {
  float V;
  float percent;
};

float JkLevels::charged_percent(bool lfp, float V) {
  // Charging at about 0.05C. Rather too close to each other: what is left shows at the next full charge, while too much
  // taken out would have to be put back.
  static const LevelPoint LFP[] = {{3.35f, 88}, {3.37f, 93}, {3.40f, 96}, {3.45f, 98}, {3.50f, 99}, {3.60f, 100}};
  static const LevelPoint NMC[] = {{3.90f, 74}, {4.00f, 84}, {4.10f, 92.5f}, {4.20f, 100}};
  const LevelPoint* table = lfp ? LFP : NMC;
  const int count = lfp ? sizeof(LFP) / sizeof(LFP[0]) : sizeof(NMC) / sizeof(NMC[0]);
  if (V <= table[0].V) {
    return table[0].percent;
  }
  for (int i = 1; i < count; i++) {
    if (V < table[i].V) {
      return table[i - 1].percent +
             (table[i].percent - table[i - 1].percent) * (V - table[i - 1].V) / (table[i].V - table[i - 1].V);
    }
  }
  return table[count - 1].percent;
}

bool JkLevels::update(const JkConfig& config, const JkInput& in, bool became_full, const uint16_t* cells_mV,
                      const uint8_t* cells) {
  if (!in.complete || in.silent_ms > 5000) {
    return false;
  }
  // LFP may count as full from 3.40 V on, when its cells drift apart
  const float from_V = config.lfp && config.taper_V > 3.40f ? 3.40f : config.taper_V;
  bool ready = false;
  if (in.max_V < from_V - 0.03f) {
    // It didn't get full, but near enough
    ready = !taken_ && highest_V_ >= (config.taper_V + config.full_V) / 2;
    highest_V_ = 0;
    taken_ = false;
    return ready;
  }
  if (taken_) {
    return false;
  }
  const bool steady =
      in.current_A > -0.02f * config.capacity_Ah && in.current_A <= 1.2f * config.taper_C * config.capacity_Ah;
  if (steady && in.max_V >= from_V && in.max_V > highest_V_) {
    highest_V_ = in.max_V;
    int at = 0;
    for (int i = 0; i < GROUPS; i++) {
      float total = 0;
      for (int c = 0; c < cells[i]; c++) {
        total += charged_percent(config.lfp, cells_mV[at++] / 1000.0f);
      }
      level_[i] = cells[i] ? total / cells[i] : 0;
    }
  }
  taken_ = highest_V_ >= config.full_V || (became_full && highest_V_ > 0);
  return taken_;
}

void jk_level_plan(const bool* with_group, const float* level, float capacity_Ah, float* Ah) {
  float lowest = 1000;
  for (int i = 0; i < JkLevels::GROUPS; i++) {
    if (with_group[i] && level[i] < lowest) {
      lowest = level[i];
    }
  }
  for (int i = 0; i < JkLevels::GROUPS; i++) {
    const float difference = level[i] - lowest;
    Ah[i] = with_group[i] && difference >= JK_LEVEL_WORTH ? difference / 100 * capacity_Ah : 0;
  }
}
