#pragma once
#include <driver/gpio.h>
#include <esp_sleep.h>

// Seeed reTerminal Sticky, Arduino Interaction and Low Power, EXT1 example.
// Keep both board supply latches asserted even when USB is disconnected.
namespace sticky_sleep {
constexpr gpio_num_t power[] = {GPIO_NUM_45, GPIO_NUM_46};
constexpr gpio_num_t peripherals[] = {GPIO_NUM_47, GPIO_NUM_42, GPIO_NUM_41, GPIO_NUM_38, GPIO_NUM_48};
constexpr gpio_num_t key = GPIO_NUM_4;

inline bool waking_from_key=false;
inline void resume() {
  waking_from_key=esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_EXT1;
  for (auto pin : power) {
    gpio_set_level(pin, 1);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
  }
  gpio_deep_sleep_hold_dis();
  for (auto pin : power) gpio_hold_dis(pin);
  for (auto pin : peripherals) gpio_hold_dis(pin);
  gpio_hold_dis(key);
}

inline void enter() {
  if (!gpio_get_level(key)) return;
  if (esp_sleep_enable_ext1_wakeup_io(1ULL << key, ESP_EXT1_WAKEUP_ANY_LOW) != ESP_OK) return;
  esphome::global_preferences->sync();
  for (auto pin : power) gpio_hold_en(pin);
  for (auto pin : peripherals) {
    gpio_set_level(pin, 0);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    gpio_hold_en(pin);
  }
  gpio_hold_en(key);
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_start();
}
}
