// Spyro's Adventure's Heroic Challenges stay on a Skylander that plays in Imaginators.
//
// A figure keeps the 32 challenges it has done as a bit each, in the four bytes at +0x46 of its main area (Spyro's Adventure
// loads them at 0x8275A8C8 and saves them at 0x8275AC68). Imaginators' save of a toy, sub_82D65438, empties 60 bytes from
// +0x20 on for the nickname, those four among them, and writes only the nickname again: after one save in this game all
// 32 were gone (a test figure in a kit run, 2026-12-26; Giants and SuperChargers leave them alone). The title update 1.1.0
// empties only 30 bytes there (0x82D66850), so its own save leaves the four alone and the hook does nothing with it.
//
// 0x82D654E0 is the call that empties them, sub_836C7420(r3 = main area + 0x20, 0, 60). r30 is the toy: its id at +20, the
// main area as it was read from the figure at +164, so the four bytes are still there. For a character that can have them
// the hook empties the 60 bytes itself without those four and goes on behind the call; for every other toy the game does it.
// Safe: a nickname of these characters ends at +0x3F, the longer ones belong to toys with an id from 2016 on.

#include <cstdint>
#include <cstring>

#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include "portal/figure_edit.h"

bool KeepHeroicChallengesHook(PPCRegister& r3, PPCRegister& r5, PPCRegister& r30) {
  constexpr uint32_t kId = 20;                  // in the toy
  constexpr uint32_t kFirst = 0x46 - 0x20;      // from the nickname on
  constexpr uint32_t kBehind = kFirst + 4;
  if (r5.u32 != 60) return false;
  auto* memory = rex::system::kernel_state()->memory();
  const uint8_t* id = memory->TranslateVirtual<uint8_t*>(r30.u32 + kId);
  const uint32_t toy = uint32_t{id[0]} << 24 | uint32_t{id[1]} << 16 | uint32_t{id[2]} << 8 | id[3];
  if (toy >= 2016 || !skylanders::portal::HasHeroicChallenges(static_cast<uint16_t>(toy))) return false;
  uint8_t* area = memory->TranslateVirtual<uint8_t*>(r3.u32);
  std::memset(area, 0, kFirst);
  std::memset(area + kBehind, 0, 60 - kBehind);
  return true;
}
