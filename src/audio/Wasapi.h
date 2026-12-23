#pragma once
#include "audio/Wav.h"
#include <atomic>

namespace mono {
enum class Request { reference, spectral, shadow, room, stop };
struct PlaybackStats {
    unsigned bufferFrames;
    unsigned channels;
    unsigned emptyEvents;
    bool mmcss;
};
PlaybackStats play(const Clip& clip, Settings settings, const std::atomic<Request>& request);
}
