#include "JK-CAPACITY.h"
#include <math.h>

static constexpr float LEAST_CHANGE = 60;      // Percent, of the state of charge. Less says too little
static constexpr float LONGEST_S = 72 * 3600;  // By then a small error of the sensor has become a large one
static constexpr float LEAST = 0.5f;           // Of the nominal capacity. Beyond is a mistake, not a worn battery
static constexpr float MOST = 1.2f;
static constexpr float LARGEST_STEP = 0.1f;  // Of the nominal capacity, by one cycle

void JkCapacity::restore(float capacity_Ah, float measured_Ah) {
  capacity_ = capacity_Ah;
  measured_ = measured_Ah;
  from_soc_ = -1;
}

bool JkCapacity::update(float dt, float moved_Ah, float known_soc, bool trusted, float nominal_Ah) {
  if (!trusted) {
    from_soc_ = -1;
    return false;
  }
  if (from_soc_ >= 0) {
    Ah_ += moved_Ah * (moved_Ah > 0 ? CHARGE_EFFICIENCY : 1);
    s_ += dt;
    if (s_ > LONGEST_S) {
      from_soc_ = -1;
    }
  }
  if (known_soc < 0) {
    return false;
  }
  const float change = known_soc - from_soc_;
  bool learned = false;
  if (from_soc_ >= 0 && fabsf(change) >= LEAST_CHANGE) {
    const float Ah = Ah_ * 100 / change;
    if (Ah >= LEAST * nominal_Ah && Ah <= MOST * nominal_Ah) {
      const float now = capacity_ > 0 ? capacity_ : nominal_Ah;
      const float most = LARGEST_STEP * nominal_Ah;
      capacity_ = now + fmaxf(-most, fminf(most, (Ah - now) / 2));
      measured_ = Ah;
      learned = true;
    }
  }
  from_soc_ = known_soc;
  Ah_ = 0;
  s_ = 0;
  return learned;
}
