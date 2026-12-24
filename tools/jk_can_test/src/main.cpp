// Looks for JK (Jikong) balancers on the CAN-B connector of a LilyGo T-2CAN and shows what they answer.
// It only sends the read request (one byte 0xFF to the balancer's address), it changes no settings.

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <driver/twai.h>
#include <stdarg.h>
#include "page.h"

static const char* AP_NAME = "JK-CAN-Test";
static const char* AP_PASSWORD = "jkreader";

static const gpio_num_t CAN_TX = GPIO_NUM_7;
static const gpio_num_t CAN_RX = GPIO_NUM_6;
static const int MAX_ADDRESS = 15;
static const int MAX_CELLS = 24;
static const uint32_t ANSWER_MS = 150;   // How long to listen after a request
static const uint32_t FOUND_MS = 10000;  // Stay at a speed while a balancer was heard this recently

struct Speed {
  int kbps;
  twai_timing_config_t timing;
};
static const Speed SPEEDS[] = {{250, TWAI_TIMING_CONFIG_250KBITS()},
                               {500, TWAI_TIMING_CONFIG_500KBITS()},
                               {125, TWAI_TIMING_CONFIG_125KBITS()},
                               {1000, TWAI_TIMING_CONFIG_1MBITS()}};
static const int SPEED_COUNT = sizeof(SPEEDS) / sizeof(SPEEDS[0]);

struct Balancer {
  uint32_t heard_ms;  // 0: never
  uint32_t answers;
  uint32_t missed;
  int kbps;
  bool has_general, has_status, has_settings;
  float volts;
  int temperature;
  int cells_seen;
  int cells_set;
  int delta_mV;
  int balance_mA;
  int max_mA;
  bool balancing_on;
  uint16_t cell_mV[MAX_CELLS];
};

struct Result {
  uint32_t sent;
  uint32_t acked;   // Somebody on the bus confirmed the frame
  uint32_t frames;  // Received
};

static Balancer balancers[MAX_ADDRESS + 1];
static Result results[SPEED_COUNT];
static int speed_now = 0;
static uint32_t rounds = 0;
static uint32_t heard_any_ms = 0;
static bool driver_ok = false;
static WebServer server(80);

// The last frames, for the file
static const int LOG_LINES = 400;
struct LogLine {
  uint32_t ms;
  uint32_t id;
  uint16_t kbps;
  char kind;  // R received, A sent and confirmed, N sent and not confirmed
  uint8_t len;
  uint8_t data[8];
};
static LogLine log_lines[LOG_LINES];
static uint32_t log_count = 0;

static void add_log(char kind, const twai_message_t& m) {
  LogLine& l = log_lines[log_count++ % LOG_LINES];
  l.ms = millis();
  l.id = m.identifier;
  l.kbps = SPEEDS[speed_now].kbps;
  l.kind = kind;
  l.len = m.data_length_code > 8 ? 8 : m.data_length_code;
  memcpy(l.data, m.data, 8);
}

static void stop_can() {
  twai_stop();
  twai_driver_uninstall();
}

static bool start_can(int speed) {
  twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX, CAN_RX, TWAI_MODE_NORMAL);
  general.rx_queue_len = 64;
  general.alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_BUS_OFF;
  const twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  speed_now = speed;
  if (twai_driver_install(&general, &SPEEDS[speed].timing, &filter) != ESP_OK) {
    return false;
  }
  if (twai_start() != ESP_OK) {
    twai_driver_uninstall();
    return false;
  }
  return true;
}

static int be16(const uint8_t* d) {
  return (d[0] << 8) | d[1];
}

static void handle_frame(const twai_message_t& m) {
  add_log('R', m);
  results[speed_now].frames++;
  if (m.extd || m.rtr || m.identifier < 1 || m.identifier > MAX_ADDRESS || m.data_length_code < 8) {
    return;
  }
  const uint8_t* d = m.data;
  if (d[0] < 1 || d[0] > 4) {
    return;
  }
  Balancer& b = balancers[m.identifier];
  b.heard_ms = heard_any_ms = millis();
  b.kbps = SPEEDS[speed_now].kbps;
  switch (d[0]) {
    case 1:
      b.has_general = true;
      b.temperature = (int16_t)be16(d + 1);
      b.volts = be16(d + 3) * 0.01f;
      b.cells_seen = d[7];
      break;
    case 2:
      b.has_status = true;
      b.delta_mV = be16(d + 4);
      b.balance_mA = be16(d + 6);
      break;
    case 3:
      b.has_settings = true;
      b.max_mA = be16(d + 3);
      b.balancing_on = d[5] == 1;
      b.cells_set = d[6];
      break;
    case 4:
      for (int i = 0; i < 3; i++) {
        if (d[1] + i < MAX_CELLS) {
          b.cell_mV[d[1] + i] = be16(d + 2 + i * 2);
        }
      }
      break;
  }
}

static void receive_for(uint32_t ms) {
  const uint32_t start = millis();
  do {
    twai_message_t m;
    while (twai_receive(&m, 0) == ESP_OK) {
      handle_frame(m);
    }
    server.handleClient();
    delay(1);
  } while (millis() - start < ms);
}

static void ask(int address) {
  twai_message_t m = {};
  m.identifier = address;
  m.data_length_code = 1;
  m.data[0] = 0xFF;
  m.ss = 1;  // Once: without anybody to confirm it, it would be repeated forever

  uint32_t alerts = 0;
  twai_read_alerts(&alerts, 0);  // Forget the old ones
  const uint32_t heard_before = balancers[address].heard_ms;
  const uint32_t asked = millis();
  if (twai_transmit(&m, pdMS_TO_TICKS(20)) == ESP_OK) {
    alerts = 0;
    twai_read_alerts(&alerts, pdMS_TO_TICKS(20));
    const bool acked = alerts & TWAI_ALERT_TX_SUCCESS;
    results[speed_now].sent++;
    results[speed_now].acked += acked;
    add_log(acked ? 'A' : 'N', m);
  }
  receive_for(ANSWER_MS);
  Balancer& b = balancers[address];
  if (b.heard_ms != heard_before && b.heard_ms >= asked) {
    b.answers++;
  } else if (b.heard_ms) {
    b.missed++;
  }

  twai_status_info_t status;
  if (twai_get_status_info(&status) != ESP_OK || status.state != TWAI_STATE_RUNNING) {
    stop_can();
    driver_ok = start_can(speed_now);
  }
}

static void addf(String& out, const char* format, ...) {
  char text[200];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  out += text;
}

static void send_state() {
  String out;
  out.reserve(4096);
  addf(out, "{\"kbps\":%d,\"rounds\":%lu,\"ok\":%s,\"speeds\":[", SPEEDS[speed_now].kbps, (unsigned long)rounds,
       driver_ok ? "true" : "false");
  for (int i = 0; i < SPEED_COUNT; i++) {
    addf(out, "%s{\"kbps\":%d,\"sent\":%lu,\"acked\":%lu,\"frames\":%lu}", i ? "," : "", SPEEDS[i].kbps,
         (unsigned long)results[i].sent, (unsigned long)results[i].acked, (unsigned long)results[i].frames);
  }
  out += "],\"found\":[";
  bool first = true;
  for (int a = 1; a <= MAX_ADDRESS; a++) {
    const Balancer& b = balancers[a];
    if (!b.heard_ms) {
      continue;
    }
    addf(out, "%s{\"address\":%d,\"kbps\":%d,\"age\":%lu,\"answers\":%lu,\"missed\":%lu", first ? "" : ",", a, b.kbps,
         (unsigned long)(millis() - b.heard_ms), (unsigned long)b.answers, (unsigned long)b.missed);
    first = false;
    if (b.has_general) {
      addf(out, ",\"volts\":%.2f,\"temperature\":%d,\"seen\":%d", b.volts, b.temperature, b.cells_seen);
    }
    if (b.has_status) {
      addf(out, ",\"delta\":%d,\"balance\":%d", b.delta_mV, b.balance_mA);
    }
    if (b.has_settings) {
      addf(out, ",\"max\":%d,\"on\":%s,\"set\":%d", b.max_mA, b.balancing_on ? "true" : "false", b.cells_set);
    }
    out += ",\"cells\":[";
    for (int i = 0; i < MAX_CELLS; i++) {
      addf(out, "%s%u", i ? "," : "", b.cell_mV[i]);
    }
    out += "]}";
  }
  out += "]}";
  server.send(200, "application/json", out);
}

static void send_log() {
  String out;
  out.reserve(LOG_LINES * 48);
  out += "JK CAN Test 1\n";
  for (int i = 0; i < SPEED_COUNT; i++) {
    addf(out, "%d kbps: sent %lu, confirmed %lu, received %lu\n", SPEEDS[i].kbps, (unsigned long)results[i].sent,
         (unsigned long)results[i].acked, (unsigned long)results[i].frames);
  }
  const uint32_t count = log_count < (uint32_t)LOG_LINES ? log_count : (uint32_t)LOG_LINES;
  for (uint32_t n = log_count - count; n != log_count; n++) {
    const LogLine& l = log_lines[n % LOG_LINES];
    addf(out, "%lu %u %c %03lX:", (unsigned long)l.ms, l.kbps, l.kind, (unsigned long)l.id);
    for (int i = 0; i < l.len; i++) {
      addf(out, " %02X", l.data[i]);
    }
    out += "\n";
  }
  server.sendHeader("Content-Disposition", "attachment; filename=\"jk-can.txt\"");
  server.send(200, "text/plain; charset=utf-8", out);
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME, AP_PASSWORD);
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", HTTP_GET, send_state);
  server.on("/api/log", HTTP_GET, send_log);
  server.onNotFound([] { server.send(404, "text/plain", ""); });
  server.begin();
  driver_ok = start_can(0);
}

void loop() {
  for (int address = 1; address <= MAX_ADDRESS; address++) {
    ask(address);
  }
  rounds++;
  if (heard_any_ms && millis() - heard_any_ms < FOUND_MS) {
    return;  // Found: stay at this speed
  }
  stop_can();
  driver_ok = start_can((speed_now + 1) % SPEED_COUNT);
  delay(20);
}
