// Sends the pages of screen.cpp to an I2C-connected 128x64
// OLED display based on the SSD1306 / SSD1309 driver.

#include "../../datalayer/datalayer.h"
#include "../hal/hal.h"
#include "../hal/i2c_bus.h"
#ifdef HW_UNIFIED_S3
#include "../hal/board_config.h"
#endif
#include "../network/network_status.h"
#include "../utils/events.h"
#include "../utils/logging.h"
#ifdef HW_LILYGO2CAN
#include "../../shunt/Shunt.h"
#endif
#include "screen.h"
#include "screen_data.h"
#include "ssd130x_init.h"

#include "Arduino.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#define I2C_MASTER_FREQ_HZ 400000  // 400 kHz; reliable for SSD1306 and SSD1309

static constexpr uint8_t CONTRAST_FULL = 0xcf;  // As in the init sequence
static constexpr uint8_t CONTRAST_DIMMED = 0x30;

i2c_master_bus_handle_t bus_handle;
i2c_master_dev_handle_t dev_handle;
bool display_initialized = false;
unsigned long lastUpdateMillis = 0;

static esp_err_t i2c_write(const uint8_t* data, size_t len) {
  return i2c_master_transmit(dev_handle, data, len, 1000 / portTICK_PERIOD_MS);
}

static bool i2c_data(const uint8_t* data, size_t len) {
  uint8_t write_buf[1 + ScreenCanvas::WIDTH];
  if (len > ScreenCanvas::WIDTH) {
    return false;
  }
  write_buf[0] = 0x40;  // Control byte 0x40 for data
  memcpy(&write_buf[1], data, len);
  return i2c_write(write_buf, len + 1) == ESP_OK;
}

static void set_ram_pointer(int x, int y) {
  uint8_t cmd[] = {
      0x80, (uint8_t)(0x00 | (x & 0x0F)),         // Set lower column address
      0x80, (uint8_t)(0x10 | ((x >> 4) & 0x0F)),  // Set higher column address
      0x00, (uint8_t)(0xB0 | (y & 0x0F)),         // Set page address
  };
  i2c_write(cmd, sizeof(cmd));
}

static void clear() {
  uint8_t blank[128] = {
      0,
  };
  for (int i = 0; i < 8; i++) {
    set_ram_pointer(0, i);
    i2c_data(blank, sizeof(blank));
  }
}

#ifdef HW_UNIFIED_S3
// The display's address: the one the board config gives, if a display answers
// there, or else the first of 0x3C and 0x3D that answers, as the other boards
// look. 0, having logged where it looked, when none does.
static uint16_t find_display_address() {
  const uint16_t configured = board_config.display_address;
  if (configured != 0) {
    if (i2c_master_probe(bus_handle, configured, 100) != ESP_OK) {
      logging.printf("Failed to find I2C Display at 0x%02X\n", configured);
      return 0;
    }
    return configured;
  }
  const bool ack_3c = i2c_master_probe(bus_handle, SSD130X_I2C_ADDR_PRIMARY, 100) == ESP_OK;
  const bool ack_3d = ack_3c ? false : (i2c_master_probe(bus_handle, SSD130X_I2C_ADDR_ALTERNATE, 100) == ESP_OK);
  const uint16_t addr = ssd130x_select_i2c_address(ack_3c, ack_3d);
  if (addr == 0) {
    logging.printf("Failed to find I2C Display at 0x3C/0x3D\n");
  }
  return addr;
}
#endif

void init_display() {
#ifdef HW_LILYGO2CAN
  if (user_selected_shunt_type == ShuntType::Qnhck2_16) {
    return;  // This current sensor is read on the display's SDA pin
  }
#endif
  auto display_sda = esp32hal->DISPLAY_SDA_PIN();
  auto display_scl = esp32hal->DISPLAY_SCL_PIN();

  if (display_sda == GPIO_NUM_NC || display_scl == GPIO_NUM_NC) {
    return;
  }

#ifdef HW_UNIFIED_S3
  // The board config may put other I2C devices on the display's pins, so the
  // display joins the bus they share instead of claiming the pins for its own.
  bus_handle = shared_i2c_bus(display_sda, display_scl);
  if (bus_handle == nullptr) {
    logging.printf("Failed to create I2C bus for Display\n");
    return;
  }
#else
  if (!esp32hal->alloc_pins("I2C Display", display_sda, display_scl)) {
    logging.printf("Failed to allocate pins for I2C Display\n");
    return;
  }

  i2c_master_bus_config_t bus_config = {
      .i2c_port = -1,  // autoselect
      .sda_io_num = display_sda,
      .scl_io_num = display_scl,
      .clk_source = I2C_CLK_SRC_DEFAULT,
      .glitch_ignore_cnt = 7,
      .intr_priority = 0,
      .trans_queue_depth = 0,
      .flags =
          {
              .enable_internal_pullup = true,
              .allow_pd = false,
          },
  };
  if (i2c_new_master_bus(&bus_config, &bus_handle) != ESP_OK) {
    logging.printf("Failed to create I2C bus for Display\n");
    return;
  }
#endif  // HW_UNIFIED_S3

#ifdef HW_UNIFIED_S3
  const uint16_t addr = find_display_address();
  if (addr == 0) {
    return;  // find_display_address() logged where it looked
  }
#else
  // Common OLED addresses: 0x3C default, 0x3D if the address jumper is set.
  const bool ack_3c = i2c_master_probe(bus_handle, SSD130X_I2C_ADDR_PRIMARY, 100) == ESP_OK;
  const bool ack_3d = ack_3c ? false : (i2c_master_probe(bus_handle, SSD130X_I2C_ADDR_ALTERNATE, 100) == ESP_OK);
  const uint16_t addr = ssd130x_select_i2c_address(ack_3c, ack_3d);
  if (addr == 0) {
    logging.printf("Failed to find I2C Display at 0x3C/0x3D\n");
    return;
  }
#endif

  i2c_device_config_t dev_config = {
      .dev_addr_length = I2C_ADDR_BIT_LEN_7,
      .device_address = addr,
#ifdef HW_UNIFIED_S3
      .scl_speed_hz = board_config.display_i2c_hz,
#else
      .scl_speed_hz = I2C_MASTER_FREQ_HZ,
#endif
      .scl_wait_us = 0,
      .flags = {},
  };
  if (i2c_master_bus_add_device(bus_handle, &dev_config, &dev_handle) != ESP_OK) {
    logging.printf("Failed to add I2C Display device\n");
    return;
  }

  // Init sequence shared by 128x64 SSD1306 and SSD1309 panels.
  uint8_t buf[sizeof(SSD130X_INIT_SEQUENCE) * 2];
  for (size_t i = 0; i < sizeof(SSD130X_INIT_SEQUENCE); i++) {
    buf[i * 2] = 0x80;  // Control byte for command
    buf[i * 2 + 1] = SSD130X_INIT_SEQUENCE[i];
  }
  if (i2c_write(buf, sizeof(buf)) != ESP_OK) {
    logging.printf("Failed to initialize I2C Display\n");
    return;
  }
#ifdef HW_UNIFIED_S3
  if (board_config.display_rotate_180) {
    // Undoes the init sequence's mirroring in both directions, which turns the
    // picture round for a panel mounted upside down.
    const uint8_t rotate[] = {0x80, 0xa0, 0x80, 0xc0};  // seg remap = 0, com scan = inc
    i2c_write(rotate, sizeof(rotate));
  }
#endif

  clear();
  display_initialized = true;
}

static void set_contrast(uint8_t contrast) {
  const uint8_t cmd[] = {0x80, 0x81, 0x80, contrast};
  i2c_write(cmd, sizeof(cmd));
}

static void collect_network(ScreenData& data) {
  if (!network_connected()) {
    return;
  }
  snprintf(data.address, sizeof(data.address), "%s", network_localIP().toString().c_str());
  const int rssi = WiFi.RSSI();
  data.signal = rssi >= -55 ? 4 : (rssi >= -67 ? 3 : (rssi >= -75 ? 2 : 1));
}

void update_display() {
  if (!display_initialized) {
    return;
  }

  // We update the display every 500ms
  auto currentMillis = millis();
  if (currentMillis - lastUpdateMillis < 500) {
    return;
  }
  lastUpdateMillis = currentMillis;

  static ScreenData data;
  static ScreenCanvas canvas;
  static ScreenCanvas shown;  // Cleared by init_display()
  static bool dimmed = false;

  const uint64_t now_ms = millis64();
  collect_screen_data(data, now_ms);
  collect_network(data);
  draw_screen(canvas, data, now_ms / 1000);

  if (screen_dimmed(data) != dimmed) {
    dimmed = !dimmed;
    set_contrast(dimmed ? CONTRAST_DIMMED : CONTRAST_FULL);
  }
  for (int page = 0; page < ScreenCanvas::HEIGHT / 8; page++) {
    if (memcmp(canvas.pages[page], shown.pages[page], ScreenCanvas::WIDTH) == 0) {
      continue;
    }
    set_ram_pointer(0, page);
    if (!i2c_data(canvas.pages[page], ScreenCanvas::WIDTH)) {
      return;  // Stays different, so it is sent again the next time
    }
    memcpy(shown.pages[page], canvas.pages[page], ScreenCanvas::WIDTH);
  }
}
