#pragma once

#include <cstdint>
#include <vector>

/** Ce que le moteur audio demande au système : des horloges, la priorité d'un fil, les cœurs. Linux et Android ; ailleurs, sans effet. */
namespace voices::platform {

/** Le temps de processeur du fil appelant (ns) : ce qu'il a calculé, pas ce qu'il a attendu. */
std::int64_t threadCpuNs();
/** L'horloge murale, croissante (ns). */
std::int64_t wallNs();
void sleepNs(std::int64_t ns);

/**
 * Monte le fil appelant à la priorité d'un fil audio : la politesse -16, celle de `THREAD_PRIORITY_AUDIO`. Une application Android y a droit,
 * mais pas à l'ordonnancement temps réel, que le système garde pour son rappel audio. Pas plus haut : sur un appareil débordé, l'écran doit
 * encore répondre. Rend la politesse obtenue : 0, rien n'a changé (un Linux sans privilège).
 */
int raisePriority();
void nameThread(const char* name);
/** Le cœur qui exécute le fil appelant ; -1 : inconnu. */
int currentCore();

/** Des cœurs de même fréquence maximale. */
struct CoreGroup {
    int count = 0;
    int maxMhz = 0; /* 0 : le système ne la donne pas */
    std::uint64_t mask = 0;
};
/** Les cœurs de l'appareil, des plus lents aux plus rapides. */
std::vector<CoreGroup> coreGroups();

/** Tient le fil appelant sur ces cœurs, jusqu'à sa destruction. */
class Pin {
public:
    explicit Pin(std::uint64_t mask);
    ~Pin();
    Pin(const Pin&) = delete;
    Pin& operator=(const Pin&) = delete;
    bool held() const { return held_; }

private:
    std::uint64_t before_ = 0;
    bool held_ = false;
};

}  // namespace voices::platform
