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
// So above 30 FPS the test counts the way a shot goes in a 30 FPS step (DuckGalleryPairHook): the gap may be as large
// as at 30, in every direction. Along the shot's way that matters as much as beside it: a target just behind a board is
// touched from the board's front, up to 100 units off, and in a test (2026-12-24) such a one was never hit at 60 FPS
// while only the reach beside the rim was made up for. For the pair to be tested that early at all the shot also gets
// the missing way as look-ahead distance, the engine's own value for it (DuckGalleryReachHook); the pair test takes it
// out again, or a shot would reach backwards and to the side as well. At 30 FPS both are 0 and nothing changes. More steps
// also mean more chances: worked out over all places a step can start at, a shot reaches 58 units beside the rim, on the
// console 50 (without this 29 at 60 FPS, 19 at 120). So never harder than there, and a little easier.
//
// Only the shots may get it, and they are known by their speed alone. A player set down somewhere else has gone the whole
// way in one step: in the first run (2026-12-24) that was a million units a second, so a look-ahead of 10180 units, for
// good, and all twelve targets were taken as soon as the game began. So nothing faster than a shot counts either, and a
// body that no longer goes at a shot's speed gets its own value back.

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <utility>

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

// Havok counts in metres: a unit of the game is an inch.
constexpr float kUnit = 0.0254f;
constexpr float kConsoleStep = 1.0f / 30.0f;
// The shots go 3000 units a second; ducks and players stay far below this, a body set down elsewhere is far above.
constexpr float kSlowest = 2400.0f * kUnit, kFastest = 3600.0f * kUnit;
// The gallery, as in frame_rate_hook.cpp's kSections.
constexpr float kX0 = 5700.0f * kUnit, kX1 = 7700.0f * kUnit, kY0 = -9700.0f * kUnit, kY1 = -7950.0f * kUnit;

// In the body, its motion and the step.
constexpr uint32_t kBodyPlace = 0x30, kBodyLookAhead = 0x3C, kMotionVelocity = 0x40, kStepSeconds = 0x20;
// In the pair test's record of a body: the body and its motion. In what all pairs share: the step.
constexpr uint32_t kPairBody = 0x0, kPairMotion = 0x8, kSharedStep = 0xC;

std::atomic<bool> g_open{false};
std::atomic<bool> g_log{false};  // log_duck_gallery, and the gallery's level is open

// The last bodies that got the longer look-ahead, with their own. A shot lives for a third of a second and there are two
// or three at a time, so an entry is long out of use when the ring comes back to it.
struct Raised {
  std::atomic<uint32_t> body{0};
  float own = 0.0f, given = 0.0f;
};
std::mutex g_raised_mutex;
Raised g_raised[16];
size_t g_next = 0;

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

uint32_t LoadAddress(const uint8_t* at) {
  uint32_t bits;
  std::memcpy(&bits, at, 4);
  return rex::byte_swap(bits);
}

// Whether the body has the longer look-ahead now, and how much of it is not its own.
bool RaisedBy(uint32_t body, float has, float* by) {
  for (Raised& entry : g_raised) {
    if (entry.body.load(std::memory_order_relaxed) != body) continue;
    std::lock_guard lock(g_raised_mutex);
    if (entry.body.load(std::memory_order_relaxed) != body || has != entry.given) return false;
    *by = entry.given - entry.own;
    return true;
  }
  return false;
}

// log_duck_gallery. The pair that is tested now, from DuckGalleryPairHook to the test's two answers further down in the same
// call; shot 0: none of the two is one. closing: the speed they come together with. own: how far apart they may be anyway.
struct Tested {
  uint32_t shot = 0, target = 0;
  float closing = 0.0f, added = 0.0f, own = 0.0f, seconds = 0.0f;
};
thread_local Tested t_tested;

// A number for the shot this body is: the same place in memory serves many, but never two within a fifth of a second.
int ShotNumber(uint32_t body, bool add) {
  using Clock = std::chrono::steady_clock;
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
    if (shot.body == body && now - shot.seen < std::chrono::milliseconds(200)) {
      if (add) shot.seen = now;
      return shot.number;
    }
    if (shot.seen < oldest->seen) oldest = &shot;
  }
  if (!add) return 0;
  *oldest = {body, ++count, now};
  return count;
}

// "needs" is the time the shot takes over the rest of the gap at that speed. The console counts a target as touched up to
// 33.3 ms before, so in the log every "touched" has to stand below that and every "not yet" above it, at any frame rate.
void LogTest(const Tested& pair, float gap, bool touched) {
  if (!(pair.closing > kSlowest * 0.05f)) return;  // it passes by: no time to give
  const float needs = (gap - pair.own) / pair.closing;
  if (needs > 0.1f) return;
  REXLOG_INFO("Duck shot {} at {:08X}: needs {:.2f} ms, {} (step {:.2f} ms, gap {:.0f} units)", ShotNumber(pair.shot, true),
              pair.target, needs * 1000.0f, touched ? "touched" : "not yet", pair.seconds * 1000.0f, gap / kUnit);
}

// Whether a body goes at a shot's speed inside the gallery.
bool IsShot(const uint8_t* body, const uint8_t* velocity) {
  const float x = LoadFloat(velocity), y = LoadFloat(velocity + 4), z = LoadFloat(velocity + 8);
  const float square = x * x + y * y + z * z;
  if (!(square > kSlowest * kSlowest && square < kFastest * kFastest)) return false;
  const float at_x = LoadFloat(body + kBodyPlace), at_y = LoadFloat(body + kBodyPlace + 4);
  return at_x > kX0 && at_x < kX1 && at_y > kY0 && at_y < kY1;
}

}  // namespace

void DuckGalleryLevel(bool open) {
  g_open.store(open && REXCVAR_GET(duck_gallery_reach), std::memory_order_relaxed);
  g_log.store(open && REXCVAR_GET(log_duck_gallery), std::memory_order_relaxed);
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
  if (!(square > kSlowest * kSlowest && square < kFastest * kFastest)) {
    for (Raised& entry : g_raised) {
      if (entry.body.load(std::memory_order_relaxed) != r3.u32) continue;
      std::lock_guard lock(g_raised_mutex);
      if (entry.body.load(std::memory_order_relaxed) != r3.u32) return;
      // Another value there is not ours: the body is a new one at the same place.
      uint8_t* ahead = memory->TranslateVirtual<uint8_t*>(r3.u32) + kBodyLookAhead;
      if (LoadFloat(ahead) == entry.given) StoreFloat(ahead, entry.own);
      entry.body.store(0, std::memory_order_relaxed);
      return;
    }
    return;
  }
  const float seconds = LoadFloat(memory->TranslateVirtual<const uint8_t*>(r6.u32 + kStepSeconds));
  if (!(seconds > 0.0f && seconds < kConsoleStep)) return;
  uint8_t* body = memory->TranslateVirtual<uint8_t*>(r3.u32);
  const float at_x = LoadFloat(body + kBodyPlace), at_y = LoadFloat(body + kBodyPlace + 4);
  if (!(at_x > kX0 && at_x < kX1 && at_y > kY0 && at_y < kY1)) return;
  const float ahead = std::sqrt(square) * (kConsoleStep - seconds);
  // Never less than the body has.
  const float has = LoadFloat(body + kBodyLookAhead);
  if (!(has < ahead)) return;
  {
    std::lock_guard lock(g_raised_mutex);
    Raised* entry = nullptr;
    for (Raised& known : g_raised) {
      if (known.body.load(std::memory_order_relaxed) == r3.u32) entry = &known;
    }
    // The same body again: its step got shorter (it has our value), or it is a new shot where an earlier one was.
    const bool ours = entry && has == entry->given;
    if (!entry) entry = &g_raised[g_next++ % std::size(g_raised)];
    if (!ours) entry->own = has;
    entry->given = ahead;
    entry->body.store(r3.u32, std::memory_order_relaxed);
    StoreFloat(body + kBodyLookAhead, ahead);
  }
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true, std::memory_order_relaxed)) {
    REXLOG_INFO("Duck gallery: the shots reach {:.0f} units further on their way, as far as at 30 FPS", ahead / kUnit);
  }
}

// In the test of two shapes (sub_83619FE8), where both bodies' look-ahead distances were added up (f12) and before the
// gap is compared with them: r10 and r24 = the two bodies' records, r3 = what all pairs share, v121 = the direction from
// the second body to the first at their nearest points. The function adds the way of this one step along it itself, so
// the rest of a 30 FPS step is missing. It comes only for a trigger's pairs, and in every other level it is one look at a
// flag.
void DuckGalleryPairHook(PPCRegister& r3, PPCRegister& r10, PPCRegister& r24, PPCRegister& f12, PPCVRegister& v121) {
  using namespace imaginatorsrecomp;
  const bool log = g_log.load(std::memory_order_relaxed);
  if (!log && !g_open.load(std::memory_order_relaxed)) return;
  auto* memory = rex::system::kernel_state()->memory();
  const auto at = [memory](uint32_t address) { return memory->TranslateVirtual<const uint8_t*>(address); };
  const uint8_t *one = at(r10.u32), *two = at(r24.u32);
  const uint32_t body_one = LoadAddress(one + kPairBody), body_two = LoadAddress(two + kPairBody);
  const float seconds = LoadFloat(at(LoadAddress(at(r3.u32 + kSharedStep)) + kStepSeconds));
  if (log) {
    const bool first = IsShot(at(body_one), at(LoadAddress(one + kPairMotion) + kMotionVelocity));
    const bool second = !first && IsShot(at(body_two), at(LoadAddress(two + kPairMotion) + kMotionVelocity));
    t_tested = {first ? body_one : second ? body_two : 0, first ? body_two : body_one};
  }
  float raised = 0.0f;
  const bool longer = g_open.load(std::memory_order_relaxed) &&
                      (RaisedBy(body_one, LoadFloat(at(body_one + kBodyLookAhead)), &raised) ||
                       RaisedBy(body_two, LoadFloat(at(body_two + kBodyLookAhead)), &raised));
  if (!longer && !(log && t_tested.shot)) return;
  const float missing = kConsoleStep - seconds;
  const uint8_t* speed_one = at(LoadAddress(one + kPairMotion) + kMotionVelocity);
  const uint8_t* speed_two = at(LoadAddress(two + kPairMotion) + kMotionVelocity);
  float closing = 0.0f;
  for (int i = 0; i < 3; ++i) {  // a vector register holds x last
    closing += (LoadFloat(speed_two + 4 * i) - LoadFloat(speed_one + 4 * i)) * v121.f32[3 - i];
  }
  const float added = longer && closing > 0.0f && missing > 0.0f ? closing * missing : 0.0f;
  if (longer) f12.f64 = double(float(f12.f64) - raised + added);
  if (log) {
    t_tested.closing = closing;
    t_tested.added = added;
    t_tested.seconds = seconds;
  }
}

// log_duck_gallery, further down in the same test, at its first answer: v61, the gap, against v62, how far apart the two may be
// without looking at their speed (with what the hook above added). Not larger: they touch. Changes nothing.
void DuckGalleryNearHook(PPCVRegister& v61, PPCVRegister& v62) {
  using namespace imaginatorsrecomp;
  if (!g_log.load(std::memory_order_relaxed) || !t_tested.shot) return;
  t_tested.own = v62.f32[3] - t_tested.added;
  if (v61.f32[3] <= v62.f32[3]) LogTest(std::exchange(t_tested, {}), v61.f32[3], true);
}

// And at its second one: v46 is v62 and the way of this step. Both hold one number in each lane. Changes nothing.
void DuckGalleryCountHook(PPCVRegister& v61, PPCVRegister& v46) {
  using namespace imaginatorsrecomp;
  if (!g_log.load(std::memory_order_relaxed) || !t_tested.shot) return;
  LogTest(std::exchange(t_tested, {}), v61.f32[3], v61.f32[3] <= v46.f32[3]);
}

// log_duck_gallery, where Havok tells the game that something entered a trigger (sub_834A30A0): r6 and r7 = the records of
// the two bodies, as in the pair test. Changes nothing.
void DuckGalleryEnteredHook(PPCRegister& r6, PPCRegister& r7) {
  using namespace imaginatorsrecomp;
  if (!g_log.load(std::memory_order_relaxed)) return;
  auto* memory = rex::system::kernel_state()->memory();
  const uint32_t one = LoadAddress(memory->TranslateVirtual<const uint8_t*>(r6.u32 + kPairBody));
  const uint32_t two = LoadAddress(memory->TranslateVirtual<const uint8_t*>(r7.u32 + kPairBody));
  int shot = ShotNumber(one, false);
  const uint32_t target = shot ? two : one;
  if (!shot) shot = ShotNumber(two, false);
  if (shot) REXLOG_INFO("Duck shot {} at {:08X}: entered", shot, target);
}
