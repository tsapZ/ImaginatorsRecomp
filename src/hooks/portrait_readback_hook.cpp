// The portraits of the player's own Imaginators (creation crystals) were black
// (ImaginatorsRecomp #15).
//
// The game renders the Imaginator into a full-screen render target, resolves it, and copies the
// picture out on the CPU with the XDK's XGUntileSurface (sub_83646FB8: r3 destination, r4 row
// pitch, r5 destination point, r6 source, r7 width, r8 height, r9 source rect, r10 bytes per
// texel) to build the portrait. On the 360 a resolve lands in main memory; here it stays in the
// GPU's copy unless it is read back, so the copy came out empty (Cemu shows the same). Reading back
// every resolve of every frame (readback_resolve) fixes it but costs about a fifth of the frame
// rate, and the target's address changes from run to run. Instead this asks the GPU for that one
// surface right before the copy (ReadBackResolvedMemory: only what was resolved there in the last
// frames), once per portrait. Found 2026-10-27 with guard pages on every resolved range: the only
// CPU reader is this call, while a level loads.
//
// The finished picture goes to the portal menu too, as the Imaginator's own on its card and in Core of Light (#296). Seen
// 2026-12-22 (Fire Knight, Water Ninja): one call per arrival, in the magic moment's state 21 (TakeHudPortrait), a
// 1280x704 surface, the rect 400,118 to 880,587, four bytes a texel in the order brightness, red, green, blue, nothing
// see-through.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/xmemory.h>

#include "game/guest_memory.h"
#include "game/magic_moment_watch.h"
#include "portal_rex/portal_menu.h"

REX_EXTERN(__imp__sub_83646FB8);  // XGUntileSurface (original)

namespace {

// The portrait as it lies in guest memory after the copy, cut to a square around its middle, for the menu.
void HandOverPortrait(rex::memory::Memory* memory, uint32_t destination, uint32_t pitch, uint32_t point, uint32_t rect,
                      uint32_t texel) {
  using imaginatorsrecomp::ReadGuest32;
  const std::optional<uint32_t> player = imaginatorsrecomp::PortraitPlayer(memory);
  if (!player || texel != 4 || !rect) return;
  uint32_t r[4] = {}, at[2] = {};
  for (uint32_t i = 0; i < 4; ++i) {
    const auto value = ReadGuest32(memory, rect + i * 4);
    if (!value || *value > 4096) return;
    r[i] = *value;
  }
  for (uint32_t i = 0; point && i < 2; ++i) {
    const auto value = ReadGuest32(memory, point + i * 4);
    if (!value || *value > 4096) return;
    at[i] = *value;
  }
  REXLOG_DEBUG("Portrait: rect {},{} to {},{} at {},{}, pitch {}", r[0], r[1], r[2], r[3], at[0], at[1], pitch);
  if (r[2] <= r[0] || r[3] <= r[1]) return;
  const uint32_t width = r[2] - r[0], height = r[3] - r[1], side = std::min(width, height);
  if (side < 64 || side > 1024 || pitch < (at[0] + width) * 4 || pitch > 65536) return;
  const uint32_t left = at[0] + (width - side) / 2, top = at[1] + (height - side) / 2;
  std::vector<uint8_t> rgba(size_t(side) * side * 4);
  std::vector<uint8_t> row(size_t(side) * 4);
  for (uint32_t y = 0; y < side; ++y) {
    const uint32_t from = destination + (top + y) * pitch + left * 4;
    if (!imaginatorsrecomp::GuestReadable(memory, from, side * 4)) return;
    std::memcpy(row.data(), memory->TranslateVirtual<const uint8_t*>(from), row.size());
    uint8_t* out = rgba.data() + size_t(y) * side * 4;
    for (uint32_t x = 0; x < side; ++x) {
      out[x * 4] = row[x * 4 + 1], out[x * 4 + 1] = row[x * 4 + 2], out[x * 4 + 2] = row[x * 4 + 3];
      out[x * 4 + 3] = 255;
    }
  }
  skylanders::KeepImaginatorPicture(*player, int(side), int(side), std::move(rgba));
}

}  // namespace

REX_HOOK_RAW(sub_83646FB8) {
  const uint32_t destination = ctx.r3.u32, pitch = ctx.r4.u32, point = ctx.r5.u32, rect = ctx.r9.u32, texel = ctx.r10.u32;
  if (auto* runtime = rex::Runtime::instance()) {
    auto* memory = runtime->memory();
    auto* graphics = runtime->graphics_system();
    // The whole tiled source surface: both sides padded to 32 texels, in whole pages.
    const uint64_t width = (ctx.r7.u32 + 31) & ~31u, height = (ctx.r8.u32 + 31) & ~31u;
    const uint64_t length = (width * height * ctx.r10.u32 + 4095) & ~uint64_t(4095);
    const uint32_t physical = memory ? memory->GetPhysicalAddress(ctx.r6.u32) : UINT32_MAX;
    if (graphics && physical != UINT32_MAX && length && length <= (64u << 20) &&
        graphics->ReadBackResolvedMemory(physical, uint32_t(length))) {
      static uint32_t count = 0;
      if (++count <= 8) {
        REXLOG_INFO("Portrait: read the rendered picture back from the GPU ({:#010x}, {} KB)",
                    physical, length >> 10);
      }
    }
  }
  __imp__sub_83646FB8(ctx, base);
  if (auto* runtime = rex::Runtime::instance(); runtime && runtime->memory()) {
    HandOverPortrait(runtime->memory(), destination, pitch, point, rect, texel);
  }
}
