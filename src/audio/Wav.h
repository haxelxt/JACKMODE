#pragma once
#include "dsp/Engine.h"
#include <filesystem>
#include <vector>

namespace mono {
struct Clip {
    unsigned rate;
    std::vector<Frame> frames;
};
Clip readWav(const std::filesystem::path& path);
void writeWav(const std::filesystem::path& path, const Clip& clip);
}
