// USB serial front end for the engine: prints zone state when it changes, link
// changes and periodic stats, and accepts typed commands that go through the engine's queue. For
// debugging without the network API. Type `help` for the command list.
#pragma once

#include <Arduino.h>

#include "rnet_engine.h"
#include "status_light.h"
#include "zone_model.h"

class UsbCli {
 public:
  // Command ids carry `id_bit`, so main can route engine results back here (on_result).
  UsbCli(Print& out, Stream& in, rnet::Engine& engine, const rnet::ZoneModel& model,
         bridge::StatusLight& status_light, uint32_t id_bit);

  void begin();
  // Prints extra status lines for the `net` command (the network lives outside the CLI).
  void set_status_hook(void (*hook)(Print& out)) { status_hook_ = hook; }
  // Starts a debug Wi-Fi scan for the `wifiscan` command.
  void set_scan_hook(void (*hook)(Print& out)) { scan_hook_ = hook; }
  // Starts a debug test AP for the `aptest <channel>` command.
  void set_aptest_hook(void (*hook)(Print& out, int channel)) { aptest_hook_ = hook; }
  // Call every loop(), after Engine::tick(), with the zones and link change taken from the model
  // and engine this tick. Never blocks.
  void poll(uint32_t now_ms, uint8_t changed_zones, bool link_changed);
  void on_result(const rnet::CommandResult& r);

 private:
  static constexpr size_t kLineMax = 80;
  static constexpr uint32_t kStatsIntervalMs = 30000;

  void read_input();
  void execute(char* line);
  void submit(rnet::CommandType type, uint8_t zone, int16_t value,
              rnet::ZoneParam param = rnet::ZoneParam::kBass);
  void print_zone(uint8_t zone);
  void print_link();
  void print_stats();
  void print_help();
  // The `led` command: previews a status light state. `state` is null if none was typed.
  void preview_light(const char* state);

  Print& out_;
  Stream& in_;
  rnet::Engine& engine_;
  const rnet::ZoneModel& model_;
  bridge::StatusLight& status_light_;
  uint32_t id_bit_;
  void (*status_hook_)(Print& out) = nullptr;
  void (*scan_hook_)(Print& out) = nullptr;
  void (*aptest_hook_)(Print& out, int channel) = nullptr;

  char line_[kLineMax];
  size_t line_len_ = 0;
  uint32_t next_id_ = 1;
  uint32_t now_ms_ = 0;
  uint32_t last_stats_ms_ = 0;
};
