#pragma once

namespace imaginatorsrecomp {

// Once a frame, from the swap: whether Golden Arcade is the open level.
void DuckGalleryLevel(bool open);

// Whether the duck gallery needs no 30 FPS hold: the gun turns by time and the shots reach as far as at 30 FPS.
bool DuckGalleryInTime();

}  // namespace imaginatorsrecomp
