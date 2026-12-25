// Older Skylanders at full strength (Core of Light #201).
//
// Imaginators weakens every toy from the earlier games: LooseData/systemData.igz (permanent.pak; the title update
// carries no copy) holds one CToyYearDamageModifiers with four floats, +8 Imaginators toys' incoming damage 1.0,
// +C their outgoing 1.0, +10 every other toy's incoming 1.5, +14 their outgoing 0.65 (member names and offsets from
// its registrar sub_82C8B1F0; all four default to 1.0, the file sets the 1.5 and the 0.65). So an older Skylander
// takes 1.5 times the damage and deals 0.65 times.
//
// The only reader is the damage calculation sub_82F4A728 (a kit read watch on the 0.65 while Chop Chop attacked:
// 5 reads, one call chain, 2026-12-15 runs/im_toyyear_1215.txt). For the attacker and again for the victim it asks
// the character for its toy (no toy: that side's factor is left out for the attacker, 1.5 for the victim), then the
// toy for its game (a virtual call), and compares that with 5, Imaginators: 0x82F4A8EC (attacker, +C or +14) and
// 0x82F4AA28 (victim, +8 or +10) are those two `cmpwi cr6,r3,5`. Each hook runs before its compare and, while the
// setting is on, makes an older toy's game 5, so the game's own branch picks the Imaginators toys' value. r3 isn't
// read again after the compare before it is loaded anew (mr r3,r25 after 0x82F4A900; lwz r3,16548(r10) after
// 0x82F4AA48). A victim without a toy, which also gets the 1.5 (a code review found it, 2026-12-15), never reaches
// the compare and keeps it. Nothing is written to the game's memory, so turning it off works at once.

#include <atomic>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

REXCVAR_DEFINE_BOOL(older_skylanders_full_strength, false, "Game",
                    "Skylanders from the earlier games deal and take damage like Imaginators' own (the game "
                    "lowers them: 0.65 times the damage dealt, 1.5 times the damage taken)");
// The portal menu's hint about it (skylanders-portal SetOlderSkylanderHint); the menu turns this off.
REXCVAR_DEFINE_BOOL(older_skylanders_hint, true, "Game",
                    "The portal menu says once per start, when you pick a Skylander from the earlier games, that they are "
                    "weaker in this game, and offers older_skylanders_full_strength. Off: never again");

namespace {

constexpr int32_t kImaginatorsToyGame = 5;

void CountAsImaginators(PPCRegister& toy_game, std::atomic<bool>& logged, const char* what) {
  if (!REXCVAR_GET(older_skylanders_full_strength) || toy_game.s32 == kImaginatorsToyGame) return;
  toy_game.u64 = kImaginatorsToyGame;
  if (!logged.exchange(true)) {
    REXLOG_INFO("Older Skylanders at full strength: {} like an Imaginators toy's (older_skylanders_full_strength)",
                what);
  }
}

}  // namespace

// 0x82F4A8EC cmpwi cr6,r3,5: the attacker's toy game; not 5 means 0.65 times the damage dealt.
void ToyYearOutgoingHook(PPCRegister& r3) {
  static std::atomic<bool> logged{false};
  CountAsImaginators(r3, logged, "damage dealt");
}

// 0x82F4AA28 cmpwi cr6,r3,5: the victim's toy game; not 5 means 1.5 times the damage taken.
void ToyYearIncomingHook(PPCRegister& r3) {
  static std::atomic<bool> logged{false};
  CountAsImaginators(r3, logged, "damage taken");
}
