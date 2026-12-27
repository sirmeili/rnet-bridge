// Tests for the status light: what someone looking at it sees, given what the bridge reports over time.
#include <unity.h>

#include <algorithm>
#include <cstdlib>

#include "status_light.h"

using bridge::LightState;
using bridge::Rgb;
using bridge::StatusLight;
using bridge::StatusSnapshot;

void setUp() {}
void tearDown() {}

namespace {

constexpr StatusSnapshot kHealthy{true, true, true};  // network, RNET link, client
constexpr StatusSnapshot kNoNetwork{false, true, true};

constexpr StatusSnapshot kLinkDown{true, false, true};
constexpr StatusSnapshot kNoClient{true, true, false};
constexpr StatusSnapshot kNothingUp{false, false, false};

constexpr StatusSnapshot kPortal{true, true, true, true};  // double reset while Ethernet works
constexpr StatusSnapshot kPortalNothingUp{false, false, false, true};

// `base`, with a firmware upload that has had `progress` pieces of data so far.
constexpr StatusSnapshot uploading(StatusSnapshot base, uint32_t progress) {
  base.uploading = true;
  base.upload_progress = progress;
  return base;
}

constexpr uint32_t kTickMs = 5;

enum class Hue { kDark, kRed, kAmber, kCyan, kGreen, kWhite, kBlue, kPurple, kOther };

Hue hue(Rgb c) {
  if (c.r == 0 && c.g == 0 && c.b == 0) return Hue::kDark;
  if (c.g == 0 && c.b == 0) return Hue::kRed;
  if (c.r == 0 && c.g == 0) return Hue::kBlue;
  if (c.g == 0) return Hue::kPurple;
  if (c.b == 0 && c.r > c.g) return Hue::kAmber;
  if (c.r == 0 && c.g == c.b) return Hue::kCyan;
  if (c.r == 0 && c.b == 0) return Hue::kGreen;
  if (c.r == c.g && c.g == c.b) return Hue::kWhite;
  return Hue::kOther;
}

// A light and its simulated clock. The light has finished starting, unless made with booting().
struct Bench {
  explicit Bench(uint32_t start_ms = 0) : now(start_ms) { light.update(now, kHealthy); }

  static Bench booting(uint32_t start_ms = 0) {
    Bench b;
    b.light = StatusLight();
    b.now = start_ms;
    return b;
  }

  Hue see(const StatusSnapshot& s) { return hue(light.update(now, s)); }

  // Runs the clock forward to just before `ms` from now, ticking all the way.
  void run(const StatusSnapshot& s, uint32_t ms) {
    const uint32_t start = now;
    for (; now - start < ms; now += kTickMs) {
      light.update(now, s);
    }
  }

  StatusLight light;
  uint32_t now;
};

// What an observer notes while watching for 12 s.
struct Seen {
  bool one_hue = true;    // apart from being dark
  Hue lit_hue = Hue::kDark;
  int flashes = 0;        // times it went from dark to lit
  uint32_t lit_ms = 0;
  uint32_t longest_flash_ms = 0;
  int brightest = 0;
  int biggest_step = 0;   // largest brightness jump between two ticks
  int dimmest = 255;
};
constexpr uint32_t kWatchMs = 12000;

Seen watch(Bench& b, const StatusSnapshot& s) {
  Seen seen;
  int last = -1;
  uint32_t flash_ms = 0;
  const uint32_t start = b.now;
  for (; b.now - start < kWatchMs; b.now += kTickMs) {
    const Rgb c = b.light.update(b.now, s);
    const int level = std::max({c.r, c.g, c.b});
    if (level > 0) {
      if (seen.lit_hue != Hue::kDark && hue(c) != seen.lit_hue) seen.one_hue = false;
      seen.lit_hue = hue(c);
      seen.lit_ms += kTickMs;
      flash_ms += kTickMs;
      seen.longest_flash_ms = std::max(seen.longest_flash_ms, flash_ms);
      if (last == 0) ++seen.flashes;
    } else {
      flash_ms = 0;
    }
    if (last >= 0) seen.biggest_step = std::max(seen.biggest_step, std::abs(level - last));
    seen.brightest = std::max(seen.brightest, level);
    seen.dimmest = std::min(seen.dimmest, level);
    last = level;
  }
  return seen;
}

void assert_hue(Hue expected, Hue actual) {
  TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual));
}

// --- Colours and rhythms ---

void test_no_network_is_a_fast_red_blink() {
  Bench b;
  b.run(kNoNetwork, 3000);
  const Seen s = watch(b, kNoNetwork);
  assert_hue(Hue::kRed, s.lit_hue);
  TEST_ASSERT_TRUE(s.one_hue);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(24, s.flashes);  // at least 2 a second
  TEST_ASSERT_UINT32_WITHIN(kWatchMs / 10, kWatchMs / 2, s.lit_ms);
}

void test_rnet_link_down_is_a_slow_amber_blink() {
  Bench b;
  b.run(kLinkDown, 3000);
  const Seen s = watch(b, kLinkDown);
  assert_hue(Hue::kAmber, s.lit_hue);
  TEST_ASSERT_TRUE(s.one_hue);
  TEST_ASSERT_GREATER_THAN_INT(0, s.flashes);
  TEST_ASSERT_LESS_OR_EQUAL_INT(12, s.flashes);  // at most 1 a second
  TEST_ASSERT_UINT32_WITHIN(kWatchMs / 10, kWatchMs / 2, s.lit_ms);
}

void test_no_client_is_one_short_cyan_flash_every_2_s() {
  Bench b;
  b.run(kNoClient, 3000);
  assert_hue(Hue::kCyan, b.see(kNoClient));  // the first flash starts as the state shows
  b.run(kNoClient, 1000);                    // watch from the middle of a gap
  const Seen s = watch(b, kNoClient);
  assert_hue(Hue::kCyan, s.lit_hue);
  TEST_ASSERT_TRUE(s.one_hue);
  TEST_ASSERT_EQUAL_INT(6, s.flashes);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(200, s.longest_flash_ms);
}

void test_all_is_well_is_a_slow_green_breathe() {
  Bench b;
  const Seen s = watch(b, kHealthy);
  assert_hue(Hue::kGreen, s.lit_hue);
  TEST_ASSERT_TRUE(s.one_hue);
  TEST_ASSERT_GREATER_THAN_INT(0, s.dimmest);                    // never goes out
  TEST_ASSERT_GREATER_OR_EQUAL_INT(2 * s.dimmest, s.brightest);  // but visibly moves
  TEST_ASSERT_LESS_OR_EQUAL_INT(2, s.biggest_step);              // and has no jumps
}

void test_all_is_well_is_dimmer_than_every_problem() {
  Bench well;
  const int dim = watch(well, kHealthy).brightest;
  for (const StatusSnapshot& problem : {kNoNetwork, kLinkDown, kNoClient}) {
    Bench b;
    b.run(problem, 3000);
    TEST_ASSERT_GREATER_THAN_INT(2 * dim, watch(b, problem).brightest);
  }
}

// --- Priorities ---

void test_the_most_important_problem_wins() {
  struct Case {
    StatusSnapshot s;
    Hue expected;
  };
  constexpr Case kCases[] = {
      {{false, false, false}, Hue::kRed}, {{false, false, true}, Hue::kRed},
      {{false, true, false}, Hue::kRed},  {{true, false, false}, Hue::kAmber},
      {{true, true, false}, Hue::kCyan},  {{true, true, true}, Hue::kGreen},
  };
  for (const Case& c : kCases) {
    Bench b;
    b.run(c.s, 3000);
    assert_hue(c.expected, b.see(c.s));
  }
}

// --- The 3 s rule ---

void test_a_problem_shows_once_it_has_lasted_3_s() {
  for (const StatusSnapshot& problem : {kNoNetwork, kLinkDown, kNoClient}) {
    StatusLight light;
    light.update(10000, kHealthy);
    light.update(20000, problem);
    assert_hue(Hue::kGreen, hue(light.update(22999, problem)));
    TEST_ASSERT_FALSE(hue(light.update(23000, problem)) == Hue::kGreen);
  }
}

void test_short_drop_outs_are_ignored_and_do_not_add_up() {
  Bench b;
  for (int i = 0; i < 5; ++i) {
    b.run(kNoClient, 2900);
    assert_hue(Hue::kGreen, b.see(kNoClient));
    b.run(kHealthy, 100);
  }
}

void test_recovery_shows_at_once() {
  for (const StatusSnapshot& problem : {kNoNetwork, kLinkDown, kNoClient}) {
    Bench b;
    b.run(problem, 10000);
    assert_hue(Hue::kGreen, b.see(kHealthy));
  }
}

void test_each_problem_has_its_own_timer() {
  StatusLight light;
  light.update(0, kHealthy);
  light.update(0, kNoNetwork);
  light.update(2000, {false, false, true});
  assert_hue(Hue::kRed, hue(light.update(3000, {false, false, true})));
  // The network is back, but the RNET link has only been down for 2 s.
  assert_hue(Hue::kGreen, hue(light.update(4000, kLinkDown)));
  assert_hue(Hue::kGreen, hue(light.update(4999, kLinkDown)));
  assert_hue(Hue::kAmber, hue(light.update(5000, kLinkDown)));
}

void test_fixing_one_problem_shows_the_next_at_once() {
  Bench b;
  b.run({false, false, false}, 3000);
  assert_hue(Hue::kRed, b.see({false, false, false}));
  assert_hue(Hue::kAmber, b.see({true, false, false}));
  assert_hue(Hue::kCyan, b.see({true, true, false}));
  assert_hue(Hue::kGreen, b.see(kHealthy));
}

void test_a_more_important_problem_takes_over() {
  Bench b;
  b.run(kNoClient, 5000);
  b.run({false, true, false}, 3000);
  assert_hue(Hue::kRed, b.see({false, true, false}));
}

// --- Starting ---

// Runs the clock forward by `ms`, checking every millisecond that only the white pulse shows.
void run_starting(Bench& b, const StatusSnapshot& s, uint32_t ms) {
  const uint32_t start = b.now;
  for (; b.now - start < ms; ++b.now) {
    const Hue seen = b.see(s);
    TEST_ASSERT_TRUE(seen == Hue::kWhite || seen == Hue::kDark);
  }
}

void test_starting_is_a_quick_white_pulse() {
  Bench b = Bench::booting();
  // The LED keeps its last colour through a reset, so the first write must be visibly white.
  assert_hue(Hue::kWhite, b.see(kNothingUp));
  const Seen s = watch(b, kNothingUp);
  assert_hue(Hue::kWhite, s.lit_hue);
  TEST_ASSERT_TRUE(s.one_hue);
  TEST_ASSERT_GREATER_OR_EQUAL_INT(12, s.flashes);  // at least 1 a second
  TEST_ASSERT_LESS_THAN_INT(36, s.flashes);         // under 3 a second (photosensitivity)
  TEST_ASSERT_LESS_OR_EQUAL_INT(5, s.biggest_step);  // fades instead of blinking
}

void test_starting_ends_once_everything_has_been_up_at_once() {
  Bench b = Bench::booting();
  // Each has been up, but never all together.
  for (const StatusSnapshot& s : {kNoNetwork, kLinkDown, kNoClient}) {
    run_starting(b, s, 1000);
  }
  assert_hue(Hue::kGreen, b.see(kHealthy));
}

void test_starting_ends_after_15_s_and_shows_a_lasting_problem_at_once() {
  struct Case {
    StatusSnapshot s;
    Hue expected;
  };
  constexpr Case kCases[] = {
      {kNothingUp, Hue::kRed}, {kLinkDown, Hue::kAmber}, {kNoClient, Hue::kCyan}};
  for (const Case& c : kCases) {
    for (const uint32_t boot : {0u, 0xFFFFE000u}) {  // the second wraps while starting
      Bench b = Bench::booting(boot);
      run_starting(b, c.s, 15000);
      assert_hue(c.expected, b.see(c.s));
    }
  }
}

void test_starting_does_not_return() {
  // Ended early.
  Bench b = Bench::booting();
  b.run(kNothingUp, 1000);
  b.see(kHealthy);
  assert_hue(Hue::kGreen, b.see(kNothingUp));
  b.run(kNothingUp, 3000);
  assert_hue(Hue::kRed, b.see(kNothingUp));
  // Ended by the 15 s, then the clock reads the same as at boot, 49.7 days later.
  Bench late = Bench::booting(1000);
  late.run(kNothingUp, 15000);
  assert_hue(Hue::kRed, late.see(kNothingUp));
  late.now = 1000;
  TEST_ASSERT_FALSE(late.see(kNothingUp) == Hue::kWhite);
}

// --- Setup portal ---

void test_the_portal_is_a_blue_double_blink() {
  Bench b;
  assert_hue(Hue::kBlue, b.see(kPortal));
  b.run(kPortal, 1500);  // watch from the middle of a gap
  const Seen s = watch(b, kPortal);
  assert_hue(Hue::kBlue, s.lit_hue);
  TEST_ASSERT_TRUE(s.one_hue);

  // The flashes come in pairs: a short gap, then a long one.
  uint32_t last_start = 0;
  uint32_t intervals[8] = {};
  int flashes = 0;
  bool lit = false;
  for (const uint32_t start = b.now; b.now - start < kWatchMs; b.now += kTickMs) {
    const bool now_lit = b.see(kPortal) == Hue::kBlue;
    if (now_lit && !lit) {
      if (flashes > 0 && flashes <= 8) intervals[flashes - 1] = b.now - last_start;
      last_start = b.now;
      ++flashes;
    }
    lit = now_lit;
  }
  TEST_ASSERT_GREATER_THAN_INT(8, flashes);
  for (int i = 0; i + 1 < 8; i += 2) {
    TEST_ASSERT_LESS_THAN_UINT32(500, intervals[i]);
    TEST_ASSERT_GREATER_THAN_UINT32(2 * intervals[i], intervals[i + 1]);
  }
}

void test_the_portal_overrides_starting_and_every_problem_at_once() {
  Bench boot = Bench::booting();
  assert_hue(Hue::kBlue, boot.see(kPortal));

  Bench starting = Bench::booting();
  run_starting(starting, kNothingUp, 1000);
  assert_hue(Hue::kBlue, starting.see(kPortalNothingUp));

  for (const StatusSnapshot& problem : {kNoNetwork, kLinkDown, kNoClient, kNothingUp}) {
    Bench b;
    b.run(problem, 5000);
    StatusSnapshot with_portal = problem;
    with_portal.portal = true;
    assert_hue(Hue::kBlue, b.see(with_portal));
  }
}

void test_closing_the_portal_shows_what_is_beneath_at_once() {
  Bench well;
  well.run(kPortal, 5000);
  assert_hue(Hue::kGreen, well.see(kHealthy));

  Bench problem;
  problem.run(kPortalNothingUp, 3000);
  assert_hue(Hue::kRed, problem.see(kNothingUp));

  // Starting carries on beneath the portal, and still ends 15 s after boot.
  Bench starting = Bench::booting();
  starting.run(kPortalNothingUp, 10000);
  assert_hue(Hue::kWhite, starting.see(kNothingUp));
  starting.run(kPortalNothingUp, 5000);
  assert_hue(Hue::kRed, starting.see(kNothingUp));
}

// --- Updates and restarts ---

void test_an_upload_is_steady_purple_over_every_other_state() {
  for (const StatusSnapshot& beneath :
       {kHealthy, kNoNetwork, kLinkDown, kNoClient, kNothingUp, kPortal, kPortalNothingUp}) {
    Bench b;
    b.run(beneath, 5000);
    const Rgb first = b.light.update(b.now, uploading(beneath, 0));
    assert_hue(Hue::kPurple, hue(first));  // at once
    for (uint32_t i = 1; i < 5000; ++i) {
      b.now += kTickMs;
      const Rgb c = b.light.update(b.now, uploading(beneath, i));
      TEST_ASSERT_TRUE(c.r == first.r && c.g == first.g && c.b == first.b);
    }
  }
  Bench starting = Bench::booting();
  run_starting(starting, kNothingUp, 1000);
  assert_hue(Hue::kPurple, starting.see(uploading(kNothingUp, 0)));
}

void test_purple_clears_10_s_after_the_last_data() {
  for (const uint32_t start : {0u, 0xFFFFE000u}) {  // the second wraps while waiting
    Bench b(start);
    b.run(uploading(kHealthy, 1), 9995);
    assert_hue(Hue::kPurple, b.see(uploading(kHealthy, 1)));
    b.run(uploading(kHealthy, 2), 9999);  // data arrived just in time: another 10 s
    b.now = start + 9995 + 9999;
    assert_hue(Hue::kPurple, b.see(uploading(kHealthy, 2)));
    b.now += 1;
    assert_hue(Hue::kGreen, b.see(uploading(kHealthy, 2)));
    b.run(uploading(kHealthy, 2), 20000);  // and stays clear
    assert_hue(Hue::kGreen, b.see(uploading(kHealthy, 2)));
    // Also once the clock reads the same as when the data stopped, 49.7 days later.
    b.now = start + 9995;
    assert_hue(Hue::kGreen, b.see(uploading(kHealthy, 2)));
    // Data again: the upload had only paused.
    assert_hue(Hue::kPurple, b.see(uploading(kHealthy, 3)));
  }
}

void test_a_failed_upload_clears_purple_and_shows_what_is_beneath_at_once() {
  struct Case {
    StatusSnapshot s;
    Hue expected;
  };
  constexpr Case kCases[] = {{kHealthy, Hue::kGreen},
                             {kNoNetwork, Hue::kRed},
                             {kLinkDown, Hue::kAmber},
                             {kNoClient, Hue::kCyan},
                             {kPortal, Hue::kBlue}};
  for (const Case& c : kCases) {
    Bench b;
    b.run(uploading(c.s, 1), 5000);  // a problem counts its 3 s beneath the purple
    assert_hue(c.expected, b.see(c.s));
  }
}

void test_an_upload_after_a_failed_or_stalled_one_gets_its_own_10_s() {
  // Failed, then retried. The progress happens to read the same as when the first one failed.
  Bench failed;
  failed.run(uploading(kHealthy, 1), 9000);
  failed.see(kHealthy);
  failed.run(uploading(kHealthy, 1), 9000);
  assert_hue(Hue::kPurple, failed.see(uploading(kHealthy, 1)));

  Bench stalled;
  stalled.run(uploading(kHealthy, 0), 11000);
  stalled.see(kHealthy);
  assert_hue(Hue::kPurple, stalled.see(uploading(kHealthy, 0)));
}

void test_a_planned_restart_is_purple_until_it_happens() {
  for (const StatusSnapshot& beneath :
       {kHealthy, kNoNetwork, kLinkDown, kNoClient, kNothingUp, kPortal, kPortalNothingUp}) {
    StatusSnapshot restarting = beneath;
    restarting.restarting = true;
    Bench b;
    b.run(beneath, 5000);
    assert_hue(Hue::kPurple, b.see(restarting));
    b.run(uploading(restarting, 1), 11000);  // an upload that stalls
    assert_hue(Hue::kPurple, b.see(uploading(restarting, 1)));
    assert_hue(Hue::kPurple, b.see(restarting));  // and then fails
    b.run(restarting, 20000);
    assert_hue(Hue::kPurple, b.see(restarting));
  }
}

// --- Previews ---

struct Preview {
  LightState state;
  Hue expected;
};
constexpr Preview kPreviews[] = {
    {LightState::kUpdating, Hue::kPurple},   {LightState::kPortalOpen, Hue::kBlue},
    {LightState::kStarting, Hue::kWhite},    {LightState::kNoNetwork, Hue::kRed},
    {LightState::kRnetLinkDown, Hue::kAmber}, {LightState::kNoClient, Hue::kCyan},
    {LightState::kAllIsWell, Hue::kGreen},
};

void test_a_preview_holds_over_everything() {
  StatusSnapshot restarting = kHealthy;
  restarting.restarting = true;
  for (const Preview& p : kPreviews) {
    Bench b = Bench::booting();
    b.run(kNothingUp, 1000);
    b.light.preview(p.state);
    assert_hue(p.expected, b.see(kNothingUp));  // at once
    // From starting through every real state, the last ones purple.
    for (const StatusSnapshot& real : {kNothingUp, kHealthy, kNoNetwork, kLinkDown, kNoClient,
                                       kPortal, uploading(kHealthy, 1), restarting}) {
      const Seen s = watch(b, real);
      assert_hue(p.expected, s.lit_hue);
      TEST_ASSERT_TRUE(s.one_hue);
    }
  }
}

void test_ending_a_preview_shows_the_real_state_at_once() {
  StatusSnapshot restarting = kHealthy;
  restarting.restarting = true;
  struct Case {
    StatusSnapshot real;
    Hue expected;
  };
  const Case kCases[] = {{kHealthy, Hue::kGreen},  {kNoNetwork, Hue::kRed},
                         {kLinkDown, Hue::kAmber}, {kNoClient, Hue::kCyan},
                         {kPortal, Hue::kBlue},    {uploading(kHealthy, 1), Hue::kPurple},
                         {restarting, Hue::kPurple}};
  for (const Case& c : kCases) {
    for (const Preview& p : kPreviews) {
      if (p.expected == c.expected) continue;  // looks the same: the rhythm just carries on
      Bench b;
      b.light.preview(p.state);
      b.run(c.real, 3000);  // a problem counts its 3 s behind the preview
      b.light.end_preview();
      assert_hue(c.expected, b.see(c.real));
    }
  }
}

void test_starting_and_stalled_uploads_still_end_behind_a_preview() {
  Bench boot = Bench::booting();
  boot.light.preview(LightState::kAllIsWell);
  boot.run(kNothingUp, 10000);
  boot.light.end_preview();
  assert_hue(Hue::kWhite, boot.see(kNothingUp));
  boot.light.preview(LightState::kAllIsWell);
  boot.run(kNothingUp, 5000);
  boot.light.end_preview();
  assert_hue(Hue::kRed, boot.see(kNothingUp));

  Bench stalled;
  stalled.light.preview(LightState::kNoNetwork);
  stalled.run(uploading(kHealthy, 1), 10000);
  stalled.light.end_preview();
  assert_hue(Hue::kGreen, stalled.see(uploading(kHealthy, 1)));
}

void test_a_preview_has_the_real_states_rhythm_and_brightness() {
  StatusSnapshot restarting = kHealthy;
  restarting.restarting = true;
  struct Case {
    LightState state;
    StatusSnapshot real;
  };
  const Case kCases[] = {{LightState::kUpdating, restarting},
                         {LightState::kPortalOpen, kPortal},
                         {LightState::kStarting, kNothingUp},
                         {LightState::kNoNetwork, kNoNetwork},
                         {LightState::kRnetLinkDown, kLinkDown},
                         {LightState::kNoClient, kNoClient},
                         {LightState::kAllIsWell, kHealthy}};
  for (const Case& c : kCases) {
    const bool starting = c.state == LightState::kStarting;
    Bench real = starting ? Bench::booting() : Bench();
    if (!starting) real.run(c.real, 3000);
    const Seen want = watch(real, c.real);

    // Previewed over a different real state.
    Bench previewed;
    previewed.light.preview(c.state);
    const Seen got = watch(previewed, c.state == LightState::kAllIsWell ? kNoNetwork : kHealthy);
    TEST_ASSERT_INT_WITHIN(1, want.flashes, got.flashes);  // they may start at different phases
    TEST_ASSERT_UINT32_WITHIN(kWatchMs / 50, want.lit_ms, got.lit_ms);
    TEST_ASSERT_EQUAL_INT(want.brightest, got.brightest);
    TEST_ASSERT_EQUAL_INT(want.dimmest, got.dimmest);
  }
}

// --- Telling the states apart ---

void test_no_two_states_share_a_colour_or_a_rhythm() {
  Seen seen[7];
  int n = 0;
  Bench starting = Bench::booting();
  seen[n++] = watch(starting, kNothingUp);
  Bench updating;
  StatusSnapshot restarting = kHealthy;
  restarting.restarting = true;
  seen[n++] = watch(updating, restarting);
  for (const StatusSnapshot& s : {kPortal, kNoNetwork, kLinkDown, kNoClient, kHealthy}) {
    Bench b;
    b.run(s, 3000);
    seen[n++] = watch(b, s);
  }
  const auto clearly_differ = [](uint32_t a, uint32_t b) {
    return 2 * std::max(a, b) >= 3 * std::min(a, b) && a != b;
  };
  for (int i = 0; i < n; ++i) {
    for (int j = i + 1; j < n; ++j) {
      TEST_ASSERT_FALSE(seen[i].lit_hue == seen[j].lit_hue);
      // Recognisable without the colour: how often it flashes, how much of the time it is lit, or
      // whether it moves at all.
      const bool one_is_steady = (seen[i].brightest == seen[i].dimmest) !=
                                 (seen[j].brightest == seen[j].dimmest);
      TEST_ASSERT_TRUE(one_is_steady ||
                       clearly_differ(static_cast<uint32_t>(seen[i].flashes),
                                      static_cast<uint32_t>(seen[j].flashes)) ||
                       clearly_differ(seen[i].lit_ms, seen[j].lit_ms));
    }
  }
}

// --- millis() wrapping round (every 49.7 days) ---

void test_the_3_s_rule_survives_the_clock_wrapping() {
  const uint32_t start = 0xFFFFFC00u;  // ~1 s before the wrap
  StatusLight light;
  light.update(start, kHealthy);
  light.update(start, kNoNetwork);
  assert_hue(Hue::kGreen, hue(light.update(start + 2999, kNoNetwork)));
  assert_hue(Hue::kRed, hue(light.update(start + 3000, kNoNetwork)));
}

void test_a_problem_older_than_the_clock_still_shows() {
  StatusLight light;
  light.update(1000, kHealthy);
  light.update(1000, kNoNetwork);
  assert_hue(Hue::kRed, hue(light.update(4000, kNoNetwork)));
  // 49.7 days later millis() reads the same as when the network was lost.
  TEST_ASSERT_FALSE(hue(light.update(0xFFFFFFFFu, kNoNetwork)) == Hue::kGreen);
  TEST_ASSERT_FALSE(hue(light.update(1000, kNoNetwork)) == Hue::kGreen);
}

void test_rhythms_do_not_skip_when_the_clock_wraps() {
  // Each state has been shown for almost 49.7 days, and the watch straddles that moment.
  Bench breathe(1000);
  breathe.see(kHealthy);
  breathe.now -= 6000;
  TEST_ASSERT_LESS_OR_EQUAL_INT(2, watch(breathe, kHealthy).biggest_step);

  Bench flash(1000);
  flash.run(kNoClient, 3000);
  assert_hue(Hue::kCyan, flash.see(kNoClient));
  flash.now -= 5000;
  const Seen s = watch(flash, kNoClient);
  TEST_ASSERT_EQUAL_INT(6, s.flashes);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(200, s.longest_flash_ms);
}

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_no_network_is_a_fast_red_blink);
  RUN_TEST(test_rnet_link_down_is_a_slow_amber_blink);
  RUN_TEST(test_no_client_is_one_short_cyan_flash_every_2_s);
  RUN_TEST(test_all_is_well_is_a_slow_green_breathe);
  RUN_TEST(test_all_is_well_is_dimmer_than_every_problem);
  RUN_TEST(test_the_most_important_problem_wins);
  RUN_TEST(test_a_problem_shows_once_it_has_lasted_3_s);
  RUN_TEST(test_short_drop_outs_are_ignored_and_do_not_add_up);
  RUN_TEST(test_recovery_shows_at_once);
  RUN_TEST(test_each_problem_has_its_own_timer);
  RUN_TEST(test_fixing_one_problem_shows_the_next_at_once);
  RUN_TEST(test_a_more_important_problem_takes_over);
  RUN_TEST(test_starting_is_a_quick_white_pulse);
  RUN_TEST(test_starting_ends_once_everything_has_been_up_at_once);
  RUN_TEST(test_starting_ends_after_15_s_and_shows_a_lasting_problem_at_once);
  RUN_TEST(test_starting_does_not_return);
  RUN_TEST(test_the_portal_is_a_blue_double_blink);
  RUN_TEST(test_the_portal_overrides_starting_and_every_problem_at_once);
  RUN_TEST(test_closing_the_portal_shows_what_is_beneath_at_once);
  RUN_TEST(test_an_upload_is_steady_purple_over_every_other_state);
  RUN_TEST(test_purple_clears_10_s_after_the_last_data);
  RUN_TEST(test_a_failed_upload_clears_purple_and_shows_what_is_beneath_at_once);
  RUN_TEST(test_an_upload_after_a_failed_or_stalled_one_gets_its_own_10_s);
  RUN_TEST(test_a_planned_restart_is_purple_until_it_happens);
  RUN_TEST(test_a_preview_holds_over_everything);
  RUN_TEST(test_ending_a_preview_shows_the_real_state_at_once);
  RUN_TEST(test_starting_and_stalled_uploads_still_end_behind_a_preview);
  RUN_TEST(test_a_preview_has_the_real_states_rhythm_and_brightness);
  RUN_TEST(test_no_two_states_share_a_colour_or_a_rhythm);
  RUN_TEST(test_the_3_s_rule_survives_the_clock_wrapping);
  RUN_TEST(test_a_problem_older_than_the_clock_still_shows);
  RUN_TEST(test_rhythms_do_not_skip_when_the_clock_wraps);
  return UNITY_END();
}
