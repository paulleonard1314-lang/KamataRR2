#pragma once
// RR2 project: a player's song (assets/sound/song_file.h) as a stream of the mixer: brought to the rate the game plays its streams at and to the loudness of its music, a piece at a time as it is played.
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/stream_source.h"

namespace kamata::audio {

// `gain`: how loud to play it (assets::songGain), 0 while that is not known yet: the song then starts at a middle loudness and moves to its own once it is. Null when the bytes are no song.
std::unique_ptr<StreamFeed> openSongFeed(std::shared_ptr<const std::vector<std::uint8_t>> bytes, std::shared_ptr<const std::atomic<float>> gain);

}  // namespace kamata::audio
