// The photo mode's side of this game (skylanders-portal portal_rex/photo_mode.h): photo_mode_hook.cpp.

#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace imaginatorsrecomp {

// The update of the game's clock (sub_828EF040, r3 = the CClock), with the time standing still while the mode is open. For the
// one hook on it, in level_script_time_hook.cpp.
void ClockUpdate(PPCContext& ctx, uint8_t* base);

// Whether the photo mode can open now: a level or the hub plays with a player in it, its time runs and its display is on
// (no pause menu, cutscene or load). UI thread; only reads.
bool PhotoModeCanOpen();

}  // namespace imaginatorsrecomp
