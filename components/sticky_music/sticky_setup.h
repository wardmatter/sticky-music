#pragma once

#include <algorithm>
#include "esp_wifi.h"
#include <cmath>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>
#include "esphome/components/display/display.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/hal.h"

struct StickySetup {
  struct Network { std::string ssid; bool secured; };
  std::vector<Network> networks;
  std::string ssid, password, manual_ssid, message;
  int offset = 0, key_mode = 0;
  bool changing = false;
  bool editing = false, entering_ssid = false, secured = true, scanning = false, connecting = false;
  uint32_t started = 0;
  void scan(esphome::wifi::WiFiComponent &wifi) {
    if (connecting || scanning) return;
    editing = false;
    scanning = true;
    message.clear();
    started = esphome::millis();
    if (wifi.is_connected()) {
      // Keep the current link while the ESPHome scan event handler collects APs.
      if (esp_wifi_scan_start(nullptr, false) != ESP_OK) {
        scanning = false;
        message = "Scan busy. Tap Scan to retry.";
      }
    } else wifi.start_scanning();
  }

  bool tick(esphome::wifi::WiFiComponent &wifi) {
    if (wifi.is_connected() && !changing) {
      const bool changed = connecting || editing || scanning;
      connecting = editing = scanning = false;
      password.clear();
      return changed;
    }
    if (connecting && esphome::millis() - started >= 25000) {
      connecting = false;
      editing = secured;
      message = "Could not join. Check the password or select another network.";
      return true;
    }
    if (editing || connecting || (scanning && esphome::millis() - started < 4000)) return false;
    // Keep rows stationary while the Wi-Fi driver retries in the background.
    if (!scanning && !networks.empty()) return false;
    std::vector<Network> found;
    esphome::wifi::ScanResultsLock lock(&wifi);
    for (const auto &ap : wifi.get_scan_result()) {
      if (ap.get_is_hidden() || ap.get_ssid().empty()) continue;
      std::string name(ap.get_ssid().c_str());
      if (std::none_of(found.begin(), found.end(), [&](const auto &n) {
        return n.ssid == name && n.secured == ap.get_with_auth();
      })) found.push_back({name, ap.get_with_auth()});
    }
    const bool changed = scanning || found.size() != networks.size() ||
      !std::equal(found.begin(), found.end(), networks.begin(), networks.end(),
                  [](const auto &a, const auto &b) { return a.ssid == b.ssid && a.secured == b.secured; });
    scanning = false;
    if (changed) {
      networks = std::move(found);
      offset = std::min(offset, networks.empty() ? 0 : (int(networks.size()) - 1) / 5 * 5);
    }
    return changed;
  }

  void connect(esphome::wifi::WiFiComponent &wifi) {
    const bool hex_key = password.size() == 64 && std::all_of(password.begin(), password.end(), [](char c) {
      return std::isxdigit(static_cast<unsigned char>(c));
    });
    if (secured && (password.size() < 8 || (password.size() == 64 && !hex_key))) {
      message = "Use 8–63 characters or a 64-digit hexadecimal key.";
      return;
    }
    connecting = true;
    message.clear();
    started = esphome::millis();
    changing = false;
    wifi.disable();
    wifi.save_wifi_sta(ssid, password);
    wifi.clear_sta();
    wifi.enable();
  }

};

inline StickySetup setup_ui;
