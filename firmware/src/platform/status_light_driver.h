// Writes the status light's colour to its WS2812 LED (docs/hardware.md). The rules are in
// bridge::StatusLight. The LED is optional: with none fitted, the writes go nowhere.
#pragma once

#include <Arduino.h>

#include "config.h"
#include "status_light.h"

class StatusLightDriver {
 public:
  static constexpr uint32_t kMinWriteIntervalMs = 20;

  // Call every main loop tick. Writes only a changed colour, and at most every
  // kMinWriteIntervalMs; a change that comes sooner goes out on a later tick.
  void show(bridge::Rgb c, uint32_t now_ms) {
    if (written_ && (same(c, last_) || now_ms - last_write_ms_ < kMinWriteIntervalMs)) {
      return;
    }
    show_now(c, now_ms);
  }

  // Writes the colour whatever was written last. For use just before something blocks the main
  // loop, when there is no later tick for show() to catch up on.
  void show_now(bridge::Rgb c, uint32_t now_ms) {
    written_ = true;
    last_ = c;
    last_write_ms_ = now_ms;
    // Waits for the 24 bits to go out, about 30 us. Takes R, G, B and sends the LED's G, R, B.
    neopixelWrite(config::kStatusLightPin, c.r, c.g, c.b);
  }

 private:
  static bool same(bridge::Rgb a, bridge::Rgb b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
  }

  bool written_ = false;  // the first write always goes out: the LED keeps its colour through a reset
  bridge::Rgb last_{0, 0, 0};
  uint32_t last_write_ms_ = 0;
};
