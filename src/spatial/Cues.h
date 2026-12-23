#pragma once

namespace mono {
// Independent filter histories allow click-free switches without a cold start.
class Cues {
public:
    explicit Cues(unsigned rate);
    struct Delta { float spectral, shadow, staticEq; };
    Delta step(float far) noexcept;
private:
    float pole_, b0_, b1_, a2_;
    float low_{}, z1_{}, z2_{};
    float peakB0_, peakB1_, peakB2_, peakA2_;
    float peakZ1_{}, peakZ2_{};
};
}
