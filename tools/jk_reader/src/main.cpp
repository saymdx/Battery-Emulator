// Reads up to eight JK (Jikong) active balancers over Bluetooth and shows them on a web page.
// It writes two settings, only when asked to on the page: balancing on or off,
// the number of cells, and its name; and, once the chemistry is chosen there, from what voltage and with what
// current it balances.

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>
#include <stdarg.h>
#include "jk_proto.h"
#include "page.h"

static const char* AP_NAME = "JK-Reader";
static const char* AP_PASSWORD = "jkreader";

static const int MAX_DEVICES = CONFIG_BT_NIMBLE_MAX_CONNECTIONS;
static const uint32_t CONNECT_TIMEOUT_MS = 8000;
static const uint32_t SILENT_MS = 15000;    // Nothing at all from the device: reconnect
static const uint32_t ASK_AGAIN_MS = 5000;  // Connected, but no cell voltages: ask again
static const uint32_t HEARD_MS = 15000;     // Connect only to a device heard this recently
static const uint32_t LISTEN_MS = 5000;
static const uint32_t LISTEN_PAUSE_MS = 3000;
static const uint32_t LISTEN_PAUSE_BUSY_MS = 10000;  // Listening takes time from the devices already connected
static const uint32_t RETRY_MIN_MS = 2000;
static const uint32_t RETRY_MAX_MS = 30000;
static const uint32_t SCAN_MS = 15000;

static const uint8_t REG_CELL_COUNT = 0x1C;
static const uint8_t REG_BALANCING = 0x1F;
static const uint8_t REG_NAME = 0x9B;
static const uint8_t REG_BALANCE_CURRENT = 0x13;  // mA
static const uint8_t REG_START_24S = 0x26;        // mV, in the JK02_24S layout
static const uint8_t REG_START_32S = 0x22;        // mV, in the JK02_32S layout

static const uint32_t BALANCE_CURRENT_MA = 300;      // The least a JK_DZ11B2A24S takes
static const uint32_t START_MV[] = {0, 3450, 3900};  // By chemistry: not chosen, LFP, NMC

enum class WriteState : uint8_t { None, Wanted, Accepted, Refused };

struct Device {
  bool used;
  bool remove;      // Set by the web page, done by the Bluetooth task
  uint8_t addr[6];  // The way NimBLE keeps it: last byte first
  uint8_t addr_type;
  char name[24];

  // Only the Bluetooth task uses these
  NimBLEClient* client;
  NimBLERemoteCharacteristic* characteristic;
  uint32_t next_try_ms;
  uint32_t tries;
  uint32_t retry_ms;
  uint32_t asked_ms;

  // Filled as data comes in
  bool connected;
  uint32_t heard_ms;  // 0: not since the last try
  bool layout_sure;
  int8_t rssi;
  JkProto layout;
  JkAssembler assembler;
  JkInfo info;
  JkSettings settings;
  JkCells cells;
  bool have_cells;
  bool have_raw[3];  // Info, settings, cells
  uint8_t raw[3][JK_FRAME_SIZE];
  uint32_t connected_ms;
  uint32_t last_data_ms;
  uint32_t last_cells_ms;
  uint32_t info_count;       // How many times its name and version came in
  uint32_t settings_count;   // The same for its settings
  bool name_wanted;          // Give it a name as soon as it answers
  uint32_t interval_ms;      // Between the last two sets of cell voltages
  uint32_t max_interval_ms;  // The longest one since the page was reset, lost connections included
  uint32_t frames;
  uint32_t bad_frames;
  uint32_t disconnects;
  uint32_t tried_start_mv;  // Written once by itself, not again and again if the balancer refuses
  uint32_t tried_current_ma;
  WriteState write_state;
  uint8_t write_reg;
  uint32_t write_value;
  const char* problem;  // Why the last connection failed or ended, for the web page
  int problem_code;
};

struct Found {
  uint8_t addr[6];
  uint8_t addr_type;
  bool is_jk;
  int8_t rssi;
  char name[24];
};

static const int MAX_FOUND = 24;

static Device devices[MAX_DEVICES];
static Found found[MAX_FOUND];
static int found_count = 0;
static uint8_t chemistry = 0;  // Index in START_MV
static volatile bool scan_wanted = false;
static volatile bool scan_stop_wanted = false;
static volatile bool scanning = false;
static volatile bool listening = false;  // This search is only for the chosen devices, not for the page
static SemaphoreHandle_t mutex;          // Guards everything above
static WebServer server(80);

// What happened to the connections, for the file saved from the page
static const int LOG_LINES = 80;
static char log_lines[LOG_LINES][96];
static uint32_t log_count = 0;
static portMUX_TYPE log_mux = portMUX_INITIALIZER_UNLOCKED;

static void note(const char* format, ...) {
  char line[96];
  const uint32_t now = millis();
  int used = snprintf(line, sizeof(line), "%lu.%lu ", (unsigned long)(now / 1000), (unsigned long)(now / 100 % 10));
  va_list args;
  va_start(args, format);
  vsnprintf(line + used, sizeof(line) - used, format, args);
  va_end(args);
  Serial.println(line);
  portENTER_CRITICAL(&log_mux);
  memcpy(log_lines[log_count++ % LOG_LINES], line, sizeof(line));
  portEXIT_CRITICAL(&log_mux);
}

// Survives a restart, but not a loss of power
struct Kept {
  uint32_t magic;
  uint32_t restarts;  // By itself, since the last connection that worked
  uint32_t first;     // Which device to try first
};
static const uint32_t KEPT_MAGIC = 0x4A4B5232;
static RTC_NOINIT_ATTR Kept kept;

struct Lock {
  Lock() { xSemaphoreTake(mutex, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mutex); }
};

static void addr_text(const uint8_t* a, char* out) {
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
}

// ── Remembering the chosen devices ──

struct Saved {
  uint8_t addr[6];
  uint8_t addr_type;
  uint8_t used;
  char name[24];
};

static void save_devices() {  // With the lock held
  Saved saved[MAX_DEVICES] = {};
  for (int i = 0; i < MAX_DEVICES; i++) {
    if (devices[i].used && !devices[i].remove) {
      memcpy(saved[i].addr, devices[i].addr, 6);
      saved[i].addr_type = devices[i].addr_type;
      saved[i].used = devices[i].name_wanted ? 3 : 1;
      strlcpy(saved[i].name, devices[i].name, sizeof(saved[i].name));
    }
  }
  Preferences prefs;
  prefs.begin("jkreader", false);
  prefs.putBytes("devices", saved, sizeof(saved));
  prefs.end();
}

static void clear_device(Device& d) {
  d = Device{};
  d.retry_ms = RETRY_MIN_MS;
}

static bool load_devices() {
  Saved saved[MAX_DEVICES] = {};
  Preferences prefs;
  prefs.begin("jkreader", false);
  const size_t size = prefs.getBytes("devices", saved, sizeof(saved));
  chemistry = prefs.getUChar("chemistry", 0) % 3;
  prefs.end();
  bool any = false;
  for (int i = 0; i < MAX_DEVICES; i++) {
    clear_device(devices[i]);
    if (size == sizeof(saved) && (saved[i].used & 1)) {
      devices[i].used = true;
      devices[i].name_wanted = saved[i].used & 2;
      memcpy(devices[i].addr, saved[i].addr, 6);
      devices[i].addr_type = saved[i].addr_type;
      strlcpy(devices[i].name, saved[i].name, sizeof(devices[i].name));
      any = true;
    }
  }
  return any;
}

// ── Looking for devices ──

// JK devices are named "JK...", or have an address of Jikong's, or end their manufacturer data with their own
// address. The service FFE0 alone says nothing: many other devices offer it.
static bool looks_like_jk(const NimBLEAdvertisedDevice* adv, const std::string& name) {
  const uint8_t* own = adv->getAddress().getVal();
  if (name.compare(0, 2, "JK") == 0 || (own[5] == 0xC8 && own[4] == 0x47 && (own[3] == 0x80 || own[3] == 0x8C))) {
    return true;
  }
  const std::string data = adv->haveManufacturerData() ? adv->getManufacturerData() : std::string();
  if (data.size() < 6) {
    return false;
  }
  for (int i = 0; i < 6; i++) {
    if ((uint8_t)data[data.size() - 6 + i] != own[5 - i]) {
      return false;
    }
  }
  return true;
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* adv) override {
    const std::string name = adv->getName();
    const bool jk = looks_like_jk(adv, name);
    const uint8_t* addr = adv->getAddress().getVal();
    Lock lock;
    for (Device& d : devices) {
      if (d.used && !d.connected && memcmp(d.addr, addr, 6) == 0) {
        d.heard_ms = max(millis(), 1UL);
        d.addr_type = adv->getAddressType();
        d.rssi = adv->getRSSI();
      }
    }
    Found* entry = nullptr;
    for (int i = 0; i < found_count; i++) {
      if (memcmp(found[i].addr, addr, 6) == 0) {
        entry = &found[i];
      }
    }
    if (!entry && found_count < MAX_FOUND) {
      entry = &found[found_count++];
      *entry = Found{};
    }
    if (!entry && jk) {  // Full: a JK device takes the place of another one
      for (int i = 0; i < found_count && !entry; i++) {
        if (!found[i].is_jk) {
          entry = &found[i];
          *entry = Found{};
        }
      }
    }
    if (!entry) {
      return;
    }
    memcpy(entry->addr, addr, 6);
    entry->addr_type = adv->getAddressType();
    entry->rssi = adv->getRSSI();
    entry->is_jk = entry->is_jk || jk;
    if (!name.empty()) {
      strlcpy(entry->name, name.c_str(), sizeof(entry->name));
    }
  }
  void onScanEnd(const NimBLEScanResults&, int) override { scanning = false; }
};
static ScanCallbacks scan_callbacks;

// ── Data from a device ──

static void handle_frame(Device& d, uint32_t now) {  // With the lock held
  const uint8_t* f = d.assembler.frame();
  const int raw_index = f[4] == JK_FRAME_INFO ? 0 : f[4] == JK_FRAME_SETTINGS ? 1 : f[4] == JK_FRAME_CELLS ? 2 : -1;
  if (raw_index < 0) {
    return;
  }
  memcpy(d.raw[raw_index], f, JK_FRAME_SIZE);
  d.have_raw[raw_index] = true;

  if (raw_index == 0) {
    jkParseInfo(f, d.info);
    d.info_count++;
    return;
  }
  if (raw_index == 1) {
    d.settings_count++;
  }
  if (raw_index == 2) {
    if (!d.layout_sure) {
      d.layout = jkDetect(f, d.info.hwMajor, d.layout_sure);
    }
    jkParseCells(d.layout, f, d.cells);
    d.have_cells = true;
    d.frames++;
    if (d.last_cells_ms != 0) {
      d.interval_ms = now - d.last_cells_ms;
      if (d.interval_ms > d.max_interval_ms) {
        d.max_interval_ms = d.interval_ms;
      }
    }
    d.last_cells_ms = now;
  }
  // Where the settings are depends on the layout, which the cell voltages show
  if (d.have_raw[1] && d.layout != JkProto::Unknown) {
    jkParseSettings(d.layout, d.raw[1], d.settings);
  }
}

static void ask(Device& d, uint8_t command) {
  uint8_t request[20];
  const size_t size = jkBuildCommand(command, request);
  if (d.characteristic) {
    d.characteristic->writeValue(request, size, false);
  }
}

// These registers are known for the JK02 layouts only
static bool can_write(const Device& d) {
  return d.connected && d.settings.valid && d.layout_sure &&
         (d.layout == JkProto::JK02_24S || d.layout == JkProto::JK02_32S) && jkIsBalancerModel(d.info.model) == 1;
}

// The name of the device in this place: JK-01, JK-02...
static void place_name(int index, char* out, size_t size) {
  snprintf(out, size, "JK-%02d", index + 1);
}

static bool took_over(int index, uint8_t reg, uint32_t value) {  // With the lock held
  const Device& d = devices[index];
  if (reg == REG_NAME) {
    char name[14];
    place_name(index, name, sizeof(name));
    return strcmp(d.info.name, name) == 0;
  }
  if (reg == REG_BALANCE_CURRENT) {
    return (uint32_t)lroundf(d.settings.maxBalanceA * 1000) == value;
  }
  if (reg == REG_START_24S || reg == REG_START_32S) {
    return (uint32_t)lroundf(d.settings.startBalanceV * 1000) == value;
  }
  return (reg == REG_CELL_COUNT ? (uint32_t)d.settings.cellCount : (uint32_t)d.settings.balanceEnabled) == value;
}

// Writes the setting, then reads it back: a balancer silently ignores what it doesn't accept
static void write_setting(int index) {
  Device& d = devices[index];
  uint8_t reg;
  uint32_t value;
  {
    Lock lock;
    reg = d.write_reg;
    value = d.write_value;
  }
  uint8_t request[20];
  if (reg == REG_NAME) {
    char name[14];
    place_name(index, name, sizeof(name));
    jkBuildRename(name, request);
  } else {
    jkBuildWrite(reg, value, request);
  }
  const uint32_t& answers = reg == REG_NAME ? d.info_count : d.settings_count;
  bool accepted = false;
  if (d.characteristic && d.characteristic->writeValue(request, sizeof(request), false)) {
    for (int attempt = 0; attempt < 3 && !accepted && d.client->isConnected(); attempt++) {
      vTaskDelay(pdMS_TO_TICKS(500));
      uint32_t before;
      {
        Lock lock;
        before = answers;
      }
      ask(d, reg == REG_NAME ? JK_CMD_DEVICE_INFO : JK_CMD_CELL_INFO);
      for (int wait = 0; wait < 20; wait++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        Lock lock;
        if (answers != before) {
          accepted = took_over(index, reg, value);
          break;
        }
      }
    }
  }
  note("[%d] setting 0x%02X = %u: %s", index + 1, reg, (unsigned)value, accepted ? "accepted" : "refused");
  Lock lock;
  d.write_state = accepted ? WriteState::Accepted : WriteState::Refused;
}

static void want_write(Device& d, uint8_t reg, uint32_t value) {
  d.write_reg = reg;
  d.write_value = value;
  d.write_state = WriteState::Wanted;
}

// Keeps the name in the list the same as in the device, gives a new device its name, and sets up its balancing
static void follow_device(int index) {
  Device& d = devices[index];
  Lock lock;
  if (!d.info.valid) {
    return;
  }
  if (d.info.name[0] && strcmp(d.name, d.info.name) != 0) {
    strlcpy(d.name, d.info.name, sizeof(d.name));
    save_devices();
  }
  if (!can_write(d) || d.write_state == WriteState::Wanted) {
    return;
  }
  if (d.name_wanted) {
    d.name_wanted = false;
    save_devices();
    if (!took_over(index, REG_NAME, 0)) {
      want_write(d, REG_NAME, 0);
      return;
    }
  }
  const uint32_t start_mv = START_MV[chemistry];
  if (start_mv == 0) {
    return;
  }
  const uint8_t start_reg = d.layout == JkProto::JK02_24S ? REG_START_24S : REG_START_32S;
  if (d.tried_start_mv != start_mv) {
    d.tried_start_mv = start_mv;
    if (!took_over(index, start_reg, start_mv)) {
      want_write(d, start_reg, start_mv);
      return;
    }
  }
  if (d.tried_current_ma != BALANCE_CURRENT_MA) {
    d.tried_current_ma = BALANCE_CURRENT_MA;
    if (!took_over(index, REG_BALANCE_CURRENT, BALANCE_CURRENT_MA)) {
      want_write(d, REG_BALANCE_CURRENT, BALANCE_CURRENT_MA);
    }
  }
}

static bool connect_device(int index) {
  Device& d = devices[index];
  if (!d.client) {
    d.client = NimBLEDevice::createClient();
    if (!d.client) {
      return false;
    }
    d.client->setConnectTimeout(CONNECT_TIMEOUT_MS);
  }
  // Data every 30-60 ms, lost after 5 s. Every second try leaves Wi-Fi some of the time while it calls the device.
  const bool share = (d.tries++ + kept.restarts) % 2 == 0;
  d.client->setConnectionParams(24, 48, 0, 500, share ? 96 : 16, share ? 64 : 16);
  note("[%d] connecting to %s, %d dBm, %s", index + 1, d.name, d.rssi, share ? "shared" : "full");
  ble_addr_t address;  // Not NimBLEAddress(bytes, type): that one turns the bytes around
  memcpy(address.val, d.addr, 6);
  address.type = d.addr_type;
  if (!d.client->connect(NimBLEAddress(address))) {
    d.problem = "noanswer";
    d.problem_code = d.client->getLastError();
    return false;
  }
  NimBLERemoteService* service = d.client->getService("FFE0");
  NimBLERemoteCharacteristic* characteristic = service ? service->getCharacteristic("FFE1") : nullptr;
  if (!characteristic) {
    note("[%d] not a JK device: it has no FFE0/FFE1", index + 1);
    d.problem = "notjk";
    d.problem_code = d.client->getLastError();
    d.client->disconnect();
    return false;
  }
  {
    Lock lock;
    d.assembler.reset();
    d.layout = JkProto::Unknown;
    d.layout_sure = false;
    d.last_data_ms = millis();
  }
  const bool subscribed =
      characteristic->subscribe(true, [index](NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
        Lock lock;
        Device& device = devices[index];
        const uint32_t now = millis();
        device.last_data_ms = now;
        const JkAssembler::Result result = device.assembler.feed(data, length);
        if (result == JkAssembler::Result::Good) {
          handle_frame(device, now);
        } else if (result == JkAssembler::Result::Bad) {
          device.bad_frames++;
        }
      });
  if (!subscribed) {
    d.problem = "subscribe";
    d.problem_code = d.client->getLastError();
    d.client->disconnect();
    return false;
  }
  d.characteristic = characteristic;
  ask(d, JK_CMD_DEVICE_INFO);
  vTaskDelay(pdMS_TO_TICKS(400));
  ask(d, JK_CMD_CELL_INFO);
  d.asked_ms = millis();
  Lock lock;
  d.connected = true;
  d.connected_ms = millis();
  return true;
}

// The library takes no new connection until the chip has reported the end of the last one, and it waits for that
// forever: every later try would fail with code 2.
static bool wait_until_free() {
  for (int i = 0; i < 40; i++) {
    if (!ble_gap_conn_active()) {
      return true;
    }
    if (i % 10 == 0) {
      ble_gap_conn_cancel();
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  return false;
}

static void restart_after(int index) {
  kept.restarts++;
  kept.first = (index + 1) % MAX_DEVICES;
  note("Bluetooth is stuck, restarting the board");
  if (kept.restarts > 5) {
    vTaskDelay(pdMS_TO_TICKS(60000));  // It doesn't help: leave time to read the page
  }
  ESP.restart();
}

static void drop_client(Device& d) {
  if (d.client) {
    NimBLEDevice::deleteClient(d.client);  // Disconnects as well
    d.client = nullptr;
    d.characteristic = nullptr;
  }
}

static bool heard(const Device& d, uint32_t now) {
  return d.heard_ms != 0 && now - d.heard_ms < HEARD_MS;
}

static void run_device(int index) {
  Device& d = devices[index];
  if (!d.used) {
    return;
  }
  if (d.remove) {
    drop_client(d);
    vTaskDelay(pdMS_TO_TICKS(300));  // Let the last callback finish
    Lock lock;
    clear_device(d);
    return;
  }
  const uint32_t now = millis();
  if (d.connected && !d.client->isConnected()) {
    d.problem = "lost";
    d.problem_code = d.client->getLastError();
    note("[%d] connection lost, code %d", index + 1, d.problem_code);
    d.characteristic = nullptr;
    d.next_try_ms = now;
    Lock lock;
    d.connected = false;
    d.disconnects++;
    if (d.write_state == WriteState::Wanted) {
      d.write_state = WriteState::Refused;
    }
    return;
  }
  if (!d.connected) {
    if ((int32_t)(now - d.next_try_ms) < 0 || scanning || !heard(d, now)) {
      return;
    }
    if (connect_device(index)) {
      note("[%d] connected", index + 1);
      d.retry_ms = RETRY_MIN_MS;
      kept.restarts = 0;
    } else {
      note("[%d] no connection: %s, code %d", index + 1, d.problem ? d.problem : "?", d.problem_code);
      if (!wait_until_free()) {
        restart_after(index);
      }
      drop_client(d);
      {
        Lock lock;
        d.heard_ms = 0;
      }
      d.next_try_ms = millis() + d.retry_ms;
      d.retry_ms = min(d.retry_ms * 2, RETRY_MAX_MS);
    }
    return;
  }

  follow_device(index);
  if (d.write_state == WriteState::Wanted) {
    write_setting(index);
    return;
  }

  uint32_t last_data_ms, last_cells_ms, connected_ms;
  const int rssi = d.client->getRssi();
  {
    Lock lock;
    d.rssi = rssi;
    last_data_ms = d.last_data_ms;
    last_cells_ms = d.last_cells_ms;
    connected_ms = d.connected_ms;
  }
  const uint32_t checked = millis();
  if (checked - last_data_ms > SILENT_MS) {
    note("[%d] silent, connecting again", index + 1);
    d.client->disconnect();
    return;
  }
  const uint32_t since_cells = min(checked - last_cells_ms, checked - connected_ms);
  if (since_cells > ASK_AGAIN_MS && checked - d.asked_ms > ASK_AGAIN_MS) {
    ask(d, JK_CMD_CELL_INFO);
    d.asked_ms = checked;
  }
}

static bool start_scan(uint32_t duration_ms, bool for_page) {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(for_page);  // The name may only come when asked for, but here it isn't needed
  listening = !for_page;
  scanning = true;  // First, the end of the search clears it
  if (!scan->start(duration_ms, false)) {
    note("search doesn't start");
    scanning = false;
  }
  return scanning;
}

static void stop_scan() {
  NimBLEDevice::getScan()->stop();
  scanning = false;
}

// Listens for the chosen devices that aren't connected, until one of them is there
static void listen_for_devices() {
  static uint32_t next_ms = 0;
  static bool started = false;
  const uint32_t now = millis();
  bool wanted = false;
  bool there = false;
  bool busy = false;
  for (const Device& d : devices) {
    busy = busy || d.connected;
    if (d.used && !d.remove && !d.connected && (int32_t)(now - d.next_try_ms) >= 0) {
      wanted = true;
      there = there || heard(d, now);
    }
  }
  if (started && (there || !scanning)) {  // Done, or taken over by a search for the page
    started = false;
    if (scanning && listening) {
      stop_scan();
    }
    next_ms = now + (busy && !there ? LISTEN_PAUSE_BUSY_MS : LISTEN_PAUSE_MS);
    Lock lock;
    for (Device& d : devices) {
      if (d.used && !d.connected && !there) {
        d.problem = "silent";
        d.problem_code = 0;
      }
    }
  }
  if (wanted && !there && !scanning && (int32_t)(now - next_ms) >= 0) {
    started = start_scan(LISTEN_MS, false);
  }
}

static void bluetooth_task(void*) {
  for (;;) {
    if (scan_stop_wanted) {
      scan_stop_wanted = false;
      scan_wanted = false;
      stop_scan();
    }
    if (scan_wanted && (!scanning || listening)) {
      scan_wanted = false;
      if (scanning) {
        stop_scan();
      }
      {
        Lock lock;
        found_count = 0;
      }
      start_scan(SCAN_MS, true);
    }
    listen_for_devices();
    for (int i = 0; i < MAX_DEVICES; i++) {
      run_device((kept.first + i) % MAX_DEVICES);
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// ── Web page ──

static String quoted(const char* text) {
  String out = "\"";
  for (const char* p = text; *p; p++) {
    const uint8_t c = (uint8_t)*p;
    if (c == '"' || c == '\\') {
      out += '\\';
      out += *p;
    } else if (c < 0x20 || c > 0x7E) {
      out += '?';  // A name may hold anything, and has to stay valid JSON
    } else {
      out += *p;
    }
  }
  return out + "\"";
}

static String number(float value, int decimals) {
  return isfinite(value) ? String(value, decimals) : String("null");
}

// A sensor that isn't there reads far outside of this
static String temperature(float value) {
  return value > -50 && value < 150 ? String(value, 1) : String("null");
}

static void append_device(String& out, int index, const Device& d, uint32_t now) {
  char addr[18];
  addr_text(d.addr, addr);
  out += "{\"i\":" + String(index) + ",\"addr\":\"" + addr + "\",\"name\":" + quoted(d.name);
  out += ",\"connected\":" + String(d.connected ? "true" : "false") + ",\"rssi\":" + String(d.rssi);
  out += ",\"frames\":" + String(d.frames) + ",\"bad\":" + String(d.bad_frames);
  out += ",\"drops\":" + String(d.disconnects);
  out += ",\"interval\":" + String(d.interval_ms) + ",\"maxInterval\":" + String(d.max_interval_ms);
  if (d.problem) {
    out += ",\"problem\":\"" + String(d.problem) + "\",\"code\":" + String(d.problem_code);
  }
  if (d.info.valid) {
    out += ",\"model\":" + quoted(d.info.model) + ",\"hw\":" + quoted(d.info.hw) + ",\"sw\":" + quoted(d.info.sw);
  }
  out += ",\"layout\":\"" + String(jkProtoName(d.layout)) + "\",\"sure\":" + (d.layout_sure ? "true" : "false");
  if (d.settings.valid) {
    out += ",\"set\":{\"cells\":" + String(d.settings.cellCount) +
           ",\"trigger\":" + number(d.settings.triggerDeltaV, 3) + ",\"start\":" + number(d.settings.startBalanceV, 3) +
           ",\"max\":" + number(d.settings.maxBalanceA, 2) +
           ",\"on\":" + (d.settings.balanceEnabled ? "true" : "false") + "}";
  }
  static const char* const write_states[] = {"", "busy", "ok", "refused"};
  out +=
      ",\"can\":" + String(can_write(d) ? "true" : "false") + ",\"write\":\"" + write_states[(int)d.write_state] + "\"";
  if (d.have_cells) {
    const JkCells& c = d.cells;
    out += ",\"age\":" + String(now - d.last_cells_ms) + ",\"balanceA\":" + number(c.balanceA, 3) +
           ",\"balancing\":" + String(c.balancing);
    if (c.hasBms) {
      // A JK_DZ11B2A24S has one sensor and sends exactly 0 for the other two
      const bool one_sensor = jkIsBalancerModel(d.info.model) == 1 && c.mosC == 0 && c.t2C == 0;
      const String missing = "null";
      out += ",\"t\":[" + (one_sensor ? missing : temperature(c.mosC)) + "," + temperature(c.t1C) + "," +
             (one_sensor ? missing : temperature(c.t2C)) + "]";
    }
    out += ",\"v\":[";
    for (int i = 0; i < c.cellCount; i++) {
      out += (i ? "," : "") + number(c.cellV[i], 3);
    }
    out += "],\"r\":[";
    for (int i = 0; i < c.cellCount; i++) {
      out += (i ? "," : "") + number(c.resistOhm[i], 3);
    }
    out += "]";
  }
  out += "}";
}

static void send_state() {
  String out;
  out.reserve(10000);
  {
    Lock lock;
    const uint32_t now = millis();
    out = "{\"uptime\":" + String(now / 1000) +
          ",\"scanning\":" + ((scanning && !listening) || scan_wanted ? "true" : "false") +
          ",\"max\":" + String(MAX_DEVICES) + ",\"restarts\":" + String(kept.restarts) +
          ",\"chem\":" + String(chemistry) + ",\"wantA\":" + String(BALANCE_CURRENT_MA / 1000.0f, 1) +
          ",\"wantV\":" + String(START_MV[chemistry] / 1000.0f, 2) + ",\"heap\":" + String(ESP.getMinFreeHeap()) +
          ",\"devices\":[";
    bool first = true;
    for (int i = 0; i < MAX_DEVICES; i++) {
      if (devices[i].used && !devices[i].remove) {
        out += first ? "" : ",";
        append_device(out, i, devices[i], now);
        first = false;
      }
    }
    out += "],\"found\":[";
    for (int i = 0; i < found_count; i++) {
      char addr[18];
      addr_text(found[i].addr, addr);
      out += String(i ? "," : "") + "{\"addr\":\"" + addr + "\",\"name\":" + quoted(found[i].name) +
             ",\"rssi\":" + String(found[i].rssi) + ",\"jk\":" + (found[i].is_jk ? "true" : "false") + "}";
    }
    out += "]}";
  }
  server.send(200, "application/json", out);
}

// Returns the HTTP status. The answer goes out without the lock: a slow phone must not hold up Bluetooth.
static int take_device(const String& wanted, bool give_name) {
  Lock lock;
  const Found* entry = nullptr;
  for (int i = 0; i < found_count; i++) {
    char addr[18];
    addr_text(found[i].addr, addr);
    if (wanted == addr) {
      entry = &found[i];
    }
  }
  if (!entry) {
    return 404;
  }
  Device* free_place = nullptr;
  for (int i = MAX_DEVICES - 1; i >= 0; i--) {
    if (!devices[i].used) {
      free_place = &devices[i];
    } else if (memcmp(devices[i].addr, entry->addr, 6) == 0) {
      return devices[i].remove ? 409 : 200;
    }
  }
  if (!free_place) {
    return 409;
  }
  for (int i = 0; i < MAX_DEVICES; i++) {  // One that already has the name of a free place gets that place
    char name[14];
    place_name(i, name, sizeof(name));
    if (!devices[i].used && strcmp(entry->name, name) == 0) {
      free_place = &devices[i];
    }
  }
  clear_device(*free_place);
  free_place->name_wanted = give_name;
  memcpy(free_place->addr, entry->addr, 6);
  free_place->addr_type = entry->addr_type;
  strlcpy(free_place->name, entry->name[0] ? entry->name : wanted.c_str(), sizeof(free_place->name));
  free_place->next_try_ms = millis();
  free_place->used = true;
  save_devices();
  return 200;
}

static void add_device() {
  const int status = take_device(server.arg("addr"), server.arg("name") == "1");
  if (status == 200) {
    scan_stop_wanted = true;  // It connects only when the search is over
  }
  server.send(status, "text/plain", "");
}

static void remove_device() {
  const int index = server.hasArg("i") ? server.arg("i").toInt() : -1;
  {
    Lock lock;
    if (index >= 0 && index < MAX_DEVICES && devices[index].used) {
      devices[index].remove = true;
      save_devices();
    }
  }
  server.send(200, "text/plain", "ok");
}

static int want_setting(int index, const String& addr, const String& what, int value) {
  if (index < 0 || index >= MAX_DEVICES) {
    return 404;
  }
  Lock lock;
  Device& d = devices[index];
  char own[18];
  addr_text(d.addr, own);
  if (!d.used || d.remove || addr != own) {  // The page may be out of date
    return 404;
  }
  if (!can_write(d) || d.write_state == WriteState::Wanted) {
    return 409;
  }
  if (what == "balancing" && (value == 0 || value == 1)) {
    d.write_reg = REG_BALANCING;
  } else if (what == "name") {
    d.write_reg = REG_NAME;
  } else if (what == "cells" && value >= 2 && value <= 24) {
    if (d.settings.balanceEnabled) {
      return 409;  // Not while it moves energy between the cells it knows
    }
    d.write_reg = REG_CELL_COUNT;
  } else {
    return 400;
  }
  d.write_value = value;
  d.write_state = WriteState::Wanted;
  return 200;
}

static void set_setting() {
  const bool complete = server.hasArg("i") && server.hasArg("value");
  const int status = complete ? want_setting(server.arg("i").toInt(), server.arg("addr"), server.arg("what"),
                                             server.arg("value").toInt())
                              : 400;
  server.send(status, "text/plain", "");
}

static void set_chemistry() {
  const int value = server.arg("value").toInt();
  if (value != 1 && value != 2) {
    server.send(400, "text/plain", "");
    return;
  }
  {
    Lock lock;
    chemistry = value;
    for (Device& d : devices) {
      d.tried_start_mv = d.tried_current_ma = 0;
    }
  }
  Preferences prefs;
  prefs.begin("jkreader", false);
  prefs.putUChar("chemistry", value);
  prefs.end();
  server.send(200, "text/plain", "ok");
}

static void reset_counters() {
  {
    Lock lock;
    for (Device& d : devices) {
      d.max_interval_ms = d.frames = d.bad_frames = d.disconnects = 0;
    }
  }
  server.send(200, "text/plain", "ok");
}

// The last frames as they came in, to add a layout this firmware doesn't know
static void send_raw() {
  static const char* const names[3] = {"info", "settings", "cells"};
  server.sendHeader("Content-Disposition", "attachment; filename=jk-raw.txt");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain", "");
  for (int i = 0; i < MAX_DEVICES; i++) {  // One by one: all at once is a lot of memory
    String out;
    out.reserve(3200);
    {
      Lock lock;
      const Device& d = devices[i];
      if (!d.used) {
        continue;
      }
      out += "== " + String(i + 1) + " " + (d.info.valid ? quoted(d.info.model) : String("?")) + " " +
             jkProtoName(d.layout) + (d.layout_sure ? "" : " (not sure)") + "\n";
      for (int k = 0; k < 3; k++) {
        out += String(names[k]) + ":";
        for (int b = 0; d.have_raw[k] && b < JK_FRAME_SIZE; b++) {
          // The info frame holds the app's passwords after byte 62, and a name and texts of the owner
          char hex[4];
          snprintf(hex, sizeof(hex), k == 0 && b >= 46 ? " --" : " %02X", d.raw[k][b]);
          out += hex;
        }
        out += "\n";
      }
    }
    server.sendContent(out);
  }
  const uint32_t count = log_count;
  for (uint32_t i = count > LOG_LINES ? count - LOG_LINES : 0; i < count; i++) {
    char line[96];
    portENTER_CRITICAL(&log_mux);
    memcpy(line, log_lines[i % LOG_LINES], sizeof(line));
    portEXIT_CRITICAL(&log_mux);
    server.sendContent(String(line) + "\n");
  }
  server.sendContent("");
}

static void print_summary() {
  Lock lock;
  for (int i = 0; i < MAX_DEVICES; i++) {
    const Device& d = devices[i];
    if (d.used && d.connected && d.have_cells) {
      Serial.printf("[%d] %s: %d cells, %.2f V, min %.3f V, max %.3f V, balancing %.2f A, %u sets, %u bad, %u drops\n",
                    i + 1, d.info.model, d.cells.cellCount, d.cells.packV, d.cells.minV, d.cells.maxV, d.cells.balanceA,
                    (unsigned)d.frames, (unsigned)d.bad_frames, (unsigned)d.disconnects);
    }
  }
}

void setup() {
  Serial.begin(115200);
  mutex = xSemaphoreCreateMutex();
  if (kept.magic != KEPT_MAGIC) {
    kept = {KEPT_MAGIC, 0, 0};
  }
  kept.first %= MAX_DEVICES;
  note("start, reset reason %d, restarts %u", (int)esp_reset_reason(), (unsigned)kept.restarts);
  scan_wanted = !load_devices();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME, AP_PASSWORD);
  Serial.printf("Wi-Fi %s, page http://%s\n", AP_NAME, WiFi.softAPIP().toString().c_str());

  NimBLEDevice::init("");
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setPower(9);
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scan_callbacks, true);
  scan->setInterval(100);
  scan->setWindow(50);  // The other half is left to Wi-Fi and the connections
  scan->setMaxResults(0);

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", HTTP_GET, send_state);
  server.on("/api/raw", HTTP_GET, send_raw);
  server.on("/api/scan", HTTP_POST, [] {
    scan_wanted = true;
    server.send(200, "text/plain", "ok");
  });
  server.on("/api/add", HTTP_POST, add_device);
  server.on("/api/remove", HTTP_POST, remove_device);
  server.on("/api/set", HTTP_POST, set_setting);
  server.on("/api/chemistry", HTTP_POST, set_chemistry);
  server.on("/api/reset", HTTP_POST, reset_counters);
  server.begin();

  xTaskCreate(bluetooth_task, "bluetooth", 8192, nullptr, 2, nullptr);
}

void loop() {
  server.handleClient();
  static uint32_t last_ms = 0;
  if (millis() - last_ms > 5000) {
    last_ms = millis();
    print_summary();
  }
  delay(2);
}
