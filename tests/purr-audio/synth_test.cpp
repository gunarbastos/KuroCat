#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

#include "../../shared/PurrSynth.hpp"

static double magnitudeAt(const std::vector<float>& samples, double frequency) {
    constexpr double pi = 3.14159265358979323846;
    double real = 0.0;
    double imag = 0.0;
    for (size_t i = 0; i < samples.size(); ++i) {
        const double phase = 2.0 * pi * frequency * (double)i / KuroCatPurr::SampleRate;
        real += samples[i] * std::cos(phase);
        imag -= samples[i] * std::sin(phase);
    }
    return std::hypot(real, imag) / samples.size();
}

int main() {
    const auto samples = KuroCatPurr::makeLoop();
    assert(samples.size() == (size_t)(KuroCatPurr::SampleRate * KuroCatPurr::LoopSeconds));

    double squareSum = 0.0;
    float peak = 0.0f;
    for (float sample : samples) {
        assert(std::isfinite(sample));
        peak = std::max(peak, std::fabs(sample));
        squareSum += sample * sample;
    }
    const double rms = std::sqrt(squareSum / samples.size());
    const double seam = std::fabs(samples.front() - samples.back());
    assert(peak > 0.715f && peak < 0.725f);
    assert(rms > 0.15 && rms < 0.45);
    assert(seam < 0.02);
    assert(magnitudeAt(samples, 78.75) > magnitudeAt(samples, 401.0) * 8.0);
    assert(KuroCatPurr::pettingLevel(0.2f, 0.0f) == 0.0f);
    assert(KuroCatPurr::pettingLevel(1.0f, 0.0f) > 0.99f);

    std::cout << "frames=" << samples.size()
              << " peak=" << peak
              << " rms=" << rms
              << " seam=" << seam << '\n';
}
