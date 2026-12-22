// The part of the forecast that touches the settings and the live values, apart from the arithmetic
// in energy_forecast.cpp so that that one can be tested on its own
#include "../../battery/BATTERIES.h"
#include "../../communication/nvm/comm_nvm.h"
#include "../../datalayer/datalayer.h"
#include "energy_forecast.h"
#include "millis64.h"
#include "system_clock.h"

EnergyForecast energy_forecast;

void energy_forecast_init() {
  BatteryEmulatorSettingsStore settings(true);
  energy_forecast.load(settings.getString("FCPROFILE", "").c_str());
}

void energy_forecast_tick() {
  static uint64_t last_ms = 0;
  const uint64_t now_ms = millis64();
  const uint64_t passed = now_ms - last_ms;
  if (passed < 1000) {
    return;
  }
  last_ms = now_ms;
  // Without the time there is no hour of the day to file it under. The first call, and one after a
  // long stall, have no measured second behind them
  if (!clock_valid || !battery || passed > 10000) {
    return;
  }
  if (energy_forecast.add(clock_utc_s(), datalayer.aggregate.active_power_W, (uint32_t)passed)) {
    // Once an hour at most. NVS spreads the writes over its pages
    BatteryEmulatorSettingsStore settings;
    settings.saveString("FCPROFILE", energy_forecast.save().c_str());
  }
}
