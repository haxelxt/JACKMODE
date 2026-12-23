#include "dsp/Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace mono {
namespace {
float unit(float x) noexcept {
    return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f;
}
float sanitize(float x) noexcept {
    return std::isfinite(x) && std::abs(x) > 1e-15f ? std::clamp(x, -1.f, 1.f) : 0.f;
}
float approach(float current, float target, float step) noexcept {
    return current + std::clamp(target - current, -step, step);
}
unsigned checkedRate(unsigned rate) {
    if (rate != 44100 && rate != 48000)
        throw std::invalid_argument("Sono supportati solo 44100 e 48000 Hz.");
    return rate;
}
}

Engine::Engine(unsigned rate, Settings s)
    : ear_(s.ear), cues_(checkedRate(rate)), room_(rate), trim_(s.trim) {
    for (auto& level : trim_) level = unit(level);
    const float dt = 1.f / static_cast<float>(rate);
    smoothing_ = 1 - std::exp(-dt / 0.012f);
    dcPole_ = std::exp(-2 * std::numbers::pi_v<float> * 8 * dt);
    lowStep_ = 1 - std::exp(-2 * std::numbers::pi_v<float> * 1800 * dt);
    ramp_ = dt / 0.010f;
    hybrid(s.hybrid);
    select(s.mode, s.intensity);
    mixOutput_.level = 1.f;
    if (s.mode == Mode::hybrid) {
        mixOutput_.level = hybrid_.mixLevel;
        mixOutput_.cut = hybrid_.mixCut;
        directOutput_.level = hybrid_.directLevel;
        directOutput_.cut = hybrid_.directCut;
    }
    spectral_ = targetSpectral_;
    shadow_ = targetShadow_;
    roomMix_ = targetRoom_;
    staticMix_ = targetStatic_;
    crosMix_ = targetCros_;
    currentTrim_ = targetTrim_;
    volume(s.volume);
    gain_ = targetGain_;
}

void Engine::select(Mode mode, float intensity) noexcept {
    selected_ = mode;
    targetSpectral_ = mode == Mode::spectral ? unit(intensity) : 0;
    targetShadow_ = mode == Mode::shadow ? unit(intensity) : 0;
    targetRoom_ = mode == Mode::room ? unit(intensity) : 0;
    targetStatic_ = mode == Mode::staticEq ? unit(intensity) : 0;
    targetCros_ = mode == Mode::cros || mode == Mode::hybrid ? unit(intensity) : 0;
    // Mode trims blend independently of intensity, including at intensity zero.
    const auto index = static_cast<size_t>(mode);
    targetTrim_ = trim_[index < trim_.size() ? index : 0];
}

void Engine::volume(float target) noexcept { targetGain_ = unit(target); }

void Engine::hybrid(HybridSettings s) noexcept {
    hybrid_ = {unit(s.mixLevel), unit(s.directLevel), unit(s.mixCut), unit(s.directCut)};
}

float Engine::render(Output& out, float sample, float level, float cut) noexcept {
    // Keep both filters warm even while the direct channel is muted.
    out.dc = sample - out.previous + dcPole_ * out.dc;
    if (std::abs(out.dc) < 1e-20f) out.dc = 0;
    out.previous = sample;
    out.low += lowStep_ * (out.dc - out.low);
    if (std::abs(out.low) < 1e-20f) out.low = 0;
    out.level = approach(out.level, level, ramp_);
    out.cut = approach(out.cut, cut, ramp_);
    const float signal = out.dc + out.cut * (out.low - out.dc);
    return std::clamp(0.8f * signal * fadeIn_ * gain_ * currentTrim_ * out.level, -0.95f, 0.95f);
}

Frame Engine::step(Frame in) noexcept {
    const bool left = ear_ == Ear::left;
    const float n = sanitize(left ? in.left : in.right);
    const float f = sanitize(left ? in.right : in.left);
    auto track = [this](float& mean, float value) {
        mean += smoothing_ * (value - mean);
        if (std::abs(mean) < 1e-32f) mean = 0;
    };
    track(nearPower_, n * n);
    track(farPower_, f * f);
    track(cross_, n * f);
    const float power = nearPower_ + farPower_;
    const float rho = std::clamp(cross_ / std::sqrt(nearPower_ * farPower_ + 1e-24f), -1.f, 1.f);
    const auto delta = cues_.step(n, f);
    auto bandDominance = [&](BandPower& band, float nearSample, float farSample) {
        track(band.nearEnergy, nearSample * nearSample);
        track(band.farEnergy, farSample * farSample);
        return unit((band.farEnergy - band.nearEnergy) / (band.farEnergy + band.nearEnergy + 1e-12f));
    };
    const float spectralD = bandDominance(spectralPower_, delta.nearBands.spectral, delta.farBands.spectral);
    const float shadowD = bandDominance(shadowPower_, delta.nearBands.shadow, delta.farBands.shadow);
    const float broadbandD = unit((farPower_ - nearPower_) / (power + 1e-12f));
    const float dominance = selected_ == Mode::spectral ? spectralD :
                            selected_ == Mode::shadow ? shadowD : broadbandD;
    // Require both negative correlation and a deep mid-energy loss.
    const float rescue = unit((-rho - 0.6f) / 0.35f)
                       * unit((-2 * cross_ / (power + 1e-12f) - 0.75f) / 0.23f);
    analysis_ = {std::max(0.f, (power + 2 * cross_) * 0.25f),
                 std::max(0.f, (power - 2 * cross_) * 0.25f), rho, dominance, rescue};

    spectral_ = approach(spectral_, targetSpectral_, ramp_);
    shadow_ = approach(shadow_, targetShadow_, ramp_);
    roomMix_ = approach(roomMix_, targetRoom_, ramp_);
    staticMix_ = approach(staticMix_, targetStatic_, ramp_);
    crosMix_ = approach(crosMix_, targetCros_, ramp_);
    currentTrim_ = approach(currentTrim_, targetTrim_, ramp_);
    gain_ = approach(gain_, targetGain_, ramp_);
    const float cue = -0.72f * spectral_ * spectralD * delta.farBands.spectral
                    - 0.78f * shadow_ * shadowD * delta.farBands.shadow
                    + staticMix_ * delta.staticEq;
    // Shift up to 25 percentage points toward the far input, keeping the sum of weights at one.
    const float mid = 0.5f * (n + f + cue) + 0.25f * crosMix_ * broadbandD * (f - n);
    const float direct = mid + rescue * (0.5f * n - mid);
    // Keep the room history current across live switches, including the cancellation guard.
    const float wet = room_.step(n, f * (1 - rescue));
    const float mix = direct + roomMix_ * (wet - .06f * direct);
    const bool stereo = selected_ == Mode::hybrid;
    const float output = render(mixOutput_, mix, stereo ? hybrid_.mixLevel : 1.f, stereo ? hybrid_.mixCut : 0.f);
    const float opposite = render(directOutput_, f, stereo ? hybrid_.directLevel : 0.f, hybrid_.directCut);
    fadeIn_ = std::min(1.f, fadeIn_ + ramp_);
    return left ? Frame{output, opposite} : Frame{opposite, output};
}

void Engine::process(std::span<Frame> frames, size_t remaining) noexcept {
    for (auto& frame : frames) {
        frame = step(frame);
        if (remaining != SIZE_MAX) {
            if (remaining) --remaining;
            const float fade = unit(static_cast<float>(remaining) * ramp_);
            frame.left *= fade;
            frame.right *= fade;
        }
    }
}

Levels matchLevels(std::span<const Frame> source, unsigned rate, Settings settings) {
    settings.trim = unity;
    std::array<double, modes.size()> energy{};
    for (size_t i = 0; i < modes.size(); ++i) {
        settings.mode = modes[i];
        Engine engine(rate, settings);
        std::array<Frame, 256> block;
        for (size_t pos = 0; pos < source.size(); pos += block.size()) {
            auto count = std::min(block.size(), source.size() - pos);
            std::copy_n(source.data() + pos, count, block.data());
            auto frames = std::span(block).first(count);
            engine.process(frames, source.size() - pos);
            for (auto frame : frames) {
                const double l = frame.left, r = frame.right;
                energy[i] += l * l + r * r;
            }
        }
    }
    // Muting or attenuating Hybrid must not change the six mono comparisons.
    const double lowest = *std::min_element(energy.begin(), energy.begin() + static_cast<size_t>(Mode::hybrid));
    Levels trims = unity;
    if (lowest > 1e-18)
        for (size_t i = 0; i < trims.size(); ++i)
            if (energy[i] > lowest) trims[i] = static_cast<float>(std::sqrt(lowest / energy[i]));
    return trims;
}
}
