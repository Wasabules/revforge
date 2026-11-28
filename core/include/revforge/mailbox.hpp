#pragma once

#include <atomic>
#include <type_traits>

namespace revforge {

/**
 * Une boîte aux lettres entre deux fils : un seul qui écrit, un seul qui lit. Trois cases, sans verrou ni allocation :
 * l'écrivain remplit la sienne puis l'échange contre celle du milieu ; le lecteur, s'il y a du neuf, échange la sienne
 * contre celle du milieu. Ni l'un ni l'autre n'attend jamais : le lecteur voit le dernier état complet écrit, les
 * précédents sont perdus s'il ne les a pas lus à temps (c'est voulu : le son veut le plus récent).
 *
 * Sert à passer `SoundDrive` (sound_drive.hpp) du fil de la physique au fil du son. `T` se copie octet par octet.
 */
template <typename T>
class Mailbox {
    static_assert(std::is_trivially_copyable_v<T>, "une boîte aux lettres copie ses lettres octet par octet");

public:
    /** Fil de l'écrivain : publie `value`, qui remplace ce que le lecteur n'a pas encore pris. */
    void write(const T& value) {
        slots_[back_] = value;
        const unsigned previous = middle_.exchange(back_ | kFresh, std::memory_order_acq_rel);
        back_ = previous & kIndex;
    }

    /** Fil du lecteur : vrai, et la dernière lettre dans `out`, s'il y a du neuf depuis la dernière lecture. */
    bool read(T& out) {
        if ((middle_.load(std::memory_order_acquire) & kFresh) == 0) return false;
        const unsigned previous = middle_.exchange(front_, std::memory_order_acq_rel);
        front_ = previous & kIndex;
        out = slots_[front_];
        return true;
    }

    /** Fil du lecteur : y a-t-il du neuf ? */
    bool fresh() const { return (middle_.load(std::memory_order_acquire) & kFresh) != 0; }

private:
    static constexpr unsigned kIndex = 3;
    static constexpr unsigned kFresh = 4;

    T slots_[3]{};
    std::atomic<unsigned> middle_{1};
    unsigned back_ = 0;   // à l'écrivain
    unsigned front_ = 2;  // au lecteur
};

}  // namespace revforge
