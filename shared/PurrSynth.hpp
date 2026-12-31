#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace KuroCatPurr {

constexpr int SampleRate = 48000;
constexpr float LoopSeconds = 4.0f;

inline float pettingLevel(float headIntensity, float bodyIntensity) {
    // Match the petting response in keysound::purrTargetLevel, including short strokes.
    return std::clamp((std::max(headIntensity, bodyIntensity) - 0.10f) / 0.55f, 0.0f, 1.0f);
}

// Upstream's inhale, brief turn and deeper exhale, applied to the fork's own harmonics.
// Fade the ends of this shorter cycle to zero because the partials no longer wrap in phase.
constexpr double BreathSeconds = 2.45;
inline double breathGain(double t) {
    constexpr double pi = 3.14159265358979323846;
    const double phase = t / BreathSeconds;
    if (phase < 0.46)
        return (0.16 + 0.74 * std::pow(std::sin(pi * phase / 0.46), 0.85)) * std::min(1.0, t / 0.01);
    if (phase < 0.52) return 0.16;
    if (phase < 0.95)
        return 0.16 + 0.84 * std::pow(std::sin(pi * (phase - 0.52) / 0.43), 0.75);
    return 0.16 * std::clamp((BreathSeconds - t) / 0.01, 0.0, 1.0);
}

// A seamless procedural loop tuned against a private real-cat reference recording.  The 26.25 Hz
// pulse, low harmonics and slow breathing envelope reproduce the shape of a natural purr without
// shipping or deriving samples from that recording.
inline std::vector<float> makeLoop(bool pauses = false) {
    const double seconds = pauses ? BreathSeconds : LoopSeconds;
    constexpr double pi = 3.14159265358979323846;
    const int frameCount = std::max(1, (int)std::lround(SampleRate * seconds));
    std::vector<float> samples((size_t)frameCount);
    float peak = 0.0f;

    for (int frame = 0; frame < frameCount; ++frame) {
        const double t = (double)frame / SampleRate;
        const double pulse = std::sin(2.0 * pi * 26.25 * t);
        const double breath = pauses ? breathGain(t) : 0.82 + 0.18 * std::sin(2.0 * pi * 0.25 * t - 0.7);
        const double throat =
              0.13 * pulse
            + 0.31 * std::sin(2.0 * pi * 52.50 * t + 0.18)
            + 0.20 * std::sin(2.0 * pi * 68.00 * t + 1.12)
            + 0.35 * std::sin(2.0 * pi * 78.75 * t + 0.46)
            + 0.16 * std::sin(2.0 * pi * 102.00 * t + 2.04)
            + 0.09 * std::sin(2.0 * pi * 131.25 * t + 0.91)
            + 0.055 * std::sin(2.0 * pi * 176.00 * t + 1.77);

        // A handful of quiet, phase-offset partials gives the low mechanical pulse a soft, furry
        // texture.  Integer-cycle frequencies keep the four-second loop click-free.
        const double texture =
              0.020 * std::sin(2.0 * pi * 113.00 * t + 0.37)
            + 0.017 * std::sin(2.0 * pi * 157.00 * t + 2.31)
            + 0.014 * std::sin(2.0 * pi * 211.00 * t + 1.48)
            + 0.011 * std::sin(2.0 * pi * 277.00 * t + 5.02)
            + 0.008 * std::sin(2.0 * pi * 401.00 * t + 3.17);

        const double pulseEnvelope = 0.88 + 0.12 * pulse;
        const float sample = (float)std::tanh((throat * pulseEnvelope + texture) * breath * 1.18);
        samples[(size_t)frame] = sample;
        peak = std::max(peak, std::fabs(sample));
    }

    if (peak > 0.0f) {
        const float gain = 0.72f / peak;
        for (float& sample : samples) sample *= gain;
    }
    return samples;
}

} // namespace KuroCatPurr
