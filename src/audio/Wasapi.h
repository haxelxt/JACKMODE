#pragma once
#include "audio/Wav.h"
#include <atomic>

namespace mono {
enum class Request { reference, spectral, shadow, room, staticEq, stop };
static_assert(static_cast<size_t>(Request::stop) == modes.size());
static_assert(std::atomic<float>::is_always_lock_free);
struct PlaybackControl {
    std::atomic<Request> command{Request::reference};
    std::atomic<float> volume{.5f};

    // Called only by the render thread, once per block.
    Request apply(Engine& engine, float intensity) const noexcept {
        const auto cmd = command.load(std::memory_order_relaxed);
        if (cmd != Request::stop) {
            engine.select(modes[static_cast<size_t>(cmd)], intensity);
            engine.volume(volume.load(std::memory_order_relaxed));
        }
        return cmd;
    }
};
struct PlaybackStats {
    unsigned bufferFrames;
    unsigned channels;
    unsigned emptyEvents;
    bool mmcss;
};
PlaybackStats play(const Clip& clip, Settings settings, const PlaybackControl& control);
}
