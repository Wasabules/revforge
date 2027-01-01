#pragma once

#include <array>
#include <cstddef>

#include "kotlin_math.hpp"

namespace revforge::dsp {

/**
 * Un son calculé à demi-cadence, rendu à pleine cadence : un filtre demi-bande de 47 points (fenêtre de Kaiser, 60 dB), dont un point sur deux est nul.
 * Un échantillon reçu en donne deux, 23 échantillons (à pleine cadence) plus tard ; plat jusqu'à 10 kHz pour une sortie à 48 kHz. N'alloue pas.
 */
class HalfBandUp {
public:
    static constexpr int kTaps = 24;
    /** Le retard, en échantillons de sortie. */
    static constexpr int kDelay = kTaps - 1;

    HalfBandUp() {
        constexpr float kBeta = 5.65f;
        const float pi = static_cast<float>(km::kPi);
        float sum = 0.0f;
        for (int j = 0; j < kTaps / 2; ++j) {
            // Les points à 1, 3, 5… échantillons du centre : ceux qui sont pairs sont nuls, sauf le centre.
            const float away = static_cast<float>(2 * j + 1);
            const float at = away / static_cast<float>(kTaps);
            const float sign = j % 2 == 0 ? 1.0f : -1.0f;
            const float tap = sign * 2.0f / (pi * away) * bessel(kBeta * km::sqrt(1.0f - at * at)) / bessel(kBeta);
            taps_[static_cast<std::size_t>(j)] = tap;
            sum += 2.0f * tap;
        }
        for (float& tap : taps_) tap /= sum;
    }

    void push(float x, float& first, float& second) {
        at_ = at_ == 0 ? kTaps - 1 : at_ - 1;
        // Écrit deux fois : la ligne se lit d'un trait, du plus récent au plus ancien.
        line_[static_cast<std::size_t>(at_)] = line_[static_cast<std::size_t>(at_ + kTaps)] = x;
        const float* line = line_.data() + at_;
        float between = 0.0f;
        for (int j = 0; j < kTaps / 2; ++j) between += taps_[static_cast<std::size_t>(j)] * (line[kTaps / 2 - 1 - j] + line[kTaps / 2 + j]);
        first = between;
        second = line[kTaps / 2 - 1];
    }

    void clear() { line_.fill(0.0f); }

private:
    /** La fonction de Bessel modifiée I₀, par sa série. */
    static float bessel(float x) {
        float sum = 1.0f, term = 1.0f;
        for (int k = 1; k < 20; ++k) {
            const float half = 0.5f * x / static_cast<float>(k);
            term *= half * half;
            sum += term;
        }
        return sum;
    }

    std::array<float, kTaps / 2> taps_{};
    std::array<float, 2 * kTaps> line_{};
    int at_ = 0;
};

}  // namespace revforge::dsp
