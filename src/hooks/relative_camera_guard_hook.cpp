// A crash in the camera behind a Skylander or vehicle while the level has no zone. The same as SuperChargersRecomp's.
//
// sub_82DA14E8 (CRelativeCamera, every frame) takes two of its values, +148 and +152 of the state it fills, from the level's
// zone (CZoneInfo: the near and the far plane) when nothing else sets them: sub_82D82B50 hands it out, or 0 when there is
// none. SuperChargers crashed there in three test runs, after a level change that was asked for but didn't begin; Imaginators
// has the same code, and no run or report has shown the crash here yet. The state is the camera's own and lives on, so
// without a zone the two keep what they were a frame ago, and the game goes on in the level it is in.

#include <rex/ppc/context.h>

// Before 0x82DA166C (lfs f0,60(r3)); true jumps over both.
bool RelativeCameraGuardHook(PPCRegister& r3) { return r3.u32 == 0; }
