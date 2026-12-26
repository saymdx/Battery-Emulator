#ifndef SCREEN_DATA_H
#define SCREEN_DATA_H

#include "../utils/events.h"
#include "screen.h"

// Everything on the display but the network. About twice a second
void collect_screen_data(ScreenData& data, uint64_t now_ms);

// A fault or a warning in 21 Ukrainian letters, nullptr if it isn't worth the display
const char* screen_event_text(EVENTS_ENUM_TYPE event);

#endif
