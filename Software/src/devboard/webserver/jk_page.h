#ifndef JK_PAGE_H
#define JK_PAGE_H

#include "../../lib/ESP32Async-ESPAsyncWebServer/src/ESPAsyncWebServer.h"

// The page of the JK balancer battery, and the speed of the CAB500 current sensor
void register_jk_routes(AsyncWebServer& server);

#endif
