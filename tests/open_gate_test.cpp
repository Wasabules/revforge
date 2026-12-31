#include "doctest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "open_gate.hpp"
#include "revforge/engine_sound.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/turbo.hpp"

using namespace revforge;

// La wastegate à l'air libre (docs/modele.md, « La wastegate à l'air libre ») : ce qui contourne la turbine sort par son propre tube, et plus par la ligne.

namespace {

constexpr float kRate = 48000.0f;
constexpr double kPi = 3.14159265358979;

/** Un six cylindres trois litres suralimenté, à la pression demandée. */
EngineConfig boosted(bool open) {
    EngineConfig e;
    e.cylinders = 6;
    e.displacementCc = 3000;
    e.boreMm = 86;
    e.redlineRpm = 8000;
    e.aspiration = Aspiration::Turbo;
    e.boostBar = 2.0f;
    e.exhaust = Exhaust::Straight;
    e.openWastegate = open;
    return e;
}

double db(double power) { return 10.0 * std::log10(std::max(power, 1e-30)); }

double power(const std::vector<float>& x) {
    double sum = 0.0;
    for (float v : x) sum += static_cast<double>(v) * v;
    return sum / static_cast<double>(std::max<std::size_t>(x.size(), 1));
}

/** Les pistes sèches de l'échappement et du plancher, à fond et à régime tenu, une membrane ouverte de `gate`. */
struct Tracks {
    std::vector<float> exhaust, floor;
};
Tracks held(const EngineConfig& engine, float gate, double seconds = 0.6) {
    Powertrain p;
    p.engine = engine;
    EngineSound sound(static_cast<int>(kRate));
    sound.setProfile(p.profile());
    TurboDrive turbo;
    turbo.shaftHz = 1800.0f;
    turbo.shaftShare = 1.0f;
    turbo.flowShare = 1.0f;
    turbo.wastegate = gate;
    const double open = kWastegateOverTurbine * gate;
    turbo.wastegateFlowShare = static_cast<float>(open / (1.0 + open));
    constexpr int kBlock = 480;
    std::array<std::vector<float>, kSources> buffers;
    std::array<float*, kSources> out{};
    for (int k = 0; k < kSources; ++k) {
        buffers[static_cast<std::size_t>(k)].resize(kBlock);
        out[static_cast<std::size_t>(k)] = buffers[static_cast<std::size_t>(k)].data();
    }
    Tracks t;
    const int blocks = static_cast<int>((1.0 + seconds) * kRate / kBlock);
    for (int b = 0; b < blocks; ++b) {
        sound.setTargetRpm(6000.0f);
        sound.setDrive(1.0f, 1.0f, false, false, 1.0f);
        sound.setTurbo(turbo);
        sound.renderSources(out.data(), kBlock);
        if (b * kBlock < kRate) continue;
        const auto& a = buffers[static_cast<std::size_t>(Source::ExhaustA)];
        const auto& f = buffers[static_cast<std::size_t>(Source::Underfloor)];
        t.exhaust.insert(t.exhaust.end(), a.begin(), a.end());
        t.floor.insert(t.floor.end(), f.begin(), f.end());
    }
    return t;
}

}  // namespace

TEST_CASE("la wastegate à l'air libre : des zéros exacts fermée, et de nouveau après la dernière bouffée") {
    OpenGate gate(kRate);
    Powertrain p;
    p.engine = boosted(true);
    gate.setProfile(p.profile());
    for (int i = 0; i < 4800; ++i) REQUIRE(gate.sample(0.0f) == 0.0f);
    float loudest = 0.0f;
    for (int i = 0; i < 4800; ++i) loudest = std::max(loudest, std::fabs(gate.sample(0.3f * static_cast<float>(1.0 + std::sin(2.0 * kPi * 300.0 * i / kRate)))));
    CHECK(loudest > 1.0f);
    for (int i = 0; i < 9600; ++i) gate.sample(0.0f);
    for (int i = 0; i < 4800; ++i) REQUIRE(gate.sample(0.0f) == 0.0f);
}

TEST_CASE("la wastegate à l'air libre : un débit constant ne laisse qu'un jet, qui suit une loi de vitesse très raide") {
    Powertrain p;
    p.engine = boosted(true);
    const auto level = [&](float mach) {
        OpenGate gate(kRate);
        gate.setProfile(p.profile());
        const float flow = mach * 622.0f * 0.25f * static_cast<float>(kPi) * gate.pipeM() * gate.pipeM();
        std::vector<float> x;
        for (int i = 0; i < 48000; ++i) {
            const float v = gate.sample(flow);
            if (i > 12000) x.push_back(v);
        }
        return db(power(x)) + 94.0;
    };
    const double slow = level(0.3f), fast = level(0.6f);
    MESSAGE("à 1 m : " << slow << " dB à 0,3 fois la vitesse du son, " << fast << " dB à 0,6");
    // Un jet : U⁸, donc 24 dB par doublement. À 0,6, un quart de watt : 103 dB à 1 m (1,2e-4·M⁵ de ½·ρ·S·U³), quelque 2 dB de moins sous le filtre.
    CHECK(fast - slow == doctest::Approx(24.0).epsilon(0.15));
    CHECK(fast == doctest::Approx(102.5).epsilon(0.02));
}

TEST_CASE("la wastegate à l'air libre : le gaz sort une fois, par le tube ou par la ligne") {
    const Tracks closed = held(boosted(true), 0.0f), plain = held(boosted(false), 0.5f), open = held(boosted(true), 0.5f);
    MESSAGE("échappement : " << db(power(plain.exhaust)) + 94.0 << " dB sans, " << db(power(open.exhaust)) + 94.0 << " dB avec ; plancher : " << db(power(plain.floor)) + 94.0
            << " dB sans, " << db(power(open.floor)) + 94.0 << " dB avec");
    // Membrane à moitié : la moitié du gaz, donc 6 dB de moins dans la ligne, à ce que les autres sources y laissent près.
    CHECK(db(power(plain.exhaust)) - db(power(open.exhaust)) > 4.0);
    CHECK(db(power(plain.exhaust)) - db(power(open.exhaust)) < 8.0);
    // Le tube, sans silencieux : bien au-dessus de tout ce qui sort du plancher.
    CHECK(db(power(open.floor)) > db(power(plain.floor)) + 10.0);
    // Fermée, elle ne laisse rien passer : le même son, au bit près, qu'une wastegate qui revient dans la ligne.
    const Tracks same = held(boosted(false), 0.0f);
    REQUIRE(closed.floor.size() == same.floor.size());
    bool equal = true;
    for (std::size_t i = 0; i < same.floor.size(); ++i) equal = equal && closed.floor[i] == same.floor[i] && closed.exhaust[i] == same.exhaust[i];
    CHECK(equal);
}

TEST_CASE("la wastegate à l'air libre : elle n'existe que sur un turbo qui en a une") {
    const auto has = [](EngineConfig e) {
        Powertrain p;
        p.engine = e;
        return p.profile().openWastegate;
    };
    EngineConfig e = boosted(true);
    CHECK(has(e));
    e.variableGeometry = true;
    CHECK_FALSE(has(e));
    e = boosted(true);
    e.aspiration = Aspiration::Natural;
    CHECK_FALSE(has(e));
    CHECK_FALSE(has(boosted(false)));
}
