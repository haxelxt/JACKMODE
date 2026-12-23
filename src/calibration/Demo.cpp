#include "calibration/Demo.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace mono {
Clip demo(unsigned rate) {
    // Identical gated broadband events on left, center and right, repeated three times.
    Clip clip{rate, std::vector<Frame>(9 * rate)};
    std::minstd_rand rng(43);
    for (unsigned i = 0; i < rate * 4 / 5; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rate);
        const float envelope = std::clamp(std::min(t, .8f - t) * 40, 0.f, 1.f);
        const float noise = 2.f * static_cast<float>(rng()) / static_cast<float>(rng.max()) - 1.f;
        const float tone = std::sin(2 * std::numbers::pi_v<float> * 440 * t);
        const float x = envelope * (.07f * noise + .03f * tone);
        for (unsigned base = 0; base < 9; base += 3) {
            clip.frames[base * rate + i] = {x, 0};
            clip.frames[(base + 1) * rate + i] = {x * .5f, x * .5f};
            clip.frames[(base + 2) * rate + i] = {0, x};
        }
    }
    return clip;
}
}
