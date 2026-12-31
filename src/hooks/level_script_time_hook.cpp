// Level scripts that count per frame go by time (Core of Light #192, #274, ImaginatorsRecomp #33).
//
// Some of the levels' scripts add or measure something once per frame, which is right only at the console's 30 FPS:
//   - Sky Fortress' wrecking ball (Level_503). WreckingBallDetector::update_001 runs every frame (its updater's
//     interval is -1) and sets Distance = the way the ball went since the last call. That is the hit's speed: a crate
//     breaks above 5, a vulture flies off above 25. At 60 FPS the ball had to be twice as fast as on the console, so
//     the bird got up again. CraneGame_Controller adds stick * 7.5 (sideways) and stick * -12.5 (up and down) to the
//     crane's place: at 60 FPS the crane ran twice as fast.
//   - Golden Arcade's duck gallery (Level_500). common_Shooting_Gallery adds stick * -0.7 (up and down) and
//     stick * -1.2 (sideways) degrees to the gun's angle: at 60 FPS it turned twice as fast.
//   - Many parts of the levels, listed in level_script_time_table.h: bridges, lifts and geysers that go up and down with
//     a sine whose angle gets a fixed step per frame, hamster wheels and flipping platforms with speed and damping per
//     frame, the coil that is shaken loose, the arcade tank, the water cannon and two parts in the air.
//   - A vulture the ball hits (Level_503_Vulture_Heavy_WreckingBall) gets one impulse, up and away, and its collision is
//     switched off in the same breath. A contact it has at that moment lives on for a while (0.04 to 0.1 s) and takes speed
//     from it in every physics step: one step at 30 FPS, a dozen at 144, so there it only shuffles and gets up again
//     (measured 2026-12-30: 690 units a second away at 30 FPS, 200 at 60, 140 at 144). The knocks below give it the speed
//     it has on the console after that first step, again in each frame, until a frame leaves it that speed.
// All four steering additions sit in the stick listener's "holding" callback. It comes once a frame: the game's update
// sub_82A43120, called by the main loop, updates the listeners' system once (sub_82903698), that every listener once
// (CInputListener's sub_829032A0), and sub_828EE478 there calls "holding" once while the stick is off its middle.
//
// So the scripts get marks when the game loads them, and the marks are answered in the game's time:
//   - the steering factors become the next float after them. Where the script interpreter loads a float constant,
//     ScriptFactorHook turns exactly these into factor * 30 * the frame's time.
//   - so do the angles' steps (kStepOf), which keeps their movement as smooth as the frame rate.
//   - an updater that adds and damps gets the interval -31: it runs in 30 of a second's frames, evenly spread
//     (g_console_frame), so everything in it is as on the console.
//   - the detector's interval changes from -1 to -30: still "every frame" to the game (it only asks whether it is above
//     0), but WreckingBallWindowHook knows this updater by it and lets it run once about 1/30 s has gone by. The way it
//     measures is the console's again, and so are 5 and 25.
// The frame's time is the game's own: CClock's _gameFrameTime, set at the start of every update (sub_828EF040), in every
// level. The bytes are looked for whole, all of a game's or none; a library without them (another level's, another
// disc's) stays as it is, and the 30 FPS hold (frame_rate_hook.cpp) stays for that place then.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include "game/guest_memory.h"
#include "hooks/photo_mode_hook.h"

namespace imaginatorsrecomp {
namespace {

constexpr float kWindowMark = -30.0f;
constexpr uint32_t kWindowMarkBits = 0xC1F00000;
constexpr float kConsoleFrameMark = -31.0f;
constexpr uint32_t kConsoleFrameMarkBits = 0xC1F80000;
// The script's impulse on a vulture is 150000 times a direction whose z it sets to 2; nothing else in the level comes near.
constexpr float kVultureUp = 250000.0f;
constexpr float kWindowSeconds = 0.028f;  // one frame at 30 FPS, two at 60, five at 144

// The CClock object's pointer, and its _gameFrameTime in seconds (0.001 to 0.1, times the game's speed).
constexpr uint32_t kClockPointer = 0x837E4980;
constexpr uint32_t kGameFrameTime = 0x20;

// The detector's start_001: this.updater.start(-1, null, this.callback).
constexpr uint8_t kStart[] = {0x02, 0x28, 0x00, 0x00, 0x00, 0x07, 0x28, 0x00, 0x00, 0x00, 0x75, 0x02,
                              0x7C, 0x00, 0x00, 0x00, 0xCB, 0x22, 0xBF, 0x80, 0x00, 0x00, 0x14, 0x02,
                              0x7B, 0x00, 0x00, 0x00, 0xB3, 0x28, 0x00, 0x00, 0x00, 0x7D, 0x2A};
// The crane's op_Addition_001 / _002 from the read of the stick on: call, ldc.r4 factor, mul, this.value, add,
// this.value =.
constexpr uint8_t kCraneSideways[] = {0x28, 0x00, 0x00, 0x01, 0x5B, 0x22, 0x40, 0xF0, 0x00, 0x00, 0x5A, 0x02,
                                      0x7B, 0x00, 0x00, 0x01, 0x15, 0x58, 0x7D, 0x00, 0x00, 0x01, 0x15};
constexpr uint8_t kCraneUpDown[] = {0x28, 0x00, 0x00, 0x01, 0x5D, 0x22, 0xC1, 0x48, 0x00, 0x00, 0x5A, 0x02,
                                    0x7B, 0x00, 0x00, 0x01, 0x18, 0x58, 0x7D, 0x00, 0x00, 0x01, 0x18};
// The gallery's op_Addition_003 / _004 from the read of the stick on: call, ldc.r4 factor, mul, this.velocity =,
// this.velocity, then the gun's angle (up and down: BaseEntity.Rotation.Y, sideways: this.change), add.
constexpr uint8_t kGalleryUpDown[] = {0x28, 0x00, 0x00, 0x00, 0x61, 0x22, 0xBF, 0x33, 0x33, 0x33, 0x5A, 0x7D,
                                      0x00, 0x00, 0x00, 0x8C, 0x02, 0x02, 0x7B, 0x00, 0x00, 0x00, 0x8C, 0x02,
                                      0x28, 0x00, 0x00, 0x00, 0x1D, 0x28, 0x00, 0x00, 0x00, 0x71, 0x28, 0x00,
                                      0x00, 0x00, 0xBF, 0x58};
constexpr uint8_t kGallerySideways[] = {0x28, 0x00, 0x00, 0x00, 0x65, 0x22, 0xBF, 0x99, 0x99, 0x9A, 0x5A, 0x7D,
                                        0x00, 0x00, 0x00, 0x90, 0x02, 0x02, 0x7B, 0x00, 0x00, 0x00, 0x90, 0x02,
                                        0x7B, 0x00, 0x00, 0x00, 0x91, 0x58, 0x7D, 0x00, 0x00, 0x00, 0x91};

// One constant of a script: the instructions around it, where its float starts in them, the mark it gets.
struct Constant {
  std::span<const uint8_t> code;
  size_t at;
  uint32_t mark;
};
// A steering factor per frame at 30 FPS, and its mark: the next float away from 0. No script library looked at holds
// one of the marks itself.
struct Factor {
  uint32_t mark;
  float value;
};
constexpr Factor kFactors[] = {
    {0x40F00001, 7.5f}, {0xC1480001, -12.5f},  // the crane, sideways, up and down
    {0xBF333334, -0.7f}, {0xBF99999B, -1.2f},  // the gallery's gun, up and down, sideways
};
constexpr Constant kWreckingBall[] = {
    {kStart, 18, kWindowMarkBits}, {kCraneSideways, 6, kFactors[0].mark}, {kCraneUpDown, 6, kFactors[1].mark}};
constexpr Constant kGallery[] = {{kGalleryUpDown, 6, kFactors[2].mark}, {kGallerySideways, 6, kFactors[3].mark}};

#include "hooks/level_script_time_table.h"

// The step per frame at 30 FPS a mark of the table stands for (the next float after it), or 0.
float StepOf(uint32_t mark) {
  switch (mark) {
    case 0x3DCCCCCE: return 0.1f;
    case 0x3F400001: return 0.75f;
    case 0x3F800001: return 1.0f;
    case 0x3FC00001: return 1.5f;
    case 0x40000001: return 2.0f;
    case 0x40800001: return 4.0f;
    case 0x40A00001: return 5.0f;
    case 0x41000001: return 8.0f;
    case 0x41200001: return 10.0f;
    default: return 0;
  }
}

std::atomic<bool> g_wrecking_ball_in_time{false};
std::atomic<bool> g_gallery_in_time{false};
// Whether this frame is one of the 30 a second the console would have had. The game's update thread only.
bool g_console_frame = true;
float g_console_frames_due = 0;

struct Game {  // at most 8 constants
  std::span<const Constant> constants;
  std::atomic<bool>* in_time;  // set once its scripts have the marks, or null
  const char* what;
};
const Game kGames[] = {
    {kWreckingBall, &g_wrecking_ball_in_time, "the wrecking ball's hits and its crane"},
    {kGallery, &g_gallery_in_time, "the duck gallery's aim"},
    {kEA01, nullptr, "the Tech realm's bridge and buckets"},
    {kEA02, nullptr, "the Fire realm's geysers and stairs"},
    {kEA04, nullptr, "the Life realm's lift and shield"},
    {kEA05, nullptr, "a realm's moon"},
    {kEA08, nullptr, "a realm's stage and lights"},
    {kEA09, nullptr, "a realm's turning rings"},
    {kLevel500, nullptr, "the arcade tank"},
    {kLevel501WaterCannon, nullptr, "the water cannon"},
    {kPU06, nullptr, "the ship around the planet"},
    {kPU07, nullptr, "the bomber"},
    {kLevel503, nullptr, "the shaking of Sky Fortress' coil"},
    {kLevel508, nullptr, "the hamster wheels"},
    {kLevel509, nullptr, "the rolling pillars"},
    {kLevel510, nullptr, "the flipping platforms"},
    {kLevel512, nullptr, "the water buckets"},
};

// The only place of `what` in the code, or null (none, or more than one).
uint8_t* Only(uint8_t* begin, uint8_t* end, std::span<const uint8_t> what) {
  uint8_t* at = std::search(begin, end, what.begin(), what.end());
  if (at == end || std::search(at + 1, end, what.begin(), what.end()) != end) return nullptr;
  return at;
}

void StoreBig(uint8_t* to, uint32_t bits) {
  for (int i = 0; i < 4; ++i) to[i] = uint8_t(bits >> (24 - 8 * i));
}

// This frame's time in seconds; the console's before the game has its clock.
float FrameSeconds() {
  auto* memory = rex::system::kernel_state()->memory();
  const auto clock = ReadGuest32(memory, kClockPointer);
  const auto bits = clock && *clock ? ReadGuest32(memory, *clock + kGameFrameTime) : std::nullopt;
  if (!bits) return 1.0f / 30.0f;
  float seconds;
  std::memcpy(&seconds, &*bits, 4);
  return seconds >= 0.0f && seconds <= 1.0f ? seconds : 1.0f / 30.0f;
}

}  // namespace

// Whether the open level's scripts measure the ball in time (frame_rate_hook.cpp needs no hold for it then).
bool WreckingBallInTime() { return g_wrecking_ball_in_time.load(std::memory_order_relaxed); }
bool WreckingBallLevelOpen();  // frame_rate_hook.cpp
// Whether the duck gallery's gun turns by time. Its shots' reach is duck_gallery_hook.cpp's part.
bool DuckGalleryAimInTime() { return g_gallery_in_time.load(std::memory_order_relaxed); }

}  // namespace imaginatorsrecomp

// In the script library loader (sub_82578728) once the library is read and before its methods are made. r17 = the
// library's code block: +0xC the code's length, +0x10 where it starts.
void LevelScriptTimeHook(PPCRegister& r17) {
  using namespace imaginatorsrecomp;
  auto* memory = rex::system::kernel_state()->memory();
  const uint32_t block = r17.u32;
  const auto length = ReadGuest32(memory, block + 0xC), start = ReadGuest32(memory, block + 0x10);
  if (!length || !start || *length > 0x1000000 || *start > 0x1000000 ||
      !GuestReadable(memory, block + *start, *length)) {
    return;
  }
  uint8_t* code = memory->TranslateVirtual<uint8_t*>(block + *start);
  uint8_t* end = code + *length;
  for (const Game& game : kGames) {
    uint8_t* found[8] = {};
    size_t count = 0;
    for (size_t i = 0; i < game.constants.size(); ++i) {
      found[i] = Only(code, end, game.constants[i].code);
      count += found[i] != nullptr;
    }
    if (!count) continue;
    if (count != game.constants.size()) {
      REXLOG_WARN("Level scripts: {} look different on this disc and stay as they are", game.what);
      continue;
    }
    for (size_t i = 0; i < count; ++i) StoreBig(found[i] + game.constants[i].at, game.constants[i].mark);
    if (game.in_time) game.in_time->store(true, std::memory_order_relaxed);
    REXLOG_INFO("Level scripts: {} go by time, not by frames", game.what);
  }
}

extern "C" void __imp__sub_82F9C1A8(PPCContext& __restrict ctx, uint8_t* base);

namespace imaginatorsrecomp {
namespace {

// What the console's first step leaves of a knock (measured at 30 FPS: away 540 to 575 of 1000, up 1112 of 3003).
constexpr float kKnockAway = 0.56f;
constexpr float kKnockUp = 0.37f;
constexpr float kKnockLongest = 0.3f;    // the bird is taken out of the level 1.25 s after the hit
constexpr float kGravity = 1000.0f;      // units per second and second, as the flying birds fall

struct Knock {
  uint32_t part;    // the physics part, 0 = free
  uint32_t entity;  // its entity then
  float speed[3];
  float seconds;    // since the hit
};
Knock g_knocks[8] = {};
uint32_t g_knock_next = 0;
int g_knock_count = 0;

float GuestFloat(uint8_t* base, uint32_t at) {
  const uint32_t bits = rex::memory::load_and_swap<uint32_t>(base + at);
  float value;
  std::memcpy(&value, &bits, 4);
  return value;
}

// Once a frame, before the game's update: a bird whose last step took speed from it gets it again, as its entity's speed (+68),
// which the game's applyImpulse (sub_82F9C1A8) then gives the body, with an impulse of nothing on top. (To the body alone it does
// nothing, the game gives a body its entity's speed in each frame; measured 2026-12-31.) Done when a step left it (nearly) all:
// the contact is over and it flies as on the console.
void KnocksGoOn(PPCContext& ctx, uint8_t* base) {
  for (Knock& knock : g_knocks) {
    if (!knock.part) continue;
    const float frame = FrameSeconds();
    knock.seconds += frame;
    // The level may have gone since the hit, and the part with it.
    const bool alive = WreckingBallLevelOpen() && ReadGuest32(rex::system::kernel_state()->memory(), knock.part + 12) == knock.entity;
    const float up = alive ? GuestFloat(base, knock.entity + 76) : 0.0f;
    const bool flies = up > 0.8f * knock.speed[2] && knock.seconds > 1.5f * frame;
#if defined(SKYLANDERS_DEVKIT)
    REXLOG_INFO("Vulture knock: {:08X} at {:.3f} s, up {:.0f} of {:.0f}{}", knock.entity, knock.seconds, up, knock.speed[2],
                flies ? ", flies" : "");
#endif
    if (!alive || flies || knock.seconds > kKnockLongest) {
      knock.part = 0;
      --g_knock_count;
      continue;
    }
    knock.speed[2] -= kGravity * frame;
    const PPCContext saved = ctx;
    ctx.r1.u32 -= 144;
    const uint32_t nothing = ctx.r1.u32 + 96;
    for (uint32_t i = 0; i < 4; ++i) rex::memory::store_and_swap<uint32_t>(base + nothing + 4 * i, 0u);
    for (uint32_t i = 0; i < 3; ++i) {
      uint32_t bits;
      std::memcpy(&bits, &knock.speed[i], 4);
      rex::memory::store_and_swap<uint32_t>(base + knock.entity + 68 + 4 * i, bits);
    }
    ctx.r3.u64 = knock.part;
    ctx.r4.u64 = nothing;
    __imp__sub_82F9C1A8(ctx, base);
    ctx = saved;
  }
}

}  // namespace
}  // namespace imaginatorsrecomp

// The clock's update, once at the start of every frame of the game (it sets CClock's times): which of the frames are the
// console's 30 a second. Below 30 FPS every one is. What is left over counts for the next one, or 75 FPS would give 25 a
// second and 40 only 20; at most one frame of it, so that a slow stretch isn't caught up on afterwards.
REX_HOOK_RAW(sub_828EF040) {
  using namespace imaginatorsrecomp;
  ClockUpdate(ctx, base);
  g_console_frames_due += FrameSeconds() * 30.0f;
  g_console_frame = g_console_frames_due > 0.98f;  // 1/30 s is never exactly that long
  if (g_console_frame) g_console_frames_due = std::min(g_console_frames_due - 1.0f, 1.0f);
  if (g_knock_count) KnocksGoOn(ctx, base);
}

// The physics part's applyImpulse (r3 = the part, +12 its entity, +44 its body's handle; r4 = the impulse). Remembers a vulture's
// knock: the speed the game gives it (the entity's, +68, written back by this function) as the console's first step leaves it.
REX_HOOK_RAW(sub_82F9C1A8) {
  using namespace imaginatorsrecomp;
  const uint32_t part = ctx.r3.u32, impulse = ctx.r4.u32;
  // The scripts stay in time for good once they are loaded, so the level is asked too: elsewhere vehicles get such impulses.
  const bool vulture = WreckingBallInTime() && GuestFloat(base, impulse + 8) > kVultureUp && WreckingBallLevelOpen();
  __imp__sub_82F9C1A8(ctx, base);
  if (!vulture || FrameSeconds() > 0.029f) return;
  const uint32_t entity = rex::memory::load_and_swap<uint32_t>(base + part + 12);
  if (!entity) return;
  Knock& knock = g_knocks[g_knock_next++ % std::size(g_knocks)];
  if (!knock.part) ++g_knock_count;
  knock = {part, entity, {GuestFloat(base, entity + 68) * kKnockAway, GuestFloat(base, entity + 72) * kKnockAway,
                         GuestFloat(base, entity + 76) * kKnockUp}, 0.0f};
}

// In the updaters' update (sub_82DFCDC8), before it asks whether the callback is due: f0 = the interval, f13 = the time
// since the last callback. True: not yet.
bool WreckingBallWindowHook(PPCRegister& f0, PPCRegister& f13) {
  using namespace imaginatorsrecomp;
  if (f0.f64 >= 0) return false;
  if (f0.f64 == double(kConsoleFrameMark)) return !g_console_frame;
  return f0.f64 == double(kWindowMark) && f13.f64 < double(kWindowSeconds);
}

// In the script interpreter (sub_82592EA0), at the store of a float constant: r5 = its bits. Every script passes here,
// so only a few compares for all the others.
void ScriptFactorHook(PPCRegister& r5) {
  using namespace imaginatorsrecomp;
  const uint32_t bits = r5.u32;
  float per_frame = StepOf(bits);
  for (const Factor& factor : kFactors) {
    if (bits == factor.mark) per_frame = factor.value;
  }
  if (per_frame == 0) return;
  const float now = per_frame * 30.0f * FrameSeconds();
  uint32_t scaled;
  std::memcpy(&scaled, &now, 4);
  r5.u64 = scaled;
}
