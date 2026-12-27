#include "status_light.h"

namespace bridge {

namespace {

// Tuning, to match to the light pipe in the finished case. Every state needs its own colour and its
// own rhythm, because some people can't tell the colours apart.

// Peak brightness, of 255.
constexpr uint8_t kDimBrightness = 24;     // all is well
constexpr uint8_t kBrightBrightness = 96;  // everything else
constexpr uint8_t kBreatheFloor = 4;       // the breathe's lowest point: it never goes out

constexpr Rgb kPurple{160, 0, 255};
constexpr Rgb kBlue{0, 0, 255};
constexpr Rgb kWhite{255, 255, 255};
constexpr Rgb kRed{255, 0, 0};
constexpr Rgb kAmber{255, 90, 0};
constexpr Rgb kCyan{0, 255, 255};
constexpr Rgb kGreen{0, 255, 0};

// No rhythm flashes more than 3 times in any second, the usual limit for photosensitive epilepsy.
constexpr uint32_t kDoubleBlinkPeriodMs = 2000;
constexpr uint32_t kDoubleBlinkLitMs = 150;  // each flash, and the gap between the two
constexpr uint32_t kPulsePeriodMs = 800;
constexpr uint32_t kFastBlinkPeriodMs = 400;
constexpr uint32_t kFastBlinkLitMs = 200;
constexpr uint32_t kSlowBlinkPeriodMs = 2000;
constexpr uint32_t kSlowBlinkLitMs = 1000;
constexpr uint32_t kFlashPeriodMs = 2000;
constexpr uint32_t kFlashLitMs = 100;
constexpr uint32_t kBreathePeriodMs = 4000;
constexpr uint32_t kSteadyPeriodMs = 1000;  // never seen: steady looks the same all through

enum class Rhythm : uint8_t { kSteady, kBlink, kDoubleBlink, kPulse, kBreathe };

struct Look {
  Rgb colour;
  uint8_t brightness;
  Rhythm rhythm;
  uint32_t period_ms;
  uint32_t lit_ms;  // each flash, for the blinks only
};

constexpr Look look_of(LightState state) {
  switch (state) {
    case LightState::kUpdating:
      // Steady, because an upload or a restart can block the main loop: nothing could animate it.
      return {kPurple, kBrightBrightness, Rhythm::kSteady, kSteadyPeriodMs, 0};
    case LightState::kPortalOpen:
      return {kBlue, kBrightBrightness, Rhythm::kDoubleBlink, kDoubleBlinkPeriodMs,
              kDoubleBlinkLitMs};
    case LightState::kStarting:
      return {kWhite, kBrightBrightness, Rhythm::kPulse, kPulsePeriodMs, 0};
    case LightState::kNoNetwork:
      return {kRed, kBrightBrightness, Rhythm::kBlink, kFastBlinkPeriodMs, kFastBlinkLitMs};
    case LightState::kRnetLinkDown:
      return {kAmber, kBrightBrightness, Rhythm::kBlink, kSlowBlinkPeriodMs, kSlowBlinkLitMs};
    case LightState::kNoClient:
      return {kCyan, kBrightBrightness, Rhythm::kBlink, kFlashPeriodMs, kFlashLitMs};
    case LightState::kAllIsWell:
      break;
  }
  return {kGreen, kDimBrightness, Rhythm::kBreathe, kBreathePeriodMs, 0};
}

// Brightness at `phase_ms` into a cycle. Every rhythm starts lit, so a new state shows at once.
uint8_t level_at(const Look& look, uint32_t phase_ms) {
  if (look.rhythm == Rhythm::kSteady) {
    return look.brightness;
  }
  if (look.rhythm == Rhythm::kBlink) {
    return phase_ms < look.lit_ms ? look.brightness : 0;
  }
  if (look.rhythm == Rhythm::kDoubleBlink) {
    const uint32_t slot = phase_ms / look.lit_ms;  // lit, gap, lit, then dark
    return slot == 0 || slot == 2 ? look.brightness : 0;
  }
  // Fade from the peak down to the floor and back. A pulse goes right out, a breathe doesn't.
  const uint8_t floor = look.rhythm == Rhythm::kBreathe ? kBreatheFloor : 0;
  const uint32_t half = look.period_ms / 2;
  const uint32_t from_floor = phase_ms < half ? half - phase_ms : phase_ms - half;
  const uint32_t range = look.brightness - floor;
  return static_cast<uint8_t>(floor + range * from_floor / half);
}

uint8_t scale(uint8_t channel, uint8_t level) {
  return static_cast<uint8_t>(channel * level / 255);
}

}  // namespace

bool StatusLight::Problem::update(uint32_t now_ms, bool present) {
  if (!present) {
    present_ = false;
    lasted_ = false;
    return false;
  }
  if (!present_) {
    present_ = true;
    since_ms_ = now_ms;
  }
  if (now_ms - since_ms_ >= kProblemDelayMs) {
    lasted_ = true;
  }
  return lasted_;
}

bool StatusLight::Upload::update(uint32_t now_ms, bool uploading, uint32_t progress) {
  if (uploading && (!uploading_ || progress != progress_)) {
    stalled_ = false;
    last_data_ms_ = now_ms;
  }
  uploading_ = uploading;
  progress_ = progress;
  if (uploading && now_ms - last_data_ms_ >= kUploadStalledMs) {
    stalled_ = true;
  }
  return uploading && !stalled_;
}

bool StatusLight::still_starting(uint32_t now_ms, const StatusSnapshot& s) {
  const bool all_up = s.network && s.rnet_link && s.client;
  if (all_up || now_ms - boot_ms_ >= kStartingMs) {
    starting_ = false;
  }
  return starting_;
}

LightState StatusLight::pick(uint32_t now_ms, const StatusSnapshot& s) {
  // Update every timer first: a problem hidden behind a higher state still counts its 3 s.
  const bool uploading = upload_.update(now_ms, s.uploading, s.upload_progress);
  const bool starting = still_starting(now_ms, s);
  const bool no_network = no_network_.update(now_ms, !s.network);
  const bool rnet_down = rnet_down_.update(now_ms, !s.rnet_link);
  const bool no_client = no_client_.update(now_ms, !s.client);
  if (s.restarting || uploading) {
    return LightState::kUpdating;
  }
  if (s.portal) {
    return LightState::kPortalOpen;
  }
  if (starting) {
    return LightState::kStarting;
  }
  if (no_network) {
    return LightState::kNoNetwork;
  }
  if (rnet_down) {
    return LightState::kRnetLinkDown;
  }
  if (no_client) {
    return LightState::kNoClient;
  }
  return LightState::kAllIsWell;
}

void StatusLight::preview(LightState state) {
  previewing_ = true;
  preview_ = state;
}

void StatusLight::end_preview() { previewing_ = false; }

Rgb StatusLight::update(uint32_t now_ms, const StatusSnapshot& s) {
  if (!updated_) {
    updated_ = true;
    boot_ms_ = now_ms;
    cycle_start_ms_ = now_ms;
  }
  // Pick even while previewing: the real state's timers keep running behind the preview.
  const LightState real = pick(now_ms, s);
  const LightState state = previewing_ ? preview_ : real;
  if (state != shown_) {
    shown_ = state;
    cycle_start_ms_ = now_ms;
  }
  const Look look = look_of(state);
  // Move the start along each cycle, so the rhythm doesn't skip when a state has been shown for
  // longer than millis() can count (49.7 days).
  const uint32_t phase = (now_ms - cycle_start_ms_) % look.period_ms;
  cycle_start_ms_ = now_ms - phase;

  const uint8_t level = level_at(look, phase);
  return {scale(look.colour.r, level), scale(look.colour.g, level), scale(look.colour.b, level)};
}

}  // namespace bridge
