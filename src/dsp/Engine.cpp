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
    ramp_ = dt / 0.010f;
    select(s.mode, s.intensity);
    spectral_ = targetSpectral_;
    shadow_ = targetShadow_;
    roomMix_ = targetRoom_;
    staticMix_ = targetStatic_;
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
    // Mode trims blend independently of intensity, including at intensity zero.
    const auto index = static_cast<size_t>(mode);
    targetTrim_ = trim_[index < trim_.size() ? index : 0];
}

void Engine::volume(float target) noexcept { targetGain_ = unit(target); }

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
    const float dominance = selected_ == Mode::spectral ? spectralD :
                            selected_ == Mode::shadow ? shadowD :
                            unit((farPower_ - nearPower_) / (power + 1e-12f));
    // Require both negative correlation and a deep mid-energy loss.
    const float rescue = unit((-rho - 0.6f) / 0.35f)
                       * unit((-2 * cross_ / (power + 1e-12f) - 0.75f) / 0.23f);
    analysis_ = {std::max(0.f, (power + 2 * cross_) * 0.25f),
                 std::max(0.f, (power - 2 * cross_) * 0.25f), rho, dominance, rescue};

    spectral_ = approach(spectral_, targetSpectral_, ramp_);
    shadow_ = approach(shadow_, targetShadow_, ramp_);
    roomMix_ = approach(roomMix_, targetRoom_, ramp_);
    staticMix_ = approach(staticMix_, targetStatic_, ramp_);
    currentTrim_ = approach(currentTrim_, targetTrim_, ramp_);
    gain_ = approach(gain_, targetGain_, ramp_);
    const float cue = -0.72f * spectral_ * spectralD * delta.farBands.spectral
                    - 0.78f * shadow_ * shadowD * delta.farBands.shadow
                    + staticMix_ * delta.staticEq;
    const float mid = 0.5f * (n + f + cue);
    const float direct = mid + rescue * (0.5f * n - mid);
    // Keep the room history current across live switches, including the cancellation guard.
    const float wet = room_.step(n, f * (1 - rescue));
    const float mix = direct + roomMix_ * (wet - .06f * direct);
    dc_ = mix - previous_ + dcPole_ * dc_;
    if (std::abs(dc_) < 1e-20f) dc_ = 0;
    previous_ = mix;
    const float output = std::clamp(0.8f * dc_ * fadeIn_ * gain_ * currentTrim_, -0.95f, 0.95f);
    fadeIn_ = std::min(1.f, fadeIn_ + ramp_);
    return left ? Frame{output, 0} : Frame{0, output};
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
                const double sample = frame.left + frame.right;
                energy[i] += sample * sample;
            }
        }
    }
    const double lowest = *std::min_element(energy.begin(), energy.end());
    Levels trims = unity;
    if (lowest > 1e-18)
        for (size_t i = 0; i < trims.size(); ++i)
            trims[i] = static_cast<float>(std::sqrt(lowest / energy[i]));
    return trims;
}
}
