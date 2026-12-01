#include <onion/fps_formula.hpp>
#include <onion/fps_sample.h>

#include <cassert>

namespace {

using onion::fps::HybridIn;
using onion::fps::HybridOut;

void test_frame_generation_uses_displayed_scanout_rate() {
  HybridIn in{};
  in.scanout_ok = true;
  in.scanout = 60.0f;
  in.ring_ok = true;
  in.ring = 30.0f;

  const HybridOut out = onion::fps::compose(in);
  assert(out.valid);
  assert(out.fps == 60.0f);
  assert((out.source & ONION_FPS_SRC_SCANOUT_AHEAD) != 0);
  assert((out.source & ONION_FPS_SRC_MULTIPASS) == 0);
}

void test_normal_game_rate_remains_render_rate() {
  HybridIn in{};
  in.scanout_ok = true;
  in.scanout = 36.0f;
  in.ring_ok = true;
  in.ring = 30.0f;

  const HybridOut out = onion::fps::compose(in);
  assert(out.valid);
  assert(out.fps == 30.0f);
  assert((out.source & ONION_FPS_SRC_SCANOUT_AHEAD) == 0);
}

void test_scanout_ahead_threshold_selects_output_rate() {
  HybridIn in{};
  in.scanout_ok = true;
  in.scanout = 40.0f;
  in.ring_ok = true;
  in.ring = 30.0f;

  const HybridOut out = onion::fps::compose(in);
  assert(out.valid);
  assert(out.fps == 40.0f);
  assert((out.source & ONION_FPS_SRC_SCANOUT_AHEAD) != 0);
}

void test_existing_multipass_detection_is_preserved() {
  HybridIn in{};
  in.scanout_ok = true;
  in.scanout = 90.0f;
  in.ring_ok = true;
  in.ring = 30.0f;
  in.calibration_ready = true;
  in.multipass = true;

  const HybridOut out = onion::fps::compose(in);
  assert(out.valid);
  assert(out.fps == 90.0f);
  assert((out.source & ONION_FPS_SRC_MULTIPASS) != 0);
  assert((out.source & ONION_FPS_SRC_SCANOUT_AHEAD) == 0);
}

void test_scanout_fallback_still_works() {
  HybridIn in{};
  in.scanout_ok = true;
  in.scanout = 60.0f;

  const HybridOut out = onion::fps::compose(in);
  assert(out.valid);
  assert(out.fps == 60.0f);
  assert((out.source & ONION_FPS_SRC_SCANOUT) != 0);
}

} // namespace

int main() {
  test_frame_generation_uses_displayed_scanout_rate();
  test_normal_game_rate_remains_render_rate();
  test_scanout_ahead_threshold_selects_output_rate();
  test_existing_multipass_detection_is_preserved();
  test_scanout_fallback_still_works();
  return 0;
}
