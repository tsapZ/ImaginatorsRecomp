// Older Skylanders at full strength (Core of Light #201).
//
// Imaginators weakens every toy from the earlier games: LooseData/systemData.igz (permanent.pak; the title update
// carries no copy) holds one CToyYearDamageModifiers with four floats, +8 Imaginators toys' incoming damage 1.0,
// +C their outgoing 1.0, +10 every other toy's incoming 1.5, +14 their outgoing 0.65 (member names and offsets from
// its registrar sub_82C8B1F0: names 82145BC8.., offset table 821B95E0 = 08 0C 10 14; all four default to 1.0, the
// file sets the 1.5 and the 0.65). So an older Skylander takes 1.5 times the damage and deals 0.65 times.
//
// The only reader is the damage calculation sub_82F4A728 (a kit read watch on the 0.65 while Chop Chop attacked:
// 5 reads, one call chain, 2026-12-15 runs/im_toyyear_1215.txt): r11 = the instance (global 0x837F4680), then
// - the attacker: a toy whose game (a virtual call) is 5, Imaginators, gets +C, else 0x82F4A8FC lfs f30,20(r11);
// - the victim: the same check, +8, else 0x82F4AA40 lfs f0,16(r11); then f30 *= f0.
// Each hook runs before its lfs and, while the setting is on, moves r11 back by 8, so an older toy reads the
// Imaginators toys' own value at +C / +8 instead. r11 isn't read again before it is loaded anew (0x82F4A900 goes
// on to a call or to lwz r11,36(r29); after 0x82F4AA40 comes fmuls, then lwz r11,36(r29)). Enemies aren't toys and
// never reach these loads. Nothing is written to the game's memory, so turning it off works at once.

#include <atomic>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

REXCVAR_DEFINE_BOOL(older_skylanders_full_strength, false, "Game",
                    "Skylanders from the earlier games deal and take damage like Imaginators' own (the game "
                    "lowers them: 0.65 times the damage dealt, 1.5 times the damage taken)");

namespace {

void LogOnce(std::atomic<bool>& logged, const char* what) {
  if (!logged.exchange(true)) {
    REXLOG_INFO("Older Skylanders at full strength: {} like an Imaginators toy's (older_skylanders_full_strength)",
                what);
  }
}

}  // namespace

// 0x82F4A8FC lfs f30,20(r11): an older attacker's outgoing multiplier (0.65).
void ToyYearOutgoingHook(PPCRegister& r11) {
  if (!REXCVAR_GET(older_skylanders_full_strength)) return;
  r11.u64 = uint32_t(r11.u32 - 8);
  static std::atomic<bool> logged{false};
  LogOnce(logged, "damage dealt");
}

// 0x82F4AA40 lfs f0,16(r11): an older victim's incoming multiplier (1.5).
void ToyYearIncomingHook(PPCRegister& r11) {
  if (!REXCVAR_GET(older_skylanders_full_strength)) return;
  r11.u64 = uint32_t(r11.u32 - 8);
  static std::atomic<bool> logged{false};
  LogOnce(logged, "damage taken");
}
