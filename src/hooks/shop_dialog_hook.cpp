// The run's shop in the game's own dialogue window (Core of Light #284). The disc has no shop menu (the store of this game was
// online), so the shop character offers one Skylander after the other in the window the game asks its questions in: the name as
// the title, what it is and the Light Shards as the text, "Buy" and "Next one" as the answers; B leaves. Nothing of it reaches the
// figure or the save.
//
// The window, read in the recompiled code (2026-12-25). The scripts' functions of CGuiNodes stand in two tables the program
// brings along, names at 83788CF0 and functions at 83788C38; openDialogTwoOptions is sub_82C10760, which hands on to
// sub_82E42618(project, player, title, text, answer 1, answer 2, pause, what else, delegate 1, delegate 2, delegate cancelled):
// - `project` is where a counted pointer to the open window goes, it must be 0; `player` the Skylander who may answer, 0 = all;
//   the texts are characters the game copies, and without the two answers the window only has its "OK"; the last four are places
//   of counted pointers, 0 in them = none.
// - It makes a CDialogBoxInfo (sub_82CA8D18) and gives it to the window, whose behaviour is a CGuiBehaviorDialogBox {+0x60 the
//   chosen answer: 0 none, 1, 2; +0x68 the CDialogBoxInfo}.
// - sub_82E3E070(behaviour, …) is "accepted": it calls what the answer has and closes the window through sub_82E3ABF0, which B
//   takes too. sub_82E3ABA0(behaviour, …) runs once a frame while the window is there, sub_82E392E0(project) closes it.

#include "hooks/shop_dialog_hook.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include "portal/figure_info.h"
#include "portal/run_logic.h"
#include "portal/run_way_text.h"
#include "portal/texts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/menu_parts.h"
#include "portal_rex/run_rules.h"
#include "portal_rex/run_seller.h"
#include "portal_rex/run_shop.h"

extern "C" void __imp__sub_82CA8D18(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82E3E070(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82E3ABF0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void __imp__sub_82E3ABA0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E42618(PPCContext& __restrict ctx, uint8_t* base);  // opens the window
extern "C" void sub_82E392E0(PPCContext& __restrict ctx, uint8_t* base);  // closes it
extern "C" void sub_824E15F8(PPCContext& __restrict ctx, uint8_t* base);  // one less who holds an object, 0 is fine

namespace {

namespace run = skylanders::run;
using Clock = std::chrono::steady_clock;

constexpr uint32_t kChoice = 0x60, kInfo = 0x68;  // of a CGuiBehaviorDialogBox
constexpr uint32_t kLine = 512;                   // bytes of one text
constexpr uint32_t kTexts = 4;

// kWare offers g_wares[g_ware]; kDone says who joined, kSoldOut that there is nobody left.
enum class Page { kWare, kDone, kSoldOut };
enum class Step { kClosed, kAsked, kOpen };  // kAsked: the window opens in the next frame

struct Ware {
  std::string skylander, name, element;
};

// The game's thread writes these; the window's hooks, which every window passes through, only ask g_info.
std::vector<Ware> g_wares;
size_t g_ware = 0;
Page g_page = Page::kWare;
Step g_step = Step::kClosed;
std::string g_joined;
bool g_too_little = false;
uint32_t g_player = 0, g_visit = 0;
uint32_t g_memory = 0;            // the project's place, a 0 for the delegates, then the texts
std::atomic<uint32_t> g_info{0};  // of our open window
bool g_making = false;            // in sub_82E42618 for ours
bool g_seen = false;              // it had a frame
uint32_t g_answer = 0;            // 0: left without one
bool g_gone = false;              // it closes
Clock::time_point g_since, g_used;

uint32_t Load(const uint8_t* base, uint32_t at) { return rex::memory::load_and_swap<uint32_t>(base + at); }
void Store(uint8_t* base, uint32_t at, uint32_t v) { rex::memory::store_and_swap<uint32_t>(base + at, v); }

// Calls of the game's functions on a stack of their own below the running one; what the running code left is there again after it.
class Calls {
 public:
  Calls(PPCContext& ctx, uint8_t* base) : ctx_(ctx), base_(base), saved_(ctx) { ctx_.r1.u64 = saved_.r1.u64 - 1024; }
  ~Calls() {
    ctx_ = saved_;
    ctx_.fpscr.restoreGuestBits(saved_.fpscr.csr);
  }
  Calls(const Calls&) = delete;
  Calls& operator=(const Calls&) = delete;
  void operator()(PPCFunc* function, uint32_t r3) {
    ctx_.r3.u64 = r3;
    function(ctx_, base_);
  }
  PPCContext& Registers() { return ctx_; }

 private:
  PPCContext& ctx_;
  uint8_t* base_;
  const PPCContext saved_;
};

const char* Tr(const char* en, const char* de) {
  return skylanders::texts::Pick(skylanders::menu_draw::GermanText(), en, de);
}

std::string With(std::string line, std::string_view what, std::string_view by) {
  if (const size_t at = line.find(what); at != line.npos) line.replace(at, what.size(), by);
  return line;
}

bool FillWares() {
  g_wares.clear();
  for (const run::SellerWare& sold : run::SellerWares()) {
    if (g_wares.size() == skylanders::portal::run::kShopSize) break;
    const auto* sky = skylanders::menu_draw::FigureOfCharacter(sold.skylander);
    Ware ware{sold.skylander, sold.skylander, "?"};
    if (sky) {
      ware.name = skylanders::portal::DisplayName(sky->name);
      ware.element = skylanders::menu_draw::ElementWord(skylanders::portal::FigureElement(*sky));
    }
    g_wares.push_back(std::move(ware));
  }
  if (g_ware >= g_wares.size()) g_ware = 0;
  return !g_wares.empty();
}

// The window that is up or just closed is let go.
void LetGo(PPCContext& ctx, uint8_t* base) {
  if (!g_memory) return;
  if (const uint32_t project = Load(base, g_memory)) {
    Store(base, g_memory, 0);
    Calls call(ctx, base);
    call(sub_824E15F8, project);
  }
}

void Open(PPCContext& ctx, uint8_t* base) {
  namespace way = skylanders::run_way_text;
  const uint32_t coins = run::CurrentChoices().coins;
  const bool german = skylanders::menu_draw::GermanText();
  std::string text[kTexts];
  if (g_page == Page::kWare) {
    const Ware& ware = g_wares[g_ware];
    text[0] = ware.name;
    text[1] = way::WareText(ware.element, skylanders::portal::run::kShopPrice, german);
    text[1] += "\n";
    text[1] += g_too_little ? With(Tr("That's not enough, you only have %c.", "Das reicht nicht, du hast nur %c."), "%c",
                                   way::ShardsWord(coins, german))
                            : way::ShardsText(coins, german);
    text[2] = Tr("Buy", "Kaufen");
    text[3] = g_wares.size() > 1 ? Tr("Next one", "N\xC3\xA4" "chster") : Tr("No, thanks", "Nein, danke");
  } else if (g_page == Page::kDone) {
    text[0] = With(Tr("%n joins your run!", "%n ist jetzt dabei!"), "%n", g_joined);
    text[1] = way::ShardsLeftText(coins, german);
    if (!g_wares.empty()) {
      text[2] = Tr("Who else is there?", "Wer ist noch da?");
      text[3] = Tr("That's all", "Das war's");
    }
  } else {
    text[0] = Tr("Sold out", "Ausverkauft");
    text[1] = Tr("Everybody I had is already with you.", "Alle, die ich hatte, sind schon bei dir.");
  }
  g_too_little = false;
  LetGo(ctx, base);
  Store(base, g_memory + 4, 0);
  uint32_t at[kTexts];
  for (uint32_t k = 0; k < kTexts; ++k) {
    at[k] = g_memory + 16 + k * kLine;
    text[k] = skylanders::texts::PlainSpaces(std::move(text[k]));
    // The buttons' font has no comma: a box stood in "Non, merci" (laptop run lang_im_1228).
    if (k >= 2) std::erase(text[k], ',');
    std::memset(base + at[k], 0, kLine);
    std::memcpy(base + at[k], text[k].data(), std::min<size_t>(text[k].size(), kLine - 1));
  }
  g_info = 0;
  g_answer = 0;
  g_gone = g_seen = false;
  {
    Calls call(ctx, base);
    PPCContext& r = call.Registers();
    r.r3.u64 = g_memory;
    r.r4.u64 = 0;
    r.r5.u64 = at[0];
    r.r6.u64 = at[1];
    r.r7.u64 = text[2].empty() ? 0 : at[2];
    r.r8.u64 = text[3].empty() ? 0 : at[3];
    r.r9.u64 = 1;  // the game waits
    r.r10.u64 = g_memory + 4;
    for (const uint32_t place : {84u, 92u, 100u}) Store(base, r.r1.u32 + place, g_memory + 4);
    g_making = true;
    sub_82E42618(r, base);
    g_making = false;
  }
  g_step = Step::kOpen;
  g_since = Clock::now();
  REXLOG_INFO("Shop: the window \"{}\" is asked for, {} coins, its info {:08X}", text[0], coins, g_info.load());
}

void Close(const char* why) {
  if (g_step == Step::kClosed) return;
  g_step = Step::kClosed;
  g_info = 0;
  g_wares.clear();
  REXLOG_INFO("Shop: closed ({})", why);
  run::SellerClosed(g_player, g_visit);
}

// The window is gone: what its answer asks for. False: the shop is over.
bool Next() {
  if (g_page == Page::kSoldOut || !g_answer) return false;
  if (g_page == Page::kDone) {
    if (g_answer != 1 || g_wares.empty()) return false;
    g_page = Page::kWare;
    return true;
  }
  if (g_answer == 2) {
    if (g_wares.size() < 2) return false;
    g_ware = (g_ware + 1) % g_wares.size();
    return true;
  }
  const Ware ware = g_wares[g_ware];
  const bool bought = run::Buy(ware.skylander);
  REXLOG_INFO("Shop: {} {}, {} coins left", ware.name, bought ? "bought" : "not bought", run::CurrentChoices().coins);
  if (!bought) {
    g_too_little = true;
    return true;
  }
  g_joined = ware.name;
  FillWares();
  g_page = Page::kDone;
  return true;
}

}  // namespace

namespace imaginatorsrecomp {

bool ShopDialogAsked(uint32_t player, uint32_t visit) {
  Close("a new visit");
  if (!g_memory) {
    g_memory = rex::system::kernel_state()->memory()->SystemHeapAlloc(16 + kTexts * kLine);
    if (!g_memory) return false;
    std::memset(rex::system::kernel_state()->memory()->TranslateVirtual(g_memory), 0, 16 + kTexts * kLine);
  }
  g_ware = 0;
  g_page = FillWares() ? Page::kWare : Page::kSoldOut;
  g_player = player;
  g_visit = visit;
  g_step = Step::kAsked;
  g_used = Clock::now();
  REXLOG_INFO("Shop: {} wares, {} coins", g_wares.size(), run::CurrentChoices().coins);
  return true;
}

bool ShopDialogOpen() { return g_step != Step::kClosed; }

void ShopDialogFrame(PPCContext& ctx, uint8_t* base, bool hub) {
  if (g_step == Step::kClosed) return;
  if (!hub) {
    if (g_step == Step::kOpen && Load(base, g_memory)) {
      Calls call(ctx, base);
      call(sub_82E392E0, g_memory);
    }
    LetGo(ctx, base);
    return Close("the hub is left");
  }
  if (g_step == Step::kAsked) return Open(ctx, base);
  const auto now = Clock::now();
  if (!g_seen && now - g_since > std::chrono::seconds(6)) {
    // Never seen: the page of our own is the shop.
    LetGo(ctx, base);
    g_step = Step::kClosed;
    g_info = 0;
    REXLOG_WARN("Shop: the window did not open, the page of our own does");
    run::OpenShopPage(g_player, g_visit);
    return;
  }
  // The window plays its way out first; two windows at once would share the answer.
  if (!g_seen || now - g_since < std::chrono::milliseconds(g_gone ? 250 : 1500)) return;
  LetGo(ctx, base);
  g_info = 0;
  if (Next()) {
    g_step = Step::kAsked;
    return;
  }
  Close(g_answer ? "answered" : "left");
}

}  // namespace imaginatorsrecomp

// A window's info: ours while we open one.
REX_HOOK_RAW(sub_82CA8D18) {
  __imp__sub_82CA8D18(ctx, base);
  if (g_making) g_info = ctx.r3.u32;
}

// "Accepted". The game goes on as with every window, our two answers have nothing to call.
REX_HOOK_RAW(sub_82E3E070) {
  const uint32_t ours = g_info.load(std::memory_order_relaxed);
  if (ours && Load(base, ctx.r3.u32 + kInfo) == ours) {
    g_answer = Load(base, ctx.r3.u32 + kChoice);
    REXLOG_INFO("Shop: answer {}", g_answer);
  }
  __imp__sub_82E3E070(ctx, base);
}

REX_HOOK_RAW(sub_82E3ABF0) {
  const uint32_t ours = g_info.load(std::memory_order_relaxed);
  if (ours && Load(base, ctx.r3.u32 + kInfo) == ours) g_gone = true;
  __imp__sub_82E3ABF0(ctx, base);
}

// Once a frame while a window is up: ours is there, and the shop is in use.
REX_HOOK_RAW(sub_82E3ABA0) {
  const uint32_t ours = g_info.load(std::memory_order_relaxed);
  if (ours && Load(base, ctx.r3.u32 + kInfo) == ours) {
    const auto now = Clock::now();
    if (!g_seen) REXLOG_INFO("Shop: the window is there");
    g_seen = true;
    g_since = now;
    if (now - g_used > std::chrono::seconds(5)) {
      g_used = now;
      run::SellerUsed(g_player, g_visit);
    }
  }
  __imp__sub_82E3ABA0(ctx, base);
}
