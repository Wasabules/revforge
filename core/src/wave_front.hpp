#pragma once

#include <cstddef>
#include <vector>

#include "kotlin_math.hpp"

namespace revforge {

/**
 * Une onde forte dans un tube nu : chaque pression y avance d'autant plus vite qu'elle est haute, et le front se raidit. Là où une partie de l'onde
 * en rattrape une autre naît un choc, et ce choc avale la crête qui le pousse : la bouffée garde son gaz, mais s'use, d'autant plus qu'elle est forte.
 * Voir « La bouffée » dans docs/modele.md.
 *
 * C'est la solution exacte de l'équation de Burgers (Hopf et Lax) : avec Ψ l'intégrale de la pression et `a` l'avance par unité de pression,
 * Ψ(t) = max sur y de Ψ₀(y) − (t − y)²/2a. Chaque instant de départ `y` donne une parabole ; seules celles de l'enveloppe restent, si bien qu'un
 * échantillon coûte toujours à peu près la même chose. Ce qui sort est la moyenne exacte de l'onde sur l'échantillon : un choc ne se replie pas.
 */
class WaveFront {
public:
    /** `aheadS` : la plus forte avance possible, donc aussi le retard de ce qui sort ; `behindS` : le plus grand recul d'une dépression. */
    explicit WaveFront(float sampleRate = 48000.0f, float aheadS = 0.0f, float behindS = 0.0f) : latency_(static_cast<double>(static_cast<int>(aheadS * sampleRate) + 1)) {
        std::size_t size = 64;
        while (size < static_cast<std::size_t>((aheadS + behindS) * sampleRate) + 8) size *= 2;
        ring_.resize(size);
        clear();
    }

    /** Un tube au repos : l'onde y est nulle depuis assez longtemps pour que rien de ce qui sort ne date d'avant. */
    void clear() {
        head_ = 0;
        count_ = 1;
        now_ = sum_ = 0.0;
        ring_[0] = Start{};
        for (double i = 0.0; i < latency_; i += 1.0) step(0.0f, 1.0f);
        left_ = 0.0;
    }

    /** Un échantillon de l'onde entre, le plus ancien sort. `perUnit` : l'avance (échantillons) d'une pression de 1. */
    float step(float pressure, float perUnit) {
        const double p = static_cast<double>(pressure), a = perUnit > 1e-3f ? static_cast<double>(perUnit) : 1e-3;
        at(count_ - 1).after = p;
        now_ += 1.0;
        sum_ += p;
        Start fresh;
        fresh.at = now_;
        fresh.sum = sum_;
        fresh.before = p;
        // La parabole de cet instant passe devant la dernière à partir de `from` ; si c'était avant que celle-ci ne serve, elle ne servira jamais.
        for (;;) {
            const Start& last = at(count_ - 1);
            fresh.from = 0.5 * (last.at + now_) - a * (sum_ - last.sum) / (now_ - last.at);
            if (count_ == 1 || fresh.from > last.from) break;
            --count_;
        }
        if (count_ == ring_.size()) drop();
        ++count_;
        at(count_ - 1) = fresh;

        const double t = now_ - latency_;
        while (count_ > 1 && at(1).from <= t) drop();
        const Start& best = at(0);
        const double gone = t - best.at;
        double psi = best.sum - gone * gone / (2.0 * a);
        // Le meilleur départ tombe entre deux échantillons : d'un côté ou de l'autre de cet instant, l'onde y a une pression constante.
        const double later = gone + a * best.after, sooner = gone + a * best.before;
        if (later > 0.0 && later < 1.0) psi = larger(psi, best.sum + best.after * later - 0.5 * a * best.after * best.after);
        if (sooner < 0.0 && sooner > -1.0) psi = larger(psi, best.sum + best.before * sooner - 0.5 * a * best.before * best.before);
        const double out = psi - left_;
        left_ = psi;
        return static_cast<float>(out);
    }

private:
    /** Un instant de départ : l'intégrale jusqu'à lui, la pression juste avant et juste après, et l'instant d'arrivée où il prend le dessus. */
    struct Start {
        double at = 0.0, sum = 0.0, from = -1e300, before = 0.0, after = 0.0;
    };

    static double larger(double x, double y) { return x > y ? x : y; }
    Start& at(std::size_t i) { return ring_[(head_ + i) & (ring_.size() - 1)]; }
    void drop() {
        head_ = (head_ + 1) & (ring_.size() - 1);
        --count_;
    }

    double latency_;
    std::vector<Start> ring_;
    std::size_t head_ = 0, count_ = 1;
    double now_ = 0.0, sum_ = 0.0, left_ = 0.0;
};

}  // namespace revforge
