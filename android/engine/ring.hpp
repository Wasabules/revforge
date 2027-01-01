#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace voices {

/**
 * Le son d'une voiture, du fil qui la calcule au rappel audio : un tampon circulaire stéréo, sans verrou. Un seul fil écrit, un seul lit ; aucun
 * des deux n'attend l'autre. Les compteurs ne font que croître, et chacun n'a qu'un écrivain.
 */
class Ring {
public:
    static constexpr int kCapacity = 8192; /* 170 ms à 48 kHz ; une puissance de deux */

    /** Ce qu'il y a d'avance, en échantillons. Exact pour le lecteur au moins, pour l'écrivain au plus. */
    int fill() const { return static_cast<int>(written_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire)); }

    /** Écrivain. L'appelant a vérifié la place : `fill() + frames <= kCapacity`. */
    void write(const float* left, const float* right, int frames) {
        const std::uint32_t at = written_.load(std::memory_order_relaxed);
        for (int i = 0; i < frames; ++i) {
            const std::uint32_t k = (at + static_cast<std::uint32_t>(i)) % kCapacity;
            left_[k] = left[i];
            right_[k] = right[i];
        }
        written_.store(at + static_cast<std::uint32_t>(frames), std::memory_order_release);
    }

    /** Lecteur : le `i`-ème échantillon en attente. */
    float left(int i) const { return left_[(read_.load(std::memory_order_relaxed) + static_cast<std::uint32_t>(i)) % kCapacity]; }
    float right(int i) const { return right_[(read_.load(std::memory_order_relaxed) + static_cast<std::uint32_t>(i)) % kCapacity]; }
    /** Lecteur : `frames` échantillons sont lus, leur place est libre. */
    void skip(int frames) { read_.store(read_.load(std::memory_order_relaxed) + static_cast<std::uint32_t>(frames), std::memory_order_release); }

private:
    static_assert((kCapacity & (kCapacity - 1)) == 0);
    std::array<float, kCapacity> left_{};
    std::array<float, kCapacity> right_{};
    alignas(64) std::atomic<std::uint32_t> written_{0};
    alignas(64) std::atomic<std::uint32_t> read_{0};
};

}  // namespace voices
