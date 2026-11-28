#include "doctest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "acoustics.hpp"
#include "chassis_sound.hpp"
#include "dsp.hpp"
#include "revforge/chassis_bench.hpp"
#include "revforge/engine_sound.hpp"
#include "revforge/presets.hpp"
#include "revforge/sound_drive.hpp"
#include "test_support.hpp"

using namespace revforge;
using namespace test;

extern std::atomic<long> g_allocations;

namespace {

constexpr double kTwoPi = 6.283185307179586;

/** Les sons du châssis seuls, l'état tenu et le relief qui défile, la physique à 1 ms : chaque roue et l'habitacle (Pa). */
struct Run {
    std::array<Samples, kWheels> wheel;
    Samples cabin;
};

Run hold(ChassisDrive d, double seconds, float reliefMs) {
    ChassisSound sound(static_cast<float>(kRate));
    Run run;
    std::array<float, kWheels> out{};
    float cabin = 0.0f;
    long done = 0;
    for (long ms = 0; ms < static_cast<long>(seconds * 1000.0); ++ms) {
        for (ChassisWheel& w : d.wheels) w.reliefM += static_cast<double>(reliefMs) * 0.001;
        sound.setDrive(d);
        for (const long until = (ms + 1) * kRate / 1000; done < until; ++done) {
            sound.sample(out, cabin);
            for (int k = 0; k < kWheels; ++k) run.wheel[static_cast<std::size_t>(k)].push_back(out[static_cast<std::size_t>(k)]);
            run.cabin.push_back(cabin);
        }
    }
    return run;
}

ChassisDrive rolling(float kmh, Ground ground = Ground::Asphalt, float loadN = 3500.0f) {
    ChassisDrive d;
    d.speedMs = kmh / 3.6f;
    for (ChassisWheel& w : d.wheels) {
        w.loadN = loadN;
        w.rollMs = d.speedMs;
        w.ground = ground;
    }
    return d;
}

/** Valeur efficace, pondérée A ou non, à partir de `from` s. */
double rmsFrom(const Samples& x, double from, bool weighted = false) {
    acoustics::AWeighting a;
    a.init(static_cast<float>(kRate));
    double sum = 0.0;
    std::size_t n = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double y = weighted ? a.process(x[i]) : static_cast<double>(x[i]);
        if (static_cast<double>(i) >= from * kRate) {
            sum += y * y;
            ++n;
        }
    }
    return std::sqrt(sum / static_cast<double>(std::max<std::size_t>(n, 1)));
}

/** Spectre de puissance moyen (fenêtres de Hann de 8192 points), à partir de `from` s. */
std::vector<double> spectrum(const Samples& x, double from) {
    constexpr int kN = 8192;
    dsp::Fft fft;
    fft.init(kN);
    std::vector<double> power(kN / 2, 0.0);
    std::vector<float> re(kN), im(kN);
    int frames = 0;
    for (std::size_t at = static_cast<std::size_t>(from * kRate); at + kN <= x.size(); at += kN / 2) {
        for (int i = 0; i < kN; ++i) {
            const double w = 0.5 - 0.5 * std::cos(kTwoPi * i / kN);
            re[static_cast<std::size_t>(i)] = static_cast<float>(x[at + static_cast<std::size_t>(i)] * w);
            im[static_cast<std::size_t>(i)] = 0.0f;
        }
        fft.transform(re.data(), im.data(), false);
        for (int k = 0; k < kN / 2; ++k) power[static_cast<std::size_t>(k)] += static_cast<double>(re[static_cast<std::size_t>(k)]) * re[static_cast<std::size_t>(k)] + static_cast<double>(im[static_cast<std::size_t>(k)]) * im[static_cast<std::size_t>(k)];
        ++frames;
    }
    return power;
}

double bandPower(const std::vector<double>& power, double fromHz, double toHz) {
    const double bin = static_cast<double>(kRate) / 8192.0;
    double sum = 0.0;
    for (std::size_t k = 0; k < power.size(); ++k) {
        const double hz = static_cast<double>(k) * bin;
        if (hz >= fromHz && hz < toHz) sum += power[k];
    }
    return sum;
}

/** La raie la plus forte entre deux fréquences (Hz), interpolée. */
double peakHz(const std::vector<double>& power, double fromHz, double toHz) {
    const double bin = static_cast<double>(kRate) / 8192.0;
    std::size_t best = 1;
    for (std::size_t k = 1; k + 1 < power.size(); ++k) {
        const double hz = static_cast<double>(k) * bin;
        if (hz >= fromHz && hz < toHz && power[k] > power[best]) best = k;
    }
    const double a = std::log(power[best - 1] + 1e-30), b = std::log(power[best] + 1e-30), c = std::log(power[best + 1] + 1e-30);
    const double shift = 0.5 * (a - c) / (a - 2.0 * b + c);
    return (static_cast<double>(best) + shift) * bin;
}

/** Le banc, son moteur tenu à 1800 tr/min sous faible charge, entendu d'ici : niveau pondéré A (fast) moyen entre deux instants. */
double benchLevel(ChassisBenchKind kind, double kmh, Listener where, double from, double to, bool chassis = true, const Point3* at = nullptr) {
    const Powertrain p = findPreset("city_14")->powertrain();
    ChassisBench bench(kind, p.profile().car, kmh, p.car.massKg);
    EngineSound sound(kRate);
    sound.setProfile(p.profile());
    sound.setVolume(0.7f);
    if (at != nullptr) sound.setListenerPosition(at->x, at->y, at->z);
    else sound.setListener(where);
    std::vector<float> buf(64);
    long done = 0;
    double energy = 0.0;
    int count = 0;
    for (long ms = 0; ms < static_cast<long>(to * 1000.0); ++ms) {
        bench.step();
        sound.setTargetRpm(1800.0f);
        sound.setDrive(0.15f, 0.0f, false, false, 0.1f);
        sound.setRoad(static_cast<float>(bench.speedMs()), 0.0f);
        if (chassis) sound.setChassis(bench.drive());
        const long until = (ms + 1) * kRate / 1000;
        sound.render(buf.data(), static_cast<int>(until - done));
        done = until;
        if (static_cast<double>(ms) >= from * 1000.0) {
            energy += std::pow(10.0, static_cast<double>(sound.levelDbA()) / 10.0);
            ++count;
        }
    }
    return 10.0 * std::log10(energy / std::max(count, 1));
}

}  // namespace

// ── Rien sans `setChassis`, et une roue au repos ne change rien ──

TEST_CASE("sans setChassis, les quatre roues se taisent, exactement") {
    const Powertrain p = findPreset("city_14")->powertrain();
    EngineSound sound(kRate);
    sound.setProfile(p.profile());
    sound.setTargetRpm(2500.0f);
    sound.setRoad(25.0f, 4.0f);
    std::vector<std::vector<float>> tracks(kSources, std::vector<float>(512));
    std::vector<float*> pointers;
    for (auto& t : tracks) pointers.push_back(t.data());
    double road = 0.0;
    for (int block = 0; block < 100; ++block) {
        sound.renderSources(pointers.data(), 512);
        for (int k = 0; k < kWheelSources; ++k) {
            for (float x : tracks[static_cast<std::size_t>(wheelSource(k))]) REQUIRE(x == 0.0f);
        }
        for (float x : tracks[static_cast<std::size_t>(Source::Road)]) road += static_cast<double>(x) * x;
    }
    // La route, elle, roule et crie à une dimension, comme avant.
    CHECK(road > 0.0);
}

TEST_CASE("une voiture au repos sur l'enrobé, roues données, sonne au bit près comme sans elles") {
    const Powertrain p = findPreset("city_14")->powertrain();
    const ChassisDrive resting = restingChassis(p.profile().car);
    Samples a(kRate * 2), b(kRate * 2);
    for (int way = 0; way < 2; ++way) {
        EngineSound sound(kRate);
        sound.setProfile(p.profile());
        sound.setListener(Listener::Cabin);
        Samples& out = way == 0 ? a : b;
        for (int block = 0; block < static_cast<int>(out.size()) / 441; ++block) {
            sound.setTargetRpm(2200.0f);
            sound.setDrive(0.3f, 0.0f, false, false, 0.25f);
            sound.setRoad(15.0f, 0.0f);
            if (way == 1) sound.setChassis(resting);
            sound.render(out.data() + block * 441, 441);
        }
    }
    CHECK(a == b);
}

TEST_CASE("avec les roues, le crissement à une dimension se tait : chaque roue crie pour elle-même") {
    const Powertrain p = findPreset("city_14")->powertrain();
    const auto squealBand = [&](bool chassis) {
        EngineSound sound(kRate);
        sound.setProfile(p.profile());
        std::vector<std::vector<float>> tracks(kSources, std::vector<float>(kRate * 2));
        std::vector<float*> pointers;
        for (auto& t : tracks) pointers.push_back(t.data());
        sound.setTargetRpm(1500.0f);
        sound.setRoad(15.0f, 8.0f);
        if (chassis) sound.setChassis(restingChassis(p.profile().car));
        sound.renderSources(pointers.data(), kRate * 2);
        const std::vector<double> power = spectrum(tracks[static_cast<std::size_t>(Source::Road)], 1.0);
        return bandPower(power, 1500.0, 1800.0) / bandPower(power, 300.0, 600.0);
    };
    const double alone = squealBand(false);
    const double withWheels = squealBand(true);
    MESSAGE("raie de 1650 Hz face à 300-600 Hz : " << 10.0 * std::log10(alone) << " dB seule, " << 10.0 * std::log10(withWheels) << " dB avec les roues");
    CHECK(alone > withWheels * 10.0);
}

// ── Temps réel ──

TEST_CASE("le rendu n'alloue jamais de mémoire, sons du châssis compris") {
    const Powertrain p = findPreset("hot_hatch_turbo")->powertrain();
    ChassisDrive d = restingChassis(p.profile().car);
    d.speedMs = 20.0f;
    d.wheels[0].slipLatMs = 4.0f;
    d.wheels[1].ground = Ground::RumbleStrip;
    d.wheels[2].ground = Ground::Gravel;
    d.wheels[3].ground = Ground::Grass;
    for (ChassisWheel& w : d.wheels) w.rollMs = 20.0f;
    EngineSound sound(kRate);
    sound.setProfile(p.profile());
    sound.setListener(Listener::Cabin);
    sound.setTargetRpm(4000.0f);
    std::vector<float> left(1024), right(1024);
    const long before = g_allocations.load();
    for (int i = 0; i < 60; ++i) {
        for (ChassisWheel& w : d.wheels) w.reliefM += 20.0 * 1024.0 / kRate;
        d.wheels[3].bumpStopN = i % 10 == 5 ? 3000.0f : 0.0f;
        d.wheels[3].travelM = i % 10 == 5 ? 0.08f : 0.0f;
        // La place d'une roue change : sa géométrie se refait sans allouer.
        d.wheels[0].at.y = i % 20 < 10 ? 0.65f : 0.7f;
        sound.setChassis(d);
        if (i % 2 == 0) sound.render(left.data(), 1024);
        else sound.renderStereo(left.data(), right.data(), 1024);
    }
    CHECK(g_allocations.load() == before);
}

TEST_CASE("le résultat ne dépend pas de la taille des blocs, sons du châssis compris") {
    const Powertrain p = findPreset("city_14")->powertrain();
    const auto render = [&](int block) {
        ChassisBench bench(ChassisBenchKind::Kerb, p.profile().car, 70.0);
        EngineSound sound(kRate);
        sound.setProfile(p.profile());
        sound.setTargetRpm(2500.0f);
        Samples out(kRate * 4);
        long done = 0;
        for (long ms = 0; done < static_cast<long>(out.size()); ++ms) {
            bench.step();
            sound.setChassis(bench.drive());
            const long until = std::min<long>((ms + 1) * kRate / 1000, static_cast<long>(out.size()));
            while (done < until) {
                const int n = static_cast<int>(std::min<long>(block, until - done));
                sound.render(out.data() + done, n);
                done += n;
            }
        }
        return out;
    };
    const Samples a = render(7);
    const Samples b = render(1024);
    CHECK(a == b);
}

TEST_CASE("chaque roue a ses propres tirages : une roue qui crie ne change rien aux autres") {
    ChassisDrive quiet = rolling(50.0f, Ground::Gravel);
    ChassisDrive loud = quiet;
    loud.wheels[0].ground = Ground::Asphalt;
    loud.wheels[0].slipLatMs = 4.0f;
    const Run a = hold(quiet, 1.0, 0.0f);
    const Run b = hold(loud, 1.0, 0.0f);
    CHECK(a.wheel[0] != b.wheel[0]);
    for (int k = 1; k < kWheels; ++k) CHECK(a.wheel[static_cast<std::size_t>(k)] == b.wheel[static_cast<std::size_t>(k)]);
}

// ── Le crissement ──

TEST_CASE("le crissement a son seuil : 0,8 m/s de glissement à 30 km/h, 1,75 m/s à 60 km/h") {
    CHECK(ChassisSound::squealThresholdMs(30.0f / 3.6f) == doctest::Approx(0.8f));
    CHECK(ChassisSound::squealThresholdMs(60.0f / 3.6f) == doctest::Approx(1.75f));
    // Le son lui-même : juste sous le seuil, presque rien à sa note ; une demi-seconde au-dessus, le palier.
    for (const float kmh : {30.0f, 60.0f}) {
        const float threshold = ChassisSound::squealThresholdMs(kmh / 3.6f);
        const auto tonal = [&](float slip) {
            ChassisDrive d = rolling(kmh);
            for (ChassisWheel& w : d.wheels) w.slipLatMs = slip;
            const Run run = hold(d, 1.5, 0.0f);
            const std::vector<double> power = spectrum(run.wheel[0], 0.5);
            const double f0 = ChassisSound::squealFundamentalHz(8.0f);
            // La part de la fondamentale, ramenée à la valeur efficace du signal : Pa.
            const double band = bandPower(power, f0 * 0.75, f0 * 1.1);
            const double all = bandPower(power, 20.0, 20000.0);
            return rmsFrom(run.wheel[0], 0.5) * std::sqrt(band / std::max(all, 1e-30));
        };
        const double below = tonal(threshold - 0.05f);
        const double above = tonal(threshold + 0.6f);
        MESSAGE(kmh << " km/h : seuil " << threshold << " m/s, " << below << " Pa juste dessous, " << above << " Pa au-dessus");
        CHECK(below < 0.1);
        CHECK(above > 1.5);
    }
}

TEST_CASE("le crissement établi : 2,4 à 6 Pa à 1 m d'un pneu, une fondamentale tirée de la gomme, ses harmoniques dessous") {
    CHECK(ChassisSound::squealFundamentalHz(9.7f) == doctest::Approx(700.0).epsilon(0.08));
    CHECK(ChassisSound::squealFundamentalHz(4.4f) == doctest::Approx(2200.0).epsilon(0.12));
    ChassisDrive d = rolling(50.0f);
    for (ChassisWheel& w : d.wheels) w.slipLatMs = 3.0f;
    const Run run = hold(d, 2.0, 0.0f);
    const double pa = rmsFrom(run.wheel[0], 1.0);
    MESSAGE("crissement établi : " << pa << " Pa à 1 m");
    CHECK(pa > 2.4);
    CHECK(pa < 6.0);
    // La raie et ses harmoniques : 2f de 5 à 15 dB sous la fondamentale (Sakai ; 8 à 15 sur les enregistrements).
    const std::vector<double> power = spectrum(run.wheel[0], 1.0);
    const double f0 = peakHz(power, 500.0, 1300.0);
    const double h1 = bandPower(power, f0 * 0.95, f0 * 1.05);
    const double h2 = bandPower(power, 2.0 * f0 * 0.95, 2.0 * f0 * 1.05);
    const double second = 10.0 * std::log10(h2 / h1);
    MESSAGE("fondamentale " << f0 << " Hz, 2f à " << second << " dB");
    CHECK(second < -5.0);
    CHECK(second > -15.0);
}

// ── Le relief ──

TEST_CASE("la cadence d'un vibreur suit la vitesse : un choc par pas du relief") {
    for (const float kmh : {60.0f, 120.0f}) {
        for (const Ground g : {Ground::Kerb, Ground::RumbleStrip}) {
            const ChassisDrive d = rolling(kmh, g);
            const Run run = hold(d, 2.0, kmh / 3.6f);
            const double expected = kmh / 3.6 / static_cast<double>(reliefOf(g).pitchM);
            // Dans l'habitacle, la caisse : la fondamentale domine.
            const double heard = peakHz(spectrum(run.cabin, 0.5), 30.0, 150.0);
            MESSAGE(kmh << " km/h, sol " << static_cast<int>(g) << " : " << heard << " Hz pour " << expected);
            CHECK(heard == doctest::Approx(expected).epsilon(0.03));
        }
    }
}

TEST_CASE("le vibreur face aux mesures : 83 à 89 dB(A) à 7,6 m dehors, 73 à 85 dB(A) dans l'habitacle") {
    // Dehors (NCHRP 1107, bandes sinusoïdales à 60 mph) : un côté de la voiture, deux roues, de 1,0 à 2,2 Pa(A) à 1 m chacune.
    const Run run = hold(rolling(97.0f, Ground::Kerb), 2.0, 97.0f / 3.6f);
    const double paA = rmsFrom(run.wheel[0], 1.0, true);
    MESSAGE("vibreur à 97 km/h : " << paA << " Pa(A) à 1 m d'une roue");
    CHECK(paA > 1.0);
    CHECK(paA < 2.2);
    // Dans l'habitacle (Asano 2003, NCHRP 1107), roues gauches sur le relief, moteur au ralenti chargé derrière.
    for (const ChassisBenchKind kind : {ChassisBenchKind::Kerb, ChassisBenchKind::RumbleStrip}) {
        const double before = benchLevel(kind, 97.0, Listener::Cabin, 1.0, 1.9);
        const double on = benchLevel(kind, 97.0, Listener::Cabin, 2.6, 3.6);
        MESSAGE(std::string(chassisBenchName(kind)) << " à 97 km/h, habitacle : " << before << " dB(A) avant, " << on << " dessus");
        CHECK(before < 66.0);
        CHECK(on > 73.0);
        CHECK(on < 86.0);
    }
}

// ── Le gravier et l'herbe ──

TEST_CASE("le gravier face aux mesures : +4 dB(A) à 7,5 m à 50 km/h, et dans l'habitacle à 60 km/h") {
    // Leipus 2010 : +4 dB(A) à 7,5 m sur gravier, à 50 km/h. On écoute à 7,5 m du côté gauche, au milieu de la voiture.
    const Point3 side{0.0f, 7.5f, 1.2f};
    const double asphalt = benchLevel(ChassisBenchKind::GravelRoad, 50.0, Listener::Outside, 3.0, 6.0, false, &side);
    const double gravel = benchLevel(ChassisBenchKind::GravelRoad, 50.0, Listener::Outside, 3.0, 6.0, true, &side);
    MESSAGE("50 km/h à 7,5 m : " << asphalt << " dB(A) sur l'enrobé, " << gravel << " sur le gravier");
    CHECK(gravel - asphalt > 2.5);
    CHECK(gravel - asphalt < 5.5);
    // Kebig 2013 : de 63 à 66 dB(A) dans la seule bande de 1 kHz à 60 km/h ; le total, de 62 à 70 dB(A).
    const double inside = benchLevel(ChassisBenchKind::GravelRoad, 60.0, Listener::Cabin, 3.0, 6.0);
    MESSAGE("60 km/h, habitacle : " << inside << " dB(A)");
    CHECK(inside > 62.0);
    CHECK(inside < 70.0);
}

TEST_CASE("peu de projections sous 30 km/h, une vingtaine par seconde et par roue au-delà de 50 km/h") {
    ChassisSound slow(static_cast<float>(kRate)), fast(static_cast<float>(kRate));
    std::array<float, kWheels> out{};
    float cabin = 0.0f;
    slow.setDrive(rolling(15.0f, Ground::Gravel));
    fast.setDrive(rolling(60.0f, Ground::Gravel));
    for (int i = 0; i < kRate * 4; ++i) {
        slow.sample(out, cabin);
        fast.sample(out, cabin);
    }
    MESSAGE("cailloux en 4 s, quatre roues : " << slow.stones() << " à 15 km/h, " << fast.stones() << " à 60 km/h");
    CHECK(slow.stones() < 10u);
    CHECK(fast.stones() > 4u * 4u * 10u);
    CHECK(fast.stones() < 4u * 4u * 30u);
}

TEST_CASE("aucun bruit du châssis ne devient un souffle blanc : 8 à 16 kHz bien sous 500 à 2000 Hz") {
    struct Case {
        const char* name;
        ChassisDrive drive;
        float reliefMs;
        double ceilingDb;
    };
    ChassisDrive squeal = rolling(50.0f);
    for (ChassisWheel& w : squeal.wheels) w.slipLatMs = 3.0f;
    // Les prises (docs/modele.md) : de −17 à −31 dB pour le gravier près du pneu, de −21 à −44 pour le crissement, de −24 à −35
    // pour les bandes rugueuses. L'herbe n'en a pas : la même borne que le crissement.
    const std::array<Case, 5> cases{{
        {"crissement", squeal, 0.0f, -20.0},
        {"gravier à 50 km/h", rolling(50.0f, Ground::Gravel), 0.0f, -16.0},
        {"bac à graviers à 50 km/h", rolling(50.0f, Ground::GravelTrap), 0.0f, -16.0},
        {"herbe à 60 km/h", rolling(60.0f, Ground::Grass), 0.0f, -20.0},
        {"bandes rugueuses à 100 km/h", rolling(100.0f, Ground::RumbleStrip), 100.0f / 3.6f, -20.0},
    }};
    for (const Case& c : cases) {
        const Run run = hold(c.drive, 2.0, c.reliefMs);
        const std::vector<double> power = spectrum(run.wheel[0], 0.5);
        const double air = 10.0 * std::log10(bandPower(power, 8000.0, 16000.0) / bandPower(power, 500.0, 2000.0));
        MESSAGE(std::string(c.name) << " : 8-16 kHz à " << air << " dB sous 500-2000 Hz");
        CHECK(air < c.ceilingDb);
    }
}

TEST_CASE("l'herbe étouffe le roulement, le gravier non") {
    ChassisSound sound(static_cast<float>(kRate));
    std::array<float, kWheels> out{};
    float cabin = 0.0f;
    ChassisDrive d = rolling(60.0f, Ground::Grass);
    d.wheels[0].ground = Ground::Asphalt;
    d.wheels[1].ground = Ground::Gravel;
    sound.setDrive(d);
    for (int i = 0; i < 64; ++i) sound.sample(out, cabin);
    CHECK(sound.rollingShare() == doctest::Approx(0.75f));
}

// ── Le talonnement ──

TEST_CASE("le talonnement s'entend dans l'habitacle, d'autant plus fort que la butée pousse") {
    const auto thump = [](float forceN) {
        ChassisSound sound(static_cast<float>(kRate));
        std::array<float, kWheels> out{};
        float cabin = 0.0f;
        double peak = 0.0;
        ChassisDrive d = rolling(50.0f);
        for (int ms = 0; ms < 400; ++ms) {
            // Une butée qui monte et retombe en 30 ms, comme celle du banc.
            const double t = (ms - 100) / 30.0;
            d.wheels[0].bumpStopN = t > 0.0 && t < 1.0 ? static_cast<float>(forceN * std::sin(3.141592653589793 * t)) : 0.0f;
            sound.setDrive(d);
            for (int i = 0; i < 44; ++i) {
                sound.sample(out, cabin);
                peak = std::max(peak, std::fabs(static_cast<double>(cabin)));
            }
        }
        return peak;
    };
    const double none = thump(0.0f);
    const double soft = thump(1000.0f);
    const double hard = thump(4000.0f);
    MESSAGE("crête à la tête : " << soft << " Pa pour 1 kN, " << hard << " Pa pour 4 kN");
    CHECK(none == 0.0);
    CHECK(soft > 0.5);
    CHECK(hard == doctest::Approx(4.0 * soft).epsilon(0.05));
}

// ── Le mode découplé ──

TEST_CASE("les roues passent par SoundDrive : apply vaut setChassis, et un état mêlé suit le relief en ligne droite") {
    const Powertrain p = findPreset("city_14")->powertrain();
    std::uint64_t hashes[2] = {0, 0};
    for (int way = 0; way < 2; ++way) {
        ChassisBench bench(ChassisBenchKind::RumbleStrip, p.profile().car, 0.0);
        EngineSound sound(kRate);
        sound.setProfile(p.profile());
        std::vector<float> out(441);
        std::uint64_t hash = 0xcbf29ce484222325ull;
        for (int i = 0; i < 400; ++i) {
            for (int k = 0; k < 10; ++k) bench.step();
            if (way == 0) {
                SoundDrive d;
                d.rpm = 3000.0f;
                d.hasChassis = true;
                d.chassis = bench.drive();
                sound.apply(d, nullptr);
            } else {
                sound.setChassis(bench.drive());
                sound.setTargetRpm(3000.0f);
            }
            sound.render(out.data(), 441);
            for (float x : out) {
                std::uint32_t bits = 0;
                std::memcpy(&bits, &x, sizeof bits);
                hash = (hash ^ bits) * 0x100000001b3ull;
            }
        }
        hashes[way] = hash;
    }
    CHECK(hashes[0] == hashes[1]);
    SoundDrive from, to;
    from.hasChassis = to.hasChassis = true;
    from.chassis.wheels[0].reliefM = 10.0;
    to.chassis.wheels[0].reliefM = 11.0;
    to.chassis.wheels[0].ground = Ground::Kerb;
    const SoundDrive half = blendSoundDrive(from, to, 0.25f);
    CHECK(half.chassis.wheels[0].reliefM == doctest::Approx(10.25));
    CHECK(half.chassis.wheels[0].ground == Ground::Kerb);
}
