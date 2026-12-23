#pragma once
#include "dsp/Engine.h"
#include <algorithm>
#include <bit>

namespace mono {
// A WAVEFORMATEXTENSIBLE channel mask orders speakers by increasing bit.
inline bool frontPair(unsigned channels, unsigned mask) noexcept {
    if (channels == 2) return mask == 0 || mask == 3;
    return (channels == 6 || channels == 8) && (mask & 3) == 3 &&
           static_cast<unsigned>(std::popcount(mask)) == channels;
}

inline void writeFront(std::span<const Frame> source, float* output, unsigned channels) noexcept {
    for (auto frame : source) {
        output[0] = frame.left;
        output[1] = frame.right;
        std::fill(output + 2, output + channels, 0.f);
        output += channels;
    }
}
}
