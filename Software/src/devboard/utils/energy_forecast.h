#ifndef ENERGY_FORECAST_H
#define ENERGY_FORECAST_H

#include <stdint.h>
#include <string>

/* How long the battery can go on feeding the load, worked out from what it has delivered at each
   hour of the day. Shown on the main page only; nothing here takes part in controlling the battery.

   There are two day profiles, working days and weekends, of 24 hourly averages each. Every full hour
   is mixed into its own average by a third, so one odd day does not turn the forecast over and a
   change of habits still comes through within a week or two.

   Only the battery's own power is known here, not the load. An hour in which the battery was charged,
   or was not used at all, says nothing about the load, so it leaves the profile as it was. Such an
   hour is filled in from the other profile, or else from the average of the known hours. */
class EnergyForecast {
 public:
  static constexpr uint16_t UNKNOWN = 0xFFFF;
  static constexpr int HOURS_AHEAD = 72;

  struct Hour {
    uint16_t watt;   // Expected average discharge
    bool estimated;  // Not measured at this hour of this kind of day
  };

  EnergyForecast() { clear(); }
  void clear();

  /* Once a second or so. power_W is negative while discharging, dt_ms the time since the last call.
     Returns true when an hour was completed and the profile changed, so that it can be saved. */
  bool add(uint64_t utc_s, int32_t power_W, uint32_t dt_ms);

  // The hours to come, the running one first. False while nothing at all is known yet
  bool ahead(uint64_t utc_s, Hour (&hours)[HOURS_AHEAD]) const;

  // The profiles as text for the settings, and back. A text that does not fit leaves them empty
  std::string save() const;
  void load(const char* text);

  uint16_t profile(bool weekend, int hour) const { return watt[weekend ? 1 : 0][hour]; }

 private:
  uint16_t watt[2][24];
  uint32_t hour_index;  // Local hours since 1970, 0 = none yet
  uint32_t seen_ms;
  uint32_t charging_ms;
  int64_t discharged_Wms;

  bool finish_hour();
};

// Kyiv time, which the hours of the day and the weekend go by: UTC+2, and +3 in summer by the EU rule.
// The clock itself stays in UTC (see system_clock.h)
uint64_t local_time_s(uint64_t utc_s);

extern EnergyForecast energy_forecast;

// Reads the saved profiles, and then keeps the forecast going. Call the tick as often as you like
void energy_forecast_init();
void energy_forecast_tick();

#endif
