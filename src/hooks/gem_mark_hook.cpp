// A question mark in the Soul Gems while they bring random Skylanders (skylanders-portal's run_gem_random), and the
// message at the pickup shows the one who joins. Built like SuperChargersRecomp's, the engine is the same.
//
// The picture. A Sensei's gem shows "ColorMap,textures@!ui!Collections!ToyInventoryIcons!2016Characters!S6<nn>_<Name>`tga,
// 111", a class' one "...!UI_TFB!MenuComponents!ClassIcon_<Weapon>`tga,111": round 64 x 64 DXT5 pictures with five levels,
// see-through at the corners, upside down (CollectibleTrackerIcons.pak, Crash's and Cortex' in Level_Crash.pak; all 41
// materials SoulGems_2016_materials,Soulgem_* read 2026-12-24; the menus have the class icons in copies of one level).
// Every texture the game loads is an igImage2 (vtable 8237CC28): its name at +8 ("S601_Penguin"), the size at +0x34 and
// +0x36, the levels at +0x3A, its GPU texture's handle at +0x54, -1 until the first draw makes it, which sub_8269ADB8 does
// (r4 the visual context, r5 the igImage2; its only caller is sub_8269AFD0). sub_82610798 (r3 the context, r4 the handle; a
// leaf that only walks the pool's blocks) gives the texture's record: a D3D texture object at +8, whose fetch constant is at
// record +0x24, where SetTexture (sub_8287A440, called by sub_82619B40 with record +8) reads the six words at every draw.
// Those words are all that changes (skylanders-portal gem_mark.h).
//
// Pictures of the levels' own files don't wait for a draw: while the file is loaded, sub_82689900 (r3 the graphics device,
// one of its virtual functions, r5 the igImage2; through sub_8268C3F8 and sub_8268C480) makes the texture and returns its
// record, kept by the image's _graphicsHelper (+0x30, an igGraphicsTextureHelper), and the handle at +0x54 stays -1 (memory of
// Imaginators' level_501, 2026-12-25). That record has the D3D texture object at +4, the fetch constant at +0x20.
//
// The question mark is the game's own, "textures@!UI_TFB!QuestIcons!QuestIcons_QuestionMark`tga,101" of Emblems_2016.pak
// (172 x 172, white, see-through around), on a dark blue plate. Read from the player's disc folder the first time random
// Soul Gems are on, on a thread of its own.
//
// The message. CGuiBehaviorMajorCollectible fills its texts in sub_831698C8 (r3 the behaviour, r4 the message, whose data
// at +0x14 holds the collectible's tracker at +0x80; its only caller is sub_83173C80, the class's own handler). For a
// CSoulGemCollectibleTracker (vtable 8204FC38) it takes from the tracker: +0xBC the toy's data (the title), +0x98 and +0x9C
// the ability's names, +0x90 and +0x94 the ability's pictures, +0xB0 the description, +0xB4 the line that is spoken. While
// random Soul Gems are on, those seven are the joining Skylander's own tracker's for the time of that call and the found
// one's again right after it, so the game writes the whole message for the one who joins, in its own language, and nothing
// else changes: the gem that is collected, saved and shown again later is the found one. (A copied pointer lives on: the
// other tracker stays loaded as long as the game runs, and the game counts its own references when it copies one.)
//
// The preview after the message. The same behaviour (its tracker's handle at +0x160) hears the player's answer in sub_83173418
// (r3 the behaviour, r4 the event). For a Soul Gem it asks "Would you like to preview <toy>?" when the tracker has a film
// (_movieName, +0xC0) and closes the page when it has none; sub_831718A8 (r3 the behaviour), called by the answer's delegate
// sub_83173100, starts the film and its spoken line (+0xB8), and sub_8315C8C0 (the same r3) speaks that line. Every Sensei's
// tracker names a film of its own and all of them are on the disc, so in these three calls the toy, the line and the film are the
// joining one's as well. Who joins with a gem of an older game has no film: the game itself then asks nothing.
//
// The trackers: CMetaGameFramework at 0x837E8C68, +0x20 its CCollectibleTrackerSystem (the class list's fields; read that
// way in 190 places), +0x0C a list per type (12 bytes: count, room, the items' pointers), the tracker's own type at its +8.
// 194 Soul Gems, this game's at 153 to 193 (where_hook.cpp SoulGemAt), the older games' before them. Whose an older one is
// says its toy's data (CToyData: the toy id at +8). Every step is checked, and with any doubt the game's own message stays.
//
// From the code and the disc's files, not seen in a running game yet: the message part, and that the images keep their
// files' names.

#include "hooks/gem_mark_hook.h"

#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>

#include "alchemy/iga_archive.h"
#include "alchemy/igz_file.h"
#include "hooks/where_hook.h"
#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/gem_picture.h"
#include "portal/run_logic.h"
#include "portal_rex/gem_mark.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/run_rules.h"
#include "xex/title_update.h"

extern "C" void __imp__sub_8269ADB8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82689900(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_831698C8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_83173418(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_831718A8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_8315C8C0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82610798(PPCContext& __restrict ctx, uint8_t* base);

namespace {

// The gems' textures by their images' names (seen in the running game without the underscore their files have in front).
constexpr std::string_view kGems[] = {
    "S601_Penguin", "S602_Triceratops", "S603_UndeadAx", "S604_LifeWhip", "S605_DarkSnakeMage",
    "S606_EarthDumbell", "S607_Falconer", "S608_FireSamurai", "S609_LifeSword", "S610_DrKrankcase",
    "S611_HoodSickle", "S612_TaeKwonCrow", "S613_GoldenQueen", "S614_Wolfgang", "S615_Painyatta",
    "S616_StaffSphinx", "S617_ThrownFourArms", "S618_ArcherGoat", "S619_TwinbladesLightGirl",
    "S620_BazookaFireFox", "S621_ChompyMage", "S622_Air_Bad_Juju", "S623_Water_Grave_Clobberer",
    "S624_Light_Blaster_Tron", "S625_ArcherRobot", "S626_TwinbladesChainsaw", "S627_Sensei_Kaos",
    "S628_SwordArmor", "S629_PistolSquid", "S630_Sensei_CrashBandicoot", "S631_Sensei_NeoCortex"};
// Not the ten "ClassIcon_<Weapon>": a battle class's gem teaches its Imaginators something and brings nobody.
constexpr uint32_t kSide = 64;
constexpr uint32_t kLevels = 5;
constexpr int kMarkSide = 128;  // ours, sharper than the game's portraits

constexpr uint32_t kImageName = 0x08;   // in an igImage2
constexpr uint32_t kImageWidth = 0x34;  // 16 bits each
constexpr uint32_t kImageHeight = 0x36;
constexpr uint32_t kImageLevels = 0x3A;
constexpr uint32_t kImageHandle = 0x54;
constexpr uint32_t kRecordFetch = 0x24;  // the fetch constant in a texture's record

constexpr char kMarkArchive[] = "Emblems_2016.pak";
constexpr std::string_view kMarkName = "!QuestIcons_QuestionMark`tga,101.igz";
constexpr std::array<uint8_t, 3> kPlate = {33, 40, 74};

constexpr uint32_t kGemTracker = 0x8204FC38;  // vtable
constexpr uint32_t kFramework = 0x837E8C68;   // the pointer to the CMetaGameFramework
constexpr uint32_t kMessageTracker = 0x80;    // in the message's data
constexpr uint32_t kBehaviorTracker = 0x160;  // the handle in the message's behaviour, in both builds
constexpr uint32_t kUnresolved = 0x30000000;  // a handle that has no object at +0x14 (yet)

// The tracker's fields: its type, its toy's data, and all the message shows. The title update's exe has a smaller
// tracker, with the type 4 bytes further on and the others 0x40 bytes before (sub_831698C8 beside the update's 8316B418,
// 2026-12-24: the same code but for these offsets; the preview's three functions the same, 2026-12-27), and the address map
// moves addresses only, so they are picked per build.
struct TrackerFields {
  uint32_t type;
  uint32_t toy;
  std::array<uint32_t, 7> shown;
  std::array<uint32_t, 3> preview;  // the film's spoken line, the toy, the film
};
const TrackerFields& Fields() {
  static const TrackerFields fields = skylanders::xex::OwnTitleUpdate(SKYLANDERS_XEX_SHA256).empty()
                                          ? TrackerFields{0x08, 0xBC, {0x90, 0x94, 0x98, 0x9C, 0xB0, 0xB4, 0xBC}, {0xB8, 0xBC, 0xC0}}
                                          : TrackerFields{0x0C, 0x7C, {0x50, 0x54, 0x58, 0x5C, 0x70, 0x74, 0x7C}, {0x78, 0x7C, 0x80}};
  return fields;
}

std::filesystem::path g_rom;

uint32_t Word(const uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<uint32_t>(base + address); }
void PutWord(uint8_t* base, uint32_t address, uint32_t value) {
  rex::memory::store_and_swap<uint32_t>(base + address, value);
}
bool GuestPointer(uint32_t v) { return v >= 0x40000000 && v < 0xC0000000 && !(v & 3); }

// The found tracker's fields are the joiner's as long as this lives.
template <size_t N>
class Lent {
 public:
  Lent(uint8_t* base, uint32_t found, uint32_t joiner, const std::array<uint32_t, N>& fields)
      : base_(base), found_(found), fields_(fields) {
    for (size_t i = 0; i < N; ++i) {
      own_[i] = Word(base, found + fields[i]);
      PutWord(base, found + fields[i], Word(base, joiner + fields[i]));
    }
  }
  ~Lent() {
    for (size_t i = 0; i < N; ++i) PutWord(base_, found_ + fields_[i], own_[i]);
  }
  Lent(const Lent&) = delete;
  Lent& operator=(const Lent&) = delete;

 private:
  uint8_t* base_;
  uint32_t found_;
  const std::array<uint32_t, N>& fields_;
  std::array<uint32_t, N> own_;
};

// The last message's trackers, 0: the game's own message. On the game's thread.
struct Named {
  uint32_t found = 0, joiner = 0;
} g_named;

// One of the preview's functions, with the names of the message before it.
void Preview(PPCFunc* function, PPCContext& ctx, uint8_t* base) {
  if (g_named.joiner && skylanders::run::GemsAreRandom()) {
    const uint32_t handle = Word(base, ctx.r3.u32 + kBehaviorTracker);
    if (GuestPointer(handle) && !(Word(base, handle) & kUnresolved) && Word(base, handle + 0x14) == g_named.found) {
      const Lent lent(base, g_named.found, g_named.joiner, Fields().preview);
      return function(ctx, base);
    }
  }
  function(ctx, base);
}

void LoadQuestionMark(const std::filesystem::path& rom) {
  namespace alchemy = skylanders::alchemy;
  const auto archive = alchemy::IgaArchive::Open(rom / "archives" / kMarkArchive);
  for (size_t i = 0; archive && i < archive->size(); ++i) {
    if (!std::string_view(archive->name(i)).ends_with(kMarkName)) continue;
    auto data = archive->Read(i);
    const auto file = data ? alchemy::IgzFile::Parse(std::move(*data)) : std::nullopt;
    auto rgba = file ? file->DecodeFirstImage() : std::nullopt;
    if (!rgba) break;
    skylanders::portal::FlipRows(rgba->pixels, rgba->width);  // stored upside down, as all of them
    REXLOG_INFO("Soul Gem mark: the game's question mark, {} x {}", rgba->width, rgba->height);
    skylanders::SetGemQuestionMark(kMarkSide, kMarkSide,
                                   skylanders::portal::PlatePicture(rgba->pixels, rgba->width, rgba->height, kMarkSide,
                                                                    0.72f, kPlate));
    return;
  }
  REXLOG_WARN("Soul Gem mark: no question mark in {}, the gems keep their portraits", kMarkArchive);
}

// The game's list of the trackers of `tracker`'s type.
struct Trackers {
  uint32_t count = 0;
  uint32_t items = 0;  // the address of their pointers, 0: not there as expected
};
Trackers TrackersLike(const uint8_t* base, uint32_t tracker) {
  uint32_t at = Word(base, kFramework);
  for (const uint32_t field : {0x20u, 0x0Cu}) {
    if (!GuestPointer(at)) return {};
    at = Word(base, at + field);
  }
  const uint32_t type = Word(base, tracker + Fields().type);
  if (!GuestPointer(at) || type >= 64) return {};
  const Trackers out{Word(base, at + 12 * type), Word(base, at + 12 * type + 8)};
  return out.count > 0 && out.count <= 512 && GuestPointer(out.items) ? out : Trackers{};
}

// The Skylander of a tracker by its toy's data, "" when that isn't loaded.
std::string ToyOf(const uint8_t* base, uint32_t tracker) {
  const uint32_t handle = Word(base, tracker + Fields().toy);
  if (!GuestPointer(handle) || (Word(base, handle) & kUnresolved)) return {};
  const uint32_t toy = Word(base, handle + 0x14);
  const uint32_t id = GuestPointer(toy) ? Word(base, toy + 8) : 0;
  if (id > 0xFFFF) return {};
  const auto* sky = skylanders::portal::FindSkylander(uint16_t(id), 0);
  return sky ? std::string(skylanders::portal::CharacterName(*sky)) : std::string();
}

// The tracker of the one who joins from the gem of `found`, 0 to leave the message as it is.
uint32_t JoinerTracker(const uint8_t* base, uint32_t found) {
  const Trackers all = TrackersLike(base, found);
  if (!all.items) {
    REXLOG_WARN("Soul Gem mark: the game's list of Soul Gems isn't as expected, its message stays");
    return 0;
  }
  uint32_t place = 0;
  while (place < all.count && Word(base, all.items + 4 * place) != found) ++place;
  const std::string gem = imaginatorsrecomp::SoulGemAt(place);
  if (gem.empty()) return 0;
  const std::string joins = skylanders::GemJoiner(gem);
  const std::string key = skylanders::portal::run::NameKey(joins);
  if (key.empty() || key == skylanders::portal::run::NameKey(gem)) return 0;
  // This game's own gems first: somebody who came back has an older one too.
  for (const bool own : {true, false}) {
    for (uint32_t i = 0; i < all.count; ++i) {
      const std::string name = imaginatorsrecomp::SoulGemAt(i);
      if (name.empty() == own) continue;
      const uint32_t tracker = Word(base, all.items + 4 * i);
      if (!GuestPointer(tracker) || Word(base, tracker) != kGemTracker) continue;
      const std::string toy = ToyOf(base, tracker);
      if (toy.empty() || skylanders::portal::run::NameKey(own ? name : toy) != key) continue;
      REXLOG_INFO("Soul Gem mark: the message for {}'s gem shows {}", gem, joins);
      skylanders::GemBoxNames(joins);  // the menu's own line would only cover it
      return tracker;
    }
  }
  REXLOG_WARN("Soul Gem mark: no Soul Gem of {} loaded, the message for {}'s gem stays", joins, gem);
  return 0;
}

}  // namespace

namespace imaginatorsrecomp {

void InstallGemMark(const std::filesystem::path& rom_dir) { g_rom = rom_dir; }

void GemMarkFrame(uint8_t* base) {
  static bool loading = false;
  const bool random = skylanders::run::GemsAreRandom();
  if (random && !loading && !g_rom.empty()) {
    loading = true;
    std::thread(LoadQuestionMark, g_rom).detach();
  }
  skylanders::GemMarkFrame(base);
  // Asked all the time while the switch is on, so the answer is there when a gem is taken.
  if (random) skylanders::GemJoiner({});
}

}  // namespace imaginatorsrecomp

namespace {

// The gem portrait's name an igImage2 has, empty for every other picture.
std::string_view GemPortrait(const uint8_t* base, uint32_t image) {
  const auto half = [&](uint32_t field) { return rex::memory::load_and_swap<uint16_t>(base + image + field); };
  if (half(kImageWidth) != kSide || half(kImageHeight) != kSide || half(kImageLevels) != kLevels) return {};
  const uint32_t text = Word(base, image + kImageName) & ~1u;  // the lowest bit may be a tag
  if (text < 0x40000000 || text >= 0xC0000000) return {};
  const char* chars = reinterpret_cast<const char*>(base + text);
  std::string_view name(chars, strnlen(chars, 64));
  if (name.starts_with('_')) name.remove_prefix(1);
  for (const std::string_view portrait : kGems) {
    if (name == portrait) return name;
  }
  return {};
}

}  // namespace

// The game makes the GPU texture of a picture while its file is loaded.
REX_HOOK_RAW(sub_82689900) {
  const uint32_t image = ctx.r5.u32;
  __imp__sub_82689900(ctx, base);
  const uint32_t record = ctx.r3.u32;
  if (!record || image < 0x40000000 || image >= 0xC0000000) return;
  const std::string_view name = GemPortrait(base, image);
  if (!name.empty()) skylanders::GemTextureMade(base, record + 0x20, kSide, kSide, std::string(name));
}

// The same at its first draw, for the pictures that wait for it.
REX_HOOK_RAW(sub_8269ADB8) {
  const uint32_t context = ctx.r4.u32, image = ctx.r5.u32;
  const bool made_before = Word(base, image + kImageHandle) != 0xFFFFFFFF;
  __imp__sub_8269ADB8(ctx, base);
  const uint32_t handle = Word(base, image + kImageHandle);
  if (made_before || handle == 0xFFFFFFFF) return;
  const std::string_view name = GemPortrait(base, image);
  if (name.empty()) return;
  PPCContext call = ctx;  // its own registers: the game's code goes on with what sub_8269ADB8 left
  call.r3.u64 = context;
  call.r4.u64 = handle;
  sub_82610798(call, base);
  if (const uint32_t record = call.r3.u32) {
    skylanders::GemTextureMade(base, record + kRecordFetch, kSide, kSide, std::string(name));
  }
}

// The game fills the message for a collectible.
REX_HOOK_RAW(sub_831698C8) {
  uint32_t found = 0, joiner = 0;
  if (skylanders::run::GemsAreRandom()) {
    const uint32_t data = GuestPointer(ctx.r4.u32) ? Word(base, ctx.r4.u32 + 0x14) : 0;
    found = GuestPointer(data) ? Word(base, data + kMessageTracker) : 0;
    if (GuestPointer(found) && Word(base, found) == kGemTracker) joiner = JoinerTracker(base, found);
  }
  g_named = {joiner ? found : 0, joiner};
  if (!joiner) {
    __imp__sub_831698C8(ctx, base);
    return;
  }
  const Lent lent(base, found, joiner, Fields().shown);
  __imp__sub_831698C8(ctx, base);
}

// The answer to the message (and the question after it), the film's start, its spoken line.
REX_HOOK_RAW(sub_83173418) { Preview(__imp__sub_83173418, ctx, base); }
REX_HOOK_RAW(sub_831718A8) { Preview(__imp__sub_831718A8, ctx, base); }
REX_HOOK_RAW(sub_8315C8C0) { Preview(__imp__sub_8315C8C0, ctx, base); }
