// Looks for JK (Jikong) balancers on the RS485 connector of a LilyGo T-CAN485 and shows what they answer.
// It only sends the read request (command 0xFF), it changes no settings.
// Request: 55 AA address FF 00 00 sum. Answer: EB 90 address FF, 69 bytes of data, sum.

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <stdarg.h>
#include "page.h"

static const char* AP_NAME = "JK-RS485-Test";
static const char* AP_PASSWORD = "jkreader";

static const int PIN_5V = 16;
static const int PIN_EN = 17;
static const int PIN_SE = 19;
static const int PIN_RX = 21;
static const int PIN_TX = 22;

static const int MAX_ADDRESS = 15;
static const int MAX_CELLS = 24;
static const size_t REQUEST_LEN = 7;
static const size_t ANSWER_LEN = 74;
static const uint32_t FOUND_MS = 10000;  // Stay at a speed while a balancer was heard this recently

struct Speed {
  uint32_t baud;
  uint32_t wait_ms;  // For an answer
};
// The balancer's document says 9600 and up to a second
static const Speed SPEEDS[] = {{9600, 350}, {115200, 120}, {19200, 200}};
static const int SPEED_COUNT = sizeof(SPEEDS) / sizeof(SPEEDS[0]);

struct Balancer {
  uint32_t heard_ms;  // 0: never
  uint32_t answers;
  uint32_t missed;
  uint32_t baud;
  uint8_t frame[ANSWER_LEN];
};

struct Result {
  uint32_t sent;
  uint32_t bytes;    // Received, without the echo of the request
  uint32_t answers;  // Whole and correct
};

static Balancer balancers[MAX_ADDRESS + 1];
static Result results[SPEED_COUNT];
static int speed_now = 0;
static uint32_t rounds = 0;
static uint32_t heard_any_ms = 0;
static uint32_t swapped = 0;  // Answers as they look with A and B swapped
static WebServer server(80);

static uint8_t rx[256];
static size_t rx_len = 0;

// The last exchanges, for the file
static const int LOG_LINES = 150;
struct LogLine {
  uint32_t ms;
  uint32_t baud;
  char kind;  // S sent, R received
  uint8_t len;
  uint8_t data[ANSWER_LEN + REQUEST_LEN + 7];
};
static LogLine log_lines[LOG_LINES];
static uint32_t log_count = 0;

static void add_log(char kind, const uint8_t* data, size_t len) {
  LogLine& l = log_lines[log_count++ % LOG_LINES];
  l.ms = millis();
  l.baud = SPEEDS[speed_now].baud;
  l.kind = kind;
  l.len = len > sizeof(l.data) ? sizeof(l.data) : len;
  memcpy(l.data, data, l.len);
}

static uint8_t sum(const uint8_t* data, size_t len) {
  uint8_t s = 0;
  while (len--) {
    s += *data++;
  }
  return s;
}

static int be16(const uint8_t* d) {
  return (d[0] << 8) | d[1];
}

static void drop(size_t count) {
  rx_len -= count;
  memmove(rx, rx + count, rx_len);
}

// Takes the whole answers out of what was received
static void find_answers() {
  for (size_t i = 0; i + ANSWER_LEN <= rx_len; i++) {
    const uint8_t* f = rx + i;
    if (f[0] != 0xEB || f[1] != 0x90 || f[3] != 0xFF || f[2] < 1 || f[2] > MAX_ADDRESS ||
        sum(f, ANSWER_LEN - 1) != f[ANSWER_LEN - 1]) {
      continue;
    }
    Balancer& b = balancers[f[2]];
    b.heard_ms = heard_any_ms = millis();
    b.answers++;
    b.baud = SPEEDS[speed_now].baud;
    memcpy(b.frame, f, ANSWER_LEN);
    results[speed_now].answers++;
    drop(i + ANSWER_LEN);
    i = (size_t)-1;
  }
}

static void ask(int address) {
  uint8_t request[REQUEST_LEN] = {0x55, 0xAA, (uint8_t)address, 0xFF, 0, 0, 0};
  request[REQUEST_LEN - 1] = sum(request, REQUEST_LEN - 1);
  rx_len = 0;
  while (Serial1.available()) {
    Serial1.read();
  }
  const uint32_t before = balancers[address].answers;
  Serial1.write(request, REQUEST_LEN);
  Serial1.flush();
  add_log('S', request, REQUEST_LEN);
  results[speed_now].sent++;

  const uint32_t start = millis();
  uint32_t last_byte = start;
  // An answer that has begun is heard to its end
  while (millis() - start < SPEEDS[speed_now].wait_ms || (rx_len && millis() - last_byte < 30)) {
    while (Serial1.available() && rx_len < sizeof(rx)) {
      rx[rx_len++] = Serial1.read();
      last_byte = millis();
    }
    if (rx_len == sizeof(rx)) {
      break;
    }
    server.handleClient();
    delay(1);
  }

  if (rx_len >= REQUEST_LEN && memcmp(rx, request, REQUEST_LEN) == 0) {
    drop(REQUEST_LEN);  // The board hears itself
  }
  if (rx_len) {
    add_log('R', rx, rx_len);
    results[speed_now].bytes += rx_len;
    if (rx_len >= 2 && rx_len <= 12 && rx[0] == 0x55 && rx[1] == 0x95) {
      swapped++;
    }
    find_answers();
  }
  if (balancers[address].heard_ms && balancers[address].answers == before) {
    balancers[address].missed++;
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
  addf(out, "{\"baud\":%lu,\"rounds\":%lu,\"swapped\":%lu,\"speeds\":[", (unsigned long)SPEEDS[speed_now].baud,
       (unsigned long)rounds, (unsigned long)swapped);
  for (int i = 0; i < SPEED_COUNT; i++) {
    addf(out, "%s{\"baud\":%lu,\"sent\":%lu,\"bytes\":%lu,\"answers\":%lu}", i ? "," : "",
         (unsigned long)SPEEDS[i].baud, (unsigned long)results[i].sent, (unsigned long)results[i].bytes,
         (unsigned long)results[i].answers);
  }
  out += "],\"found\":[";
  bool first = true;
  for (int a = 1; a <= MAX_ADDRESS; a++) {
    const Balancer& b = balancers[a];
    if (!b.heard_ms) {
      continue;
    }
    const uint8_t* f = b.frame;
    addf(out, "%s{\"address\":%d,\"baud\":%lu,\"age\":%lu,\"answers\":%lu,\"missed\":%lu", first ? "" : ",", a,
         (unsigned long)b.baud, (unsigned long)(millis() - b.heard_ms), (unsigned long)b.answers,
         (unsigned long)b.missed);
    first = false;
    // The temperature is in 0.1 C, whatever the document says
    addf(out,
         ",\"volts\":%.2f,\"seen\":%d,\"delta\":%d,\"balance\":%d,\"max\":%d,\"on\":%s,\"set\":%d,\"temperature\":%.1f",
         be16(f + 4) * 0.01, f[8], be16(f + 13), be16(f + 15), be16(f + 19), f[21] == 1 ? "true" : "false", f[22],
         (int16_t)be16(f + 71) * 0.1);
    out += ",\"cells\":[";
    for (int i = 0; i < MAX_CELLS; i++) {
      addf(out, "%s%d", i ? "," : "", be16(f + 23 + i * 2));
    }
    out += "]}";
  }
  out += "]}";
  server.send(200, "application/json", out);
}

// In parts: the whole file wouldn't fit into the free memory in one piece
static void send_log() {
  server.sendHeader("Content-Disposition", "attachment; filename=\"jk-rs485.txt\"");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain; charset=utf-8", "");
  String out = "JK RS485 Test 1\n";
  for (int i = 0; i < SPEED_COUNT; i++) {
    addf(out, "%lu baud: sent %lu, bytes received %lu, answers %lu\n", (unsigned long)SPEEDS[i].baud,
         (unsigned long)results[i].sent, (unsigned long)results[i].bytes, (unsigned long)results[i].answers);
  }
  const uint32_t count = log_count < (uint32_t)LOG_LINES ? log_count : (uint32_t)LOG_LINES;
  for (uint32_t n = log_count - count; n != log_count; n++) {
    const LogLine& l = log_lines[n % LOG_LINES];
    addf(out, "%lu %lu %c", (unsigned long)l.ms, (unsigned long)l.baud, l.kind);
    for (int i = 0; i < l.len; i++) {
      addf(out, " %02X", l.data[i]);
    }
    out += "\n";
    if (out.length() > 2000) {
      server.sendContent(out);
      out = "";
    }
  }
  if (out.length()) {
    server.sendContent(out);
  }
  server.sendContent("");
}

void setup() {
  Serial.begin(115200);
  for (int pin : {PIN_5V, PIN_EN, PIN_SE}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  Serial1.setRxBufferSize(512);
  Serial1.begin(SPEEDS[0].baud, SERIAL_8N1, PIN_RX, PIN_TX);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME, AP_PASSWORD);
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", HTTP_GET, send_state);
  server.on("/api/log", HTTP_GET, send_log);
  server.onNotFound([] { server.send(404, "text/plain", ""); });
  server.begin();
}

void loop() {
  for (int address = 1; address <= MAX_ADDRESS; address++) {
    ask(address);
  }
  rounds++;
  if (heard_any_ms && millis() - heard_any_ms < FOUND_MS) {
    return;  // Found: stay at this speed
  }
  speed_now = (speed_now + 1) % SPEED_COUNT;
  Serial1.updateBaudRate(SPEEDS[speed_now].baud);
}
