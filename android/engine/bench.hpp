#pragma once

#include "engine.hpp"
#include "platform.hpp"

#include <array>
#include <atomic>
#include <string>
#include <string_view>
#include <vector>

namespace voices {

/** Le coût du son d'une voiture, en part d'un cœur à 48 kHz. Négatif : pas mesuré. */
struct Cost {
    const char* preset = "";
    std::array<double, REVFORGE_DETAILS> share{-1.0, -1.0, -1.0};
    double worstMs = 0.0; /* le pire bloc de `kBlock` échantillons, en plein détail */
    /** La même voiture sur ses quatre roues (`revforge_vehicle`), leurs pneus et leur sol au son : une voix du jeu, physique comprise. */
    double wheelsFull = -1.0;
    double wheelsDistant = -1.0;
};

/** Combien de voitures tiennent en temps réel. */
struct Capacity {
    bool threads = false;
    int others = REVFORGE_DETAIL_FULL; /* le détail de toutes les voitures, sauf celle qu'on conduit */
    int cars = -1;                     /* -1 : pas mesuré ; `kMaxVoices` : au moins autant */
};

struct BenchResult {
    std::vector<platform::CoreGroup> cores;
    std::array<Cost, 4> costs;
    double slowShare = -1.0; /* la voiture de `kSlowCar`, sur un cœur lent ; négatif : tous les cœurs se valent */
    std::array<Capacity, 4> capacities;
    int nice = 0;
    double seconds = 0.0;
    bool complete = false;
};
/** Une citadine, une compacte turbo, un V8, un W16 (presets/presets.json). */
inline constexpr std::array<const char*, 4> kBenchCars{"city_14", "hot_hatch_turbo", "v8_cross_plane", "w16_hypercar"};
inline constexpr int kSlowCar = 2;

/** Suivi et arrêt, depuis un autre fil. */
struct BenchControl {
    std::atomic<float> progress{0.0f}; /* 0 à 1 */
    std::atomic<bool> cancel{false};
};

/** Moins d'une minute ; l'appelant attend. Rien ne s'entend, rien n'est envoyé nulle part. Arrêter d'abord tout autre son. */
BenchResult runBench(BenchControl& control);

/** Le résultat en quelques lignes, à copier ou à partager. `device` : une ligne sur l'appareil. */
std::string report(const BenchResult& result, std::string_view device, bool french);

}  // namespace voices
