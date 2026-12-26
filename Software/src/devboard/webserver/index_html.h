#ifndef INDEX_HTML_H
#define INDEX_HTML_H

#include "theme.h"

// The icon itself is served from /favicon.svg (webserver.cpp) with a long
// cache lifetime, so every page carries only this link tag. Small-flash
// devices omit the icon entirely.
#ifndef SMALL_FLASH_DEVICE
#define INDEX_HTML_FAVICON_LINK "<link rel=\"icon\" href=\"/favicon.svg\">"
#else
#define INDEX_HTML_FAVICON_LINK ""
#endif  // SMALL_FLASH_DEVICE

// Settings page: offers the Ford F-150 Lightning (battery type 63) the same manual power options as the Mach-E
#define INDEX_HTML_LIGHTNING_CSS \
  "<style>form[data-battery='63'] :is(.if-estimated,.if-chgestimated){display:contents}</style>"

// uk.js shows the pages in Ukrainian. It is loaded ahead of the body, so the English is replaced
// before it is painted. Raise UI_VERSION when uk.js or the styles in /nav.css change: browsers keep
// both for a while, and a new address makes them fetch the new ones right after an update.
#define UI_VERSION "10"

#define INDEX_HTML_HEADER                                                                                                                               \
  R"rawliteral(<!doctype html><html lang=uk><head><meta charset="utf-8"><title>Battery Emulator UI Lite mod</title>)rawliteral" INDEX_HTML_FAVICON_LINK \
  "<meta content='width=device-width,initial-scale=1' name=viewport>"                                                                                   \
  "<style>html{font-family:Arial,Helvetica,sans-serif;text-align:center;background:var(--k0,#071425);color:#fff;"                                       \
  "}body{max-width:800px;margin:0 auto}h2{font-size:18px}</style>"                                                                                      \
  "<link rel=stylesheet href='/theme.css'>"                                                                                                             \
  "<script src='/uk.js?v=" UI_VERSION "'></script>" INDEX_HTML_LIGHTNING_CSS "</head><body>"
#define INDEX_HTML_FOOTER R"rawliteral(</body></html>)rawliteral";

// Help buttons (help.js). A page carries only this tag; the loader is cached by the browser and
// the texts are fetched from web_data/help/help.json, so neither costs flash per page. A form
// field gets a button when help.json has an entry for its name, any other element when it has a
// data-h attribute that help.json has an entry for. Put it early in the page: it loads async and
// adds the buttons while the rest of the page streams in.
#define HELP_SCRIPT "<script src=/help.js async></script>"

// The navigation row at the top of every sub page and the look they share: colors, buttons, form
// fields, cards. The rules live once, in INDEX_HTML_NAV_CSS, served as /nav.css (webserver.cpp) and
// cached by the browser, so no page carries its own copy: a page puts INDEX_HTML_NAV_LINK ahead of
// its own style block and starts its body with INDEX_HTML_NAV_START, then the page's own buttons
// (the first is always Back to main page) and INDEX_HTML_NAV_END.
#define INDEX_HTML_NAV_CSS                                                                                     \
  ":root{" THEME_DEFAULT_COLORS                                                                                \
  "}body{background:var(--k0);color:#fff}a{color:#fff}h1{font-size:22px;line-height:28px;margin:12px 0}"       \
  "button,.battery-tab{box-sizing:border-box;min-height:44px;padding:8px 14px;margin:0;background:var(--k4);"  \
  "color:#fff;border:0;border-radius:10px;font:15px/1.2 Arial,Helvetica,sans-serif;cursor:pointer}"            \
  "button:hover,.battery-tab:hover{background:var(--k5)}button:disabled{opacity:.5}"                           \
  "button.red{background:var(--k16)}button.red:hover{background:var(--k17)}"                                   \
  "button.go{background:#1E7F4F}button.go:hover{background:#259460}"                                           \
  "button.dk{background:var(--k3);box-shadow:inset 0 0 0 1px var(--k6)}button.dk:hover{background:var(--k13)}" \
  ".tt{border-collapse:collapse;width:100%;font-size:15px}.tt td,.tt th{padding:8px 4px;"                      \
  "border-bottom:1px solid var(--k6);text-align:left}"                                                         \
  "button.wide{display:block;width:100%;font-weight:700;margin-top:10px}[hidden]{display:none!important}"      \
  "select,input:not([type=checkbox]):not([type=radio]):not([type=file]){box-sizing:border-box;width:100%;"     \
  "min-width:0;min-height:44px;padding:0 10px;background:var(--k8);color:#fff;border:1px solid var(--k6);"     \
  "border-radius:8px;font:16px Arial,Helvetica,sans-serif}::placeholder{color:var(--k12)}"                     \
  "input[type=checkbox]{width:22px;height:22px;margin:0;accent-color:var(--k9)}"                               \
  ".settings-card,.battery-panel{background:var(--k1);border-radius:28px;padding:16px 18px;margin:0 0 10px}"   \
  ".settings-card h3,.battery-panel h3{margin:0 0 12px;font-size:18px;line-height:24px}"                       \
  ".subnav{display:flex;flex-wrap:wrap;gap:8px;margin:0;padding:10px 0}.subnav button{flex:1 1 auto}"
#define INDEX_HTML_NAV_LINK "<link rel=stylesheet href='/nav.css?v=" UI_VERSION "'>"
#define INDEX_HTML_NAV_START "<div class=subnav><button onclick=\"location.href='/'\">Back to main page</button>"
#define INDEX_HTML_NAV_END "</div>"

// Shared chrome for the battery sub pages (More Battery Info, Cellmonitor). Opens the style block
// only - the page appends its own rules and the closing </style>, so both pages carry one styling
// idea instead of two that drift apart.
#define INDEX_HTML_SUBPAGE_STYLE \
  INDEX_HTML_NAV_LINK R"rawliteral(<style>body{padding:0 12px 16px}
.battery-tab{display:inline-flex;align-items:center;margin:0 4px 10px;text-decoration:none}
.battery-tab[aria-current=page]{background:var(--k2);outline:2px solid var(--k9)}
)rawliteral"

#define COMMON_JAVASCRIPT \
  R"rawliteral(
<script>
function askReboot() {
  if (window.confirm('Are you sure you want to reboot the emulator? NOTE: If emulator is handling contactors, they will open during reboot!')) {
    reboot();
  }
}
function reboot() {
  var xhr = new XMLHttpRequest();
  xhr.open('GET', '/reboot', true);
  xhr.send();
  setTimeout(function() {
    window.location = "/";
  }, 3000);
}
</script>
)rawliteral"

extern const char index_html[];
extern const char index_html_header[];
extern const char index_html_footer[];

#endif  // INDEX_HTML_H
