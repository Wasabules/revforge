#pragma once

#include <array>

namespace voices {

/**
 * Le limiteur du bus : plusieurs voitures ensemble dépassent la pleine échelle, et une crête coupée net grésille. Il regarde 64 échantillons
 * (1,3 ms) devant lui et baisse avant la crête, en pente ; il remonte en un cinquième de seconde environ. Sous le plafond, il ne fait que
 * retarder. La sortie ne dépasse jamais `kCeiling`.
 */
class Limiter {
public:
    static constexpr int kLookahead = 64;
    static constexpr float kCeiling = 0.98f;

    explicit Limiter(int sampleRate);
    void process(float* left, float* right, int frames);
    /** Le gain du dernier échantillon : 1, il ne fait rien. */
    float gain() const { return gain_; }

private:
    std::array<float, kLookahead> left_{};
    std::array<float, kLookahead> right_{};
    std::array<float, kLookahead> needed_{}; /* le gain que demande chacun des derniers échantillons */
    std::array<float, kLookahead> held_{};   /* leur minimum glissant, remontée comprise : sa moyenne est le gain */
    float release_;
    float hold_ = 1.0f;
    float gain_ = 1.0f;
    float sum_ = static_cast<float>(kLookahead);
    int at_ = 0;
    int quiet_ = kLookahead; /* depuis combien d'échantillons rien ne dépasse */
};

}  // namespace voices
