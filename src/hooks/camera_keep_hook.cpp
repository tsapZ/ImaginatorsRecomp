// A script's camera that was stopped while somebody else kept it doesn't come back (camera_give_back), and the log says
// who started, stopped, kept and put back a camera (issue #34: the camera stayed low in the fog for good).
//
// A scene or a script puts its own camera over the game's: an "override camera", a blend in the list of
// COverrideCameraSystem. Four parts of the game take the whole list away for a while and put it back later: the change of a
// Skylander (CMagicMoment), a movie or a screen without the world behind it (CRenderOverrideSystem), the Skylander in the
// pause menu (CScreenspaceCharacterManager) and the creation editor. They keep a copy of every camera in the list
// (COverrideCameraSystemSaveState: +8 the blends themselves, +12 the copies), and putting back means: the blends out, the
// copies in. When the script stops its camera in between, only the blend in the list hears of it. The copy comes back
// afterwards and nobody stops it a second time. The game knows this hole: its own scripts for the characters call
// removeCameraFromMagicMomentSaveState and removeCameraFromRenderSaveState. The levels' scripts don't.
//
// Found on 2026-12-27 by reading the recompiled code from the script natives' names on; that this is what players see in
// issue #34 is not proven, so the setting is off. The log lines are always written: a report then shows whether it was this.
//
//   sub_82F22AB8  start: r3 the override system, r4 the camera, r8 the kind (EOverrideCameraType: 1 the game's, 2 a script's)
//   sub_82F22B68  stop one camera: r3 the system, r4 the camera
//   sub_82F48568  a scene ends: stop all on every screen, r5 the kinds as bits
//   sub_82D20788, sub_82D207E8  the scripts' stopOverrideCameras: kind 2. (The four keepers stop everything too, right before
//                 they put it back; that goes through sub_82F3D010 directly and must not count, so the hooks sit here.)
//   sub_82F22CF8  keep: r3 the system, r4 the save state
//   sub_82F4EDF8  put back: r3 the system, r4 the save state
//   sub_82F2DE98  the game's own "take this camera out of the save state": r4 the save state, r5 the camera
//
// Safe: every hook runs the original with its registers as they were. The setting only calls the game's own function, with
// a camera that is still in the copies, before they are put back. The cameras are compared as numbers and only read while
// the blend that holds them is in one of the lists.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>

REXCVAR_DEFINE_BOOL(camera_give_back, false, "Game",
                    "Experimental: a scene's camera that has ended doesn't come back after a change of Skylander or a movie");

extern "C" void __imp__sub_82F22AB8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82F22B68(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82F48568(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82D20788(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82D207E8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82F22CF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82F4EDF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F2DE98(PPCContext& __restrict ctx, uint8_t* base);

namespace {

constexpr uint32_t kCopies = 12;                                // COverrideCameraSystemSaveState _savedOverrideCameraBlends
constexpr uint32_t kCount = 8, kData = 20;                      // an igObjectList
constexpr uint32_t kReversed = 8, kCamera = 12, kKind = 52;     // COverrideCameraBlend: _isReversed, _camera, _overrideType
constexpr uint32_t kPlace = 8, kTurn = 20;                      // CCameraBase: _position, _rotation
constexpr uint32_t kScript = 2;                                 // eOCT_Script
constexpr uint32_t kMost = 32;                                  // more blends than that is no list

struct Kept {
  uint32_t camera;
  uint32_t kind;
  uint32_t stopped_by = 0;  // the caller's address, 0: still wanted
  bool by_scene = false;    // only a scene ended, see AllStopped
};

std::mutex g_mutex;
std::map<uint32_t, std::vector<Kept>> g_kept;  // by save state
std::string g_last_line;

uint32_t Load(const uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<uint32_t>(base + address); }
float LoadFloat(const uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<float>(base + address); }

// Which camera it is, for im_cameras.py: its class (vtable), place and turn.
std::string Name(const uint8_t* base, uint32_t camera) {
  return fmt::format("{:08X} (class {:08X}, place {:.0f} {:.0f} {:.0f}, turn {:.2f} {:.2f} {:.2f})", camera, Load(base, camera),
                     LoadFloat(base, camera + kPlace), LoadFloat(base, camera + kPlace + 4),
                     LoadFloat(base, camera + kPlace + 8), LoadFloat(base, camera + kTurn), LoadFloat(base, camera + kTurn + 4),
                     LoadFloat(base, camera + kTurn + 8));
}

// Some scripts ask for the same thing every frame: a line is written once until another one comes, and at most 60 a minute.
// The lines a report is read for (`always`) are written in any case. Called with g_mutex held.
void Say(std::string line, bool always = false) {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point minute;
  static int written = 0;
  if (line == g_last_line) return;
  if (const auto now = Clock::now(); now - minute > std::chrono::minutes(1)) {
    minute = now;
    written = 0;
  }
  if (++written > 60 && !always) return;
  REXLOG_INFO("Camera: {}", line);
  g_last_line = std::move(line);
}

// The copies the game keeps in a save state now.
std::vector<Kept> Copies(const uint8_t* base, uint32_t state) {
  std::vector<Kept> kept;
  const uint32_t list = state ? Load(base, state + kCopies) : 0;
  if (!list) return kept;
  const uint32_t count = Load(base, list + kCount), data = Load(base, list + kData);
  if (!data || count > kMost) return kept;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t blend = Load(base, data + 4 * i);
    const uint32_t camera = blend ? Load(base, blend + kCamera) : 0;
    // One that was already on its way out when it was copied ends by itself.
    if (camera && !base[blend + kReversed]) kept.push_back({camera, Load(base, blend + kKind)});
  }
  return kept;
}

void Stopped(uint32_t camera, uint32_t kinds, uint32_t caller, bool by_scene) {
  for (auto& [state, kept] : g_kept) {
    for (Kept& one : kept) {
      if (camera ? one.camera != camera : !(one.kind & kinds)) continue;
      if (one.stopped_by && (by_scene || !one.by_scene)) continue;
      one.stopped_by = caller;
      one.by_scene = by_scene;
    }
  }
}

// A scene that ends takes everybody's cameras, also those that are still wanted, and the change of a Skylander can end a
// scene itself (sub_82A50640). So that is only written down, the setting leaves those cameras alone.
void AllStopped(uint32_t kinds, uint32_t caller, bool by_scene) {
  std::lock_guard lock(g_mutex);
  Say(fmt::format("{} stops all cameras of kind {} (from {:08X})", by_scene ? "a scene" : "a script", kinds, caller));
  Stopped(0, kinds, caller, by_scene);
}

}  // namespace

REX_HOOK_RAW(sub_82F22AB8) {
  if (const uint32_t camera = ctx.r4.u32) {
    std::lock_guard lock(g_mutex);
    Say(fmt::format("start {}, kind {} (from {:08X})", Name(base, camera), ctx.r8.u32, uint32_t(ctx.lr)));
    for (auto& [state, kept] : g_kept)  // wanted again
      for (Kept& one : kept)
        if (one.camera == camera) one = {camera, one.kind};
  }
  __imp__sub_82F22AB8(ctx, base);
}

REX_HOOK_RAW(sub_82F22B68) {
  if (const uint32_t camera = ctx.r4.u32) {
    std::lock_guard lock(g_mutex);
    Say(fmt::format("stop {:08X} (from {:08X})", camera, uint32_t(ctx.lr)));
    Stopped(camera, 0, uint32_t(ctx.lr), false);
  }
  __imp__sub_82F22B68(ctx, base);
}

REX_HOOK_RAW(sub_82F48568) {
  AllStopped(ctx.r5.u32, uint32_t(ctx.lr), true);
  __imp__sub_82F48568(ctx, base);
}

REX_HOOK_RAW(sub_82D20788) {
  AllStopped(kScript, uint32_t(ctx.lr), false);
  __imp__sub_82D20788(ctx, base);
}

REX_HOOK_RAW(sub_82D207E8) {
  AllStopped(kScript, uint32_t(ctx.lr), false);
  __imp__sub_82D207E8(ctx, base);
}

REX_HOOK_RAW(sub_82F22CF8) {
  const uint32_t state = ctx.r4.u32;
  const uint32_t caller = uint32_t(ctx.lr);
  __imp__sub_82F22CF8(ctx, base);
  std::lock_guard lock(g_mutex);
  std::vector<Kept> kept = Copies(base, state);
  // Kept twice without being put back: what was stopped before stays stopped.
  if (const auto before = g_kept.find(state); before != g_kept.end())
    for (Kept& one : kept)
      for (const Kept& old : before->second)
        if (old.camera == one.camera && old.stopped_by) one = old;
  if (!kept.empty()) Say(fmt::format("{} kept in {:08X} (from {:08X})", kept.size(), state, caller));
  g_kept[state] = std::move(kept);
}

REX_HOOK_RAW(sub_82F4EDF8) {
  const uint32_t state = ctx.r4.u32;
  std::vector<uint32_t> gone;
  {
    std::lock_guard lock(g_mutex);
    const std::vector<Kept> now = Copies(base, state);  // the game may have taken some out itself
    if (const auto it = g_kept.find(state); it != g_kept.end()) {
      for (const Kept& one : it->second) {
        const bool there = std::any_of(now.begin(), now.end(), [&](const Kept& copy) { return copy.camera == one.camera; });
        if (!one.stopped_by || !there) continue;
        // The line to look for in a report: without the setting this camera now stays.
        const bool take_out = REXCVAR_GET(camera_give_back) && !one.by_scene;
        Say(fmt::format("{} comes back though {} stopped it (from {:08X}) while it was kept in {:08X}{}", Name(base, one.camera),
                        one.by_scene ? "a scene's end" : "a script", one.stopped_by, state, take_out ? ": taken out" : ""),
            true);
        if (take_out) gone.push_back(one.camera);
      }
      g_kept.erase(it);
    }
    if (!now.empty()) Say(fmt::format("{} put back from {:08X} (from {:08X})", now.size(), state, uint32_t(ctx.lr)));
  }
  if (!gone.empty()) {
    const PPCContext saved = ctx;
    ctx.r1.u64 = saved.r1.u64 - 1024;
    for (const uint32_t camera : gone) {
      ctx.r4.u64 = state;
      ctx.r5.u64 = camera;
      sub_82F2DE98(ctx, base);
    }
    ctx = saved;
    ctx.fpscr.restoreGuestBits(saved.fpscr.csr);
  }
  __imp__sub_82F4EDF8(ctx, base);
}
