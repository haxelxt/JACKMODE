#include "spatial/Cues.h"
#include <cmath>
#include <numbers>

namespace mono {
Cues::Cues(unsigned rate) {
    constexpr float tau = 2 * std::numbers::pi_v<float>;
    const float radians = tau / static_cast<float>(rate);
    pole_ = std::exp(-1800 * radians);
    const float w = 3200 * radians;
    const float alpha = std::sin(w) / (2 * 1.15f);
    b0_ = 1 / (1 + alpha);
    b1_ = -2 * std::cos(w) * b0_;
    a2_ = (1 - alpha) * b0_;

    // RBJ peaking EQ, -10 dB. Normalize by a0, with a1 == b1.
    const float a = std::pow(10.f, -10.f / 40.f);
    const float scale = 1 / (1 + alpha / a);
    peakB0_ = (1 + alpha * a) * scale;
    peakB1_ = -2 * std::cos(w) * scale;
    peakB2_ = (1 - alpha * a) * scale;
    peakA2_ = (1 - alpha / a) * scale;
}

Cues::Delta Cues::step(float far) noexcept {
    const auto clean = [](float x) { return std::abs(x) < 1e-20f ? 0.f : x; };
    low_ = clean(low_ + (1 - pole_) * (far - low_));
    // Unity outside the rejection band. Transposed direct form II.
    const float notch = b0_ * far + z1_;
    z1_ = clean(b1_ * (far - notch) + z2_);
    z2_ = clean(b0_ * far - a2_ * notch);
    const float peak = peakB0_ * far + peakZ1_;
    peakZ1_ = clean(peakB1_ * (far - peak) + peakZ2_);
    peakZ2_ = clean(peakB2_ * far - peakA2_ * peak);
    return {0.72f * (notch - far), 0.78f * (low_ - far), peak - far};
}
}
