#pragma once

namespace mono {
// Independent filter histories allow click-free switches without a cold start.
class Cues {
public:
    explicit Cues(unsigned rate);
    struct Delta { float spectral, shadow; };
    Delta step(float far) noexcept;
private:
    float pole_, b0_, b1_, a2_;
    float low_{}, z1_{}, z2_{};
};
}
