#ifndef SETTINGS_SAVE_H
#define SETTINGS_SAVE_H

class AsyncWebServer;

/* The form posts of the settings pages:
     /saveSettings  the service page. Its checkboxes are switched off when they are missing from the
                    form, as browsers leave an unticked one out
     /saveWifi      name, password and static address of the home network, on the first page. A route of its own, so
                    that saving them touches no other setting
     /saveSupport   the support number of the main page. In effect at once, without a restart */
void register_save_settings_routes(AsyncWebServer& server);

#endif
