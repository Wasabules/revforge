// Le gaz d'échappement, du cylindre à l'entrée de la ligne, et l'onde forte dans un tube nu, seuls, face à des lois connues. Voir « La bouffée » dans
// docs/modele.md.
#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "exhaust_gas.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"
#include "wave_front.hpp"

using namespace revforge;

namespace {

constexpr double kPi = 3.141592653589793;
// Le calage d'origine du son (engine_sound.cpp), à 1 mm de levée.
constexpr float kEvo = 132.0f / 720.0f;
constexpr float kEvc = 370.0f / 720.0f;

EngineProfile profileOf(const char* preset) { return findPreset(preset)->powertrain().profile(); }

/**
 * Un moteur au banc, le gaz seul : chaque chambre s'ouvre sur cette pression, à régime tenu. `keep` voit chaque échantillon des derniers cycles.
 */
template <typename Keep>
void hold(const EngineProfile& p, float rate, float rpm, float openBar, float warmth, int cycles, int kept, Keep keep) {
    ExhaustGas gas(rate);
    gas.setProfile(p);
    if (!p.rotary && !p.twoStroke) gas.setTiming(kEvo, kEvc);
    gas.clear();
    const double step = static_cast<double>(rpm) / 120.0 / static_cast<double>(rate);
    std::vector<char> was(static_cast<std::size_t>(p.firingCount), 0);
    const long total = std::lround(cycles / step), from = std::lround((cycles - kept) / step);
    for (long i = 0; i < total; ++i) {
        const double phase = std::fmod(static_cast<double>(i) * step, 1.0);
        for (int c = 0; c < p.firingCount; ++c) {
            double theta = phase - static_cast<double>(p.firing[static_cast<std::size_t>(c)]);
            if (theta < 0.0) theta += 1.0;
            const bool now = theta >= static_cast<double>(gas.opens()) && theta < static_cast<double>(gas.closes());
            if (now && was[static_cast<std::size_t>(c)] == 0) gas.open(c, openBar, warmth);
            was[static_cast<std::size_t>(c)] = now ? 1 : 0;
            gas.step(c, p.twoBanks ? p.bank[static_cast<std::size_t>(c)] : 0, now, static_cast<float>(theta), static_cast<float>(step));
        }
        gas.join();
        if (i >= from) keep(gas, phase);
    }
}

/** Ce qui entre dans la première ligne, à la fin d'un régime tenu. */
std::vector<double> flowOf(const EngineProfile& p, float rate, float rpm, float openBar, float warmth = 1.0f, int kept = 8) {
    std::vector<double> out;
    hold(p, rate, rpm, openBar, warmth, 24, kept, [&](const ExhaustGas& gas, double) { out.push_back(static_cast<double>(gas.flow(0))); });
    return out;
}

double meanOf(const std::vector<double>& x) {
    double sum = 0.0;
    for (const double v : x) sum += v;
    return sum / static_cast<double>(x.size());
}

double highest(const std::vector<double>& x) { return *std::max_element(x.begin(), x.end()); }

/** À une part près de la valeur attendue (`doctest::Approx` y ajoute un : trop large pour de petits nombres). */
bool near(double value, double expected, double share) { return std::abs(value / expected - 1.0) < share; }

/** L'amplitude du rang `n` d'une onde périodique, donnée sur une période. */
double harmonic(const std::vector<double>& x, int n) {
    double c = 0.0, s = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double a = 2.0 * kPi * n * static_cast<double>(i) / static_cast<double>(x.size());
        c += x[i] * std::cos(a);
        s += x[i] * std::sin(a);
    }
    return 2.0 * std::hypot(c, s) / static_cast<double>(x.size());
}

/** Une sinusoïde qui a parcouru `sigma` fois la distance où naît son choc : sa dernière période, une fois l'onde établie. */
std::vector<double> travelled(double sigma, int period = 480, int periods = 12) {
    constexpr double kCrest = 0.3;
    const double ahead = sigma * period / (2.0 * kPi * kCrest);
    WaveFront front(1.0f, static_cast<float>(ahead * kCrest + 2.0), static_cast<float>(ahead * kCrest + 2.0));
    std::vector<double> out;
    for (int i = 0; i < period * periods; ++i) {
        const double p = kCrest * std::sin(2.0 * kPi * i / period);
        out.push_back(static_cast<double>(front.step(static_cast<float>(p), static_cast<float>(ahead))) / kCrest);
    }
    return {out.end() - period, out.end()};
}

/** Un ralenti établi, par demi-octaves depuis 2 kHz (dB face au total) : une période entière, donc des raies exactes. */
std::vector<double> idleBands(float openBar) {
    constexpr double kRate = 48000.0, kRpm = 800.0;
    const std::vector<double> x = flowOf(profileOf("four_cyl_sport"), static_cast<float>(kRate), static_cast<float>(kRpm), openBar, 0.8f, 1);
    const double lineHz = kRpm / 120.0;
    double whole = 0.0;
    std::vector<double> bands(4, 0.0);
    for (int n = 1; n * lineHz < 8000.0; ++n) {
        const double e = harmonic(x, n) * harmonic(x, n), octaves = std::log2(n * lineHz / 2000.0);
        whole += e;
        if (octaves >= 0.0) bands[static_cast<std::size_t>(2.0 * octaves)] += e;
    }
    for (double& e : bands) e = 10.0 * std::log10(e / whole);
    return bands;
}

}  // namespace

TEST_CASE("onde forte : une sinusoide se raidit comme Fubini le calcule, puis s'use en dents de scie") {
    // Avant le choc (Fubini, 1935) : l'amplitude du rang n vaut 2·Jn(nσ)/(nσ).
    const std::vector<double> before = travelled(0.5);
    CHECK(near(harmonic(before, 1), 0.96907, 0.001));
    CHECK(near(harmonic(before, 2), 0.22981, 0.005));
    CHECK(near(harmonic(before, 3), 0.08129, 0.01));
    // Bien après (Fay, 1931, sans viscosité) : une dent de scie, aux rangs en 2/(n·(1 + σ)). Sa crête vaut sin φ, avec φ = σ·sin φ (Blackstock, 1966) :
    // 0,519 à σ = 5, et un demi pour cent de moins en moyenne sur un échantillon.
    const std::vector<double> after = travelled(5.0);
    for (int n = 1; n <= 4; ++n) CHECK(near(harmonic(after, n), 2.0 / (n * 6.0), 0.01));
    CHECK(near(highest(after), 0.519, 0.01));
}

TEST_CASE("onde forte : un choc avale sa crete, et la bouffee garde son gaz") {
    // Un triangle, front devant : sa crête tombe en 1/√(1 + a·P/T), sa durée croît d'autant.
    constexpr int kLong = 400;
    constexpr float kAhead = 200.0f;
    WaveFront front(1.0f, kAhead + 2.0f, 4.0f);
    double in = 0.0, out = 0.0, crest = 0.0;
    int lasts = 0;
    for (int i = 0; i < 3000; ++i) {
        const float p = i >= 100 && i < 100 + kLong ? 1.0f - static_cast<float>(i - 100) / kLong : 0.0f;
        const double q = static_cast<double>(front.step(p, kAhead));
        in += static_cast<double>(p);
        out += q;
        crest = std::max(crest, q);
        lasts += q > 1e-4 ? 1 : 0;
    }
    const double worn = std::sqrt(1.0 + static_cast<double>(kAhead) / kLong);
    CHECK(near(crest, 1.0 / worn, 0.005));
    CHECK(near(lasts, kLong * worn, 0.01));
    CHECK(near(out, in, 1e-4));
}

TEST_CASE("bouffee : une soupape qui s'ouvre sur du vide aspire le gaz de la ligne, puis le rend") {
    const EngineProfile p = profileOf("four_cyl_sport");
    for (const float opened : {0.5f, 4.0f}) {
        // Ce que voit le premier cylindre, de son ouverture à sa fermeture.
        std::vector<double> chamber;
        double first = 0.0;
        hold(p, 48000.0f, 1500.0f, opened, 1.0f, 12, 1, [&](const ExhaustGas& gas, double phase) {
            if (phase >= static_cast<double>(gas.opens()) && phase < static_cast<double>(gas.closes())) chamber.push_back(static_cast<double>(gas.cylinderBar(0)));
        });
        REQUIRE(chamber.size() > 100);
        first = chamber[chamber.size() / 4];
        MESSAGE("ouverte sur " << opened << " bar : " << first << " bar au quart de sa levée, " << chamber[chamber.size() / 2] << " à mi-course");
        // Au quart de la levée, il a déjà rejoint la ligne, par le haut ou par le bas.
        CHECK(first > (opened < 1.0f ? 0.85 : 1.0));
        CHECK(first < (opened < 1.0f ? 1.15 : 2.2));
        CHECK(near(chamber[chamber.size() / 2], static_cast<double>(ExhaustGas::kLineBar), 0.1));
    }
    // Et la ligne en reçoit d'abord un creux : une bouffée à l'envers.
    const std::vector<double> pumped = flowOf(p, 48000.0f, 1500.0f, 0.5f), blown = flowOf(p, 48000.0f, 1500.0f, 4.0f);
    MESSAGE("creux et crête : " << -highest([&] { std::vector<double> x = pumped; for (double& v : x) v = -v; return x; }()) << " et " << highest(pumped) << " m³/s sous vide, crête " << highest(blown) << " à 4 bar");
    CHECK(*std::min_element(pumped.begin(), pumped.end()) < -0.5 * highest(pumped));
    CHECK(highest(blown) > 3.0 * highest(pumped));
}

TEST_CASE("bouffee : autant de gaz par cycle a tout regime, et il suit la cylindree") {
    const EngineProfile p = profileOf("four_cyl_sport");
    const auto perCycle = [&](const EngineProfile& engine, float rpm) { return meanOf(flowOf(engine, 48000.0f, rpm, 5.3f)) * 120.0 / static_cast<double>(rpm); };
    const double slow = perCycle(p, 1500.0f), middle = perCycle(p, 3000.0f), fast = perCycle(p, 6000.0f);
    EngineProfile small = p;
    small.boreM *= 0.8f;
    small.strokeM *= 0.8f;
    const double half = perCycle(small, 3000.0f);
    MESSAGE("par cycle : " << slow * 1000.0 << ", " << middle * 1000.0 << " et " << fast * 1000.0 << " L ; à 0,8 fois les cotes, " << half / middle);
    CHECK(near(middle, slow, 0.03));
    CHECK(near(fast, slow, 0.03));
    CHECK(near(half / middle, 0.512, 0.06));
}

TEST_CASE("bouffee : la meme a toute frequence d'echantillonnage, sans rien qui oscille") {
    for (const char* preset : {"four_cyl_sport", "hot_hatch_turbo", "twin_rotor_13", "two_stroke_triple"}) {
        const EngineProfile p = profileOf(preset);
        const std::vector<double> coarse = flowOf(p, 48000.0f, 3000.0f, 4.0f, 1.0f, 1), fine = flowOf(p, 192000.0f, 3000.0f, 4.0f, 1.0f, 1);
        // Par octaves de 125 Hz à 4 kHz, des raies de 25 Hz : rien ne bat plus bas.
        std::string gaps;
        for (int octave = 1; octave < 7; ++octave) {
            double at48 = 0.0, at192 = 0.0;
            for (int n = 1; n * 25.0 < 6000.0; ++n) {
                if (std::lround(std::log2(n * 25.0 / 63.0)) != octave) continue;
                at48 += harmonic(coarse, n) * harmonic(coarse, n);
                at192 += harmonic(fine, n) * harmonic(fine, n);
            }
            const double gap = 10.0 * std::log10(at48 / at192);
            gaps += " " + std::to_string(gap).substr(0, 5);
            CHECK(std::abs(gap) < (octave < 5 ? 0.5 : (octave < 6 ? 1.0 : 1.5)));
        }
        MESSAGE(std::string(preset) << ", 48 kHz face à 192, de 125 Hz à 4 kHz :" << gaps << " dB");
        // Une pression démesurée, soupape grande ouverte : la chambre se vide sans jamais remonter, tant que le piston ne la recomprime pas.
        double worst = 0.0, before = 1e9;
        int seen = 0;
        hold(p, 48000.0f, 1000.0f, 20.0f, 1.0f, 6, 1, [&](const ExhaustGas& gas, double phase) {
            const double into = phase - static_cast<double>(gas.opens());
            if (into < 0.0 || into > 30.0 / 720.0) return;
            const double now = static_cast<double>(gas.cylinderBar(0));
            if (seen++ > 1) worst = std::isfinite(now) ? std::max(worst, now - before) : 1e9;
            before = now;
        });
        CHECK(seen > 100);
        CHECK(worst < 0.01);
    }
}

TEST_CASE("bouffee : le debit se retourne sans a-coup, au ralenti") {
    // Une chambre qui s'ouvre presque à l'équilibre : son débit s'inverse plusieurs fois. Sans la masse du gaz dans l'orifice, il se retourne d'un
    // échantillon à l'autre, et tout ce qui dépasse 3 kHz monte de 10 à 17 dB.
    const std::vector<double> bands = idleBands(1.1f);
    MESSAGE("de 2 à 8 kHz, par demi-octaves : " << bands[0] << ", " << bands[1] << ", " << bands[2] << " et " << bands[3] << " dB");
    CHECK(bands[2] < -88.0);
    CHECK(bands[3] < -94.0);
}

TEST_CASE("bouffee : au ralenti, aucune table ne siffle") {
    // Reliée par des droites, une table trop grossière ajoute des raies vers 4 kHz, toujours les mêmes : une bosse, là où le spectre ne fait que descendre.
    for (const float opened : {0.6f, 1.4f}) {
        const std::vector<double> bands = idleBands(opened);
        for (std::size_t i = 1; i < bands.size(); ++i) CHECK(bands[i] < bands[i - 1] - 3.0);
    }
}

TEST_CASE("bouffee : deux entrees de turbine gardent les bouffees entieres") {
    EngineProfile p = profileOf("hot_hatch_turbo");
    REQUIRE(p.turbo);
    const auto wheel = [&](int entries) {
        p.turbineEntries = entries;
        std::vector<double> bar;
        hold(p, 48000.0f, 2000.0f, 5.0f, 1.0f, 40, 8, [&](const ExhaustGas& gas, double) { bar.push_back(static_cast<double>(gas.turbineBar(0))); });
        return std::pair{meanOf(bar), highest(bar)};
    };
    const auto [oneMean, oneCrest] = wheel(1);
    const auto [twoMean, twoCrest] = wheel(2);
    MESSAGE("devant la roue : " << oneMean << " bar en moyenne, " << oneCrest << " en crête ; à deux entrées " << twoMean << " et " << twoCrest);
    CHECK(twoCrest - 1.0 > 1.2 * (oneCrest - 1.0));
    // Le même gaz par la même section : la moyenne bouge peu.
    CHECK(near(twoMean, oneMean, 0.03));
}
