#include "status_light.h"

namespace bridge {

namespace {

// Tuning, to match to the light pipe in the finished case. Every state needs its own colour and its
// own rhythm, because some people can't tell the colours apart.

// Peak brightness, of 255.
constexpr uint8_t kDimBrightness = 24;     // all is well
constexpr uint8_t kBrightBrightness = 96;  // everything else
constexpr uint8_t kBreatheFloor = 4;       // a breathe's lowest point: it never goes out

constexpr Rgb kRed{255, 0, 0};
constexpr Rgb kAmber{255, 90, 0};
constexpr Rgb kCyan{0, 255, 255};
constexpr Rgb kGreen{0, 255, 0};

// Under 3 flashes a second, the usual limit for photosensitive epilepsy.
constexpr uint32_t kFastBlinkPeriodMs = 400;
constexpr uint32_t kFastBlinkLitMs = 200;
constexpr uint32_t kSlowBlinkPeriodMs = 2000;
constexpr uint32_t kSlowBlinkLitMs = 1000;
constexpr uint32_t kFlashPeriodMs = 2000;
constexpr uint32_t kFlashLitMs = 100;
constexpr uint32_t kBreathePeriodMs = 4000;

enum class Rhythm : uint8_t { kBlink, kBreathe };

struct Look {
  Rgb colour;
  uint8_t brightness;
  Rhythm rhythm;
  uint32_t period_ms;
  uint32_t lit_ms;  // kBlink only
};

constexpr Look look_of(LightState state) {
  switch (state) {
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
  if (look.rhythm == Rhythm::kBlink) {
    return phase_ms < look.lit_ms ? look.brightness : 0;
  }
  // Breathe: from the peak down to the floor and back.
  const uint32_t half = look.period_ms / 2;
  const uint32_t from_floor = phase_ms < half ? half - phase_ms : phase_ms - half;
  const uint32_t range = look.brightness - kBreatheFloor;
  return static_cast<uint8_t>(kBreatheFloor + range * from_floor / half);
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

LightState StatusLight::pick(uint32_t now_ms, const StatusSnapshot& s) {
  // Update every timer first: a problem hidden behind a higher one still counts its 3 s.
  const bool no_network = no_network_.update(now_ms, !s.network);
  const bool link_down = link_down_.update(now_ms, !s.rnet_link);
  const bool no_client = no_client_.update(now_ms, !s.client);
  if (no_network) {
    return LightState::kNoNetwork;
  }
  if (link_down) {
    return LightState::kRnetLinkDown;
  }
  if (no_client) {
    return LightState::kNoClient;
  }
  return LightState::kAllIsWell;
}

Rgb StatusLight::update(uint32_t now_ms, const StatusSnapshot& s) {
  const LightState state = pick(now_ms, s);
  if (!started_ || state != shown_) {
    started_ = true;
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
