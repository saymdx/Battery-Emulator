#include "ntp.h"

#include <IPAddress.h>
#include <esp_sntp.h>

#include "../utils/logging.h"
#include "../utils/system_clock.h"

std::string ntp_server;

// Few home routers hand out an NTP server, and the forecast on the main page needs the time
static const char NTP_FALLBACK_SERVER[] = "pool.ntp.org";
static bool using_fallback = false;

/* lwIP's SNTP client calls this, in the TCP/IP task, with each time it receives. It replaces
   ESP-IDF's own, a weak function meant to be replaced, so that system_clock alone sets the clock:
   it checks the time, keeps it through restarts and lets NTP win over the inverter. The time is UTC
   and goes in as it is. Arduino's configTime() is left out on purpose, as it sets a timezone:
   timezone and DST are for the UI to handle. */
extern "C" void sntp_sync_time(struct timeval* tv) {
  const bool first = !clock_from_ntp;
  if (clock_set_ntp_us((uint64_t)tv->tv_sec * 1000000 + tv->tv_usec) && first) {
    LOG_SET_NEXT_SEVERITY(5);  // notice
    logging.printf("Clock set from NTP server %s\n", !ntp_server.empty() ? ntp_server.c_str()
                                                     : using_fallback    ? NTP_FALLBACK_SERVER
                                                                         : ntp_dhcp_server().c_str());
  }
}

void ntp_init() {
  if (ntp_server.empty()) {
    esp_sntp_servermode_dhcp(true);
  } else {
    esp_sntp_setservername(0, ntp_server.c_str());  // Keeps the pointer: ntp_server never changes
  }
  sntp_set_sync_interval(3600 * 1000);  // Once an hour, instead of ESP-IDF's 3
}

void ntp_start() {
  if (ntp_server.empty() && !using_fallback && ip_addr_isany(esp_sntp_getserver(0))) {
    // Off, or the next DHCP renewal would clear the server again
    esp_sntp_servermode_dhcp(false);
    esp_sntp_setservername(0, NTP_FALLBACK_SERVER);
    using_fallback = true;
  }
  if (!esp_sntp_enabled()) {
    esp_sntp_init();  // Asks within 5 s, then once an hour. Retries sooner while there is no answer
  }
}

void ntp_stop() {
  esp_sntp_stop();
}

String ntp_dhcp_server() {
  const ip_addr_t* server = esp_sntp_getserver(0);
  return (ntp_server.empty() && !using_fallback && !ip_addr_isany(server)) ? IPAddress(server).toString() : String();
}
