#pragma once

#include "engine.hpp"

#include <atomic>
#include <functional>
#include <thread>

namespace voices {

/**
 * Une carte son sans carte son : un fil à haute priorité appelle le moteur à la cadence de l'horloge, comme le ferait le rappel d'un téléphone. Une
 * carte joue par blocs et en garde quelques-uns d'avance : un bloc rendu après l'heure où elle en a besoin s'entend, et se compte en retard.
 */
class PacedOutput {
public:
    /** Un téléphone courant : des blocs de 4 ms, deux d'avance. */
    static constexpr int kBurst = 192;
    static constexpr int kBursts = 2;

    /** `sink` : reçoit chaque bloc rendu (un fichier) ; peut être vide. */
    explicit PacedOutput(Engine& engine, std::function<void(const float*, int)> sink = {});
    ~PacedOutput();
    PacedOutput(const PacedOutput&) = delete;
    PacedOutput& operator=(const PacedOutput&) = delete;

    int late() const { return late_.load(std::memory_order_relaxed); }

private:
    void run();

    Engine& engine_;
    std::function<void(const float*, int)> sink_;
    std::atomic<bool> stop_{false};
    std::atomic<int> late_{0};
    std::thread thread_;
};

}  // namespace voices
