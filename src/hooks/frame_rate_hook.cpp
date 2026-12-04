// Frame rate unlock: overrides the presentation interval of the game's D3D swaps.
//
// SwapForceRecomp's hook (its src/hooks/frame_rate_hook.cpp and docs/high-framerate.md have how it
// was found there): the game paces itself through the D3D library's swap queue. sub_8287A750
// queues a swap and takes a swap word in r3 whose bits 8-11 are the presentation interval
// (vblanks per frame); the vblank handler only flips to the frame once the vblank counter reaches
// "last swap + interval". This game uses interval 2, i.e. 30 FPS at 60 Hz: measured 2026-10-21,
// 30.0 FPS in play with frame_rate_limit 60 and 72.0 with 144 (the emulated vblank's rate / 2).
// The midasm hook at 0x8287A750 (config/default.toml) rewrites the interval before the function
// reads it. The function is the D3D library's own code, found in a dump of this game's code by
// Swap Force's instructions (38 of its first 40 the same).
//
// Off by default: whether all of the game keeps its speed at more frames is checked per game (see
// docs/STATUS.md).

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "dev/where.h"

REXCVAR_DEFINE_INT32(present_interval, 0, "Graphics",
                     "Override the game's presentation interval (vblanks per frame): 0 = game "
                     "default (2, 30 FPS), 1 = 60 FPS and more (up to frame_rate_limit).");
REXCVAR_DECLARE(int32_t, frame_rate_limit);
REXCVAR_DECLARE(double, guest_vblank_rate);

namespace imaginatorsrecomp {
namespace {

// Parts of a level whose scripted physics only work at the console's 30 FPS: while a player is in one, the swaps
// keep 30 FPS whatever the frame rate settings say. Boxes in the level map's coordinates (the players' positions as
// where_hook.cpp reports them).
struct Section {
  const char* level;
  float x0, x1, y0, y1;
  const char* what;
};
// Sky Fortress (chapter 5), the wrecking ball game (Core of Light #192): the ball knocks the bird on the ship down
// and the crate he carries should go over the side; at 60 FPS and more the crate stays, the bird gets up and picks
// it up again, and the story can't go on (at 30 FPS it works, the player tested). The section's objects, from the
// level map Level_503_WreckingBall.igz (debug\kit\igz_gem_spots.py --name wreck): WreckingBallDetector 8668 -62397,
// WreckingBall_CrateKillVolume 7301 -64093, WreckingBall_PlatformTarget1 7388 -64185, WreckingBall_BoatHouseVolume
// 6480 -59595, WreckingBall_ExitVolume 7347 -62638; the box takes them with about 1000 units around.
constexpr Section kSections[] = {
    {"Level_503", 5500.f, 9700.f, -65200.f, -58600.f, "Sky Fortress wrecking ball"},
};

using Clock = std::chrono::steady_clock;
// The hold follows the players' reports, not a timer: a player seen in a section starts it, and only a player seen
// outside (with nobody inside for a second, for co-op) ends it. Reports can stop for a while in a section (a respawn,
// maybe the minigame itself steering the ball; a kit test saw 2.5 s gaps), and a timer ran out there.
std::atomic<int64_t> g_last_inside{0};   // steady_clock ms of the last report in a section (0: none yet)
std::atomic<int64_t> g_last_outside{0};  // ... and outside every section (any level)
std::atomic<int> g_section{-1};          // the section a player was seen in last

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// Vblanks per frame for at most 30 FPS: the emulated vblank runs at the video mode's 60 Hz, or faster with
// frame_rate_limit / guest_vblank_rate (the SDK's graphics_system.cpp vsync worker takes the highest).
uint32_t ThirtyFpsInterval() {
  double rate = 60.0;
  const int32_t limit = REXCVAR_GET(frame_rate_limit);
  if (limit > 0) rate = std::max(rate, double(limit));
  rate = std::max(rate, std::min(REXCVAR_GET(guest_vblank_rate), 1000.0));
  return uint32_t(std::clamp(int(std::ceil(rate / 30.0 - 1e-6)), 2, 15));
}

}  // namespace

// Whether the 30 FPS hold is on now: the last report was in a section, or one in a section came less than a second
// ago (another player is still there).
bool SectionHeld() {
  const int64_t inside = g_last_inside.load();
  if (inside == 0) return false;
  return g_last_outside.load() <= inside || NowMs() - inside < 1000;
}

// From where_hook.cpp's per-player hook, every frame for every player. `relative` (the player stands on something
// that moves) isn't a reason to skip: Sky Fortress is an airship, and its players stand on it all the time, in the
// map's coordinates as the kit's goto to the map's own places showed (2026-12-04).
void NoteFrameRateSection(float x, float y, bool relative) {
  (void)relative;
  for (int i = 0; i < int(std::size(kSections)); ++i) {
    const Section& s = kSections[i];
    if (x < s.x0 || x > s.x1 || y < s.y0 || y > s.y1) continue;
    // The level as the game opened its archive: "level_503" (lower case, 2026-12-04), so compared without case.
    const std::string level = skylanders::dev::ArchiveLevel();
    const std::string_view want = s.level;
    if (level.size() != want.size() ||
        !std::equal(level.begin(), level.end(), want.begin(),
                    [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); })) {
      continue;
    }
    g_section.store(i);
    g_last_inside.store(NowMs());
    return;
  }
  g_last_outside.store(NowMs());
}

}  // namespace imaginatorsrecomp

void SwapIntervalHook(PPCRegister& r3) {
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) {
    REXLOG_INFO("Swap: game presentation interval {} (swap word {:08X})", (r3.u32 >> 8) & 0xF, r3.u32);
  }
  using namespace imaginatorsrecomp;
  static std::atomic<bool> held{false};
  if (SectionHeld()) {
    const uint32_t interval = ThirtyFpsInterval();
    if (!held.exchange(true)) {
      const int i = g_section.load();
      REXLOG_INFO("Frame rate: 30 FPS for the {} (interval {}); the game's physics there need it",
                  i >= 0 ? kSections[i].what : "section", interval);
    }
    r3.u32 = (r3.u32 & ~0xF00u) | (interval << 8);
    return;
  }
  if (held.exchange(false)) REXLOG_INFO("Frame rate: back to the settings' frame rate");
  const int32_t interval = REXCVAR_GET(present_interval);
  if (interval > 0 && interval <= 15) {
    r3.u32 = (r3.u32 & ~0xF00u) | (static_cast<uint32_t>(interval) << 8);
  }
}
