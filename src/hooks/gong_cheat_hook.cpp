// The battle gong for every Skylander, as a cheat (Imaginators #20).
//
// Every story level has a battle gong that only a Sensei can ring (the battle it starts is part of
// the Sensei's own play). Its script asks the script binding isSensei (Sky-Chi class, name at
// 0x820D3AA0): the wrapper sub_82B3DCD8, which takes the arguments from the script machine, calls
// the native sub_82DFA750 ("is this toy a Sensei": toy id 600-650 at +20 of its toy data) and hands
// the script the answer and its negation, two bytes on its stack at r1+80 and r1+81.
//
// One midasm hook (config/default.toml) at 0x82B3DD30, the instruction right after that call: with
// cheat_gong_for_everyone on, the gong's own script gets a yes. Up to 0.10.0-beta.9 every script
// did, and others ask too: the floor buttons of Cradle of Creation (Level_508_Button) and of level
// 509 (Level_509_Button) then did nothing when stepped on, so the gates there stayed shut (Core of
// Light #260), and so do the world map, a rock of level 504 and the Sensei shrine. All script files
// of the disc were searched for isSensei: the gong's is the one shared script for every level,
// Scripts.Graph.common_BattleGong_Manager.
//
// Who asks is in the script machine's call frame (r30 here; sub_82572048 builds it): +4 the calling
// frame, whose +8 is its method, +0x24 of that the method's class, +8 of that the class's name.
// Every read is checked; anything unexpected keeps the real answer. The gong asks about three times
// a second while somebody is near it.
//
// Test runs (developer kit, Chop Chop, 2026-11-18, 2026-11-28 and 2026-12-17): with the cheat the gong
// lit up as for a real Sensei, no Sky-Chi meter appeared, Chop Chop's figure file after the run was
// byte for byte the one of the same run with the cheat off, and the buttons of level 508 work. The
// native code's own callers (the portal, the figure arrival) never saw the cheat.

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

#include "game/guest_memory.h"

REXCVAR_DEFINE_BOOL(cheat_gong_for_everyone, false, "Extras",
                    "Every Skylander can ring the battle gong, not only Senseis (achievements don't unlock while "
                    "it's on)");

namespace {

// The class of the script that made this call, "" when the frame isn't as expected.
std::string AskingScript(rex::memory::Memory* memory, uint32_t call_frame) {
  std::optional<uint32_t> at = call_frame;
  for (const uint32_t offset : {0x4u, 0x8u, 0x24u, 0x8u}) {
    at = *at ? imaginatorsrecomp::ReadGuest32(memory, *at + offset) : std::nullopt;
    if (!at) return {};
  }
  return *at ? imaginatorsrecomp::ReadGuestString(memory, *at).value_or("") : "";
}

}  // namespace

// lwz r11,12(r30) right after bl sub_82DFA750 in isSensei's wrapper: r30 is the script call's frame,
// r1+80 the "is a Sensei" byte and r1+81 its negation.
void GongSenseiHook(PPCRegister& r30, PPCRegister& r1) {
  if (!REXCVAR_GET(cheat_gong_for_everyone)) return;
  auto* memory = rex::system::kernel_state()->memory();
  auto* answer = memory->TranslateVirtual<uint8_t*>(r1.u32 + 80);
  if (answer[0]) return;  // a real Sensei
  if (AskingScript(memory, r30.u32) != "Scripts.Graph.common_BattleGong_Manager") return;
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) REXLOG_INFO("Gong for everyone: the battle gong takes a non-Sensei as a Sensei");
  answer[0] = 1;
  answer[1] = 0;
}
