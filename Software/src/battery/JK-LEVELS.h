#ifndef JK_LEVELS_H
#define JK_LEVELS_H

#include "JK-LOGIC.h"

/* How far apart the groups of cells are. A JK balancer evens out its own cells, nothing evens out the groups: they are
   compared whenever the battery gets nearly full, the only point where the voltage of LFP tells, and the user is told
   which one to discharge or charge a little, and for how long. Numbers in, numbers out, as in JK-LOGIC. */

class JkLevels {
 public:
  static constexpr int GROUPS = 8;

  // Once a second, with the cells of all the groups one after another. True when a new comparison is ready.
  bool update(const JkConfig& config, const JkInput& in, const uint16_t* cells_mV, const uint8_t* cells);
  // How full each group was then, in percent
  const float* levels() const { return level_; }

  // How full a cell is while it is charged with a small current. Good only near the top.
  static float charged_percent(bool lfp, float cell_V);

 private:
  float level_[GROUPS] = {};
  float highest_V_ = 0;
  bool taken_ = false;
};

// Below this difference it isn't worth the trouble, percent
static constexpr float JK_LEVEL_WORTH = 2;

/* What to take out of each group with a discharger, or put in with a charger, Ah. 0: leave it. With_group: which ones
   there are, level: how full, percent. */
void jk_level_plan(const bool* with_group, const float* level, bool charger, float capacity_Ah, float* Ah);

#endif
