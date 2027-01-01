#include "bench.hpp"

#include "paced_output.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <thread>

namespace voices {

namespace {

/** Ce qu'une mesure de coût rend : d'abord de quoi démarrer et passer le fondu d'un niveau de détail à l'autre (une demi-seconde), puis ce qu'on compte. */
constexpr double kWarmS = 1.25;
constexpr double kCountedS = 2.5;
/**
 * Un essai en temps réel, et les manques qui suffisent à l'arrêter. Devant des voitures ou un détail nouveaux, il joue d'abord sans compter : le
 * fondu d'un niveau de détail à l'autre fait tourner les deux calculs ensemble une demi-seconde.
 */
constexpr std::int64_t kTrialNs = 1'300'000'000;
constexpr std::int64_t kSettleNs = 700'000'000;
constexpr int kHopeless = 6;
constexpr int kChances = 3;
/** La part des coûts dans la barre d'avancement, et le nombre de mesures. */
constexpr float kCostsProgress = 0.45f;
constexpr int kMeasures = 4 * (REVFORGE_DETAILS + 2) + 1;

int blocksOf(double seconds) { return static_cast<int>(seconds * kSampleRate / kBlock); }

/** Le pied droit du banc : plein gaz deux secondes, levé une demi-seconde. Le moteur monte, passe un rapport, retombe. */
float pedalAt(double t) { return std::fmod(t, 2.5) < 2.0 ? 1.0f : 0.0f; }

struct Measure {
    double share = -1.0;
    double worstMs = 0.0;
};

Measure measureCar(int preset, int detail) {
    Controls controls;
    const auto voice = std::make_unique<Voice>(preset, 0, detail, &controls);
    if (!voice->valid()) return {};
    controls.ignition.store(true);
    controls.cranks.store(1);
    const int warm = blocksOf(kWarmS);
    const int all = warm + blocksOf(kCountedS);
    std::int64_t before = 0;
    for (int i = 0; i < all; ++i) {
        if (i == warm) {
            before = voice->meters().cpuNs.load();
            voice->meters().worstNs.store(0);
        }
        controls.throttle.store(i < warm / 2 ? 0.0f : pedalAt(static_cast<double>(i - warm / 2) * kBlock / kSampleRate));
        voice->renderBlock();
        float left[kBlock] = {};
        float right[kBlock] = {};
        voice->mix(left, right, kBlock);
    }
    const double cpuS = static_cast<double>(voice->meters().cpuNs.load() - before) * 1e-9;
    return {cpuS / kCountedS, static_cast<double>(voice->meters().worstNs.load()) * 1e-6};
}

/** Une voix du jeu : le véhicule sur un sol plat, ses quatre roues au son. */
double measureWheels(int preset, int detail) {
    const auto vehicle = std::unique_ptr<revforge_vehicle, decltype(&revforge_vehicle_destroy)>(
        revforge_vehicle_create(revforge_preset_id(preset), REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, nullptr), &revforge_vehicle_destroy);
    const auto sound = std::unique_ptr<revforge_sound, decltype(&revforge_sound_destroy)>(revforge_sound_create(nullptr, kSampleRate, nullptr), &revforge_sound_destroy);
    const auto ground =
        std::unique_ptr<revforge_terrain, decltype(&revforge_terrain_destroy)>(revforge_terrain_create_flat(0.0, REVFORGE_GROUND_ASPHALT, nullptr), &revforge_terrain_destroy);
    if (!vehicle || !sound || !ground) return -1.0;
    revforge_sound_push_vehicle(sound.get(), vehicle.get());
    revforge_sound_set_detail(sound.get(), detail);
    const int warm = blocksOf(kWarmS);
    const int all = warm + blocksOf(kCountedS);
    std::int64_t start = 0;
    for (int i = 0; i < all; ++i) {
        if (i == warm) start = platform::threadCpuNs();
        revforge_vehicle_controls controls{};
        controls.throttle = i < warm / 2 ? 0.0 : static_cast<double>(pedalAt(static_cast<double>(i - warm / 2) * kBlock / kSampleRate));
        revforge_vehicle_step_alone(vehicle.get(), static_cast<double>(kBlock) / kSampleRate, &controls, ground.get());
        revforge_sound_push_vehicle(sound.get(), vehicle.get());
        float left[kBlock];
        float right[kBlock];
        revforge_sound_render(sound.get(), left, right, kBlock);
    }
    return static_cast<double>(platform::threadCpuNs() - start) * 1e-9 / kCountedS;
}

/** Un essai en temps réel : `cars` voitures jouent sans un manque. */
bool holdsOnce(Engine& engine, Setup setup, int cars, bool settle, const BenchControl& control) {
    setup.count = cars;
    if (!engine.configure(setup)) return false;
    engine.controls().ignition.store(true);
    engine.controls().cranks.fetch_add(1);
    engine.play();
    // Chaque fil prend d'abord son avance ; un appareil qui n'y arrive pas ne tiendra pas non plus.
    const std::int64_t patience = platform::wallNs() + kTrialNs;
    while (!engine.ready() && platform::wallNs() < patience) platform::sleepNs(1'000'000);
    bool held = engine.ready();
    if (held) {
        const PacedOutput output(engine);
        const std::int64_t start = platform::wallNs();
        const auto play = [&](std::int64_t until, int enough) {
            engine.load();
            const int late = output.late();
            int missed = 0;
            for (std::int64_t t = platform::wallNs() - start; t < until && !control.cancel.load(); t = platform::wallNs() - start) {
                engine.controls().throttle.store(pedalAt(static_cast<double>(t) * 1e-9));
                platform::sleepNs(20'000'000);
                missed += engine.load().missed;
                if (missed + output.late() - late >= enough) break;
            }
            return missed + output.late() - late;
        };
        const std::int64_t counted = settle ? kSettleNs : 0;
        if (settle) play(counted, std::numeric_limits<int>::max());
        held = play(counted + kTrialNs, kHopeless) == 0;
    }
    engine.pause();
    return held;
}

/** Le plus grand nombre de voitures qui tient, en partant de `guess`. */
int capacityFrom(Engine& engine, const Setup& setup, int guess, BenchControl& control, float until) {
    int good = 0;
    int bad = kMaxVoices + 1;
    int next = std::clamp(guess, 1, kMaxVoices);
    int seen = 0;
    while (bad - good > 1 && !control.cancel.load()) {
        // Un accroc peut venir d'ailleurs (une notification, un autre programme) : un nombre de voitures qui a manqué a d'autres chances. Trop
        // de voitures manquent à chaque fois, et vite.
        bool held = holdsOnce(engine, setup, next, next > seen, control);
        for (int again = 1; again < kChances && !held && !control.cancel.load(); ++again) held = holdsOnce(engine, setup, next, false, control);
        (held ? good : bad) = next;
        seen = std::max(seen, next);
        // On ne sait pas combien d'essais il faudra : chacun fait un tiers du chemin qui reste.
        control.progress.store(control.progress.load() + (until - control.progress.load()) / 3.0f);
        // Près de l'estimation d'abord ; une fois encadré, par moitiés.
        if (bad > kMaxVoices) next = std::min(kMaxVoices, good + std::max(1, good / 3));
        else if (good == 0) next = std::max(1, bad - std::max(1, bad / 3));
        else next = (good + bad) / 2;
    }
    return good;
}

void run(BenchResult& out, BenchControl& control) {
    const std::int64_t start = platform::wallNs();
    out.cores = platform::coreGroups();
    out.nice = platform::raisePriority();
    control.progress.store(0.0f);

    int measured = 0;
    const auto step = [&] {
        ++measured;
        control.progress.store(kCostsProgress * static_cast<float>(measured) / static_cast<float>(kMeasures));
        return !control.cancel.load();
    };
    {
        // Une mesure reproductible : toujours sur les cœurs les plus rapides, où le système finit par mettre un fil audio qui travaille.
        const platform::Pin fast(out.cores.back().mask);
        for (std::size_t i = 0; i < kBenchCars.size(); ++i) {
            const int preset = presetIndex(kBenchCars[i]);
            Cost& cost = out.costs[i];
            cost.preset = kBenchCars[i];
            for (int detail = 0; detail < REVFORGE_DETAILS; ++detail) {
                const Measure m = measureCar(preset, detail);
                cost.share[static_cast<std::size_t>(detail)] = m.share;
                if (detail == REVFORGE_DETAIL_FULL) cost.worstMs = m.worstMs;
                if (!step()) return;
            }
            cost.wheelsFull = measureWheels(preset, REVFORGE_DETAIL_FULL);
            if (!step()) return;
            cost.wheelsDistant = measureWheels(preset, REVFORGE_DETAIL_DISTANT);
            if (!step()) return;
        }
    }
    if (out.cores.size() > 1) {
        const platform::Pin slow(out.cores.front().mask);
        if (slow.held()) out.slowShare = measureCar(presetIndex(kBenchCars[kSlowCar]), REVFORGE_DETAIL_FULL).share;
    }
    if (!step()) return;

    Engine engine;
    Setup setup;
    setup.leadGrows = false;
    for (std::size_t i = 0; i < setup.cars.size(); ++i) setup.cars[i].preset = presetIndex(kBenchCars[i % kBenchCars.size()]);
    double full = 0.0;
    double distant = 0.0;
    for (const Cost& cost : out.costs) {
        full += cost.share[REVFORGE_DETAIL_FULL] / static_cast<double>(out.costs.size());
        distant += cost.share[REVFORGE_DETAIL_DISTANT] / static_cast<double>(out.costs.size());
    }
    // D'après les coûts : sur un fil, un cœur aux neuf dixièmes ; sur plusieurs, la moitié des cœurs.
    int cores = 0;
    for (const platform::CoreGroup& group : out.cores) cores += group.count;
    std::size_t done = 0;
    // Un seul fil d'abord : plusieurs cœurs à fond échauffent l'appareil, qui ralentit.
    for (const bool threads : {false, true}) {
        setup.threads = threads;
        for (const int others : {REVFORGE_DETAIL_FULL, REVFORGE_DETAIL_DISTANT}) {
            for (std::size_t i = 1; i < setup.cars.size(); ++i) setup.cars[i].detail = others;
            const double each = others == REVFORGE_DETAIL_FULL ? full : distant;
            const double budget = threads ? 0.5 * cores : 0.9;
            const int guess = static_cast<int>(std::max(0.0, budget - full) / std::max(1e-3, each)) + 1;
            Capacity& capacity = out.capacities[done];
            capacity.threads = threads;
            capacity.others = others;
            ++done;
            const float until = kCostsProgress + (1.0f - kCostsProgress) * static_cast<float>(done) / static_cast<float>(out.capacities.size());
            const int cars = capacityFrom(engine, setup, guess, control, until);
            if (control.cancel.load()) return;
            capacity.cars = cars;
            control.progress.store(until);
        }
    }
    out.seconds = static_cast<double>(platform::wallNs() - start) * 1e-9;
    out.complete = true;
}

}  // namespace

BenchResult runBench(BenchControl& control) {
    BenchResult out;
    // Dans son propre fil : sa priorité et ses cœurs imposés s'en vont avec lui.
    std::thread([&out, &control] { run(out, control); }).join();
    return out;
}

}  // namespace voices
