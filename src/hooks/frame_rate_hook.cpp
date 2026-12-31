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
#include "hooks/duck_gallery_hook.h"

REXCVAR_DEFINE_INT32(present_interval, 0, "Graphics",
                     "Override the game's presentation interval (vblanks per frame): 0 = game "
                     "default (2, 30 FPS), 1 = 60 FPS and more (up to frame_rate_limit).");
// Off only to look for what in those parts depends on the frame rate (Core of Light #192, #274).
REXCVAR_DEFINE_BOOL(frame_rate_hold, true, "Graphics",
                    "Hold 30 FPS in the few places whose physics only work at the console's frame rate");
REXCVAR_DECLARE(int32_t, frame_rate_limit);
REXCVAR_DECLARE(double, guest_vblank_rate);

namespace imaginatorsrecomp {
bool WreckingBallInTime();  // level_script_time_hook.cpp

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
// Since 2026-12-23 only when the level's scripts can't be put on time (level_script_time_hook.cpp: another disc).
// To the crane itself since 2026-12-21 (Core of Light #274): WB_Minigame_CraneHead 9915 -62381 stood outside the
// first box (it ended at 9700), so a player steering from the crane may have counted as outside, which ends the hold.
// Golden Arcade (Level_500), the duck shooting gallery in Room 2 (Core of Light #192, the same player): above 30 FPS
// the two upper targets can't be hit, at 30 they can. From the room's map Level_500_Room_2.igz (igz_gem_spots.py
// --name room_2): Shooting_Gallery_1 6362 -8365, SlingShot_Auto_Trigger_1 6385 -8459 (where the player shoots from),
// Shooting_FRAME 7022 -9226, the ducks' rows and the Bounce / Chompie targets between x 6080 and 6960, y -9310 and
// -8290; the box takes them with a margin and leaves out the room's other parts (the bullseye door at x 7849, the
// winners' circle at 8426, the NPC who starts the game at y -7891). Since 2026-12-24 only when the gun can't be put on
// time (level_script_time_hook.cpp: another disc) or duck_gallery_reach is off: the shots' reach shrank with the length
// of a frame, and duck_gallery_hook.cpp gives them back what is missing.
constexpr Section kSections[] = {
    {"Level_503", 5500.f, 11200.f, -65200.f, -58600.f, "Sky Fortress wrecking ball"},
    {"Level_500", 5700.f, 7700.f, -9700.f, -7950.f, "Golden Arcade duck game"},
};
constexpr int kDuckGallery = 1;

using Clock = std::chrono::steady_clock;
// The hold follows each player's last report, not a timer: it stands while any player's last report was in a section.
// Reports can stop for a while in a section (a respawn, maybe the minigame itself steering the ball; a kit test saw
// 2.5 s gaps), so a pause keeps that player inside; only a player's own report outside, or no report from him for
// 10 s (he left the game, the level ended through a menu), takes him out. Per player, so in co-op a player outside the
// box doesn't end the hold for the one at the wrecking ball (code review 2026-12-04).
struct PlayerState {
  std::atomic<uint32_t> key{0};      // the player's jump component (where_hook.cpp), 0 = free
  std::atomic<int64_t> last_ms{0};   // his last report
  std::atomic<int> section{-1};      // the section of that report, -1 outside
};
PlayerState g_players[16];  // the players, and room for ones who left (NoteFrameRateSection)
constexpr int64_t kPlayerGoneMs = 10000;

// The level, compared at most twice a second (ArchiveLevel locks and copies a string; the reports run per player
// every frame): whether a section's level is the one open now.
std::atomic<int64_t> g_level_checked_ms{0};
std::atomic<int> g_level_section{-1};  // the first section whose level is open, -1 none

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

bool SameLevel(const std::string& level, std::string_view want) {
  // The level as the game opened its archive: "level_503" (lower case, 2026-12-04), so compared without case.
  return level.size() == want.size() &&
         std::equal(level.begin(), level.end(), want.begin(),
                    [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); });
}

// Which section's level is open now (cached for 500 ms), or -1.
int OpenSectionLevel() {
  const int64_t now = NowMs();
  if (now - g_level_checked_ms.load(std::memory_order_relaxed) >= 500) {
    const std::string level = skylanders::dev::ArchiveLevel();
    int found = -1;
    for (int i = 0; i < int(std::size(kSections)) && found < 0; ++i) {
      if (SameLevel(level, kSections[i].level)) found = i;
    }
    g_level_section.store(found, std::memory_order_relaxed);
    g_level_checked_ms.store(now, std::memory_order_relaxed);
  }
  return g_level_section.load(std::memory_order_relaxed);
}

// Vblanks per frame for at most 30 FPS: the emulated vblank runs at the video mode's 60 Hz, or faster with
// frame_rate_limit / guest_vblank_rate (the SDK's graphics_system.cpp vsync worker takes the highest).
uint32_t ThirtyFpsInterval() {
  double rate = 60.0;
  const int32_t limit = REXCVAR_GET(frame_rate_limit);
  if (limit > 0) rate = std::max(rate, double(limit));
  rate = std::max(rate, std::min(REXCVAR_GET(guest_vblank_rate), 1000.0));
  // Rounded up: at most 30 FPS (28.8 at 144 Hz), the side the physics work on. The swap word has four bits, so over
  // 450 Hz 30 FPS can't be reached (a warning once, SwapIntervalHook).
  return uint32_t(std::clamp(int(std::ceil(rate / 30.0 - 1e-6)), 2, 15));
}

}  // namespace

// Whether the level of the wrecking ball (the first section) is the one open now.
bool WreckingBallLevelOpen() { return OpenSectionLevel() == 0; }

// The section the hold is for now (a player's last report was in it, not too long ago, and its level is open), or -1.
int HeldSection() {
  const int level = OpenSectionLevel();
  if (level < 0 || (level == 0 && WreckingBallInTime()) || (level == kDuckGallery && DuckGalleryInTime())) return -1;
  const int64_t now = NowMs();
  for (const PlayerState& p : g_players) {
    if (!p.key.load(std::memory_order_relaxed)) continue;
    const int section = p.section.load(std::memory_order_relaxed);
    if (section == level && now - p.last_ms.load(std::memory_order_relaxed) < kPlayerGoneMs) return section;
  }
  return -1;
}

// From where_hook.cpp's per-player hook, every frame for every player (`player`: his jump component). Players on
// something that moves count too: Sky Fortress is an airship, and its players stand on it all the time, in the map's
// coordinates as the kit's goto to the map's own places showed (2026-12-04).
void NoteFrameRateSection(uint32_t player, float x, float y) {
  int section = -1;
  for (int i = 0; i < int(std::size(kSections)) && section < 0; ++i) {
    const Section& s = kSections[i];
    if (x >= s.x0 && x <= s.x1 && y >= s.y0 && y <= s.y1) section = i;
  }
  const int64_t now = NowMs();
  // His slot, else a free one, else the one outside a section silent longest, else the one silent longest: a player
  // at the wrecking ball whose reports pause (the minigame) never loses his slot to a newcomer while another one is
  // there. The hook is CPlayerJumpComponent's, so only players report; the 16 slots leave room for players who left
  // and joined again (a new component each time) without a reuse before their 10 s are over.
  PlayerState* slot = nullptr;
  for (PlayerState& p : g_players) {
    if (p.key.load(std::memory_order_relaxed) == player) slot = &p;
  }
  if (!slot) {
    auto older = [](const PlayerState* a, const PlayerState& b) {
      return !a || b.last_ms.load(std::memory_order_relaxed) < a->last_ms.load(std::memory_order_relaxed);
    };
    PlayerState* empty = nullptr;
    PlayerState* outside = nullptr;
    PlayerState* any = nullptr;
    for (PlayerState& p : g_players) {
      if (!p.key.load(std::memory_order_relaxed)) {
        if (!empty) empty = &p;
        continue;
      }
      if (p.section.load(std::memory_order_relaxed) < 0 && older(outside, p)) outside = &p;
      if (older(any, p)) any = &p;
    }
    slot = empty ? empty : outside ? outside : any;
    slot->key.store(player, std::memory_order_relaxed);
  }
  slot->section.store(section, std::memory_order_relaxed);
  slot->last_ms.store(now, std::memory_order_relaxed);
}

}  // namespace imaginatorsrecomp

void SwapIntervalHook(PPCRegister& r3) {
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) {
    REXLOG_INFO("Swap: game presentation interval {} (swap word {:08X})", (r3.u32 >> 8) & 0xF, r3.u32);
  }
  using namespace imaginatorsrecomp;
  DuckGalleryLevel(OpenSectionLevel() == kDuckGallery);
  static std::atomic<bool> held{false};
  if (const int section = REXCVAR_GET(frame_rate_hold) ? HeldSection() : -1; section >= 0) {
    const uint32_t interval = ThirtyFpsInterval();
    if (!held.exchange(true)) {
      REXLOG_INFO("Frame rate: 30 FPS for the {} (interval {}); the game's physics there need it",
                  kSections[section].what, interval);
      if (interval == 15 && REXCVAR_GET(frame_rate_limit) > 450) {
        REXLOG_WARN("Frame rate: the limit {} is too high to bring this part to 30 FPS (at most {:.0f} here); a "
                    "limit of 450 or less keeps it working", REXCVAR_GET(frame_rate_limit),
                    double(REXCVAR_GET(frame_rate_limit)) / 15.0);
      }
    }
    // Raised to it, never lowered: a slower interval the game asks for itself stays (code review 2026-12-13 of
    // SuperChargers' copy of this hold).
    const uint32_t game = (r3.u32 >> 8) & 0xF;
    r3.u32 = (r3.u32 & ~0xF00u) | (std::max(game, interval) << 8);
    return;
  }
  if (held.exchange(false)) {
    REXLOG_INFO("Frame rate: back to the settings' frame rate ({})",
                OpenSectionLevel() < 0 ? "another level" : "no player in the section any more");
  }
  const int32_t interval = REXCVAR_GET(present_interval);
  if (interval > 0 && interval <= 15) {
    r3.u32 = (r3.u32 & ~0xF00u) | (static_cast<uint32_t>(interval) << 8);
  }
}
