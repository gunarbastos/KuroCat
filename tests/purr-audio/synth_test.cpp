#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

#include "../../shared/PurrSynth.hpp"
#include "../../shared/KeySound.hpp"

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
    // A two-pixel head stroke registers 0.08 + 2/26. The old curve never started the stream.
    assert(KuroCatPurr::pettingLevel(0.08f + 2.0f / 26, 0) > 0.015f);
    for (float pet : {0.0f, 0.1f, 0.15f, 0.2f, 0.45f, 0.65f, 1.0f}) {
        const float upstream = keysound::purrTargetLevel(keysound::PurrMode::PetOrSleep,
                                                         pet, 0, 0, 0, 0, 0);
        assert(KuroCatPurr::pettingLevel(pet, 0) == upstream);
        assert(KuroCatPurr::pettingLevel(0, pet) == upstream);
    }

    const auto paused = KuroCatPurr::makeLoop(true);
    assert(paused.size() == 117600);
    assert(std::fabs(paused.front() - paused.back()) < 0.001f);
    assert(magnitudeAt(paused, 78.75) > magnitudeAt(paused, 401.0) * 8);
    auto energy = [&](double start, double end) {
        double sum = 0;
        for (size_t i = start * paused.size(); i < end * paused.size(); ++i) {
            assert(std::isfinite(paused[i]) && std::fabs(paused[i]) <= 0.721f);
            sum += paused[i] * paused[i];
        }
        return sum / (end - start);
    };
    const double turn = energy(0.46, 0.52);
    assert(turn > 0 && energy(0.18, 0.28) > 16 * turn);
    assert(energy(0.68, 0.78) > 16 * turn);
    assert(energy(0.95, 1.0) < 2 * turn);

    std::cout << "frames=" << samples.size()
              << " peak=" << peak
              << " rms=" << rms
              << " seam=" << seam << '\n';
}
