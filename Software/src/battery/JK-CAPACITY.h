#ifndef JK_CAPACITY_H
#define JK_CAPACITY_H

/* Learns the real capacity: counts what goes through the current sensor between two moments when the voltage tells how
   full the battery is. Numbers in, numbers out, as in JK-LOGIC.

   The idea is that of the SoC observer of homusman, https://github.com/homusman/Battery-Emulator (GPL-3.0). */
class JkCapacity {
 public:
  /* Once a second. Moved_Ah: positive = charged. Known_soc: percent, negative when the voltage doesn't tell.
     Trusted: everything that went in or out was measured. True when there is a new capacity(). */
  bool update(float dt_s, float moved_Ah, float known_soc, bool trusted, float nominal_Ah);
  // To count with. 0: nothing learned yet
  float capacity() const { return capacity_; }
  // What the last cycle alone gave
  float measured() const { return measured_; }
  void restore(float capacity_Ah, float measured_Ah);

  // Of what is put in, so much comes out again
  static constexpr float CHARGE_EFFICIENCY = 0.99f;

 private:
  float capacity_ = 0;
  float measured_ = 0;
  float from_soc_ = -1;  // Where counting began, negative = it didn't
  float Ah_ = 0;
  float s_ = 0;
};

#endif
