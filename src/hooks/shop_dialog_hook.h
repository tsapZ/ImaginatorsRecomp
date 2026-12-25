// The run's shop in the game's own dialogue window (shop_dialog_hook.cpp), only in a Soul Gem run with the shop character.
// On the game's thread.

#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace imaginatorsrecomp {

// `player` (0 to 3) talked to the shop character, visit `visit` of the library's: the window opens in the next frame. False when it
// can't, then the page of our own is the shop.
bool ShopDialogAsked(uint32_t player, uint32_t visit);

// The window is up, or one of its questions follows.
bool ShopDialogOpen();

// Once a frame (seller_hook.cpp); `hub`: the hub is there.
void ShopDialogFrame(PPCContext& ctx, uint8_t* base, bool hub);

}  // namespace imaginatorsrecomp
