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
  bool portal = false;  // the setup portal is open or opening
  bool restarting = false;       // a restart is planned, or work that ends in one is blocking
  bool uploading = false;        // an accepted firmware upload is in progress. False once it fails
  uint32_t upload_progress = 0;  // changes whenever the upload receives data
};

// What the light can show, highest priority first.
enum class LightState : uint8_t {
  kUpdating,  // or restarting
  kPortalOpen,
  kStarting,
  kNoNetwork,
  kRnetLinkDown,
  kNoClient,
  kAllIsWell
};

class StatusLight {
 public:
  // A problem shows only after lasting this long. Recovery shows at once.
  static constexpr uint32_t kProblemDelayMs = 3000;
  // Starting ends this long after the first update(), if not everything has come up by then.
  static constexpr uint32_t kStartingMs = 15000;

  // An upload that receives no data for this long stops showing.
  static constexpr uint32_t kUploadStalledMs = 10000;

  // The colour to show now. Call once early at boot, then every main loop tick.
  Rgb update(uint32_t now_ms, const StatusSnapshot& s);

  // Holds `state`'s light over everything from the next update(), whatever the bridge's real state.
  void preview(LightState state);
  // Shows the real state again, which has been tracked all along.
  void end_preview();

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

  // An upload in progress, until it has had no data for kUploadStalledMs.
  class Upload {
   public:
    // True while the upload is live.
    bool update(uint32_t now_ms, bool uploading, uint32_t progress);

   private:
    bool uploading_ = false;
    bool stalled_ = false;  // latched until data arrives, so millis() wrapping round can't undo it
    uint32_t progress_ = 0;
    uint32_t last_data_ms_ = 0;
  };

  bool still_starting(uint32_t now_ms, const StatusSnapshot& s);
  LightState pick(uint32_t now_ms, const StatusSnapshot& s);

  Upload upload_;
  Problem no_network_;
  Problem rnet_down_;
  Problem no_client_;
  bool updated_ = false;   // update() has been called
  bool previewing_ = false;
  LightState preview_ = LightState::kAllIsWell;  // while previewing_
  bool starting_ = true;  // latched off, so it doesn't return until the next boot
  uint32_t boot_ms_ = 0;
  LightState shown_ = LightState::kStarting;
  uint32_t cycle_start_ms_ = 0;  // when the shown state's current rhythm cycle began
};

}  // namespace bridge
