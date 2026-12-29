// Gold and experience gained right before a change of Skylander aren't lost.
//
// The game keeps a CPortalTag for every place on the portal. A changed value sets its _pendingWrite, and sub_82D68600 decides
// when that is written: at once for a few (a level, gold spent), else 3 s after the last save with 100 gold or more, or after
// 30 s. Our portal menu and the quick swap take the figure off faster than that, and sub_82D50CF8
// clears the flags without a write, as it does for a toy lifted by hand.
//
// sub_82D6AA08 is the tag's update, called every frame for every tag (r3); it calls the decision while the tag is idle and
// _pendingWrite is set. Before it runs, the menu (skylanders-portal portal/save_wait.h) hears whether the figure has something
// that isn't written yet, a write under way (_isWriting) included. When the menu waits to take that figure off, the tag's own
// _forceInstantNextWrite is set: the decision then writes at once, by the game's own path. Nothing else is written here, and in
// ordinary play nothing is written earlier than before.
//
// Read in the recompiled code and the class's field table on 2026-12-26. Safe: the update reads these very fields of the same
// object right after. _forceInstantNextWrite is only read by the decision and cleared with the write or when the figure goes.
// _isWriting only stands until the tag's state machine has begun the write; from then until the last block is
// on the figure and read back the tag waits (_state 1) to go idle (_nextState 20). Both together leave no gap, so the menu can
// take the figure off with that word (2026-12-28). The last read of a figure that just went on looks the same: a moment longer.
// A blocked tag (_blockWrite) can't be written now, so nobody waits for it. The title
// update has the same fields.

#include <cstdint>

#include <rex/hook.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>

#include "portal/save_wait.h"

namespace {

// CPortalTag
constexpr uint32_t kHeaderReady = 0x08;   // _headerDataReady: it knows the figure that stands there
constexpr uint32_t kSerial = 0x0C;        // _serialNumber: the first four bytes of the figure, the lowest first
constexpr uint32_t kState = 0x74;        // _state
constexpr uint32_t kNextState = 0x78;    // _nextState, after a wait
constexpr uint32_t kWaits = 1, kIdle = 20;
constexpr uint32_t kReadAgain = 2, kResetOwner = 15;  // after a reset or a recovery; a reset's last block
constexpr uint32_t kPending = 0xA4D;     // _pendingWrite
constexpr uint32_t kBlocked = 0xA90;     // _blockWrite
constexpr uint32_t kWriteAtOnce = 0xA93; // _forceInstantNextWrite
constexpr uint32_t kWriteOnIdle = 0xA95; // _forceWriteOnIdle
constexpr uint32_t kWriting = 0xA96;     // _isWriting

}  // namespace

extern "C" void __imp__sub_82D6AA08(PPCContext& __restrict ctx, uint8_t* base);

REX_HOOK_RAW(sub_82D6AA08) {
  uint8_t* const tag = base + ctx.r3.u32;
  const uint32_t state = rex::memory::load_and_swap<uint32_t>(tag + kState);
  const uint32_t next = rex::memory::load_and_swap<uint32_t>(tag + kNextState);
  // Not only a save goes on after _isWriting: a reset writes its blocks, then the owner's, and reads all again. The step that
  // starts it clears _headerDataReady (a recovery's too), so these states are looked at without that flag: only a reset or a
  // recovery sets them, and the serial number is still that figure's.
  const bool resets = state == kResetOwner || (state == kWaits && (next == kResetOwner || next == kReadAgain));
  // A write asked for while the last one still goes on (gearbits spent twice) waits in _forceWriteOnIdle, not in _pendingWrite: the
  // tag's update begins it in the first idle frame, after this hook. Without it that frame would say that nothing is left.
  if (tag[kHeaderReady] || resets) {
    const bool pending = tag[kHeaderReady] && tag[kPending] && !tag[kBlocked];
    const uint32_t serial = rex::memory::load_and_swap<uint32_t>(tag + kSerial);
    const bool writes = tag[kWriting] || tag[kWriteOnIdle] || resets || (state == kWaits && next == kIdle);
    const bool now = skylanders::portal::GameFigureSaves().Report(serial, pending || writes, true);
    if (now && pending) tag[kWriteAtOnce] = 1;
  }
  __imp__sub_82D6AA08(ctx, base);
}
