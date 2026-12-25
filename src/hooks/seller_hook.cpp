// The shop character in the hub, only in a Soul Gem run with the shop (run_soul_gems, run_shop and run_seller, all off by default).
// Who he is: kSeller below, one line. Who has the shop is the library's (portal_rex/run_seller.h), the page too (run_shop.h).
// Without such a run the hook here goes straight on to the game's own function.
//
// Nobody is made and nobody is taken away: Buzz stands at the training ground at 1172 265 1320, from the first visit on, with
// a chat of his own, and only the press on him opens our page instead of it. Persephone's press opens the abilities, so not her; Hugo is not there yet in an early save (tour 2026-12-25).
//
// The press, read in the recompiled code (2026-12-25), instruction for instruction as in SuperChargers: a CInteraction (vtable
// 8215E020) has at +0x10 a handle to its entity, at +0x38 the state, at +0x3C a handle to the player (CPlayer, _playerId at
// +0x40). A press that got through sets the state to 5, "interacted" (sub_82F4B2C8), which calls sub_82F43998: the sound, the event
// and the message to the entity.
// state 4 is somebody who is still holding the button and has a function of its own; a run with a log of both showed a short press on
// Ari in SuperChargers go from 3 (the button shows) straight to 5. For the shop character in such a
// run that call is left out: his script hears nothing of the press.
//
// Talked to again: after a press the game switches the entity's CInteractionComponent off (sub_82E8B400 -> sub_82E74EC0: bit 0x8000
// of the component's +0x10, for a component whose _delayToReactivate is below 0), and the script's node enableInteraction_v2 at the
// end of the chat switches it on again. His chat is the call left out, so the shop does what the node does once it is closed: the
// bit, then sub_825F9EA8 (the game's own way everywhere: sub_82F365E8 has the same three instructions), which starts the
// component's states from the beginning. Without it Buzz answered once per visit of the hub (run 11r, 2026-12-25).

#include "hooks/seller_hook.h"

#include <algorithm>
#include <array>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>

#include "dev/where.h"
#include "hooks/shop_dialog_hook.h"
#include "portal_rex/run_seller.h"
#include "portal_rex/run_shop.h"

// The library's (portal_rex/run_rules.cpp).
REXCVAR_DECLARE(bool, run_soul_gems);
REXCVAR_DECLARE(bool, run_shop);
REXCVAR_DECLARE(bool, run_seller);

extern "C" void __imp__sub_82F43998(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82494D40(PPCContext& __restrict ctx, uint8_t* base);  // the object of the handle at r3, 0 for none
extern "C" void sub_82CB4DB8(PPCContext& __restrict ctx, uint8_t* base);  // the class CInteractionComponent
extern "C" void sub_825FAC30(PPCContext& __restrict ctx, uint8_t* base);  // (entity, class, n) its nth component of the class
extern "C" void sub_825F9EA8(PPCContext& __restrict ctx, uint8_t* base);  // a component's enabled bit was changed

namespace imaginatorsrecomp {
namespace {

// Who sells: the hub's entity of this name.
constexpr std::string_view kSeller = "Buzz_Character";
// The hub as the game names its archive (Hub_2016.pak), in lower case.
constexpr std::string_view kHub = "hub_2016";
bool IsHub(std::string_view level) {
  if (const size_t slash = level.find_last_of("/\\"); slash != level.npos) level.remove_prefix(slash + 1);
  return std::equal(level.begin(), level.end(), kHub.begin(), kHub.end(),
                    [](char a, char b) { return (a >= 'A' && a <= 'Z' ? char(a + 32) : a) == b; });
}

constexpr uint32_t kEntityHandle = 0x10, kPlayerHandle = 0x3C;  // of a CInteraction
constexpr uint32_t kEntityName = 0x64;                          // CEntity _name
constexpr uint32_t kPlayerId = 0x40;                            // CPlayer _playerId

constexpr uint32_t kComponentFlags = 0x10, kEnabled = 0x8000;    // of a component
constexpr uint32_t kComponentInteraction = 0x1C;                // of a CInteractionComponent

uint32_t g_pressed = 0;           // his component, switched off by the press
uint32_t g_pressed_frames = 0;    // since then
constexpr uint32_t kAwakeAfter = 30;
bool g_in_hub = false;            // the library was told so
bool g_there = false;             // it asked for him in this visit of the hub
std::array<uint32_t, 2> g_age{};  // frames of player 1 since each player was last seen
constexpr uint32_t kGoneAfter = 30;

uint32_t Load(uint8_t* base, uint32_t at) { return rex::memory::load_and_swap<uint32_t>(base + at); }
bool GuestPointer(uint32_t v) { return v >= 0x40000000 && v < 0xC0000000; }

// Calls into the game from the hook, on a frame below the caller's; every register and the floating-point mode are as before
// afterwards.
class GuestCall {
 public:
  explicit GuestCall(PPCContext& ctx) : ctx_(ctx), saved_(ctx) { ctx_.r1.u64 = saved_.r1.u64 - 512; }
  ~GuestCall() {
    ctx_ = saved_;
    ctx_.fpscr.restoreGuestBits(saved_.fpscr.csr);
  }
  GuestCall(const GuestCall&) = delete;
  GuestCall& operator=(const GuestCall&) = delete;

 private:
  PPCContext& ctx_;
  PPCContext saved_;
};

// The object behind the handle at `at`, the way sub_82F43998 itself asks for the entity and the player.
uint32_t Behind(PPCContext& ctx, uint8_t* base, uint32_t at) {
  GuestCall call(ctx);
  ctx.r3.u64 = at;
  sub_82494D40(ctx, base);
  return GuestPointer(ctx.r3.u32) ? ctx.r3.u32 : 0;
}

// An entity's name without the level in front ("Hub_2016.Buzz_Character" and "Buzz_Character" are both his). Bit 0 of a text's address is a tag.
std::string NameOf(uint8_t* base, uint32_t entity) {
  const uint32_t text = Load(base, entity + kEntityName) & ~1u;
  std::string name;
  if (!GuestPointer(text)) return name;
  for (uint32_t k = 0; k < 80 && base[text + k]; ++k) name += char(base[text + k]);
  if (const size_t dot = name.rfind('.'); dot != std::string::npos) name.erase(0, dot + 1);
  return name;
}

// The component of the entity that has this interaction, 0 for none.
uint32_t ComponentOf(PPCContext& ctx, uint8_t* base, uint32_t entity, uint32_t interaction) {
  for (uint32_t n = 0; n < 8; ++n) {
    GuestCall call(ctx);
    sub_82CB4DB8(ctx, base);
    ctx.r4.u64 = ctx.r3.u32;
    ctx.r3.u64 = entity;
    ctx.r5.u64 = n;
    sub_825FAC30(ctx, base);
    const uint32_t component = ctx.r3.u32;
    if (!GuestPointer(component)) return 0;
    if (Load(base, component + kComponentInteraction) == interaction) return component;
  }
  return 0;
}

// He can be talked to again, once the shop is closed.
void WakeHim(PPCContext& ctx, uint8_t* base) {
  if (!g_pressed || ++g_pressed_frames < kAwakeAfter || ShopDialogOpen()) return;
  const uint32_t component = g_pressed, flags = Load(base, component + kComponentFlags);
  g_pressed = 0;
  if (flags & kEnabled) return;
  rex::memory::store_and_swap<uint32_t>(base + component + kComponentFlags, flags | kEnabled);
  GuestCall call(ctx);
  ctx.r3.u64 = component;
  sub_825F9EA8(ctx, base);
  REXLOG_INFO("Seller: Buzz can be talked to again");
}

// True when the press was the shop keeper's: the game's part of it is left out then.
bool Pressed(PPCContext& ctx, uint8_t* base, uint32_t interaction) {
  const uint32_t entity = Behind(ctx, base, interaction + kEntityHandle);
  if (!entity) {
    REXLOG_INFO("Seller: a press on something without an entity");
    return false;
  }
  const std::string name = NameOf(base, entity);
  if (name != kSeller) {
    REXLOG_INFO("Seller: a press on \"{}\", not the shop keeper", name);
    return false;
  }
  const uint32_t player_object = Behind(ctx, base, interaction + kPlayerHandle);
  const uint32_t player = player_object ? Load(base, player_object + kPlayerId) : 4;
  if (player >= g_age.size()) {
    REXLOG_WARN("Seller: talked to by nobody who plays ({})", player);
    return false;
  }
  g_pressed = ComponentOf(ctx, base, entity, interaction);
  g_pressed_frames = 0;
  const auto answer = skylanders::run::SellerTalkedTo(player);
  if (answer.open && !ShopDialogAsked(player, answer.visit)) skylanders::run::OpenShopPage(player, answer.visit);
  return true;
}

}  // namespace

bool SellerWanted() { return REXCVAR_GET(run_seller) && REXCVAR_GET(run_shop) && REXCVAR_GET(run_soul_gems); }

void SellerFrame(PPCContext& ctx, uint8_t* base, const std::string& level, uint32_t player) {
  if (!SellerWanted() || !IsHub(level)) {
    ShopDialogFrame(ctx, base, false);
    if (g_in_hub) skylanders::run::SellerFrame({});
    g_in_hub = g_there = false;
    g_pressed = 0;  // the hub is gone, and he with it
    return;
  }
  if (player < g_age.size()) g_age[player] = 0;
  if (player != 0) return;
  g_in_hub = true;
  ShopDialogFrame(ctx, base, true);
  WakeHim(ctx, base);
  ++g_age[1];
  // The game's own state only, no clock of the PC's. A talk or a scene lets no press through by itself.
  skylanders::run::SellerSight sight;
  sight.in_hub = sight.calm = sight.may_open = true;
  sight.there = g_there;
  sight.players = 1u | (g_age[1] < kGoneAfter ? 2u : 0u);
  if (skylanders::run::SellerFrame(sight).make) {
    g_there = true;  // nothing to make
    REXLOG_INFO("Seller: Buzz, the hub's own, at the training ground");
  }
}

}  // namespace imaginatorsrecomp

// What a press on somebody or something does (see the top). Left out only for the shop keeper in a run with the shop; for
// everything else the game's own function runs as it is.
REX_HOOK_RAW(sub_82F43998) {
  using namespace imaginatorsrecomp;
  if (SellerWanted() && IsHub(skylanders::dev::ArchiveLevel()) && Pressed(ctx, base, ctx.r3.u32)) return;
  __imp__sub_82F43998(ctx, base);
}
