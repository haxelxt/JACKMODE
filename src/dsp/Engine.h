#pragma once
#include "spatial/Cues.h"
#include "spatial/Room.h"
#include <array>
#include <cstdint>
#include <span>

namespace mono {
struct Frame { float left{}, right{}; };
enum class Ear { left, right };
enum class Mode { reference, spectral, shadow, room, staticEq, cros, hybrid };
inline constexpr std::array modes{Mode::reference, Mode::spectral, Mode::shadow, Mode::room, Mode::staticEq, Mode::cros, Mode::hybrid};
using Levels = std::array<float, modes.size()>;
inline constexpr Levels unity = [] { Levels levels{}; levels.fill(1.f); return levels; }();
struct HybridSettings {
    float mixLevel = 1.f, directLevel = .5f;
    float mixCut = 0.f, directCut = 0.f;
};
struct Settings {
    Ear ear = Ear::left;
    Mode mode = Mode::reference;
    float volume = 0.5f;
    float intensity = 1.f;
    Levels trim = unity;
    HybridSettings hybrid{};
};
struct Analysis {
    float midPower, sidePower, correlation, farDominance, rescue;
};

class Engine {
public:
    Engine(unsigned rate, Settings settings = {});
    // Single audio-thread owner. Set targets between blocks.
    void select(Mode mode, float intensity) noexcept;
    void volume(float target) noexcept;
    void hybrid(HybridSettings settings) noexcept;
    void process(std::span<Frame> frames, std::size_t remaining = SIZE_MAX) noexcept;
    Analysis analysis() const noexcept { return analysis_; }
private:
    Frame step(Frame input) noexcept;
    Ear ear_;
    Cues cues_;
    Room room_;
    Levels trim_;
    float smoothing_, ramp_;
    float nearPower_{}, farPower_{}, cross_{};
    struct BandPower { float nearEnergy{}, farEnergy{}; };
    BandPower spectralPower_, shadowPower_;
    Mode selected_{};
    float spectral_{}, shadow_{}, gain_{}, fadeIn_{};
    float targetSpectral_{}, targetShadow_{}, targetGain_{};
    float roomMix_{}, targetRoom_{};
    float staticMix_{}, targetStatic_{};
    float crosMix_{}, targetCros_{};
    float currentTrim_{}, targetTrim_{};
    struct Output {
        float previous{}, dc{}, low{}, level{}, cut{};
    } mixOutput_, directOutput_;
    float render(Output& out, float sample, float level, float cut) noexcept;
    HybridSettings hybrid_;
    float dcPole_, lowStep_;
    Analysis analysis_{};
};

// Offline full-program RMS matching, attenuation only.
Levels matchLevels(std::span<const Frame> source, unsigned rate, Settings settings);
}
