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
    explicit LiveQueue(unsigned rate) : target_(rate / 50) {}
    void reset() noexcept { head_ = count_ = 0; phase_ = 0; primed_ = false; speed_ = 1; }
    void push(Frame frame) noexcept {
        if (count_ == data_.size()) {
            head_ = (head_ + count_ - target_) % data_.size();
            count_ = target_;
            phase_ = 0;
            primed_ = false;
        }
        data_[(head_ + count_) % data_.size()] = frame;
        ++count_;
    }
    void pull(std::span<Frame> dest) noexcept {
        const auto desired = std::max(target_, dest.size() + 2);
        if (!primed_ && count_ < desired) {
            std::fill(dest.begin(), dest.end(), Frame{});
            return;
        }
        primed_ = true;
        const double error = (static_cast<double>(count_) - desired) / static_cast<double>(target_);
        speed_ += .025 * (1.0 + std::clamp(error * .005, -.002, .002) - speed_);
        for (auto& f : dest) {
            if (count_ < 2) { reset(); f = {}; continue; }
            const auto& a = data_[head_];
            const auto& b = data_[(head_ + 1) % data_.size()];
            const float t = static_cast<float>(phase_);
            f = {a.left + t * (b.left - a.left), a.right + t * (b.right - a.right)};
            phase_ += speed_;
            const auto consumed = static_cast<size_t>(phase_);
            phase_ -= static_cast<double>(consumed);
            head_ = (head_ + consumed) % data_.size();
            count_ -= consumed;
        }
    }
private:
    std::array<Frame, 8192> data_{};
    size_t target_, head_{}, count_{};
    double phase_{}, speed_{1};
    bool primed_{};
};
}
