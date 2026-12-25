#include "jk_ble.h"
#ifdef JK_BLUETOOTH

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <math.h>
#include "../../battery/JK-BALANCERS.h"
#include "../../devboard/hal/hal.h"
#include "../../devboard/utils/logging.h"
#include "jk_proto.h"

static const uint32_t CONNECT_TIMEOUT_MS = 8000;
static const uint32_t SILENT_MS = 8000;     // Nothing at all from the balancer: connect again
static const uint32_t ASK_AGAIN_MS = 4000;  // Connected, but no cell voltages: ask again
static const uint32_t HEARD_MS = 15000;     // Connect only to a balancer heard this recently
static const uint32_t LISTEN_MS = 5000;
static const uint32_t LISTEN_PAUSE_MS = 2000;
static const uint32_t LISTEN_PAUSE_BUSY_MS = 5000;  // Listening takes time from those already connected
static const uint32_t RETRY_MIN_MS = 2000;
static const uint32_t RETRY_MAX_MS = 30000;
static const uint32_t SEARCH_MS = 15000;

static const uint8_t REG_BALANCE_CURRENT = 0x13;  // mA
static const uint8_t REG_CELL_COUNT = 0x1C;
static const uint8_t REG_BALANCING = 0x1F;
static const uint8_t REG_START_32S = 0x22;  // mV, in the JK02_32S layout
static const uint8_t REG_START_24S = 0x26;  // The same in the JK02_24S layout
static const uint8_t REG_NAME = 0x9B;
/* Nowhere documented. Balancers list the commands they take, and of the settings this is the only one there without
   a known meaning. So the settings from before and after are compared, and anything else it changed is put back. */
static const uint8_t REG_BUS_ADDRESS = 0x23;

struct Link {
  // The Bluetooth task only
  uint8_t address[6];
  uint8_t address_type;
  bool used;
  bool up;
  NimBLEClient* client;
  NimBLERemoteCharacteristic* characteristic;
  uint32_t next_try_ms;
  uint32_t retry_ms;
  uint32_t tries;
  uint32_t asked_ms;
  struct {
    uint32_t value;
    uint8_t count;
  } tried[5];

  // With the lock: filled as data comes in
  uint32_t advert_ms;  // Heard calling, 0 = not since the last try
  uint32_t data_ms;
  uint32_t connected_ms;
  bool layout_sure;
  JkProto layout;
  JkAssembler assembler;
  JkInfo info;
  JkSettings settings;
  bool have_settings;
  uint8_t settings_frame[JK_FRAME_SIZE];
  uint32_t info_count;
  uint32_t settings_count;
};

static Link* links = nullptr;  // As many as places
static volatile bool scanning = false;
static bool listening = false;  // This search is only for the balancers already chosen
static JkCells cells;           // With the lock, too large for the stack of the Bluetooth library

// ── Looking for balancers ──

// They are named "JK...", or have an address of Jikong's, or end their manufacturer data with their own address. The
// service FFE0 alone says nothing: many other devices offer it.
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
    const uint8_t* address = adv->getAddress().getVal();
    const bool jk = looks_like_jk(adv, name);
    JkLock lock(jk_balancers.mutex);
    for (int i = 0; i < JK_BALANCERS; i++) {
      if (links[i].used && memcmp(links[i].address, address, 6) == 0) {
        links[i].advert_ms = max(millis(), 1UL);
        links[i].address_type = adv->getAddressType();
        if (!links[i].up) {
          jk_balancers.readings[i].rssi = adv->getRSSI();
        }
      }
    }
    if (listening || !jk) {
      return;
    }
    JkFound* entry = nullptr;
    for (int i = 0; i < jk_balancers.found_count; i++) {
      if (memcmp(jk_balancers.found[i].address, address, 6) == 0) {
        entry = &jk_balancers.found[i];
      }
    }
    if (!entry) {
      if (jk_balancers.found_count >= JK_FOUND) {
        return;
      }
      entry = &jk_balancers.found[jk_balancers.found_count++];
      *entry = JkFound{};
      memcpy(entry->address, address, 6);
    }
    entry->address_type = adv->getAddressType();
    entry->is_jk = true;
    entry->rssi = adv->getRSSI();
    if (!name.empty()) {
      strlcpy(entry->name, name.c_str(), sizeof(entry->name));
    }
  }
  void onScanEnd(const NimBLEScanResults&, int) override { scanning = false; }
};
static ScanCallbacks scan_callbacks;

static void init_bluetooth() {
  NimBLEDevice::init("");
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setPower(9);
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scan_callbacks, true);
  scan->setInterval(100);
  scan->setWindow(50);  // The other half is left to Wi-Fi and the connections
  scan->setMaxResults(0);
}

static void start_scan(uint32_t duration_ms, bool for_page) {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(for_page);  // The name may only come when asked for, but listening doesn't need it
  listening = !for_page;
  scanning = true;  // First, the end of the search clears it
  if (!scan->start(duration_ms, false)) {
    scanning = false;
  }
}

static void stop_scan() {
  NimBLEDevice::getScan()->stop();
  scanning = false;
}

// ── Data from a balancer ──

static void handle_frame(int index, uint32_t now) {  // With the lock held
  Link& l = links[index];
  if (memcmp(l.address, jk_balancers.places[index].address, 6) != 0) {
    return;  // Another one has just got this place
  }
  JkReading& r = jk_balancers.readings[index];
  const uint8_t* f = l.assembler.frame();
  if (f[4] == JK_FRAME_INFO) {
    jkParseInfo(f, l.info);
    l.info_count++;
    strlcpy(r.name, l.info.name, sizeof(r.name));
    strlcpy(r.model, l.info.model, sizeof(r.model));
    return;
  }
  if (f[4] == JK_FRAME_SETTINGS) {
    memcpy(l.settings_frame, f, JK_FRAME_SIZE);
    l.have_settings = true;
    l.settings_count++;
  } else if (f[4] == JK_FRAME_CELLS) {
    if (!l.layout_sure) {
      l.layout = jkDetect(f, l.info.hwMajor, l.layout_sure);
    }
    jkParseCells(l.layout, f, cells);
    r.seen = 0;
    for (int i = 0; i < JK_CELLS; i++) {
      r.mV[i] = (uint16_t)lroundf(cells.cellV[i] * 1000);
      if (cells.cellV[i] > 0.5f && (l.layout == JkProto::JK04 || (cells.seenMask >> i & 1))) {
        r.seen |= 1UL << i;
      }
      r.wire_mOhm[i] = (uint16_t)lroundf(cells.resistOhm[i] * 1000);
    }
    r.wire_warning = cells.resistWarning;
    r.balance_mA = (int16_t)lroundf(cells.balanceA * 1000);
    r.has_temperature = cells.hasBms && cells.t1C > -50 && cells.t1C < 150;  // Without a sensor it says -200
    r.temperature_dC = r.has_temperature ? (int16_t)lroundf(cells.t1C * 10) : 0;
    r.heard_ms = max(now, (uint32_t)1);
  } else {
    return;
  }
  // Where the settings are depends on the layout, which the cell voltages show
  if (l.have_settings && l.layout_sure) {
    jkParseSettings(l.layout, l.settings_frame, l.settings);
    r.has_settings = true;
    r.set_cells = (uint8_t)l.settings.cellCount;
    r.balancing_on = l.settings.balanceEnabled;
    r.max_mA = (uint16_t)lroundf(l.settings.maxBalanceA * 1000);
    r.start_mV = (uint16_t)lroundf(l.settings.startBalanceV * 1000);
    r.bus_address = l.settings.address;
  }
}

static void ask(Link& l, uint8_t command) {
  uint8_t request[20];
  const size_t size = jkBuildCommand(command, request);
  if (l.characteristic) {
    l.characteristic->writeValue(request, size, false);
  }
}

// ── Settings ──

// Waits until the balancer has sent its settings or its name once more
static bool read_back(int index, bool name) {
  Link& l = links[index];
  const uint32_t& answers = name ? l.info_count : l.settings_count;
  for (int attempt = 0; attempt < 3 && l.client->isConnected(); attempt++) {
    vTaskDelay(pdMS_TO_TICKS(500));
    uint32_t before;
    {
      JkLock lock(jk_balancers.mutex);
      before = answers;
    }
    ask(l, name ? JK_CMD_DEVICE_INFO : JK_CMD_CELL_INFO);
    for (int wait = 0; wait < 20; wait++) {
      vTaskDelay(pdMS_TO_TICKS(100));
      JkLock lock(jk_balancers.mutex);
      if (answers != before) {
        return true;
      }
    }
  }
  return false;
}

static bool write_register(Link& l, uint8_t reg, uint32_t value) {
  uint8_t request[20];
  jkBuildWrite(reg, value, request);
  return l.characteristic && l.characteristic->writeValue(request, sizeof(request), false);
}

static uint32_t setting_at(const uint8_t* frame, int offset) {
  return frame[offset] | frame[offset + 1] << 8 | frame[offset + 2] << 16 | (uint32_t)frame[offset + 3] << 24;
}

static void give_address(int index) {
  Link& l = links[index];
  uint8_t before[JK_FRAME_SIZE];
  {
    JkLock lock(jk_balancers.mutex);
    memcpy(before, l.settings_frame, sizeof(before));
  }
  char result[80];
  if (!write_register(l, REG_BUS_ADDRESS, index + 1) || !read_back(index, false)) {
    snprintf(result, sizeof(result), "JK-%02d: немає відповіді", index + 1);
  } else {
    uint8_t after[JK_FRAME_SIZE];
    {
      JkLock lock(jk_balancers.mutex);
      memcpy(after, l.settings_frame, sizeof(after));
    }
    int other = -1;
    for (int at = 6; at + 4 <= 282; at += 4) {
      if (at != 270 && setting_at(before, at) != setting_at(after, at)) {
        other = at;
      }
    }
    if (other >= 0) {
      write_register(l, REG_BUS_ADDRESS, setting_at(before, other));
      read_back(index, false);
      snprintf(result, sizeof(result), "JK-%02d: не та команда, повернуто як було (%d)", index + 1, other);
    } else if (setting_at(after, 270) == (uint32_t)(index + 1)) {
      snprintf(result, sizeof(result), "JK-%02d: номер на шині %d записано", index + 1, index + 1);
    } else {
      snprintf(result, sizeof(result), "JK-%02d: балансир не прийняв номер", index + 1);
    }
  }
  logging.printf("JK Bluetooth: address of %d: %u -> %u\n", index + 1, (unsigned)setting_at(before, 270),
                 (unsigned)(index + 1));
  JkLock lock(jk_balancers.mutex);
  strlcpy(jk_balancers.address_result, result, sizeof(jk_balancers.address_result));
}

// Writes one setting that isn't as it should be and reads it back: a balancer silently ignores what it doesn't accept.
// True if it did something.
static bool follow_settings(int index) {
  Link& l = links[index];
  enum { NAME, CELLS, START, CURRENT, SWITCH, COUNT };
  static const char* const words[COUNT] = {"name", "cells", "start", "current", "switch"};
  char name[8];
  jk_place_name(index, name, sizeof(name));
  uint32_t want[COUNT] = {};
  bool wrong[COUNT] = {};
  uint8_t reg[COUNT] = {REG_NAME, REG_CELL_COUNT, 0, REG_BALANCE_CURRENT, REG_BALANCING};

  auto look = [&]() {  // With the lock held
    const JkReading& r = jk_balancers.readings[index];
    const JkWanted& w = jk_balancers.wanted;
    wrong[NAME] = strcmp(l.info.name, name) != 0;
    want[CELLS] = jk_balancers.places[index].cells;
    wrong[CELLS] = want[CELLS] != 0 && want[CELLS] != r.set_cells;
    want[START] = w.start_mV;
    wrong[START] = w.start_mV != 0 && w.start_mV != r.start_mV;
    want[CURRENT] = w.balance_mA;
    wrong[CURRENT] = w.balance_mA != 0 && w.balance_mA != r.max_mA;
    want[SWITCH] = w.balancing_on;
    wrong[SWITCH] = w.balancing_on != r.balancing_on;
  };
  bool give = false;
  {
    JkLock lock(jk_balancers.mutex);
    // These registers are known for the JK02 layouts only
    if (!l.info.valid || !jk_balancers.readings[index].has_settings || l.layout == JkProto::JK04 ||
        jkIsBalancerModel(l.info.model) != 1) {
      return false;
    }
    look();
    const uint8_t bit = 1 << index;
    give = jk_balancers.wanted.write_address & bit;
    jk_balancers.wanted.write_address &= ~bit;
    reg[START] = l.layout == JkProto::JK02_24S ? REG_START_24S : REG_START_32S;
  }
  if (give) {
    give_address(index);
    return true;
  }
  for (int i = 0; i < COUNT; i++) {
    if (!wrong[i]) {
      l.tried[i].count = 0;
      continue;
    }
    if (l.tried[i].count > 0 && l.tried[i].value != want[i]) {
      l.tried[i].count = 0;
    }
    if (l.tried[i].count >= 3) {
      continue;  // It doesn't take it
    }
    l.tried[i].value = want[i];
    l.tried[i].count++;
    if (i == NAME) {
      uint8_t request[20];
      jkBuildRename(name, request);
      l.characteristic->writeValue(request, sizeof(request), false);
    } else {
      write_register(l, reg[i], want[i]);
    }
    const bool answered = read_back(index, i == NAME);
    JkLock lock(jk_balancers.mutex);
    look();
    const bool ok = answered && !wrong[i];
    jk_balancers.readings[index].refused = ok ? nullptr : words[i];
    logging.printf("JK Bluetooth: %d %s = %u: %s\n", index + 1, words[i], (unsigned)want[i], ok ? "ok" : "refused");
    return true;
  }
  return false;
}

// ── Connections ──

static void set_problem(int index, const char* problem, int code) {
  JkLock lock(jk_balancers.mutex);
  jk_balancers.readings[index].problem = problem;
  jk_balancers.readings[index].problem_code = code;
}

static bool connect_balancer(int index) {
  Link& l = links[index];
  if (!l.client) {
    l.client = NimBLEDevice::createClient();
    if (!l.client) {
      return false;
    }
    l.client->setConnectTimeout(CONNECT_TIMEOUT_MS);
  }
  // Data every 30-60 ms, lost after 5 s. Every second try leaves Wi-Fi some of the time while it calls the balancer.
  const bool share = l.tries++ % 2 == 0;
  l.client->setConnectionParams(24, 48, 0, 500, share ? 96 : 16, share ? 64 : 16);
  ble_addr_t address;  // Not NimBLEAddress(bytes, type): that one turns the bytes around
  memcpy(address.val, l.address, 6);
  address.type = l.address_type;
  if (!l.client->connect(NimBLEAddress(address))) {
    set_problem(index, "noanswer", l.client->getLastError());
    return false;
  }
  NimBLERemoteService* service = l.client->getService("FFE0");
  NimBLERemoteCharacteristic* characteristic = service ? service->getCharacteristic("FFE1") : nullptr;
  if (!characteristic) {
    set_problem(index, "notjk", l.client->getLastError());
    l.client->disconnect();
    return false;
  }
  {
    JkLock lock(jk_balancers.mutex);
    l.assembler.reset();
    l.layout = JkProto::Unknown;
    l.layout_sure = false;
    l.have_settings = false;
    l.info = JkInfo{};
    l.data_ms = millis();
    jk_balancers.readings[index].has_settings = false;
  }
  const bool subscribed =
      characteristic->subscribe(true, [index](NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
        JkLock lock(jk_balancers.mutex);
        Link& link = links[index];
        const uint32_t now = millis();
        link.data_ms = now;
        if (link.assembler.feed(data, length) == JkAssembler::Result::Good) {
          handle_frame(index, now);
        }
      });
  if (!subscribed) {
    set_problem(index, "noanswer", l.client->getLastError());
    l.client->disconnect();
    return false;
  }
  l.characteristic = characteristic;
  memset(l.tried, 0, sizeof(l.tried));
  ask(l, JK_CMD_DEVICE_INFO);
  vTaskDelay(pdMS_TO_TICKS(400));
  ask(l, JK_CMD_CELL_INFO);
  l.asked_ms = millis();
  l.up = true;
  JkLock lock(jk_balancers.mutex);
  l.connected_ms = millis();
  jk_balancers.readings[index].connected = true;
  jk_balancers.readings[index].problem = nullptr;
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

static void link_down(int index, const char* problem, int code) {
  Link& l = links[index];
  l.up = false;
  l.characteristic = nullptr;
  l.next_try_ms = millis();
  JkLock lock(jk_balancers.mutex);
  JkReading& r = jk_balancers.readings[index];
  r.connected = false;
  r.problem = problem;
  r.problem_code = code;
  r.drops++;
}

// Not the whole board: that would open the contactors at once. All the connections come back within seconds.
static void restart_bluetooth() {
  logging.println("JK Bluetooth: stuck, starting it again");
  for (int i = 0; i < JK_BALANCERS; i++) {
    if (links[i].up) {
      link_down(i, "lost", 0);
    }
    links[i].client = nullptr;  // The library deletes them
  }
  scanning = false;
  NimBLEDevice::deinit(true);
  vTaskDelay(pdMS_TO_TICKS(500));
  init_bluetooth();
}

static void drop_client(Link& l) {
  if (l.client) {
    NimBLEDevice::deleteClient(l.client);  // Disconnects as well
    l.client = nullptr;
    l.characteristic = nullptr;
  }
}

static bool heard(const Link& l, uint32_t now) {
  return l.advert_ms != 0 && now - l.advert_ms < HEARD_MS;
}

// Takes over what the web page changed in the list. False: nothing in this place.
static bool follow_place(int index) {
  Link& l = links[index];
  JkPlace place;
  {
    JkLock lock(jk_balancers.mutex);
    place = jk_balancers.places[index];
  }
  if (l.used == (bool)place.used && (!l.used || memcmp(l.address, place.address, 6) == 0)) {
    return l.used;
  }
  drop_client(l);
  vTaskDelay(pdMS_TO_TICKS(300));  // Let the last callback finish
  JkLock lock(jk_balancers.mutex);
  l = Link{};
  l.used = place.used;
  memcpy(l.address, place.address, 6);
  l.address_type = place.address_type;
  l.retry_ms = RETRY_MIN_MS;
  for (int i = 0; i < jk_balancers.found_count; i++) {  // Just found: no need to listen for it first
    if (memcmp(jk_balancers.found[i].address, l.address, 6) == 0) {
      l.advert_ms = max(millis(), 1UL);
    }
  }
  return l.used;
}

static void run_balancer(int index) {
  Link& l = links[index];
  if (!follow_place(index)) {
    return;
  }
  const uint32_t now = millis();
  if (l.up && !l.client->isConnected()) {
    const int code = l.client->getLastError();
    logging.printf("JK Bluetooth: %d lost, code %d\n", index + 1, code);
    link_down(index, "lost", code);
    return;
  }
  if (!l.up) {
    if ((int32_t)(now - l.next_try_ms) < 0 || scanning || !heard(l, now)) {
      return;
    }
    if (connect_balancer(index)) {
      logging.printf("JK Bluetooth: %d connected\n", index + 1);
      l.retry_ms = RETRY_MIN_MS;
      return;
    }
    if (!wait_until_free()) {
      restart_bluetooth();
    }
    drop_client(l);
    {
      JkLock lock(jk_balancers.mutex);
      l.advert_ms = 0;
    }
    l.next_try_ms = millis() + l.retry_ms;
    l.retry_ms = min(l.retry_ms * 2, RETRY_MAX_MS);
    return;
  }

  if (follow_settings(index)) {
    return;
  }

  const int rssi = l.client->getRssi();
  uint32_t data_ms, cells_ms, connected_ms;
  {
    JkLock lock(jk_balancers.mutex);
    jk_balancers.readings[index].rssi = rssi;
    data_ms = l.data_ms;
    cells_ms = jk_balancers.readings[index].heard_ms;
    connected_ms = l.connected_ms;
  }
  const uint32_t checked = millis();
  if (checked - data_ms > SILENT_MS) {
    l.client->disconnect();
    return;
  }
  const uint32_t since_cells = min(checked - cells_ms, checked - connected_ms);
  if (since_cells > ASK_AGAIN_MS && checked - l.asked_ms > ASK_AGAIN_MS) {
    ask(l, JK_CMD_CELL_INFO);
    l.asked_ms = checked;
  }
}

// Listens for the chosen balancers that aren't connected, until one of them is there
static void listen_for_balancers() {
  static uint32_t next_ms = 0;
  static bool started = false;
  const uint32_t now = millis();
  bool wanted = false;
  bool there = false;
  bool busy = false;
  for (int i = 0; i < JK_BALANCERS; i++) {
    const Link& l = links[i];
    busy = busy || l.up;
    if (l.used && !l.up && (int32_t)(now - l.next_try_ms) >= 0) {
      wanted = true;
      there = there || heard(l, now);
    }
  }
  if (started && (there || !scanning)) {  // Done, or taken over by a search for the page
    started = false;
    if (scanning && listening) {
      stop_scan();
    }
    next_ms = now + (busy && !there ? LISTEN_PAUSE_BUSY_MS : LISTEN_PAUSE_MS);
    if (!there) {
      JkLock lock(jk_balancers.mutex);
      for (int i = 0; i < JK_BALANCERS; i++) {
        if (links[i].used && !links[i].up) {
          jk_balancers.readings[i].problem = "silent";
          jk_balancers.readings[i].problem_code = 0;
        }
      }
    }
  }
  if (wanted && !there && !scanning && (int32_t)(now - next_ms) >= 0) {
    start_scan(LISTEN_MS, false);
    started = scanning;
  }
}

static void bluetooth_task(void*) {
  init_bluetooth();
  for (;;) {
    bool search = false;
    bool added = false;
    {
      JkLock lock(jk_balancers.mutex);
      search = jk_balancers.search_wanted;
      jk_balancers.search_wanted = false;
      for (int i = 0; i < JK_BALANCERS; i++) {
        added = added || (jk_balancers.places[i].used && !links[i].used);
      }
    }
    if (scanning && (search || (added && !listening))) {
      stop_scan();  // It connects only when the search is over
    }
    if (search) {
      {
        JkLock lock(jk_balancers.mutex);
        jk_balancers.found_count = 0;
      }
      start_scan(SEARCH_MS, true);
    }
    listen_for_balancers();
    for (int i = 0; i < JK_BALANCERS; i++) {
      follow_place(i);  // All first: two may have changed places, and only one that is let go can be called
    }
    for (int i = 0; i < JK_BALANCERS; i++) {
      run_balancer(i);
    }
    {
      JkLock lock(jk_balancers.mutex);
      jk_balancers.searching = scanning && !listening;
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

void start_jk_bluetooth() {
  if (links) {
    return;
  }
  links = new Link[JK_BALANCERS]();
  xTaskCreatePinnedToCore(bluetooth_task, "jk_bluetooth", 6144, nullptr, 2, nullptr, esp32hal->WIFICORE());
}

#endif  // JK_BLUETOOTH
