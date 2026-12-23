#ifndef MAIN_PAGE_HTML_H
#define MAIN_PAGE_HTML_H

#include <Arduino.h>
#include <string>

class AsyncWebServerRequest;

// The support number at the top of the main page. Empty, so the line is left out until a number is
// entered on the service page, where it can be hidden too. Keep real numbers out of the code: it is public
#define SUPPORT_PHONE_DEFAULT ""
extern std::string support_phone;
extern bool support_phone_shown;

// Reads both from the settings
void load_support_phone();

// Digits, spaces, dashes and brackets, with an optional leading plus. Empty is valid too
bool support_phone_valid(const String& phone);

// The main page, or only the part of it that changes, which the page polls as /live
void send_main_page(AsyncWebServerRequest* request, bool live_only);

// Only the needles and values of the gauges, a line each: id|angle|value. Asked for every second or two
void send_gauges_now(AsyncWebServerRequest* request);

#endif
