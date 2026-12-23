#pragma once
#include "audio/Wav.h"
#include <atomic>
#include <string>

namespace mono {
enum class Request { reference, spectral, shadow, room, staticEq, cros, hybrid, stop };
static_assert(static_cast<size_t>(Request::stop) == modes.size());
static_assert(std::atomic<float>::is_always_lock_free);
// The UI resets this between workers. The audio thread publishes the format
// once at Start, then updates independent lock-free readings once per block.
struct PlaybackMonitor {
    std::wstring output;
    unsigned rate{}, capacity{}, channels{};
    bool mmcss{};
    std::atomic<bool> started{};
    std::atomic<unsigned long long> frames{};
    std::atomic<unsigned> emptyEvents{};
    std::atomic<float> correlation{}, dominance{}, rescue{}, volume{};
    std::atomic<Request> mode{Request::reference};

    void reset() noexcept {
        started = false;
        frames = 0;
        emptyEvents = 0;
        correlation = dominance = rescue = 0.f;
    }
    void begin(unsigned hz, unsigned size, unsigned count, bool priority) noexcept {
        rate = hz;
        capacity = size;
        channels = count;
        mmcss = priority;
        started.store(true, std::memory_order_release);
    }
    void report(Analysis a, unsigned count) noexcept {
        correlation.store(a.correlation, std::memory_order_relaxed);
        dominance.store(a.farDominance, std::memory_order_relaxed);
        rescue.store(a.rescue, std::memory_order_relaxed);
        frames.fetch_add(count, std::memory_order_relaxed);
    }
};
struct PlaybackControl {
    std::atomic<Request> command{Request::reference};
    std::atomic<float> volume{.5f};
    PlaybackMonitor* monitor{};
    std::atomic<float> mixLevel{HybridSettings{}.mixLevel}, directLevel{HybridSettings{}.directLevel};
    std::atomic<float> mixCut{}, directCut{};

    HybridSettings hybrid() const noexcept {
        return {mixLevel.load(std::memory_order_relaxed), directLevel.load(std::memory_order_relaxed),
                mixCut.load(std::memory_order_relaxed), directCut.load(std::memory_order_relaxed)};
    }

    // Called only by the render thread, once per block.
    Request apply(Engine& engine, float intensity) const noexcept {
        const auto cmd = command.load(std::memory_order_relaxed);
        if (cmd != Request::stop) {
            engine.select(modes[static_cast<size_t>(cmd)], intensity);
            const auto gain = volume.load(std::memory_order_relaxed);
            engine.volume(gain);
            engine.hybrid(hybrid());
            if (monitor) {
                monitor->mode.store(cmd, std::memory_order_relaxed);
                monitor->volume.store(gain, std::memory_order_relaxed);
            }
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
