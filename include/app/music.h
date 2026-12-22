#pragma once

// Background music from the flash "audio" partition (see tools/music/build.sh). toggle() starts it
// looping, or stops it if it is playing. It does nothing when the partition holds no music.
namespace music {

void toggle();

}  // namespace music
