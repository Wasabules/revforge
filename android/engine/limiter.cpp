#include "limiter.hpp"

#include <algorithm>
#include <cmath>

namespace voices {

Limiter::Limiter(int sampleRate) : release_(1.0f - std::exp(-1.0f / (0.08f * static_cast<float>(sampleRate)))) {
    needed_.fill(1.0f);
    held_.fill(1.0f);
}

void Limiter::process(float* left, float* right, int frames) {
    for (int i = 0; i < frames; ++i) {
        const float peak = std::max(std::fabs(left[i]), std::fabs(right[i]));
        const float need = peak > kCeiling ? kCeiling / peak : 1.0f;
        needed_[static_cast<std::size_t>(at_)] = need;
        quiet_ = need < 1.0f ? 0 : std::min(quiet_ + 1, kLookahead);
        // Le minimum des 64 derniers : tenu, il vaut pour chaque gain qui entre dans la moyenne quand la crête sort du retard.
        const float lowest = quiet_ < kLookahead ? *std::min_element(needed_.begin(), needed_.end()) : 1.0f;
        hold_ = lowest < hold_ ? lowest : hold_ + (lowest - hold_) * release_;
        sum_ += hold_ - held_[static_cast<std::size_t>(at_)];
        held_[static_cast<std::size_t>(at_)] = hold_;
        left_[static_cast<std::size_t>(at_)] = left[i];
        right_[static_cast<std::size_t>(at_)] = right[i];
        at_ = (at_ + 1) % kLookahead;
        if (at_ == 0) {
            // La somme glissante se refait à chaque tour : ses arrondis ne s'accumulent pas.
            sum_ = 0.0f;
            for (const float h : held_) sum_ += h;
        }
        gain_ = std::min(1.0f, sum_ / static_cast<float>(kLookahead));
        left[i] = std::clamp(left_[static_cast<std::size_t>(at_)] * gain_, -kCeiling, kCeiling);
        right[i] = std::clamp(right_[static_cast<std::size_t>(at_)] * gain_, -kCeiling, kCeiling);
    }
}

}  // namespace voices
