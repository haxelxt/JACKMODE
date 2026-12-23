#include "spatial/Room.h"
#include <cmath>
#include <numbers>

namespace mono {
Room::Room(unsigned rate) {
    const float radians = 2 * std::numbers::pi_v<float> / static_cast<float>(rate);
    bassCoeff_ = 1 - std::exp(-220 * radians);
    dampingCoeff_ = 1 - std::exp(-5500 * radians);
    // Tenths of a millisecond, rounded once at setup for 44.1 or 48 kHz.
    const auto delays = [rate](std::array<unsigned, 5> times) {
        std::array<std::size_t, 5> samples{};
        for (std::size_t i = 0; i < times.size(); ++i)
            samples[i] = (times[i] * rate + 5000) / 10000;
        return samples;
    };
    near_.delays = delays({52, 107, 163, 249, 331});
    far_.delays = delays({76, 128, 199, 282, 367});
}

float Room::reflect(Path& path, float input) noexcept {
    // Limit low-frequency buildup and soften the reflected highs. No feedback.
    const auto clean = [](float x) { return std::abs(x) < 1e-20f ? 0.f : x; };
    path.bass = clean(path.bass + bassCoeff_ * (input - path.bass));
    path.damped = clean(path.damped + dampingCoeff_ * (input - path.bass - path.damped));
    path.history[cursor_] = path.damped;
    constexpr std::array gains{.28f, .20f, .14f, .10f, .08f};
    float sum = 0;
    for (std::size_t i = 0; i < gains.size(); ++i)
        sum += gains[i] * path.history[(cursor_ + path.history.size() - path.delays[i]) % path.history.size()];
    return sum;
}

float Room::step(float nearInput, float farInput) noexcept {
    const float wet = .5f * (reflect(near_, nearInput) + reflect(far_, farInput));
    cursor_ = (cursor_ + 1) % near_.history.size();
    return wet;
}
}
