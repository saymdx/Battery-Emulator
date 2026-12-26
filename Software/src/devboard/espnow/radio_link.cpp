#include "radio_link.h"

#include <esp_random.h>
#include <string.h>
#include "../../battery/Battery.h"
#include "../../inverter/InverterProtocol.h"
#include "../utils/events.h"

RadioLink radio_link;
char user_selected_radio_code[33] = "";
bool radio_remote_stop = false;

extern const char* version_number;

static constexpr uint8_t MAGIC_0 = 'B';
static constexpr uint8_t MAGIC_1 = 'L';  // 'E' is the telemetry in espnow.h
static constexpr uint8_t PROTOCOL = 1;   // Another number: the boards don't understand each other
static constexpr size_t SIGNATURE = 8;
static constexpr uint32_t RECENT_MS = 10000;

enum Kind : uint8_t { BATTERY = 1, INVERTER = 2, CELLS = 3 };

struct __attribute__((packed)) Header {
  uint8_t magic[2];
  uint8_t protocol;
  uint8_t kind;
  uint16_t version;  // Of the firmware
  uint32_t session;
  uint32_t challenge;
  uint32_t echo;  // Of the last challenge from the other board
  uint32_t counter;
};
static_assert(sizeof(Header) == 22, "The boards have to agree on it");
static_assert(sizeof(RadioBatteryData) == 49, "The boards have to agree on it");
static_assert(sizeof(Header) + sizeof(RadioBatteryData) + SIGNATURE <= RadioLink::MAX_FRAME, "Too long");

// First cell, number of cells, voltages
static constexpr size_t CELLS_HEAD = 2;
static_assert(sizeof(Header) + CELLS_HEAD + RadioLink::CELLS_IN_FRAME * 2 + SIGNATURE <= RadioLink::MAX_FRAME,
              "Too long");

// SipHash-2-4 by J.-P. Aumasson and D. J. Bernstein, made for keyed checksums of short messages
static uint64_t rotl(uint64_t x, int b) {
  return (x << b) | (x >> (64 - b));
}

uint64_t siphash(const uint64_t key[2], const uint8_t* data, size_t length) {
  uint64_t v0 = key[0] ^ 0x736f6d6570736575ULL;
  uint64_t v1 = key[1] ^ 0x646f72616e646f6dULL;
  uint64_t v2 = key[0] ^ 0x6c7967656e657261ULL;
  uint64_t v3 = key[1] ^ 0x7465646279746573ULL;
  auto round = [&]() {
    v0 += v1;
    v1 = rotl(v1, 13) ^ v0;
    v0 = rotl(v0, 32);
    v2 += v3;
    v3 = rotl(v3, 16) ^ v2;
    v0 += v3;
    v3 = rotl(v3, 21) ^ v0;
    v2 += v1;
    v1 = rotl(v1, 17) ^ v2;
    v2 = rotl(v2, 32);
  };
  uint64_t word = 0;
  for (size_t i = 0; i < length; i++) {
    word |= (uint64_t)data[i] << (8 * (i % 8));
    if (i % 8 == 7) {
      v3 ^= word;
      round();
      round();
      v0 ^= word;
      word = 0;
    }
  }
  word |= (uint64_t)length << 56;
  v3 ^= word;
  round();
  round();
  v0 ^= word;
  v2 ^= 0xff;
  for (int i = 0; i < 4; i++) {
    round();
  }
  return v0 ^ v1 ^ v2 ^ v3;
}

using Lock = std::lock_guard<std::mutex>;

// A frame may come in just after the caller read the time
static uint64_t since(uint64_t then_ms, uint64_t now_ms) {
  return now_ms > then_ms ? now_ms - then_ms : 0;
}

void RadioLink::begin(RadioRole role, const char* code, uint16_t version, uint32_t session, uint32_t (*random)()) {
  Lock lock(mutex_);
  const size_t length = strlen(code);
  role_ = role;
  has_code_ = length >= MIN_CODE;
  static constexpr uint64_t FIRST[2] = {0x426174746572790aULL, 1};
  static constexpr uint64_t SECOND[2] = {0x426174746572790aULL, 2};
  key_[0] = siphash(FIRST, reinterpret_cast<const uint8_t*>(code), length);
  key_[1] = siphash(SECOND, reinterpret_cast<const uint8_t*>(code), length);
  version_ = version;
  random_ = random;
  session_ = session;
  challenge_ = random();
  counter_ = 0;
  their_session_ = their_challenge_ = their_counter_ = 0;
  filled_ = ever_ = foreign_ = different_ = false;
}

uint64_t RadioLink::signature(const uint8_t* frame, size_t length) const {
  return siphash(key_, frame, length);
}

void RadioLink::sign(uint8_t* frame, size_t length) const {
  const uint64_t mark = signature(frame, length);
  memcpy(frame + length, &mark, SIGNATURE);
}

void RadioLink::set(const RadioBatteryData& data) {
  Lock lock(mutex_);
  battery_ = data;
  filled_ = true;
}

void RadioLink::set(const RadioInverterData& data) {
  Lock lock(mutex_);
  inverter_ = data;
  filled_ = true;
}

bool RadioLink::get(RadioBatteryData& data) const {
  Lock lock(mutex_);
  data = battery_;
  return ever_;
}

bool RadioLink::get(RadioInverterData& data) const {
  Lock lock(mutex_);
  data = inverter_;
  return ever_;
}

bool RadioLink::alive(uint64_t now_ms) const {
  Lock lock(mutex_);
  return ever_ && since(last_ms_, now_ms) < LOST_MS;
}

bool RadioLink::ever() const {
  Lock lock(mutex_);
  return ever_;
}

uint64_t RadioLink::age_ms(uint64_t now_ms) const {
  Lock lock(mutex_);
  return since(last_ms_, now_ms);
}

int8_t RadioLink::rssi() const {
  Lock lock(mutex_);
  return rssi_;
}

bool RadioLink::other_code(uint64_t now_ms) const {
  Lock lock(mutex_);
  return foreign_ && since(foreign_ms_, now_ms) < RECENT_MS;
}

bool RadioLink::other_version(uint64_t now_ms) const {
  Lock lock(mutex_);
  return different_ && since(different_ms_, now_ms) < RECENT_MS;
}

void RadioLink::put_cells_to(uint16_t* cells_mV, uint8_t cells_max) {
  Lock lock(mutex_);
  cells_mV_ = cells_mV;
  cells_max_ = cells_max;
}

size_t RadioLink::header(uint8_t* frame, uint8_t kind) {
  const Header head = {{MAGIC_0, MAGIC_1}, PROTOCOL,         kind,      version_, session_,
                       challenge_,         their_challenge_, ++counter_};
  memcpy(frame, &head, sizeof(head));
  return sizeof(head);
}

size_t RadioLink::build(uint8_t* frame) {
  Lock lock(mutex_);
  if (role_ == RadioRole::None || !has_code_ || !filled_) {
    return 0;
  }
  size_t length;
  if (role_ == RadioRole::AtBattery) {
    length = header(frame, BATTERY);
    memcpy(frame + length, &battery_, sizeof(battery_));
    length += sizeof(battery_);
  } else {
    length = header(frame, INVERTER);
    memcpy(frame + length, &inverter_, sizeof(inverter_));
    length += sizeof(inverter_);
  }
  sign(frame, length);
  return length + SIGNATURE;
}

size_t RadioLink::build_cells(uint8_t* frame, const uint16_t* cells_mV, uint8_t cells, uint8_t first) {
  Lock lock(mutex_);
  if (role_ != RadioRole::AtBattery || !has_code_ || first >= cells) {
    return 0;
  }
  const uint8_t count = cells - first > CELLS_IN_FRAME ? CELLS_IN_FRAME : cells - first;
  size_t length = header(frame, CELLS);
  frame[length++] = first;
  frame[length++] = count;
  memcpy(frame + length, cells_mV + first, count * 2);
  length += count * 2;
  sign(frame, length);
  return length + SIGNATURE;
}

void RadioLink::receive(const uint8_t* frame, size_t length, int8_t rssi, uint64_t now_ms) {
  Lock lock(mutex_);
  if (role_ == RadioRole::None || !has_code_ || length < sizeof(Header) + SIGNATURE || length > MAX_FRAME ||
      frame[0] != MAGIC_0 || frame[1] != MAGIC_1) {
    return;
  }
  Header head;
  memcpy(&head, frame, sizeof(head));
  const bool from_battery = head.kind == BATTERY || head.kind == CELLS;
  if (from_battery != (role_ == RadioRole::AtInverter)) {
    return;  // Another board of the same kind
  }
  const size_t signed_length = length - SIGNATURE;
  uint64_t mark;
  memcpy(&mark, frame + signed_length, SIGNATURE);
  if (mark != signature(frame, signed_length)) {
    foreign_ = true;
    foreign_ms_ = now_ms;
    return;
  }
  different_ = head.protocol != PROTOCOL || head.version != version_;
  different_ms_ = now_ms;
  if (head.protocol != PROTOCOL) {
    return;
  }

  if (head.session != their_session_) {
    // It has started again, or somebody plays back what was said before that. Only the board itself knows my new number
    their_session_ = head.session;
    their_counter_ = 0;
    challenge_ = random_();
  }
  if (head.counter <= their_counter_) {
    return;
  }
  if (head.echo != challenge_) {
    their_challenge_ = head.challenge;
    return;
  }
  their_challenge_ = head.challenge;
  their_counter_ = head.counter;

  const uint8_t* body = frame + sizeof(Header);
  const size_t body_length = signed_length - sizeof(Header);
  if (head.kind == BATTERY && body_length == sizeof(battery_)) {
    memcpy(&battery_, body, sizeof(battery_));
  } else if (head.kind == INVERTER && body_length == sizeof(inverter_)) {
    memcpy(&inverter_, body, sizeof(inverter_));
  } else {
    if (head.kind == CELLS && body_length >= CELLS_HEAD && body_length == CELLS_HEAD + body[1] * 2u && cells_mV_ &&
        body[0] + body[1] <= cells_max_) {
      memcpy(cells_mV_ + body[0], body + CELLS_HEAD, body[1] * 2);
    }
    return;
  }
  ever_ = true;
  last_ms_ = now_ms;
  rssi_ = rssi;
}

uint8_t RadioChannelSearch::next(RadioRole role, bool may, bool heard, uint8_t channel, uint64_t now_ms) {
  static constexpr uint32_t PATIENCE_MS = 15000;  // Longer than LOST_MS
  // Quickly through all channels while the other one stays on one
  static constexpr uint32_t QUICK_MS = 1200;
  static constexpr uint32_t SLOW_MS = QUICK_MS * (CHANNELS + 2);
  if (!may || heard) {
    since_ms_ = now_ms;
    searching_ = false;
    return 0;
  }
  const uint32_t wait_ms = role == RadioRole::AtInverter ? (searching_ ? SLOW_MS : PATIENCE_MS + SLOW_MS)
                                                         : (searching_ ? QUICK_MS : PATIENCE_MS);
  if (now_ms - since_ms_ < wait_ms) {
    return 0;
  }
  since_ms_ = now_ms;
  searching_ = true;
  return channel >= CHANNELS ? 1 : channel + 1;
}

RadioRole selected_radio_role() {
  const bool battery_far = user_selected_battery_type == BatteryType::RadioLink;
  const bool inverter_far = user_selected_inverter_protocol == InverterProtocolType::RadioLink;
  return battery_far == inverter_far ? RadioRole::None : battery_far ? RadioRole::AtInverter : RadioRole::AtBattery;
}

void init_radio_link() {
  // A number for the version is enough to see that two differ
  uint16_t version = 5381;
  for (const char* c = version_number; *c; c++) {
    version = version * 33 + (uint8_t)*c;
  }
  radio_link.begin(selected_radio_role(), user_selected_radio_code, version, esp_random(), esp_random);
}

void report_radio_link(uint64_t now_ms) {
  // After a start both need their time, and to find the channel
  static constexpr uint64_t START_MS = 60000;
  const bool lost = !radio_link.alive(now_ms) && (radio_link.ever() || now_ms > START_MS);
  set_or_clear_event(EVENT_RADIO_LINK_LOST, lost, radio_link.ready() ? 0 : 1);
}
