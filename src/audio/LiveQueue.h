#pragma once
#include "dsp/Engine.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace mono {
// Single owner. Drain captured packets and render on the output device's event.
// Limit drift correction to 0.2%. Drop stale data instead of accumulating delay.
class LiveQueue {
public:
    explicit LiveQueue(unsigned rate) : target_(rate / 50), fadeLength_(rate / 250) {}
    void reset() noexcept {
        clearBuffer();
        interrupt();
    }
    void push(Frame frame) noexcept {
        if (count_ == data_.size()) {
            head_ = (head_ + count_ - target_) % data_.size();
            count_ = target_;
            phase_ = 0;
            primed_ = false;
            interrupt();
        }
        data_[(head_ + count_) % data_.size()] = frame;
        ++count_;
    }
    // Raw resampler. Return the length before any starvation padding.
    size_t pull(std::span<Frame> dest) noexcept {
        const auto desired = std::max(target_, dest.size() + 2);
        if (!primed_ && count_ < desired) {
            std::fill(dest.begin(), dest.end(), Frame{});
            return 0;
        }
        primed_ = true;
        const double error = (static_cast<double>(count_) - desired) / static_cast<double>(target_);
        speed_ += .025 * (1.0 + std::clamp(error * .005, -.002, .002) - speed_);
        for (size_t i = 0; i < dest.size(); ++i) {
            if (count_ < 2) {
                clearBuffer();
                std::fill(dest.begin() + i, dest.end(), Frame{});
                return i;
            }
            const auto& a = data_[head_];
            const auto& b = data_[(head_ + 1) % data_.size()];
            const float t = static_cast<float>(phase_);
            dest[i] = {a.left + t * (b.left - a.left), a.right + t * (b.right - a.right)};
            phase_ += speed_;
            const auto consumed = static_cast<size_t>(phase_);
            phase_ -= static_cast<double>(consumed);
            head_ = (head_ + consumed) % data_.size();
            count_ -= consumed;
        }
        return dest.size();
    }

    // Fade after DSP so DC removal and delayed room reflections cannot leak into a gap.
    void render(Engine& engine, std::span<Frame> dest, size_t remaining = SIZE_MAX) noexcept {
        const auto prefix = std::min(fadeOut_, dest.size());
        std::fill_n(dest.begin(), prefix, Frame{});
        const auto valid = prefix < dest.size() ? pull(dest.subspan(prefix)) : 0;
        engine.process(dest, remaining);
        for (size_t i = 0; i < dest.size(); ++i) {
            auto& frame = dest[i];
            if (i >= prefix && i < prefix + valid) {
                if (fadeIn_ < fadeLength_) {
                    const float gain = static_cast<float>(++fadeIn_) / static_cast<float>(fadeLength_);
                    frame = {gain * frame.left, gain * frame.right};
                }
                playing_ = true;
            } else {
                if (playing_) interrupt();
                if (remaining != SIZE_MAX) fadeOut_ = std::min(fadeOut_, remaining > i ? remaining - i : 0);
                // No future sample is available. Bring the last output smoothly to zero.
                const float gain = fadeOut_ ? static_cast<float>(fadeOut_ - 1) / static_cast<float>(fadeOut_) : 0;
                frame = {last_.left * gain, last_.right * gain};
                if (fadeOut_) --fadeOut_;
            }
            last_ = frame;
        }
    }
private:
    void clearBuffer() noexcept {
        head_ = count_ = 0;
        phase_ = 0;
        primed_ = false;
        speed_ = 1;
    }
    void interrupt() noexcept {
        if (!playing_) return;
        playing_ = false;
        fadeOut_ = fadeLength_;
        fadeIn_ = 0;
    }
    std::array<Frame, 8192> data_{};
    size_t target_, head_{}, count_{};
    size_t fadeLength_, fadeOut_{}, fadeIn_{};
    Frame last_{};
    bool playing_{};
    double phase_{}, speed_{1};
    bool primed_{};
};
}
