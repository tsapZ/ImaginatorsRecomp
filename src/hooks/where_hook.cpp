// Where the player is, for problem reports (skylanders-portal dev/where.h).
//
// The level: the level archive the game opened last (rom\archives: Overland_Map, the map between
// the levels; Level_500 to Level_512, Level_Crash, Hub_2016, EA_01 to EA_10, PU_*, the adventure
// packs APA1-4, APL1-4, APS1-4; their sound banks, cutscenes and figure parts are other archives). The title
// update's Level_515 and Level_516 are inside update.pak: ArchivePathBuilt hears their paths.
//
// The player: CPlayerJumpComponent's stuck-falling check, sub_82EEB308, runs once a frame for every
// player (from the component's update sub_82EEB628; stuck_falling_hook.cpp has midasm hooks inside
// it). The component's +12 is its entity, and the entity's +16, +20, +24 its position as the game
// reads it (sub_825FAF58), relative to the entity's parent at +8 when it has one. Found 2026-10-29;
// the first player checked of those seen in the last half second is player 1 (ReportPlayerFrame).

#include "hooks/where_hook.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <regex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include "dev/where.h"
#include "hooks/seller_hook.h"
#include "hooks/gem_mark_hook.h"
#include "portal_rex/player_places.h"
#include "portal/run_logic.h"
#include "portal/slot_saves.h"
#include "portal/vv_save.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/run_rules.h"
#include "portal_rex/soul_gems.h"

namespace {

uint32_t Load32(uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<uint32_t>(base + address); }
float LoadFloat(uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<float>(base + address); }
bool GuestPointer(uint32_t v) { return v >= 0x40000000 && v < 0xC0000000; }

// "D:\archives\Level_503.pak" -> "Level_503"; "" for any other file.
std::string LevelOfArchive(std::string_view path) {
  static const std::regex level(
      R"((?:^|[\\/])((?:Overland_Map|Level_(?:\d+|Crash)|Hub_2016|EA_\d+|PU_\d+|AP[ALS]\d))\.pak$)",
      std::regex::icase);
  std::cmatch m;
  if (!std::regex_search(path.data(), path.data() + path.size(), m, level)) return {};
  return m[1].str();
}

// The Soul Gem movies (skylanders-portal soul_gems.h): archives\SG_<name>.bk2, the Senseis'
// (SG_KingPen, SG_GoldenQueen) and the battle classes' (SG_Brawler, SG_Knight: a class for the
// Imaginators, logged by its name). Half the Senseis' gems carry a code name, not the Sensei's
// (SG_WeedWhacker is Ambush's; Core of Light #71, 2026-12-02: a Soul Gem run freed "WeedWhacker"):
// the lib's run::SenseiOfGemCode has the 16, read from the game's tracker list.
std::string SoulGemOf(std::string_view path) {
  std::string_view name = skylanders::AfterPrefix(skylanders::FileStem(path, ".bk2"), "SG_");
  if (name.empty()) return {};
  if (const std::string_view sensei = skylanders::portal::run::SenseiOfGemCode(name); !sensei.empty()) name = sensei;
  const std::string skylander = skylanders::SkylanderNamed(name);
  return skylander.empty() ? std::string(name) : skylander;
}

// Story levels finished the first time, from the slot saves (Core of Light #71, portal/vv_save.h): a
// zone's _storyModeHighestDifficulty goes from -1 to the difficulty when its level is finished the
// first time. Imaginators keeps it in the CZoneInfoUserSession the zone points to (field 2).
// Found 2026-11-17 in copies of the owner's saves before and after their first levels; the field names
// from the game's meta objects (debug kit). Reads only.
constexpr size_t kFinishedField = 2;
// The same state's _storyModeLevelCompletions, how often the level was finished: a run on a save that has the level already
// gets its reward too. Seen in the owner's saves: 1 in every finished level, 2 in the ones finished twice.
constexpr size_t kCountField = 17;
// The story levels the run spreads the locked Skylanders over (the zones' last path part).
const std::vector<std::string> kStoryLevels = {
    "level_500", "level_501", "level_502", "level_503", "level_504", "level_505", "level_506", "level_507",
    "level_508", "level_509", "level_510", "level_512",
};
// Zones that count when finished but aren't in that list: the final boss is a zone of
// its own, and whether it is finished apart from level_512 isn't known; a listed level that never
// finishes would keep Skylanders locked at the end.
const std::vector<std::string> kAlsoLevels = {"finalbossbattle"};

std::filesystem::path g_user_data;  // set before the game runs

// The slot saves (not the options file, not the photos of the slots' albums, which are save folders beside them).
// Runs on the lib's watcher thread.
std::vector<std::filesystem::path> SlotFiles() { return skylanders::portal::SlotSaves(g_user_data, "41560930"); }

// Soul Gems from the slot save (2026-11-18): the game saves the slot right after a pickup, and this game's
// own gems are the second field of the slot's CCollectibleTrackerSystemSlotSaveData, a 41-bit mask (portal/
// vv_save.h ReadVvTrackerBits): bit b is place 153 + b of the game's SoulGems tracker list (permanent.pak,
// LooseData/CollectibleTrackers.igz, 194 places for all games' Skylanders). Found with two scripted pickups
// in level_501 on copies of the owner's save: CopyCat's gem set bit 12 (place 165), Dr. Krankcase's bit 17
// (place 170); the owner's own slot has 19 (Weed Whacker, level_508's gem) and 37 (the Sorcerer class).
// Named by their Soul Gem movies (archives\SG_<name>.bk2, as SoulGemOf): the Senseis by the list's names,
// the ten class gems (CYOS_Archer ... CYOS_Thrown) by their classes' movies. Reads only.
const std::vector<std::string_view> kGemMovies = {
    "Cyclone",     "Atmosfear",   "BadJuju",        "TriTip",        "Boulderella", "GoldenQueen", "Ember",
    "Barrage",     "TaeKwonCrow", "KingPen",        "Aquamarine",    "GraveClobber", "CopyCat",    "Scapegoat",
    "Painyatta",   "ScreenShot",  "ChainReaction",  "DrKrankcase",   "AwesomeBlossom", "WeedWhacker",
    "ChompyMage",  "GrimCleaver", "Viper",          "Wolfgang",      "FlashDash",   "BlasterTron", "DarkStar",
    "HoodSickle",  "KaosSensei",  "Cortex",         "CrashBandicoot",
    // CYOS_Archer, _Bazooka, _Blades, _Club, _Doubler, _Fist, _Mage, _Pistol, _Sword, _Thrown
    "Bowslinger",  "Bazooker",    "Swashbuckler",   "Smasher",       "Sentinel",    "Brawler",     "Sorcerer",
    "Quickshot",   "Knight",      "Ninja",
};

// The story levels finished between two versions of a slot save, told to the run, and the Soul Gems
// found between them (the run's names, as the Soul Gem movies give them).
std::vector<std::string> SaveFinds(std::span<const uint8_t> before, std::span<const uint8_t> after) {
  std::vector<std::string> zones = skylanders::portal::VvZonesFinished(before, after, kFinishedField);
  for (std::string& zone : skylanders::portal::VvZonesFinishedAgain(before, after, kCountField)) {
    if (std::find(zones.begin(), zones.end(), zone) == zones.end()) zones.push_back(std::move(zone));
  }
  for (const std::string& zone : zones) {
    const bool story = std::find(kStoryLevels.begin(), kStoryLevels.end(), zone) != kStoryLevels.end() ||
                       std::find(kAlsoLevels.begin(), kAlsoLevels.end(), zone) != kAlsoLevels.end();
    REXLOG_INFO("Level finished (the save): {}{}", zone, story ? "" : " (not a story level)");
    if (story) skylanders::LevelFinished(zone);
  }
  std::vector<std::string> gems;
  for (const uint32_t bit : skylanders::portal::VvTrackerBitsNew(
           before, after, 0, uint32_t(kGemMovies.size()), "CCollectibleTrackerSystemSlotSaveData", 1)) {
    std::string name = SoulGemOf("SG_" + std::string(kGemMovies[bit]) + ".bk2");
    REXLOG_INFO("Soul Gem found (the save): {}", name);
    gems.push_back(std::move(name));
  }
  return gems;
}

// The game's Soul Gem Skylanders and the ones a slot holds, with no side effects, for Core of Light's overview
// (skylanders-portal CacheSoulGems, CoL #214): the same bits as SaveFinds, against nothing.
std::string GemName(size_t place) { return SoulGemOf("SG_" + std::string(kGemMovies[place]) + ".bk2"); }
std::vector<std::string> AllGems() {
  std::vector<std::string> out;
  for (size_t place = 0; place < kGemMovies.size(); ++place) out.push_back(GemName(place));
  return out;
}
std::optional<std::vector<std::string>> GemsInSave(const std::filesystem::path&, std::span<const uint8_t> slot) {
  std::vector<std::string> out;
  for (const uint32_t bit : skylanders::portal::VvTrackerBitsNew(
           {}, slot, 0, uint32_t(kGemMovies.size()), "CCollectibleTrackerSystemSlotSaveData", 1)) {
    out.push_back(GemName(bit));
  }
  return out;
}

}  // namespace

namespace imaginatorsrecomp {

// The game's list of Soul Gems has this game's 41 at 153 (see kGemMovies).
std::string SoulGemAt(size_t place) {
  return place >= 153 && place - 153 < kGemMovies.size() ? GemName(place - 153) : std::string();
}

void InstallWhere(const std::filesystem::path& user_data_root) {
  skylanders::dev::WatchLevelArchives(&LevelOfArchive);
  skylanders::WatchSoulGems(&SoulGemOf);
  g_user_data = user_data_root;
  skylanders::run::SetStoryLevels(kStoryLevels);
  // Core of Light's Soul Gem overview reads this file beside the SDK's achievements\ (CoL #214).
  skylanders::CacheSoulGems(user_data_root / "soul_gems" / "41560930.txt", AllGems(), &GemsInSave);
  skylanders::WatchSoulGemSaves(&SlotFiles, &SaveFinds);
}

}  // namespace imaginatorsrecomp

// The path of an archive the game is about to open, as sub_828E63C8 built it (config/default.toml ArchivePathBuilt):
// the title update's levels are archives inside update.pak, which no file open names. Loads only, a few per level.
void ArchivePathBuilt(PPCRegister& r4) {
  if (!GuestPointer(r4.u32)) return;
  const char* text = reinterpret_cast<const char*>(rex::system::kernel_state()->memory()->virtual_membase() + r4.u32);
  skylanders::dev::NoteArchiveOpened(std::string_view(text, strnlen(text, 260)));
}

// The swap wheel over the Skylander (player_place_hook.cpp, Core of Light #280): a point over his head, about his height above
// the place at his feet.
constexpr float kOverHead = 150.0f;

namespace {
// The number of the player this Skylander belongs to, 0 for player 1, 4 for nobody's: the entity's handle at +240 leads to
// their CPlayer (sub_829ED570 takes the same way), whose _playerId is at +64. A handle's object is at its +20 when none of
// the bits 0x30000000 is set in its first word (else it goes through a lock, and that frame is left out).
uint32_t PlayerOf(uint8_t* base, uint32_t entity) {
  const uint32_t handle = Load32(base, entity + 240);
  if (!GuestPointer(handle) || (Load32(base, handle) & 0x30000000)) return 4;
  const uint32_t player = Load32(base, handle + 20);
  return GuestPointer(player) ? Load32(base, player + 64) : 4;
}

}  // namespace

extern "C" void __imp__sub_82EEB308(PPCContext& __restrict ctx, uint8_t* base);

REX_HOOK_RAW(sub_82EEB308) {
  // Random Soul Gems (run_gem_random): the question mark in the gems (gem_mark_hook.cpp).
  imaginatorsrecomp::GemMarkFrame(base);
  const uint32_t component = ctx.r3.u32;
  const uint32_t entity = GuestPointer(component) ? Load32(base, component + 12) : 0;
  if (GuestPointer(entity)) {
    const float x = LoadFloat(base, entity + 16), y = LoadFloat(base, entity + 20);
    const bool relative = Load32(base, entity + 8) != 0;
    skylanders::dev::ReportPlayerFrame(component, x, y, LoadFloat(base, entity + 24), relative);
    // The shop character in the hub (seller_hook.cpp), only in a run that has him; the first call without one tells it so.
    static bool seller = false;
    if (imaginatorsrecomp::SellerWanted() || seller) {
      seller = imaginatorsrecomp::SellerWanted();
      imaginatorsrecomp::SellerFrame(ctx, base, skylanders::dev::ArchiveLevel(), PlayerOf(base, entity));
    }
    // In a vehicle the place is the seat's, in the vehicle: none then.
    if (!relative && skylanders::PlayerPlacesWanted()) {
      skylanders::NotePlayerPlace(PlayerOf(base, entity), x, y, LoadFloat(base, entity + 24) + kOverHead);
    }
    // A part of a level that needs the console's 30 FPS (frame_rate_hook.cpp, Core of Light #192).
    imaginatorsrecomp::NoteFrameRateSection(component, x, y);
  }
#if defined(SKYLANDERS_DEVKIT)
  // The developer kit (a private test build only) does its per-player work here as well.
  DevKitPlayerCheck(ctx, base);
#endif
  __imp__sub_82EEB308(ctx, base);
}

// The same level once more, for what a run counts per level.
//
// sub_82A4CED0 (r3 the level manager) takes the old map down. Its callers are the map load sub_82A530D8 and three others that load
// nothing after it; the return address 82A53228 is the load's call, once for every map. The manager's +40 is the path of the map
// being left, +44 the new one's, both put there just before (sub_82A58330), so the same path twice is the same map again. The
// pause menu's restart and the one after everybody fell come here, as a level's end and the way to the title do. A respawn at
// a checkpoint, a swap, a join and a fall load no map. Found 2026-12-26 from the callers of sub_82A0BCE8, where the game
// forgets which toys were used. Only looks; it counts once the old level is gone, so a fall of its last moment stays in it.
namespace {

constexpr uint32_t kMapLoadCall = 0x82A53228;

// The path at one of the manager's two words: a pooled text, whose lowest bit is a mark unless it lies in the game's own image.
std::string MapPath(uint8_t* base, uint32_t word) {
  uint32_t at = Load32(base, word);
  if (at >> 24 != 0x82 && at >> 24 != 0x83) at &= ~1u;
  if (!GuestPointer(at)) return {};
  const char* text = reinterpret_cast<const char*>(base + at);
  return std::string(text, strnlen(text, 260));
}

// The level begins once more: a new visit for the library (dev::LevelVisits), as after a level change, so what a run counts per
// level (who fell, the team) starts over. The library counts another level's name only, so the level is left and entered again
// here, in one go on the game's thread. Before the first level there is nothing to count.
void CountLevelAgain(const char* why) {
  const std::string level = skylanders::dev::CurrentLevel();
  if (level.empty()) return;
  skylanders::dev::ReportPlace("Level start", false, 0, 0, 0);
  skylanders::dev::ReportPlace(level, false, 0, 0, 0);
  REXLOG_INFO("Level start: {} counts anew, {} (visit {})", level, why, skylanders::dev::LevelVisits());
}

// "wildwoods/ww1/ww1" -> "ww1", in lower case.
std::string LastPart(std::string_view map) {
  const size_t cut = map.find_last_of("/\\");
  std::string out(cut == std::string_view::npos ? map : map.substr(cut + 1));
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = char(c + 32);
  }
  return out;
}

// A map was loaded. Two loads count as a new start: the level's own map once more, and the main menu's (the title reports no
// level, so the same level after it wouldn't be a new one by name). Not another map: the library sees a new level by its name.
// A part of a level with a map of its own is no new start.
void NoteMapLoad(std::string_view map, bool same) {
  const std::string name = LastPart(map);
  if (name.empty()) return;
  const std::string level = skylanders::dev::CurrentLevel();
  REXLOG_INFO("Level start: map {} loaded{}, the level was {}", name, same ? " again" : "", level.empty() ? "none" : level);
  if (name == "mainmenubackground") {
    CountLevelAgain("left for the title");
  } else if (same && name == LastPart(level)) {
    CountLevelAgain("the same map once more");
  }
}

}  // namespace

extern "C" void __imp__sub_82A4CED0(PPCContext& __restrict ctx, uint8_t* base);

REX_HOOK_RAW(sub_82A4CED0) {
  const bool load = uint32_t(ctx.lr) == kMapLoadCall;
  const std::string old_map = load ? MapPath(base, ctx.r3.u32 + 40) : std::string();
  const std::string new_map = load ? MapPath(base, ctx.r3.u32 + 44) : std::string();
  __imp__sub_82A4CED0(ctx, base);
  if (load) NoteMapLoad(new_map, !new_map.empty() && old_map == new_map);
}
