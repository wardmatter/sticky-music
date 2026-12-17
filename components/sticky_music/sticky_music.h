#pragma once
#include "esphome/core/component.h"
#include "sticky_gt911.h"
#include "sticky_ma.h"
#include "sticky_sleep.h"

namespace esphome::sticky_music {
class StickyMusic final : public Component {
 public:
  void setup() override {
    ui.init_keys();
    sticky_ma.setup();
  }
  float get_setup_priority() const override { return setup_priority::LATE; }
};
}  // namespace esphome::sticky_music
