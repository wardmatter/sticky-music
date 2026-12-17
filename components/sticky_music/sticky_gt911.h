#pragma once

#include <algorithm>
#include <cstdlib>
#include <driver/gpio.h>
#include "esphome/components/i2c/i2c.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

struct StickyGt911 {
  uint8_t address = 0;
  int max_x = 0, max_y = 0;
  bool pressed = false, moved = false;
  int first_x = 0, first_y = 0, end_x = 0;
  bool cancelled = false;
  uint32_t last_probe = 0, last_report = 0;
  bool reset_complete = false;

  void hold_interrupt_low() {
    gpio_set_level(GPIO_NUM_21, 0);
    gpio_set_direction(GPIO_NUM_21, GPIO_MODE_OUTPUT);
  }

  void release_interrupt() {
    gpio_set_direction(GPIO_NUM_21, GPIO_MODE_INPUT);
    reset_complete = true;
  }

  static int little_endian(const uint8_t *bytes) {
    return bytes[0] | (int(bytes[1]) << 8);
  }

  static bool read(esphome::i2c::I2CBus &bus, uint8_t address, uint16_t reg,
                   uint8_t *data, size_t size) {
    const uint8_t command[] = {uint8_t(reg >> 8), uint8_t(reg)};
    return bus.write(address, command, sizeof(command)) == esphome::i2c::ERROR_OK &&
           bus.read(address, data, size) == esphome::i2c::ERROR_OK;
  }

  void probe(esphome::i2c::I2CBus &bus, uint32_t now) {
    if (now - last_probe < 1000) return;
    last_probe = now;
    for (uint8_t addr : {uint8_t(0x14), uint8_t(0x5d)}) {
      uint8_t switches, resolution[4];
      if (!read(bus, addr, 0x804d, &switches, 1) ||
          !read(bus, addr, 0x8048, resolution, sizeof(resolution))) continue;
      max_x = little_endian(resolution);
      max_y = little_endian(resolution + 2);
      if (max_x < 100 || max_x > 4096 || max_y < 100 || max_y > 4096) {
        // Seeed's Sticky touch example uses the panel's fixed portrait range.
        max_x = 480;
        max_y = 800;
        ESP_LOGI("sticky_touch", "Using Seeed portrait touch bounds");
      }
      address = addr;
      ESP_LOGI("sticky_touch", "GT911 at 0x%02X, native bounds %d x %d", address, max_x, max_y);
      return;
    }
    ESP_LOGW("sticky_touch", "GT911 did not provide usable touch bounds");
  }

  bool finish_tap(int &x, int &y, bool diagnostic) {
    if (!pressed) return false;
    pressed = false;
    if (cancelled || (diagnostic && moved)) return false;
    x = first_x;
    y = first_y;
    if (diagnostic) ESP_LOGD("sticky_touch", "Released portrait tap (%d,%d)", x, y);
    return true;
  }

  bool poll(esphome::i2c::I2CBus &bus, int &x, int &y, bool diagnostic) {
    const uint32_t now = esphome::millis();
    if (!reset_complete) return false;
    if (!address) {
      probe(bus, now);
      return false;
    }
    uint8_t status = 0;
    if (!read(bus, address, 0x814e, &status, 1)) return false;
    if (!(status & 0x80)) return now - last_report > 180 && finish_tap(x, y, diagnostic);
    const uint8_t count = status & 0x0f;
    uint8_t point[8];
    const bool valid = count == 1 && read(bus, address, 0x814f, point, sizeof(point));
    const uint8_t acknowledge[] = {0x81, 0x4e, 0};
    bus.write(address, acknowledge, sizeof(acknowledge));
    if (count == 0) return finish_tap(x, y, diagnostic);
    last_report = now;
    if (!valid) {
      cancelled = true;
      return false;
    }
    const int raw_x = little_endian(point + 1), raw_y = little_endian(point + 3);
    // Seeed's landscape renderer adds a 180-degree framebuffer flip.
    // ESPHome's 90-degree portrait renderer has only the effective axis swap.
    // The resulting portrait transform keeps GT911 X and reverses GT911 Y.
    const int px = std::clamp((raw_x * 479 + max_x / 2) / max_x, 0, 479);
    const int py = 799 - std::clamp((raw_y * 799 + max_y / 2) / max_y, 0, 799);
    end_x=px;
    if (!pressed) {
      cancelled=false;
      pressed = true;
      moved = false;
      first_x = px;
      first_y = py;
      if (diagnostic) ESP_LOGD("sticky_touch", "Contact raw=(%d,%d), portrait=(%d,%d)", raw_x, raw_y, px, py);
    } else if (std::abs(py-first_y)>28) {
      cancelled=true;
    } else if (std::abs(px - first_x) > 24 || std::abs(py - first_y) > 24) {
      moved = true;
    }
    return false;
  }
};

inline StickyGt911 sticky_touch;
