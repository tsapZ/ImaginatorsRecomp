// Sky Fortress' wrecking ball at any frame rate (Core of Light #192, #274).
//
// The level's scripts (Level_503, the shared library of the level) count two things per frame, not per second:
//   - Level_503_WreckingBallDetector::update_001 runs every frame (its updater's interval is -1) and sets
//     Distance = the way the ball went since the last call. That is the hit's speed: a crate breaks above 5, a vulture
//     flies off above 25. At 60 FPS the ball had to be twice as fast as on the console, so the bird got up again.
//   - Level_503_CraneGame_Controller adds stick * 7.5 (sideways) and stick * -12.5 (up and down) to the crane's
//     place on every call while the stick is held, one call a frame: at 60 FPS the crane ran twice as fast.
//
// So the scripts get marks when the game loads them, and the marks are answered in the game's time:
//   - WreckingBallScriptHook changes the detector's interval from -1 to -30: still "every frame" to the game (it only
//     asks whether it is above 0), but WreckingBallWindowHook knows this updater by it and lets it run once about
//     1/30 s has gone by. The way it measures is the console's again, and so are 5 and 25.
//   - the two steering factors become the next float after them (7.5000005, -12.500001). Where the script
//     interpreter loads a float constant, CraneSteeringHook turns exactly these into factor * 30 * the frame's time.
// The bytes are looked for whole; a library without them (another level's, another disc's) stays as it is, and the
// 30 FPS hold (frame_rate_hook.cpp) stays for the wrecking ball then.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include "game/guest_memory.h"

namespace imaginatorsrecomp {
namespace {

constexpr float kWindowMark = -30.0f;            // 0xC1F00000
constexpr uint32_t kSidewaysMark = 0x40F00001;   // 7.5 is 0x40F00000
constexpr uint32_t kUpDownMark = 0xC1480001;     // -12.5 is 0xC1480000
constexpr float kWindowSeconds = 0.028f;         // one frame at 30 FPS, two at 60, five at 144

// The detector's start_001: this.updater.start(-1, null, this.callback). The float's bytes start at 18.
constexpr uint8_t kStart[] = {0x02, 0x28, 0x00, 0x00, 0x00, 0x07, 0x28, 0x00, 0x00, 0x00, 0x75, 0x02,
                              0x7C, 0x00, 0x00, 0x00, 0xCB, 0x22, 0xBF, 0x80, 0x00, 0x00, 0x14, 0x02,
                              0x7B, 0x00, 0x00, 0x00, 0xB3, 0x28, 0x00, 0x00, 0x00, 0x7D, 0x2A};
constexpr size_t kStartFloat = 18;
// op_Addition_001 / _002 from the read of the stick on: call, ldc.r4 factor, mul, this.value, add, this.value =.
constexpr uint8_t kSideways[] = {0x28, 0x00, 0x00, 0x01, 0x5B, 0x22, 0x40, 0xF0, 0x00, 0x00, 0x5A, 0x02,
                                 0x7B, 0x00, 0x00, 0x01, 0x15, 0x58, 0x7D, 0x00, 0x00, 0x01, 0x15};
constexpr uint8_t kUpDown[] = {0x28, 0x00, 0x00, 0x01, 0x5D, 0x22, 0xC1, 0x48, 0x00, 0x00, 0x5A, 0x02,
                               0x7B, 0x00, 0x00, 0x01, 0x18, 0x58, 0x7D, 0x00, 0x00, 0x01, 0x18};
constexpr size_t kFactorFloat = 6;

std::atomic<bool> g_in_time{false};
std::atomic<float> g_frame_seconds{1.0f / 30.0f};

// The only place of `what` in the code, or null (none, or more than one).
template <size_t N>
uint8_t* Only(uint8_t* begin, uint8_t* end, const uint8_t (&what)[N]) {
  uint8_t* at = std::search(begin, end, std::begin(what), std::end(what));
  if (at == end || std::search(at + 1, end, std::begin(what), std::end(what)) != end) return nullptr;
  return at;
}

void StoreBig(uint8_t* to, uint32_t bits) {
  for (int i = 0; i < 4; ++i) to[i] = uint8_t(bits >> (24 - 8 * i));
}

}  // namespace

// Whether the open level's scripts measure the ball in time (frame_rate_hook.cpp needs no hold for it then).
bool WreckingBallInTime() { return g_in_time.load(std::memory_order_relaxed); }

}  // namespace imaginatorsrecomp

// In the script library loader (sub_82578728) once the library is read and before its methods are made. r17 = the
// library's code block: +0xC the code's length, +0x10 where it starts.
void WreckingBallScriptHook(PPCRegister& r17) {
  using namespace imaginatorsrecomp;
  auto* memory = rex::system::kernel_state()->memory();
  const uint32_t block = r17.u32;
  const auto length = ReadGuest32(memory, block + 0xC), start = ReadGuest32(memory, block + 0x10);
  if (!length || !start || *length < sizeof(kStart) || *length > 0x1000000 || *start > 0x1000000 ||
      !GuestReadable(memory, block + *start, *length)) {
    return;
  }
  uint8_t* code = memory->TranslateVirtual<uint8_t*>(block + *start);
  uint8_t* end = code + *length;
  uint8_t* interval = Only(code, end, kStart);
  if (!interval) return;
  uint8_t* sideways = Only(code, end, kSideways);
  uint8_t* up_down = Only(code, end, kUpDown);
  if (!sideways || !up_down) {
    REXLOG_WARN("Wrecking ball: its scripts look different on this disc, the 30 FPS hold stays");
    return;
  }
  uint32_t mark;
  std::memcpy(&mark, &kWindowMark, 4);
  StoreBig(interval + kStartFloat, mark);
  StoreBig(sideways + kFactorFloat, kSidewaysMark);
  StoreBig(up_down + kFactorFloat, kUpDownMark);
  g_in_time.store(true, std::memory_order_relaxed);
  REXLOG_INFO("Wrecking ball: hits and the crane go by time, not by frames");
}

// In the updaters' update (sub_82DFCDC8), before it asks whether the callback is due: f0 = the interval, f13 = the time
// since the last callback, f1 = this frame's. True: not yet.
bool WreckingBallWindowHook(PPCRegister& f0, PPCRegister& f13, PPCRegister& f1) {
  if (f0.f64 != double(imaginatorsrecomp::kWindowMark)) return false;
  imaginatorsrecomp::g_frame_seconds.store(float(f1.f64), std::memory_order_relaxed);
  return f13.f64 < double(imaginatorsrecomp::kWindowSeconds);
}

// In the script interpreter (sub_82592EA0), at the store of a float constant: r5 = its bits. Every script passes here,
// so only two compares for all the others.
void CraneSteeringHook(PPCRegister& r5) {
  using namespace imaginatorsrecomp;
  const uint32_t bits = r5.u32;
  if (bits != kSidewaysMark && bits != kUpDownMark) return;
  const float factor =
      (bits == kSidewaysMark ? 7.5f : -12.5f) * 30.0f * g_frame_seconds.load(std::memory_order_relaxed);
  uint32_t scaled;
  std::memcpy(&scaled, &factor, 4);
  r5.u64 = scaled;
}
