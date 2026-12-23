#pragma once
#include "audio/Wav.h"
#include <atomic>

namespace mono {
enum class Request { reference, spectral, shadow, room, staticEq, stop };
static_assert(static_cast<size_t>(Request::stop) == modes.size());
struct PlaybackStats {
    unsigned bufferFrames;
    unsigned channels;
    unsigned emptyEvents;
    bool mmcss;
};
PlaybackStats play(const Clip& clip, Settings settings, const std::atomic<Request>& request);
}
