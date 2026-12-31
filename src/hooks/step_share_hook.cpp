// The camera of a land vehicle swings back after a drift by a growing share of the angle in each frame (sub_82F1AD38, as in
// SuperChargers), so at a high frame rate it snaps back (found by reading the code for such steps, 2026-12-31). The console's share
// for 1/30 s becomes the share that leads to the same angle after the same time. At 30 FPS and below nothing changes.

#include <algorithm>
#include <cmath>

#include <rex/cvar.h>
#include <rex/ppc/context.h>

REXCVAR_DEFINE_BOOL(fix_step_shares, true, "Extras", "Test: false lets the camera after a drift take its share once per frame, as in the game");

// f10 the share of the drift's angle that goes in this frame, f30 the frame's seconds.
void DriftCameraHook(PPCRegister& f10, PPCRegister& f30) {
  if (!REXCVAR_GET(fix_step_shares) || !(f10.f64 > 0) || f10.f64 >= 1 || !(f30.f64 > 0)) return;
  f10.f64 = double(float(1.0 - std::pow(1.0 - f10.f64, std::min(f30.f64 * 30.0, 1.0))));
}
