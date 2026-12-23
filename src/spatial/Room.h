#pragma once
#include <array>
#include <cstddef>

namespace mono {
// Two virtual speakers, one receiver. Only the reflected paths are delayed.
class Room {
public:
    explicit Room(unsigned rate);
    float step(float nearInput, float farInput) noexcept;
private:
    struct Path {
        std::array<float, 2048> history{};
        std::array<std::size_t, 5> delays{};
        float bass{}, damped{};
    };
    float reflect(Path& path, float input) noexcept;
    Path near_, far_;
    std::size_t cursor_{};
    float bassCoeff_, dampingCoeff_;
};
}
