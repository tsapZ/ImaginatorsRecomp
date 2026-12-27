// Golden Arcade's duck gallery (Level_500) at any frame rate (Core of Light #192): the shots' reach.
//
// A target is a trigger: an upright disc, radius 30, 15 to 30 thick. Havok reports it as entered once the shot and the disc
// get a manifold (sub_83619FE8, sub_834A30A0). Two things decide that, once per physics step, and a step is a frame:
//  - the boxes around both have to meet, the shot's with the way it goes in this step ahead of it (sub_834BC410);
//  - the gap between them must not be larger than what both can move in this step, in any direction.
// Both come from sub_8360ADE0, how far a body can get in a step: 100 units at the console's 30 FPS, 50 at 60 and 25 at 120
// (3000 units a second). It is no sweep, so a shot that passes beside the disc touches it as well. Worked out for shots as
// they come from the gun, up to 28 units above the rim and 50 beside it at 30 FPS, 14 and 28 at 60, 8 and 18 at 120. Every
// target was that much smaller at more frames than the game was made for, and the two upper ones are only open for half a
// second.
//
// So for the gallery's shots that function counts a step of 1/30 s, however short the real one is (DuckGalleryStepHook).
// Everything it works out is then what it is on the console: the box's way ahead and the gap that counts. The shot flies on
// as before, and what it hits for real still depends on the real step. Shorter steps mean more chances: the farthest a shot
// counts stays the same, on average it is a little more. So never harder than on the console, and a little easier.
//
// Havok has a second, stricter rule, which only counts the way towards the other body. It is for pairs whose quality asks
// for it (LINEAR_ONLY_COLLISION_LOOK_AHEAD, 0x1800 in the pair's flags). The gallery's shots don't: their data has
// _allowMotionWelding, which gives them quality 10 or 11 (sub_82E84698, sub_82E7A3C0), and those two don't have it
// (sub_8348FDE0). An earlier version of this file worked in that rule's branch and never ran for a shot (2026-12-27), and
// the look-ahead distance it gave them instead let them count up to 100 units beside a target, in every direction.
//
// Only the shots may get it, and they are known by their speed alone: a player set down somewhere else has gone the whole
// way in one step, a million units a second in the first run (2026-12-24). So nothing faster than a shot counts either.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "hooks/duck_gallery_hook.h"

// Off only to compare (Core of Light #192).
REXCVAR_DEFINE_BOOL(duck_gallery_reach, true, "Graphics",
                    "Golden Arcade's duck gallery: above 30 FPS the shots hit as far around as at 30");
// For test runs: what the physics' own test says about each shot and target. Read by the frame rate's hook, once a frame.
REXCVAR_DEFINE_BOOL(log_duck_gallery, false, "Debug", "Log how far the duck gallery's shots are from each target they come near");

namespace imaginatorsrecomp {
bool DuckGalleryAimInTime();  // level_script_time_hook.cpp

namespace {

using Clock = std::chrono::steady_clock;

// Havok counts in metres: a unit of the game is an inch.
constexpr float kUnit = 0.0254f;
constexpr float kConsoleStep = 1.0f / 30.0f;
// The shots go 3000 units a second; ducks and players stay far below this, a body set down elsewhere is far above.
constexpr float kSlowest = 2400.0f * kUnit, kFastest = 3600.0f * kUnit;
// The gallery, as in frame_rate_hook.cpp's kSections.
constexpr float kX0 = 5700.0f * kUnit, kX1 = 7700.0f * kUnit, kY0 = -9700.0f * kUnit, kY1 = -7950.0f * kUnit;

// In the body: its place, and its flags with "tells who enters it" (sub_834A30A0 looks at it). In a shape: its rounding.
constexpr uint32_t kBodyPlace = 0x30, kBodyFlags = 0x40, kTellsEntering = 0x10, kShapeRadius = 0x14;

std::atomic<bool> g_open{false};
std::atomic<bool> g_log{false};  // log_duck_gallery, and the gallery's level is open

float LoadFloat(const uint8_t* at) {
  uint32_t bits;
  std::memcpy(&bits, at, 4);
  bits = rex::byte_swap(bits);
  float value;
  std::memcpy(&value, &bits, 4);
  return value;
}

uint32_t LoadAddress(const uint8_t* at) {
  uint32_t bits;
  std::memcpy(&bits, at, 4);
  return rex::byte_swap(bits);
}

// log_duck_gallery: what happened since the last line about it, so that a run without any shot in the log says where they
// got lost. In this order: a shot's step (how many of them counted as 1/30 s), a test of two shapes, one with a shot in it,
// one of those against a target, a touch in that, a target that was told.
struct Counts {
  std::atomic<int> steps{0}, longer{0}, tests{0}, with_shot{0}, at_target{0}, touched{0}, told{0};
} g_counts;

void LogCounts() {
  static Clock::time_point last;
  const auto now = Clock::now();
  if (now - last < std::chrono::seconds(1)) return;
  last = now;
  const auto take = [](std::atomic<int>& count) { return count.exchange(0, std::memory_order_relaxed); };
  const int steps = take(g_counts.steps), longer = take(g_counts.longer), tests = take(g_counts.tests);
  const int with_shot = take(g_counts.with_shot), at_target = take(g_counts.at_target);
  const int touched = take(g_counts.touched), told = take(g_counts.told);
  if (!steps && !with_shot && !told) return;
  REXLOG_INFO("Duck gallery: {} steps of shots ({} counted as 33.3 ms), {} tests of two shapes, {} with a shot, {} of them at a "
              "target, {} touched, {} told", steps, longer, tests, with_shot, at_target, touched, told);
}

// A number for the shot this body is, 0 if it is none: the same place in memory serves many, but a shot is seen in every
// step, and never two within a fifth of a second. add: it is one, as its speed says.
int ShotNumber(uint32_t body, bool add) {
  struct Shot {
    uint32_t body = 0;
    int number = 0;
    Clock::time_point seen;
  };
  static std::mutex mutex;
  static Shot shots[16];
  static int count = 0;
  std::lock_guard lock(mutex);
  const auto now = Clock::now();
  Shot* oldest = &shots[0];
  for (Shot& shot : shots) {
    if (shot.number && shot.body == body && now - shot.seen < std::chrono::milliseconds(200)) {
      if (add) shot.seen = now;
      return shot.number;
    }
    if (shot.seen < oldest->seen) oldest = &shot;
  }
  if (!add) return 0;
  *oldest = {body, ++count, now};
  return count;
}

}  // namespace

void DuckGalleryLevel(bool open) {
  g_open.store(open && REXCVAR_GET(duck_gallery_reach), std::memory_order_relaxed);
  const bool log = open && REXCVAR_GET(log_duck_gallery);
  g_log.store(log, std::memory_order_relaxed);
  if (log) LogCounts();
}

bool DuckGalleryInTime() { return REXCVAR_GET(duck_gallery_reach) && DuckGalleryAimInTime(); }

}  // namespace imaginatorsrecomp

// In the function that works out how far a body can get in a step (sub_8360ADE0), where the step's seconds (v54, the same in
// each lane) and the body's velocity (v60, x in the last lane) are loaded and not used yet; r3 = the body. All its results
// are v54 times something. It comes for every moving body in every step, so in every other level it is one look at two
// flags, and in this one three products for all but the shots.
void DuckGalleryStepHook(PPCRegister& r3, PPCVRegister& v54, PPCVRegister& v60) {
  using namespace imaginatorsrecomp;
  const bool open = g_open.load(std::memory_order_relaxed), log = g_log.load(std::memory_order_relaxed);
  if (!open && !log) return;
  const float x = v60.f32[3], y = v60.f32[2], z = v60.f32[1];
  const float square = x * x + y * y + z * z;
  if (!(square > kSlowest * kSlowest && square < kFastest * kFastest)) return;
  const uint8_t* place = rex::system::kernel_state()->memory()->TranslateVirtual<const uint8_t*>(r3.u32 + kBodyPlace);
  const float at_x = LoadFloat(place), at_y = LoadFloat(place + 4);
  if (!(at_x > kX0 && at_x < kX1 && at_y > kY0 && at_y < kY1)) return;
  const float seconds = v54.f32[3];
  const bool longer = open && seconds > 0.0f && seconds < kConsoleStep;
  if (longer) {
    for (int lane = 0; lane < 4; ++lane) v54.f32[lane] = kConsoleStep;
  }
  if (!log) return;
  g_counts.steps.fetch_add(1, std::memory_order_relaxed);
  if (longer) g_counts.longer.fetch_add(1, std::memory_order_relaxed);
  ShotNumber(r3.u32, true);
}

// log_duck_gallery, in the test of two shapes (sub_83619FE8), where it has found the gap: r30 below 5 means it is not larger
// than allowed. The rest stands on its stack (r1): the gap (+0x2D0) and the most it may be (+0x2B0), both from the shapes'
// cores, the two shapes (+0xA0, +0xA4), the two bodies' records (+0xF8C, +0xF94: the body first) and the pair's cache
// (+0xF9C, its flags at +0xE). Changes nothing.
void DuckGalleryTestHook(PPCRegister& r1, PPCRegister& r30) {
  using namespace imaginatorsrecomp;
  if (!g_log.load(std::memory_order_relaxed)) return;
  g_counts.tests.fetch_add(1, std::memory_order_relaxed);
  auto* memory = rex::system::kernel_state()->memory();
  const auto at = [memory](uint32_t address) { return memory->TranslateVirtual<const uint8_t*>(address); };
  const uint8_t* stack = at(r1.u32);
  const uint32_t one = LoadAddress(at(LoadAddress(stack + 0xF8C))), two = LoadAddress(at(LoadAddress(stack + 0xF94)));
  int shot = ShotNumber(one, false);
  const uint32_t target = shot ? two : one;
  if (!shot) shot = ShotNumber(two, false);
  if (!shot) return;
  g_counts.with_shot.fetch_add(1, std::memory_order_relaxed);
  if (!(LoadAddress(at(target + kBodyFlags)) & kTellsEntering)) return;
  g_counts.at_target.fetch_add(1, std::memory_order_relaxed);
  const bool touched = r30.s32 < 5;
  if (touched) g_counts.touched.fetch_add(1, std::memory_order_relaxed);
  const float round = LoadFloat(at(LoadAddress(stack + 0xA0) + kShapeRadius)) + LoadFloat(at(LoadAddress(stack + 0xA4) + kShapeRadius));
  // The flags are 16 bits; with one of 0x1800 in them the stricter rule would still have to agree.
  const uint32_t flags = LoadAddress(at(LoadAddress(stack + 0xF9C)) + 0xC) & 0xFFFF;
  REXLOG_INFO("Duck shot {} at {:08X}: gap {:.1f} of {:.1f} units, {} (flags {:04X})", shot, target,
              (LoadFloat(stack + 0x2D0) - round) / kUnit, (LoadFloat(stack + 0x2B0) - round) / kUnit, touched ? "touched" : "not yet",
              flags);
}

// log_duck_gallery, where Havok tells the game that something entered a trigger (sub_834A30A0): r6 and r7 = the records of
// the two bodies, as in the test. Changes nothing.
void DuckGalleryEnteredHook(PPCRegister& r6, PPCRegister& r7) {
  using namespace imaginatorsrecomp;
  if (!g_log.load(std::memory_order_relaxed)) return;
  auto* memory = rex::system::kernel_state()->memory();
  const uint32_t one = LoadAddress(memory->TranslateVirtual<const uint8_t*>(r6.u32));
  const uint32_t two = LoadAddress(memory->TranslateVirtual<const uint8_t*>(r7.u32));
  int shot = ShotNumber(one, false);
  const uint32_t target = shot ? two : one;
  if (!shot) shot = ShotNumber(two, false);
  if (!shot) return;
  g_counts.told.fetch_add(1, std::memory_order_relaxed);
  REXLOG_INFO("Duck shot {} at {:08X}: entered", shot, target);
}
