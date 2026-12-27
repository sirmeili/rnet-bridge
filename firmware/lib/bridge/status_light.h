// The status light's rules (issue #28), separated from the LED driver so they can be tested on the
// host. Each tick the device code passes what it sees and writes the returned colour to the LED.
// Pure C++17, no Arduino dependencies.
#pragma once

#include <cstdint>

namespace bridge {

struct Rgb {
  uint8_t r, g, b;
};

// What the bridge sees this tick.
struct StatusSnapshot {
  bool network;    // serving on Ethernet or Wi-Fi
  bool rnet_link;  // the controller answers
  bool client;     // an authorized WebSocket client is connected
};

// What the light can show, highest priority first.
enum class LightState : uint8_t { kNoNetwork, kRnetLinkDown, kNoClient, kAllIsWell };

class StatusLight {
 public:
  // A problem shows only after lasting this long. Recovery shows at once.
  static constexpr uint32_t kProblemDelayMs = 3000;

  // The colour to show now. Call every main loop tick.
  Rgb update(uint32_t now_ms, const StatusSnapshot& s);

 private:
  // One condition's 3 s delay.
  class Problem {
   public:
    // True once the condition has lasted kProblemDelayMs.
    bool update(uint32_t now_ms, bool present);

   private:
    bool present_ = false;
    bool lasted_ = false;  // latched, so a problem older than millis() wrapping round still shows
    uint32_t since_ms_ = 0;
  };

  LightState pick(uint32_t now_ms, const StatusSnapshot& s);

  Problem no_network_;
  Problem link_down_;
  Problem no_client_;
  bool started_ = false;
  LightState shown_ = LightState::kAllIsWell;
  uint32_t cycle_start_ms_ = 0;  // when the shown state's current rhythm cycle began
};

}  // namespace bridge
