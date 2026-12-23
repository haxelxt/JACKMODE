#pragma once

namespace mono {
// Independent filter histories allow click-free switches without a cold start.
class Cues {
public:
    explicit Cues(unsigned rate);
    struct Bands { float spectral, shadow; };
    struct Delta { Bands nearBands, farBands; float staticEq; };
    Delta step(float nearInput, float farInput) noexcept;
private:
    struct History { float low{}, z1{}, z2{}; };
    Bands bands(History& history, float input) const noexcept;
    float pole_, b0_, b1_, a2_;
    History near_, far_;
    float peakB0_, peakB1_, peakB2_, peakA2_;
    float peakZ1_{}, peakZ2_{};
};
}
