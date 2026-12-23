#include "audio/Output.h"
#include "audio/LiveQueue.h"
#include "audio/Wasapi.h"
#include "calibration/Demo.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>

namespace {
using namespace mono;
using Frames = std::vector<Frame>;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x " at line " + std::to_string(__LINE__)); } while (false)

template<class F> void rejects(F operation) {
    try { operation(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("Expected failure");
}

Frames tone(unsigned rate, float hz, float l, float r) {
    Frames frames(rate / 4);
    for (size_t i = 0; i < frames.size(); ++i) {
        const float x = static_cast<float>(std::sin(2 * std::numbers::pi * hz * static_cast<double>(i) / rate));
        frames[i] = {l * x, r * x};
    }
    return frames;
}

double rms(std::span<const Frame> data) {
    double sum = 0;
    for (auto f : data) sum += f.left*f.left + f.right*f.right;
    return std::sqrt(sum / static_cast<double>(data.size()));
}

void liveQueue(unsigned rate) {
    LiveQueue queue(rate);
    const unsigned size = rate / 100;
    Frames block(size);
    queue.pull(block);
    CHECK(rms(block) == 0);
    auto signal = tone(rate, 1200, 0, .4f);
    Engine engine(rate, {Ear::left, Mode::spectral});
    for (unsigned i = 0; i < 500; ++i) {
        const auto n = size + (i % 7 == 0 ? 1 : 0);
        for (unsigned j = 0; j < n; ++j) queue.push(signal[j]);
        queue.pull(block);
        engine.process(block);
        if (i > 1) CHECK(rms(block) > .02);
        for (auto f : block) CHECK(f.right == 0 && std::isfinite(f.left));
    }
    for (int i = 0; i < 10; ++i) queue.pull(block);
    CHECK(rms(block) == 0);
    for (unsigned i = 0; i < 24000; ++i) queue.push({.25f, -.5f});
    queue.pull(block);
    for (auto f : block) CHECK(f.left == .25f && f.right == -.5f);
    queue.reset();
    queue.pull(block);
    CHECK(rms(block) == 0);
}

void liveFades(unsigned rate) {
    const unsigned size = rate / 100, fade = rate / 250;
    for (bool discontinuity : {false, true}) for (bool immediate : {false, true}) {
        LiveQueue queue(rate);
        Engine engine(rate);
        auto fill = [&](float amplitude) {
            for (unsigned i = 0; i < 2 * size; ++i)
                queue.push({i % 2 ? -amplitude : amplitude, 0});
        };
        fill(.5f);
        Frames first(size);
        queue.render(engine, first);
        float last = first.back().left;
        Frames gap(fade);
        if (discontinuity) {
            // Same reset used by WASAPI on DATA_DISCONTINUITY.
            queue.reset();
        } else {
            // Drift correction slows the second block just below 1x. Starve mid-block.
            Frames tail(size + 7);
            queue.render(engine, tail);
            last = tail[size - 1].left;
            std::copy_n(tail.begin() + size, 7, gap.begin());
        }
        CHECK(std::abs(last) > .09f);
        if (immediate) fill(last > 0 ? -.5f : .5f);
        const unsigned offset = discontinuity ? 0 : 7;
        queue.render(engine, std::span(gap).subspan(offset, 11));
        queue.render(engine, std::span(gap).subspan(offset + 11));
        for (unsigned i = 0; i < fade; ++i) {
            const float expected = last * static_cast<float>(fade - 1 - i) / static_cast<float>(fade);
            CHECK(std::abs(gap[i].left - expected) < 1e-5f && gap[i].right == 0);
        }
        CHECK(gap.back().left == 0);
        if (!immediate) {
            queue.render(engine, first);
            CHECK(rms(first) == 0);
            fill(.5f);
        }
        queue.render(engine, std::span(first).first(13));
        queue.render(engine, std::span(first).subspan(13));
        for (unsigned i = 0; i < fade; ++i) {
            const float expected = .1f * static_cast<float>(i + 1) / static_cast<float>(fade);
            CHECK(std::abs(std::abs(first[i].left) - expected) < .003f && first[i].right == 0);
        }
        CHECK(std::abs(first.back().left) > .09f);
        queue.reset();
        queue.render(engine, std::span(first).first(20), 20);
        CHECK(first[19].left == 0);
    }
}

void routing(unsigned rate) {
    CHECK(frontPair(2, 0) && frontPair(2, 3) && frontPair(6, 63) && frontPair(8, 1599));
    CHECK(!frontPair(1, 4) && !frontPair(2, 12) && !frontPair(8, 3) && !frontPair(6, 0));
    for (auto ear : {Ear::left, Ear::right}) for (auto mode : modes) {
        for (auto l : {0.f, .5f}) {
            auto frames = tone(rate, 800, l, .5f - l);
            Engine engine(rate, {ear, mode});
            engine.process(frames);
            CHECK(rms(frames) > .04);
            const bool directInput = ear == Ear::left ? l == 0 : l != 0;
            if (mode != Mode::hybrid || !directInput)
                for (auto f : frames) CHECK((ear == Ear::left ? f.right : f.left) == 0);
            for (unsigned channels : {2u, 6u, 8u}) {
                std::vector<float> output(frames.size() * channels, 1);
                writeFront(frames, output.data(), channels);
                for (size_t i = 0; i < frames.size(); ++i)
                    for (size_t ch = 0; ch < channels; ++ch)
                        CHECK(output[i * channels + ch] == (ch == 0 ? frames[i].left : ch == 1 ? frames[i].right : 0));
            }
        }
    }
}

void cancellation(unsigned rate) {
    for (auto mode : modes) {
        auto inverted = tone(rate, 1000, .5f, -.5f);
        Engine engine(rate, {Ear::left, mode});
        engine.process(inverted);
        const auto a = engine.analysis();
        CHECK(a.correlation < -.99f && a.rescue > .99f && a.sidePower > .1f && a.midPower < 1e-6f);
        if (mode == Mode::hybrid) {
            for (auto& f : inverted) {
                CHECK(std::abs(f.left + f.right) < 1e-6f);
                f.right = 0;
            }
        }
        CHECK(rms(inverted) > .06 && rms(inverted) < .08);
        auto identical = tone(rate, 1000, .5f, .5f);
        engine.process(identical);
        CHECK(engine.analysis().rescue == 0 && engine.analysis().correlation > .99f);
        CHECK(rms(identical) > .12);
    }
}

void filters(unsigned rate) {
    auto response = [rate](Mode mode, float hz) {
        auto data = tone(rate, hz, 0, .5f);
        Engine engine(rate, {Ear::left, mode});
        engine.process(data);
        CHECK(engine.analysis().farDominance > .99f);
        return rms(data);
    };
    CHECK(response(Mode::spectral, 3200) < .32 * response(Mode::reference, 3200));
    CHECK(response(Mode::spectral, 300) > .97 * response(Mode::reference, 300));
    CHECK(response(Mode::shadow, 9000) < .4 * response(Mode::reference, 9000));
    CHECK(response(Mode::shadow, 300) > .96 * response(Mode::reference, 300));
    for (auto r : {0.f, .4f}) {
        auto input = tone(rate, 3200, .4f, r);
        auto baseline = input;
        Engine(rate).process(baseline);
        for (auto mode : {Mode::reference, Mode::spectral, Mode::shadow}) {
            auto data = input;
            Engine(rate, {Ear::left, mode}).process(data);
            for (size_t i = 0; i < data.size(); ++i) CHECK(data[i].left == baseline[i].left);
        }
    }
}

void bands(unsigned rate) {
    for (auto ear : {Ear::left, Ear::right}) for (auto mode : {Mode::spectral, Mode::shadow}) {
        const float hz = mode == Mode::spectral ? 3200.f : 9000.f;
        auto input = tone(rate, 500, .3f, .3f);
        const auto farTone = tone(rate, hz, .15f, .15f);
        for (size_t i = 0; i < input.size(); ++i)
            (ear == Ear::left ? input[i].right : input[i].left) += farTone[i].left;
        auto amplitude = [&](Mode m) {
            auto data = input;
            Engine engine(rate, {ear, m});
            engine.process(data);
            if (m == mode) CHECK(engine.analysis().farDominance > .5f);
            // Project the last 100 ms onto both quadratures, excluding startup.
            double x = 0, y = 0;
            auto tail = std::span(data).last(rate / 10);
            for (size_t i = 0; i < tail.size(); ++i) {
                const double angle = 2 * std::numbers::pi * hz * static_cast<double>(i) / rate;
                const double sample = tail[i].left + tail[i].right;
                x += sample * std::cos(angle);
                y += sample * std::sin(angle);
            }
            return 2 * std::hypot(x, y) / static_cast<double>(tail.size());
        };
        const double reference = amplitude(Mode::reference);
        CHECK(reference > .029 && reference < .031);
        const double db = 20 * std::log10(amplitude(mode) / reference);
        std::cout << rate << " Hz " << (ear == Ear::left ? "left " : "right ")
                  << hz << " Hz component: " << db << " dB\n";
        CHECK(db <= (mode == Mode::spectral ? -7. : -3.));
    }
}

void staticEq(unsigned rate) {
    for (auto ear : {Ear::left, Ear::right}) {
        auto level = [&](float nearAmp, float farAmp, float intensity, Mode mode = Mode::staticEq) {
            auto data = tone(rate, 3200, nearAmp, farAmp);
            if (ear == Ear::right) for (auto& f : data) std::swap(f.left, f.right);
            Engine(rate, {ear, mode, .5f, intensity}).process(data);
            return rms(std::span(data).last(rate / 10));
        };
        const double dry = level(0, .4f, 1, Mode::reference);
        const double gain = std::pow(10., -10. / 20.);
        CHECK(std::abs(level(0, .4f, 1) / dry - gain) < .0001);
        CHECK(std::abs(level(0, .4f, .5f) / dry - (1 + gain) / 2) < .0001);
        CHECK(level(0, .4f, 0) == dry && level(.4f, 0, 1) == dry);
        CHECK(std::abs(level(.4f, .4f, 1) / dry - (1 + gain)) < .0001);
    }
    Engine engine(rate);
    auto frames = tone(rate, 3200, 0, .5f);
    auto block = std::span(frames).first(rate / 10);
    engine.process(block);
    engine.select(Mode::staticEq, 1);
    auto next = std::span(frames).subspan(block.size(), block.size());
    engine.process(next);
    CHECK(rms(next.first(100)) > .05 && rms(next.last(100)) < .025);
}

void cros(unsigned rate) {
    for (auto ear : {Ear::left, Ear::right}) {
        auto ratio = [&](float nearAmp, float farAmp, float intensity) {
            auto data = tone(rate, 1000, nearAmp, farAmp);
            if (ear == Ear::right) for (auto& f : data) std::swap(f.left, f.right);
            auto reference = data;
            Engine(rate, {ear, Mode::reference}).process(reference);
            Engine(rate, {ear, Mode::cros, .5f, intensity}).process(data);
            return rms(data) / rms(reference);
        };
        CHECK(ratio(.4f, 0, 1) == 1 && ratio(.4f, .4f, 1) == 1);
        CHECK(ratio(.4f, .2f, 1) == 1 && ratio(0, .4f, 0) == 1);
        CHECK(std::abs(ratio(0, .4f, .5f) - 1.25) < .0001);
        CHECK(std::abs(ratio(0, .4f, 1) - 1.5) < .0001);
        // A 4:1 far-to-near power ratio gives 60% dominance and a 65:35 mix.
        CHECK(std::abs(ratio(.2f, .4f, 1) - 1.1) < .0001);
    }

    Engine engine(rate);
    PlaybackControl control;
    for (auto request : {Request::reference, Request::cros, Request::reference}) {
        control.command = request;
        CHECK(control.apply(engine, 1) == request);
        auto data = tone(rate, 1000, 0, .5f);
        engine.process(data);
        const auto start = rms(std::span(data).first(rate / 500));
        const auto end = rms(std::span(data).last(rate / 500));
        if (request == Request::cros) CHECK(start < .08 && end > .10);
        else CHECK(end > .07 && end < .072);
    }
}

void hybrid(unsigned rate) {
    for (auto ear : {Ear::left, Ear::right}) {
        const bool left = ear == Ear::left;
        auto source = tone(rate, 9000, .15f, .5f);
        auto original = tone(rate, 9000, .5f, .5f);
        if (!left) for (auto& f : source) std::swap(f.left, f.right);
        auto mix = source;
        Engine(rate, {ear, Mode::cros}).process(mix);
        Engine(rate, {ear, Mode::reference}).process(original);
        Settings s{ear, Mode::hybrid};
        auto data = source;
        Engine(rate, s).process(data);
        for (size_t i = 0; i < data.size(); ++i) {
            CHECK((left ? data[i].left : data[i].right) == (left ? mix[i].left : mix[i].right));
            CHECK((left ? data[i].right : data[i].left) == .5f * (left ? original[i].left : original[i].right));
        }
        for (bool checkMix : {true, false}) {
            s.hybrid = checkMix ? HybridSettings{.25f, 0} : HybridSettings{0, .25f};
            auto dry = source;
            Engine(rate, s).process(dry);
            for (auto f : dry) CHECK((left == checkMix ? f.right : f.left) == 0);
            CHECK(std::abs(rms(dry) / rms(checkMix ? mix : original) - .25) < 1e-6);
            s.hybrid.mixCut = checkMix ? 1.f : 0.f;
            s.hybrid.directCut = checkMix ? 0.f : 1.f;
            auto filtered = source;
            Engine(rate, s).process(filtered);
            CHECK(rms(filtered) > 0 && rms(filtered) < .3 * rms(dry));
        }
    }

    PlaybackControl control;
    Engine engine(rate);
    control.command = Request::hybrid;
    control.directLevel = 1.f;
    control.mixLevel = 0.f;
    auto block = [&] {
        control.apply(engine, 1);
        auto data = tone(rate, 1000, 0, .5f);
        engine.process(data);
        return data;
    };
    auto data = block();
    CHECK(std::abs(data[5].right) < .001f);
    CHECK(data.back().left == 0 && rms(data) > .13);
    control.directCut = 1.f;
    control.directLevel = 0.f;
    data = block();
    CHECK(data[5].right != 0 && rms(std::span(data).last(rate / 10)) == 0);
    control.directLevel = 1.f;
    block();
    control.command = Request::cros;
    data = block();
    CHECK(data[5].right != 0 && data.back().left != 0);
    for (auto f : std::span(data).subspan(rate / 100 + 1)) CHECK(f.right == 0);

    Settings s{Ear::left, Mode::hybrid, 1.f};
    s.hybrid.directLevel = 1.f;
    Frames step(rate, {1, 1});
    step[0] = {NAN, INFINITY};
    std::fill(step.begin() + rate/2, step.end(), Frame{-1, -1});
    Engine(rate, s).process(step, step.size());
    for (auto f : step) CHECK(std::abs(f.left) <= .95f && std::abs(f.right) <= .95f);
    CHECK(step[rate/2].left == -.95f && step[rate/2].right == -.95f);
    CHECK(step.back().left == 0 && step.back().right == 0);
}

void room(unsigned rate) {
    const unsigned start = rate / 50;
    for (bool farInput : {false, true}) {
        Frames impulse(rate / 8);
        impulse[start] = farInput ? Frame{0, .8f} : Frame{.8f, 0};
        auto dry = impulse;
        Engine(rate).process(dry);
        auto bypass = impulse;
        Engine(rate, {Ear::left, Mode::room, .5f, 0}).process(bypass);
        auto wet = impulse;
        Engine(rate, {Ear::left, Mode::room}).process(wet);
        const auto times = farInput ? std::array{76u, 128u, 199u, 282u, 367u}
                                    : std::array{52u, 107u, 163u, 249u, 331u};
        const auto offset = [=](unsigned t) { return start + (rate * t + 5000) / 10000; };
        CHECK(wet[start].left > .14f);
        for (size_t i = 0; i < wet.size(); ++i) {
            CHECK(bypass[i].left == dry[i].left && wet[i].right == 0);
            if (i < offset(times.front()))
                CHECK(std::abs(wet[i].left - .94f * dry[i].left) < 1e-6f);
        }
        for (auto t : times) CHECK(wet[offset(t)].left > .005f);
        CHECK(rms(std::span(wet).last(rate / 50)) < .00001);

        // A switch during silence must use recent audio history and fade back out.
        Engine switched(rate);
        auto frames = std::span(impulse);
        switched.process(frames.first(start + 1));
        switched.select(Mode::room, 1);
        const auto cut = offset(times[1]) + 1;
        switched.process(frames.subspan(start + 1, cut - start - 1));
        CHECK(impulse[cut-1].left > .01f);
        switched.select(Mode::reference, 1);
        switched.process(frames.subspan(cut));
        CHECK(std::abs(impulse[offset(times.back())].left) < .001f);
    }
    // Centered material must also receive reflections.
    auto center = tone(rate, 723, .4f, .4f);
    auto dry = center;
    Engine(rate).process(dry);
    Engine(rate, {Ear::left, Mode::room}).process(center);
    for (size_t i = 0; i < center.size(); ++i) center[i].left -= .94f * dry[i].left;
    CHECK(rms(center) > .005);
}

void volume(unsigned rate) {
    auto input = tone(rate, 1000, .3f, .3f);
    auto full = input;
    Engine(rate, {Ear::left, Mode::reference, 1}).process(full);
    Engine engine(rate, {Ear::left, Mode::reference, .25f});
    PlaybackControl control{Request::reference, .25f};
    const unsigned block = rate / 100;
    engine.process(std::span(input).first(block));
    float gain = .25f;
    unsigned offset = block;
    for (float target : {.75f, .1f}) {
        control.volume.store(target);
        CHECK(control.apply(engine, 1) == Request::reference);
        engine.process(std::span(input).subspan(offset, block));
        for (unsigned i = offset; i < offset + block; ++i) {
            const float step = 1.f / static_cast<float>(block);
            gain += std::clamp(target - gain, -step, step);
            CHECK(std::abs(input[i].left - gain * full[i].left) < 1e-5f);
        }
        offset += block;
    }
    control.command.store(Request::stop);
    CHECK(control.apply(engine, 1) == Request::stop);
}

void transitions(unsigned rate) {
    auto data = tone(rate, 3200, 0, .5f);
    Engine engine(rate);
    engine.process(data);
    engine.select(Mode::spectral, 1);
    auto next = tone(rate, 3200, 0, .5f);
    engine.process(next);
    CHECK(rms(std::span(next).first(100)) > .05);
    CHECK(rms(std::span(next).last(100)) < .025);
    engine.volume(0);
    engine.process(next);
    CHECK(rms(std::span(next).last(100)) == 0);
    auto clip = tone(rate, 600, .4f, .4f);
    Engine(rate).process(clip, clip.size());
    CHECK(clip.back().left == 0 && rms(std::span(clip).first(100)) < .025);
    auto full = tone(rate, 600, .4f, .4f);
    Engine(rate, {Ear::left, Mode::reference, 1}).process(full, full.size());
    for (size_t i = 0; i < full.size(); ++i)
        CHECK(std::abs(clip[i].left * 2 - full[i].left) < 1e-6f);
}

void protection(unsigned rate) {
    rejects([] { Engine invalid(1234); });
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto inf = std::numeric_limits<float>::infinity();
    Frames frames{{nan, inf}, {-inf, nan}, {1e30f, -1e30f}};
    frames.resize(rate, {1, 1});
    std::fill(frames.begin() + rate/2, frames.end(), Frame{-1, -1});
    Engine engine(rate, {Ear::left, Mode::shadow, 2});
    engine.process(frames);
    for (auto f : frames) CHECK(std::isfinite(f.left) && std::abs(f.left) <= .95f && f.right == 0);
    CHECK(frames[0].left == 0 && frames[rate / 2].left == -.95f);
    CHECK(std::abs(frames.back().left) < .0001f);
    Engine(rate, {Ear::left, Mode::spectral, nan, nan}).process(frames);
    CHECK(rms(frames) == 0);
}

void blocks(unsigned rate, Mode mode) {
    auto a = tone(rate, 1733, .15f, .5f);
    auto b = a;
    Engine full(rate, {Ear::left, mode});
    Engine split = full;
    full.process(a, a.size());
    for (size_t i = 0; i < b.size(); i += 127)
        split.process(std::span(b).subspan(i, std::min<size_t>(127, b.size()-i)), b.size()-i);
    for (size_t i = 0; i < a.size(); ++i) CHECK(a[i].left == b[i].left && a[i].right == b[i].right);
}

void match(unsigned rate) {
    auto source = tone(rate, 3200, 0, .6f);
    Settings s;
    s.trim = matchLevels(source, rate, s);
    double target = 0;
    for (auto mode : modes) {
        s.mode = mode;
        CHECK(s.trim[static_cast<size_t>(mode)] <= 1);
        auto data = source;
        Engine(rate, s).process(data, data.size());
        if (!target) target = rms(data);
        CHECK(target > .01 && std::abs(rms(data) - target) < .00001);
    }
    auto opposite = tone(rate, 1000, .5f, -.5f);
    auto trims = matchLevels(opposite, rate, s);
    CHECK(std::abs(trims.back() / trims.front() - std::sqrt(.5f)) < .0001f);
    s.hybrid = {0, 0};
    auto muted = matchLevels(opposite, rate, s);
    CHECK(muted.back() == 1 && std::equal(trims.begin(), trims.end()-1, muted.begin()));
    auto silence = matchLevels(Frames(256), rate, s);
    for (auto level : silence) CHECK(level == 1);
}

struct Temp {
    std::filesystem::path path = "mono-test-" + std::to_string(std::random_device{}()) + ".wav";
    ~Temp() { std::error_code ec; std::filesystem::remove(path, ec); }
};

void fixture(const Temp& file, unsigned rate, unsigned bits, bool fp, bool extended) {
    std::ofstream out(file.path, std::ios::binary);
    auto word = [&](unsigned value, unsigned n = 4) {
        for (unsigned i = 0; i < n; ++i) out.put(static_cast<char>(value >> (8 * i)));
    };
    const auto bytes = bits / 8;
    out << "RIFF"; word(46 + (extended ? 24 : 0) + 2 * bytes);
    out << "WAVEJUNK"; word(1); word(0, 2);
    out << "fmt "; word(extended ? 40 : 16);
    word(extended ? 65534 : fp ? 3 : 1, 2); word(1, 2); word(rate);
    word(rate * bytes); word(bytes, 2); word(bits, 2);
    if (extended) {
        word(22, 2); word(bits, 2); word(4);
        word(fp ? 3 : 1); word(0x00100000); word(0xaa000080); word(0x719b3800);
    }
    out << "data"; word(2 * bytes);
    word(fp ? std::bit_cast<unsigned>(-.5f) : 0xc0000000u >> (32 - bits), bytes);
    word(fp ? 0x7fc00000u : 0, bytes);
}

void wave(unsigned rate) {
    Temp file;
    Clip clip{rate, {{-.35f, .5f}, {0, 0}}};
    writeWav(file.path, clip);
    rejects([&] { writeWav(file.path, clip); });
    auto loaded = readWav(file.path);
    CHECK(loaded.rate == rate && loaded.frames.size() == 2);
    CHECK(std::abs(loaded.frames[0].left + .35f) < .0001f && loaded.frames[0].right == .5f);
    for (auto bits : {16u, 24u, 32u}) for (bool ext : {false, true}) for (bool fp : {false, true}) {
        if (fp && bits != 32) continue;
        fixture(file, rate, bits, fp, ext);
        auto frames = readWav(file.path).frames;
        CHECK(frames.size() == 2 && frames[0].left == -.5f && frames[0].right == -.5f);
        CHECK(frames[1].left == 0 && frames[1].right == 0);
    }
}

void malformed(unsigned rate) {
    Temp file;
    auto bad = [&] { readWav(file.path); };
    fixture(file, 96000, 16, false, false);
    rejects(bad);
    fixture(file, rate, 8, false, false);
    rejects(bad);
    fixture(file, rate, 32, true, true);
    std::filesystem::resize_file(file.path, 70);
    rejects(bad);
    for (int offset : {0, 4, 8, 16, 26, 30, 34, 36, 46, 52}) {
        fixture(file, rate, 16, false, false);
        std::fstream f(file.path, std::ios::binary | std::ios::in | std::ios::out);
        f.seekp(offset);
        f.put(static_cast<char>(255));
        f.close();
        rejects(bad);
    }
}
}

int main(int argc, char** argv) try {
    if (argc != 2) return 2;
    const std::string_view name(argv[1]);
    for (unsigned rate : {44100u, 48000u}) {
        if (name == "live_queue") liveQueue(rate);
        else if (name == "live_fades") liveFades(rate);
        else if (name == "routing") routing(rate);
        else if (name == "cancellation") cancellation(rate);
        else if (name == "filters") filters(rate);
        else if (name == "static") staticEq(rate);
        else if (name == "cros") cros(rate);
        else if (name == "hybrid") hybrid(rate);
        else if (name == "bands") bands(rate);
        else if (name == "room") room(rate);
        else if (name == "transitions") transitions(rate);
        else if (name == "volume") volume(rate);
        else if (name == "protection") protection(rate);
        else if (name == "blocks") { for (auto mode : modes) blocks(rate, mode); }
        else if (name == "match") match(rate);
        else if (name == "wave") wave(rate);
        else if (name == "malformed") malformed(rate);
        else return 2;
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
