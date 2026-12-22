#pragma once

// Opens the portal menu when the game asks a player for a Skylander ("Coloca tu Skylander en
// el Portal de Poder"), and closes it again if the game stops waiting before a figure was
// chosen. Reads the game's CMagicMoment state from guest memory; see magic_moment_watch.cpp.

#include <cstdint>
#include <optional>

namespace rex::memory {
class Memory;
}  // namespace rex::memory

namespace imaginatorsrecomp {

// Starts the watcher thread. Call once, after the runtime is set up.
void StartMagicMomentWatch(rex::memory::Memory* memory);

// Stops and joins it; call before the runtime (and its guest memory) goes away.
void StopMagicMomentWatch();

// True while the game runs its figure sequence (asking for a Skylander, bringing one in): any
// CMagicMoment state but Inactive, as of the last poll.
bool MagicMomentActive();

// The player (0-3) whose Skylander arrives right now, for the health bar's portrait the game takes of it (the state
// TakeHudPortrait and the ones around it); none otherwise. Any thread.
std::optional<uint32_t> PortraitPlayer(rex::memory::Memory* memory);

}  // namespace imaginatorsrecomp
