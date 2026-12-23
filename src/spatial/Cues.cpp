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

static float clean(float x) noexcept { return std::abs(x) < 1e-20f ? 0.f : x; }

Cues::Bands Cues::bands(History& h, float input) const noexcept {
    h.low = clean(h.low + (1 - pole_) * (input - h.low));
    const float notch = b0_ * input + h.z1;
    h.z1 = clean(b1_ * (input - notch) + h.z2);
    h.z2 = clean(b0_ * input - a2_ * notch);
    // Complements of the notch and low-pass are a band-pass and a high-pass.
    return {input - notch, input - h.low};
}

Cues::Delta Cues::step(float nearInput, float far) noexcept {
    const float peak = peakB0_ * far + peakZ1_;
    peakZ1_ = clean(peakB1_ * (far - peak) + peakZ2_);
    peakZ2_ = clean(peakB2_ * far - peakA2_ * peak);
    return {bands(near_, nearInput), bands(far_, far), peak - far};
}
}
