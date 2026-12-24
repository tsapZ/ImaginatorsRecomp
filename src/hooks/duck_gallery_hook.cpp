// Golden Arcade's duck gallery (Level_500) at any frame rate (Core of Light #192): the shots' reach.
//
// A target is a trigger: an upright disc, radius 30, 15 to 30 thick. Havok reports it as entered once the shot and the
// disc get a manifold, and they do as soon as the gap between them is smaller than both bodies' look-ahead distance plus
// the way the shot goes towards the disc in one step (sub_83619FE8, sub_834A30A0). The physics take one step a frame, so
// that way is 100 units at the console's 30 FPS, 50 at 60 and 25 at 120 (3000 units a second). It is not a sweep: the
// direction to the disc is the one at the step's start, so a shot that passes beside the disc touches it as well, up to
// half a step beside the rim: 50 units at 30 FPS, 25 at 60, 12 at 120. Every target was that much smaller at more frames
// than the game was made for, and the two upper ones are only open for half a second.
//
// So above 30 FPS the gallery's shots get what is missing as look-ahead distance, the engine's own value for it: it
// counts for the discs, the boards and the search for pairs alike. Over all the places a step can start at, a shot
// reaches pi / 8 of a step beside the rim; the look-ahead is that for the part of a 30 FPS step this one is short of (20
// units at 60 FPS, 29 at 120). At 30 FPS it is 0 and nothing changes.

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "hooks/duck_gallery_hook.h"

// Off only to compare (Core of Light #192).
REXCVAR_DEFINE_BOOL(duck_gallery_reach, true, "Graphics",
                    "Golden Arcade's duck gallery: above 30 FPS the shots hit as far around as at 30");

namespace imaginatorsrecomp {
bool DuckGalleryAimInTime();  // level_script_time_hook.cpp

namespace {

// Havok counts in metres: a unit of the game is an inch.
constexpr float kUnit = 0.0254f;
constexpr float kConsoleStep = 1.0f / 30.0f;
// The shots go 3000 units a second; ducks and players stay far below this.
constexpr float kFast = 2400.0f * kUnit;
// The gallery, as in frame_rate_hook.cpp's kSections.
constexpr float kX0 = 5700.0f * kUnit, kX1 = 7700.0f * kUnit, kY0 = -9700.0f * kUnit, kY1 = -7950.0f * kUnit;

// In the body, its motion and the step.
constexpr uint32_t kBodyPlace = 0x30, kBodyLookAhead = 0x3C, kMotionVelocity = 0x40, kStepSeconds = 0x20;

std::atomic<bool> g_open{false};

float LoadFloat(const uint8_t* at) {
  uint32_t bits;
  std::memcpy(&bits, at, 4);
  bits = rex::byte_swap(bits);
  float value;
  std::memcpy(&value, &bits, 4);
  return value;
}

void StoreFloat(uint8_t* at, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, 4);
  bits = rex::byte_swap(bits);
  std::memcpy(at, &bits, 4);
}

}  // namespace

void DuckGalleryLevel(bool open) {
  g_open.store(open && REXCVAR_GET(duck_gallery_reach), std::memory_order_relaxed);
}

bool DuckGalleryInTime() { return REXCVAR_GET(duck_gallery_reach) && DuckGalleryAimInTime(); }

}  // namespace imaginatorsrecomp

// In the function that works out how far a body can get in a step (sub_8360ADE0): r3 = the body, r4 = its motion, r6 =
// the step. It comes for every moving body in every step, so in every other level it is one look at a flag.
void DuckGalleryReachHook(PPCRegister& r3, PPCRegister& r4, PPCRegister& r6) {
  using namespace imaginatorsrecomp;
  if (!g_open.load(std::memory_order_relaxed)) return;
  auto* memory = rex::system::kernel_state()->memory();
  const uint8_t* velocity = memory->TranslateVirtual<const uint8_t*>(r4.u32 + kMotionVelocity);
  const float x = LoadFloat(velocity), y = LoadFloat(velocity + 4), z = LoadFloat(velocity + 8);
  const float square = x * x + y * y + z * z;
  if (!(square > kFast * kFast)) return;
  const float seconds = LoadFloat(memory->TranslateVirtual<const uint8_t*>(r6.u32 + kStepSeconds));
  if (!(seconds > 0.0f && seconds < kConsoleStep)) return;
  uint8_t* body = memory->TranslateVirtual<uint8_t*>(r3.u32);
  const float at_x = LoadFloat(body + kBodyPlace), at_y = LoadFloat(body + kBodyPlace + 4);
  if (!(at_x > kX0 && at_x < kX1 && at_y > kY0 && at_y < kY1)) return;
  const float ahead = std::sqrt(square) * (kConsoleStep - seconds) * 0.3927f;  // pi / 8
  // Never less than the body has. The value goes with the body: a new one starts with its own again.
  if (!(LoadFloat(body + kBodyLookAhead) < ahead)) return;
  StoreFloat(body + kBodyLookAhead, ahead);
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true, std::memory_order_relaxed)) {
    REXLOG_INFO("Duck gallery: the shots reach {:.0f} units further around, as far as at 30 FPS", ahead / kUnit);
  }
}
