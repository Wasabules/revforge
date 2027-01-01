#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "bench.hpp"
#include "platform.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <new>
#include <numbers>
#include <vector>

// Le fil qui joue le rappel audio ne doit rien allouer : on compte ce qu'il demande, et lui seul.
namespace {
thread_local bool counting = false;
std::atomic<int> allocations{0};
}  // namespace

void* operator new(std::size_t size) {
    if (counting) allocations.fetch_add(1);
    if (void* p = std::malloc(size)) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (counting) allocations.fetch_add(1);
    return std::malloc(size);
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace voices;

namespace {

Setup fourCars(bool threads) {
    Setup setup;
    setup.cars = grid(presetIndex("v8_cross_plane"), REVFORGE_DETAIL_FULL, REVFORGE_DETAIL_DISTANT);
    setup.count = 4;
    setup.threads = threads;
    return setup;
}

/** Ce que rend le moteur, en attendant que les fils aient de quoi répondre : sans horloge, donc toujours le même son. */
std::vector<float> rendered(bool threads, int blocks) {
    constexpr int kFrames = 192;
    Engine engine;
    REQUIRE(engine.configure(fourCars(threads)));
    engine.controls().ignition.store(true);
    engine.controls().cranks.store(1);
    engine.controls().throttle.store(0.7f);
    engine.play();
    while (!engine.ready()) platform::sleepNs(1'000'000);
    std::vector<float> out(static_cast<std::size_t>(2 * kFrames * blocks));
    allocations.store(0);
    for (int i = 0; i < blocks; ++i) {
        while (threads && engine.ahead() < kFrames) platform::sleepNs(200'000);
        counting = true;
        engine.render(&out[static_cast<std::size_t>(2 * kFrames * i)], kFrames);
        counting = false;
    }
    CHECK(allocations.load() == 0);
    CHECK(engine.load().missed == 0);
    return out;
}

float peakOf(const std::vector<float>& samples) {
    float peak = 0.0f;
    for (const float s : samples) peak = std::max(peak, std::fabs(s));
    return peak;
}

}  // namespace

TEST_CASE("un fil par voiture ou un seul : le même son, au bit près, et rien n'est alloué dans le rappel") {
    const std::vector<float> one = rendered(false, 500);
    const std::vector<float> each = rendered(true, 500);
    CHECK(peakOf(one) > 0.05f);
    CHECK(peakOf(one) <= Limiter::kCeiling);
    CHECK(one == each);
}

TEST_CASE("le limiteur : jamais au-dessus du plafond, et rien ne change dessous") {
    Limiter limiter(kSampleRate);
    std::vector<float> left(48000), right(48000);
    for (std::size_t i = 0; i < left.size(); ++i) {
        // Un son faible, puis quatre fois trop fort, avec des crêtes isolées, puis faible à nouveau.
        const float level = i < 16000 ? 0.5f : i < 32000 ? 4.0f : 0.5f;
        left[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * 110.0 * static_cast<double>(i) / kSampleRate));
        right[i] = i % 5000 == 4999 ? 6.0f : 0.1f;
    }
    const std::vector<float> dry = left;
    for (std::size_t i = 0; i < left.size(); i += 100) limiter.process(&left[i], &right[i], 100);
    CHECK(peakOf(left) <= Limiter::kCeiling);
    CHECK(peakOf(right) <= Limiter::kCeiling);
    CHECK(peakOf(left) > 0.9f);
    // Avant la première crête, un simple retard.
    bool same = true;
    for (std::size_t i = Limiter::kLookahead; i < 4900; ++i) same = same && left[i] == dry[i - Limiter::kLookahead + 1];
    CHECK(same);
    // Le gain baisse en pente, pas d'un coup : entre deux échantillons, la sortie ne saute pas plus que le son lui-même.
    float step = 0.0f;
    for (std::size_t i = 16000 + 2 * Limiter::kLookahead; i < 32000; ++i) step = std::max(step, std::fabs(left[i] - left[i - 1]));
    CHECK(step < 0.1f);
}

TEST_CASE("une voix qui manque se compte et s'éteint sans claquer") {
    Engine engine;
    Setup setup = fourCars(true);
    setup.count = 1;
    setup.leadGrows = false;
    REQUIRE(engine.configure(setup));
    engine.controls().ignition.store(true);
    engine.controls().cranks.store(1);
    engine.play();
    while (!engine.ready()) platform::sleepNs(1'000'000);
    std::vector<float> out(2 * 4096);
    // Bien plus que son avance, d'un coup : aucun fil ne suit.
    engine.render(out.data(), 4096);
    CHECK(engine.load().missed >= 1);
    float step = 0.0f;
    for (std::size_t i = 2; i < out.size(); ++i) step = std::max(step, std::fabs(out[i] - out[i - 2]));
    CHECK(step < 0.2f);
    // À l'arrêt, du silence.
    engine.pause();
    engine.render(out.data(), 4096);
    CHECK(peakOf(out) == 0.0f);
}

TEST_CASE("changer de réglage en marche : les voitures gardées, le préréglage inconnu refusé") {
    Engine engine;
    std::atomic<bool> stop{false};
    // Un rappel audio qui ne s'arrête jamais, pendant que l'écran change tout.
    std::thread callback([&] {
        std::vector<float> out(2 * 192);
        while (!stop.load()) {
            engine.render(out.data(), 192);
            platform::sleepNs(1'000'000);
        }
    });
    Setup setup = fourCars(true);
    REQUIRE(engine.configure(setup));
    engine.controls().ignition.store(true);
    engine.controls().cranks.store(1);
    engine.play();
    for (int i = 0; i < 12; ++i) {
        setup.count = 1 + i % 5;
        setup.threads = i % 3 != 0;
        setup.cars[0].preset = i % 2;
        setup.cars[1].detail = i % REVFORGE_DETAILS;
        CHECK(engine.configure(setup));
        CHECK(engine.playing());
        engine.controls().throttle.store(static_cast<float>(i % 2));
        platform::sleepNs(30'000'000);
        CHECK(engine.load().count == setup.count);
    }
    setup.cars[0].preset = 9999;
    CHECK_FALSE(engine.configure(setup));
    CHECK(engine.playing());
    stop.store(true);
    callback.join();
    engine.pause();
}

TEST_CASE("le rapport : les deux langues, des lignes qui tiennent sur un téléphone") {
    BenchResult result;
    for (std::size_t i = 0; i < kBenchCars.size(); ++i) result.costs[i].preset = kBenchCars[i];
    for (const bool french : {false, true}) {
        const std::string text = report(result, "Essai", french);
        std::size_t width = 0;
        std::size_t longest = 0;
        for (const char c : text) {
            width = c == '\n' ? 0 : width + ((static_cast<unsigned char>(c) & 0xC0u) != 0x80u);
            longest = std::max(longest, width);
        }
        CHECK(longest <= 42);
        CHECK(text.find(french ? "Voitures tenues" : "Cars held") != std::string::npos);
    }
}
