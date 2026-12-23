#include "dsp/Engine.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <vector>

int main() {
    using namespace mono;
    using Clock = std::chrono::steady_clock;
    constexpr int count = 10000;
    std::array<Frame, 128> input, block;
    std::minstd_rand gen(8);
    std::uniform_real_distribution<float> sample(-0.45f, 0.45f);
    for (auto& f : input) f = {sample(gen) * .3f, sample(gen)};
    std::vector<double> times(count);
    for (unsigned rate : {44100u, 48000u}) {
        for (auto mode : modes) {
            Engine engine(rate, {Ear::left, mode});
            double sum = 0, checksum = 0;
            for (int i = -100; i < count; ++i) {
                block = input;
                auto start = Clock::now();
                engine.process(block);
                auto stop = Clock::now();
                if (i >= 0) {
                    times[i] = std::chrono::duration<double, std::micro>(stop - start).count();
                    sum += times[i];
                    checksum += block[10].left;
                }
            }
            std::sort(times.begin(), times.end());
            std::cout << rate << " Hz mode " << static_cast<int>(mode)
                      << " mean_us " << sum/count << " p99_us " << times[count*99/100]
                      << " max_us " << times.back() << " checksum " << checksum << '\n';
        }
    }
}
