#include "doctest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "acoustics.hpp"
#include "chassis_sound.hpp"
#include "dsp.hpp"
#include "revforge/engine_sound.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/vehicle.hpp"
#include "test_support.hpp"
#include "tyre_sound.hpp"

using namespace revforge;
using namespace test;

extern std::atomic<long> g_allocations;

// Le bruit des pneus (docs/modele.md, « Le bruit des pneus ») : le roulement, le frottement et le cri d'une roue seule, puis ce que la
// vraie brique véhicule en fait en conduite normale et à la limite. Chaque essai du cri a sa contre-épreuve : la situation voisine où il
// doit se faire entendre.

namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr double kG = 9.81;

ChassisWheel rollingWheel(float kmh, float loadN = 3500.0f, Ground ground = Ground::Asphalt) {
    ChassisWheel w;
    w.loadN = loadN;
    w.rollMs = kmh / 3.6f;
    w.ground = ground;
    w.saturation = 0.0f;
    return w;
}

/** Une roue en dérive de `degrees` (pneu de tourisme : le sommet à 10° sous 4 kN). */
ChassisWheel corneringWheel(float kmh, float degrees, float loadN = 4000.0f, Ground ground = Ground::Asphalt) {
    ChassisWheel w = rollingWheel(kmh, loadN, ground);
    const float angle = degrees * static_cast<float>(kTwoPi) / 360.0f;
    w.slipLatMs = w.rollMs * std::tan(angle);
    w.saturation = std::tan(angle) / 0.176f;
    return w;
}

ChassisWheel lockedWheel(float kmh, float loadN = 4000.0f, Ground ground = Ground::Asphalt) {
    ChassisWheel w = rollingWheel(kmh, loadN, ground);
    w.slipLongMs = -w.rollMs;
    w.rollMs = 0.0f;
    w.saturation = 10.0f;
    return w;
}

ChassisWheel spinningWheel(float carKmh, float spinMs, float loadN = 4000.0f) {
    ChassisWheel w = rollingWheel(carKmh, loadN);
    w.slipLongMs = spinMs;
    w.rollMs += spinMs;
    w.saturation = 10.0f;
    return w;
}

/** Un pneu seul, son état tenu ou changé au fil du temps : la pression à 1 m (Pa). */
struct Tyre {
    TyreSound sound;
    Samples out;
    int left = 0;

    explicit Tyre(std::uint32_t salt = 0x9E3779B9u, float note = 1.0f, int rate = kRate) { sound.init(static_cast<float>(rate), salt, note); }
    void run(const ChassisWheel& w, double seconds, int rate = kRate) {
        const int n = static_cast<int>(seconds * rate);
        for (int i = 0; i < n; ++i) {
            if (left == 0) {
                sound.control(w, true);
                left = TyreSound::kControlSamples;
            }
            --left;
            out.push_back(sound.sample());
        }
    }
    double pa(double from) const {
        double sum = 0.0;
        std::size_t n = 0;
        for (std::size_t i = static_cast<std::size_t>(from * kRate); i < out.size(); ++i, ++n) sum += static_cast<double>(out[i]) * out[i];
        return std::sqrt(sum / static_cast<double>(std::max<std::size_t>(n, 1)));
    }
};

std::vector<double> spectrumOf(const Samples& x, std::size_t from, std::size_t to) {
    constexpr int kN = 4096;
    dsp::Fft fft;
    fft.init(kN);
    std::vector<double> power(kN / 2, 0.0);
    std::vector<float> re(kN), im(kN);
    for (std::size_t at = from; at + kN <= std::min(to, x.size()); at += kN / 4) {
        for (int i = 0; i < kN; ++i) {
            re[static_cast<std::size_t>(i)] = x[at + static_cast<std::size_t>(i)] * static_cast<float>(0.5 - 0.5 * std::cos(kTwoPi * i / kN));
            im[static_cast<std::size_t>(i)] = 0.0f;
        }
        fft.transform(re.data(), im.data(), false);
        for (int k = 0; k < kN / 2; ++k) power[static_cast<std::size_t>(k)] += static_cast<double>(re[static_cast<std::size_t>(k)]) * re[static_cast<std::size_t>(k)] + static_cast<double>(im[static_cast<std::size_t>(k)]) * im[static_cast<std::size_t>(k)];
    }
    return power;
}

double band(const std::vector<double>& power, double lowHz, double highHz) {
    const double bin = static_cast<double>(kRate) / (2.0 * static_cast<double>(power.size()));
    double sum = 0.0;
    for (std::size_t k = 0; k < power.size(); ++k) {
        const double hz = static_cast<double>(k) * bin;
        if (hz >= lowHz && hz < highHz) sum += power[k];
    }
    return sum + 1e-30;
}

double db(double ratio) { return 10.0 * std::log10(ratio); }

/**
 * Ce qu'on mesure d'un bruit de pneu : niveau, note, 2f face à f, la raie et ses harmoniques face au reste, la pente vers les aigus, et la
 * finesse de la raie (ce qu'en gardent ±1,5 %, en dB).
 */
struct Timbre {
    double pa = 0.0, noteHz = 0.0, second = 0.0, lines = 0.0, bright = 0.0, sharp = 0.0;
};

Timbre timbreOf(const Samples& x, double from, double to) {
    const std::size_t a = static_cast<std::size_t>(from * kRate), b = static_cast<std::size_t>(to * kRate);
    const std::vector<double> p = spectrumOf(x, a, b);
    const double bin = static_cast<double>(kRate) / (2.0 * static_cast<double>(p.size()));
    std::size_t best = 0;
    double top = 0.0;
    for (std::size_t k = 0; k < p.size(); ++k) {
        const double hz = static_cast<double>(k) * bin;
        if (hz > 450.0 && hz < 1600.0 && p[k] > top) {
            top = p[k];
            best = k;
        }
    }
    Timbre t;
    double sum = 0.0;
    for (std::size_t i = a; i < std::min(b, x.size()); ++i) sum += static_cast<double>(x[i]) * x[i];
    t.pa = std::sqrt(sum / static_cast<double>(std::max<std::size_t>(std::min(b, x.size()) - a, 1)));
    t.noteHz = static_cast<double>(best) * bin;
    const double h1 = band(p, 0.92 * t.noteHz, 1.08 * t.noteHz), h2 = band(p, 1.84 * t.noteHz, 2.16 * t.noteHz), h3 = band(p, 2.76 * t.noteHz, 3.24 * t.noteHz);
    t.sharp = db(band(p, 0.985 * t.noteHz, 1.015 * t.noteHz) / h1);
    t.second = db(h2 / h1);
    t.lines = db((h1 + h2 + h3) / std::max(band(p, 400.0, 6000.0) - h1 - h2 - h3, 1e-30));
    t.bright = db(band(p, 2000.0, 8000.0) / band(p, 300.0, 2000.0));
    return t;
}

Powertrain bodyCar(Body body) {
    const char* id = "city_14";
    switch (body) {
        case Body::Compact: id = "four_cyl_sport"; break;
        case Body::Coupe: id = "inline_six"; break;
        case Body::Supercar: id = "flat_six"; break;
        case Body::Van: id = "diesel_four"; break;
        case Body::Retro: id = "retro_coupe"; break;
        case Body::Sedan: id = "sedan_16v"; break;
        case Body::City: break;
    }
    return findPreset(id)->powertrain();
}

constexpr std::array<Body, 7> kBodies{Body::City, Body::Compact, Body::Coupe, Body::Supercar, Body::Van, Body::Retro, Body::Sedan};
const char* const kBodyNames[] = {"citadine", "compacte", "coupé", "supercar", "fourgon", "années 80", "berline"};

/** Une voiture sur la vraie brique véhicule, et ce que ses pneus font entendre : aucun moteur, les quatre roues seules. */
struct Course {
    std::unique_ptr<Vehicle> car;
    FlatGround ground;
    ChassisSound sound{static_cast<float>(kRate)};
    std::array<float, kWheels> out{};
    long done = 0, ms = 0;
    // Le plus fort cri depuis la dernière remise à zéro, et la roue qui le fait.
    float cry = 0.0f;
    int wheel = -1;

    explicit Course(const Powertrain& p, Ground surface = Ground::Asphalt) : car(std::make_unique<Vehicle>(withMemo(p))), ground(0.0, surface) {
        VehicleAids aids;
        aids.stability = false;
        car->setAids(aids);
    }
    void roll(double ms, double yawRate) {
        RigidState s;
        s.position = {0.0, 0.0, car->rideHeightM()};
        s.velocity = {ms, 0.0, 0.0};
        s.angularVelocity = {0.0, 0.0, yawRate};
        car->place(s);
    }
    void step(const VehicleControls& c) {
        car->stepAlone(0.001, c, ground);
        sound.setDrive(car->soundDrive().chassis);
        ++ms;
        float cabin = 0.0f;
        for (const long until = ms * kRate / 1000; done < until; ++done) sound.sample(out, cabin);
        for (int k = 0; k < kWheels; ++k) {
            if (sound.squealShare(k) > cry) {
                cry = sound.squealShare(k);
                wheel = k;
            }
        }
    }
    double lateralG() const {
        const Vec3 f = rotate(car->state().orientation, {1.0, 0.0, 0.0});
        return std::fabs(dot(car->acceleration(), normalized(Vec3{-f.y, f.x, 0.0}))) / kG;
    }
};

}  // namespace

// ── Les lois ──

TEST_CASE("la note vient de l'épaisseur de gomme : 700 Hz pour 9,7 mm, 2200 Hz pour 4,4 mm (Senda)") {
    CHECK(TyreSound::fundamentalHz(9.7f) == doctest::Approx(700.0).epsilon(0.08));
    CHECK(TyreSound::fundamentalHz(4.4f) == doctest::Approx(2200.0).epsilon(0.12));
    // En long, le pain est plus long que large : un peu plus raide.
    CHECK(TyreSound::fundamentalHz(8.0f, 60.0f) > TyreSound::fundamentalHz(8.0f, 25.0f));
}

TEST_CASE("la loi du seuil retrouve les mesures publiées, des sols de banc à leurs vitesses") {
    // Le seuil d'une roue en dérive : la plus petite vitesse de glissement où la vibration croît.
    const auto threshold = [](const TyreGround& g, float kmh, float share, float contactM) {
        for (float v = 0.05f; v < 6.0f; v += 0.005f) {
            if (TyreSound::growthPerS(g, v, kmh / 3.6f, share, contactM) > 0.0f) return v;
        }
        return 99.0f;
    };
    // Senda 1984, tableau 3 : un tambour garni, 2940 N, 0,17 MPa (aire de 0,10 m, la moitié glisse : F_y/F_z est aux neuf dixièmes de
    // son sommet) : 1,1 m/s à 30 km/h, 1,35 à 40, 1,6 à 50, 1,75 à 60. La pente et la vitesse de son frottement, ajustées une fois.
    TyreGround senda;
    senda.squealGain = 270.0f;
    senda.squealFromMs = 0.43f;
    senda.squealWidthMs = 50.0f;
    for (const auto& [kmh, published] : {std::pair{30.0f, 1.1f}, {40.0f, 1.35f}, {50.0f, 1.6f}, {60.0f, 1.75f}}) {
        const float v = threshold(senda, kmh, 0.5f, 0.10f);
        MESSAGE("Senda, " << kmh << " km/h : seuil " << v << " m/s pour " << published);
        CHECK(v == doctest::Approx(published).epsilon(0.08));
    }
    // Sakai 1994, fig. 9 et 11 : une toile abrasive, 5 kN, 0,2 MPa (aire de 0,15 m ; la part qui glisse, calculée de F_y/F_z face à un
    // sommet de 1,2) : 0,78 m/s à 30 km/h (5,4°), 0,91 à 40 (4,7°), 0,99 à 50 (4,1°), 1,05 à 60 (3,6°).
    TyreGround sakai;
    sakai.squealGain = 760.0f;
    sakai.squealFromMs = 0.62f;
    sakai.squealWidthMs = 50.0f;
    struct Point {
        float kmh, share, published;
    };
    for (const Point& p : {Point{30.0f, 0.54f, 0.78f}, {40.0f, 0.46f, 0.91f}, {50.0f, 0.36f, 0.99f}, {60.0f, 0.31f, 1.05f}}) {
        const float v = threshold(sakai, p.kmh, p.share, 0.15f);
        MESSAGE("Sakai, " << p.kmh << " km/h : seuil " << v << " m/s pour " << p.published);
        CHECK(v == doctest::Approx(p.published).epsilon(0.09));
    }
    // L'enrobé crie plus tard que ces toiles ; un sol lisse, bien plus tôt ; l'herbe et le gravier, jamais.
    const float road = threshold(tyreGroundOf(Ground::Asphalt), 50.0f, 0.6f, 0.15f);
    CHECK(road > threshold(sakai, 50.0f, 0.6f, 0.15f));
    CHECK(threshold(tyreGroundOf(Ground::SmoothFloor), 15.0f, 0.4f, 0.15f) < 0.35f);
    CHECK(threshold(tyreGroundOf(Ground::Grass), 50.0f, 1.0f, 0.15f) > 90.0f);
    CHECK(threshold(tyreGroundOf(Ground::Gravel), 50.0f, 1.0f, 0.15f) > 90.0f);
    // Une roue bloquée garde ses pains : elle crie à toute vitesse au-dessus du sommet du frottement.
    CHECK(TyreSound::growthPerS(tyreGroundOf(Ground::Asphalt), 10.0f, 0.0f, 1.0f, 0.15f) > 200.0f);
    CHECK(TyreSound::growthPerS(tyreGroundOf(Ground::Asphalt), 0.4f, 0.0f, 1.0f, 0.15f) < 0.0f);
}

// ── Le roulement ──

TEST_CASE("le roulement : quatre roues donnent les 72 + 34·lg(v/70) dB(A) de CNOSSOS à 7,5 m, et le timbre bouge avec la vitesse") {
    const Powertrain p = findPreset("city_14")->powertrain();
    const EngineProfile profile = p.profile();
    const auto at = [&](float kmh) {
        EngineSound sound(kRate);
        sound.setProfile(profile);
        sound.setVolume(0.7f);
        sound.setListenerPosition(0.0f, -7.5f, 1.2f, 1000.0f);
        sound.setTargetRpm(750.0f);
        sound.setDrive(0.0f, 0.0f, false, false, 0.0f);
        ChassisDrive d = restingChassis(profile.car);
        d.speedMs = kmh / 3.6f;
        for (ChassisWheel& w : d.wheels) {
            w.rollMs = kmh / 3.6f;
            w.saturation = 0.0f;
        }
        std::vector<float> buf(kRate / 100);
        double energy = 0.0;
        int n = 0;
        for (int i = 0; i < 400; ++i) {
            sound.setRoad(kmh / 3.6f, 0.0f);
            sound.setChassis(d);
            sound.render(buf.data(), static_cast<int>(buf.size()));
            if (i > 150) {
                energy += std::pow(10.0, static_cast<double>(sound.levelDbA()) / 10.0);
                ++n;
            }
        }
        return 10.0 * std::log10(energy / n);
    };
    for (const float kmh : {30.0f, 50.0f, 70.0f, 90.0f, 110.0f}) {
        const double expected = 72.0 + 34.0 * std::log10(static_cast<double>(kmh) / 70.0);
        const double heard = at(kmh);
        MESSAGE(kmh << " km/h à 7,5 m : " << heard << " dB(A), CNOSSOS " << expected);
        CHECK(std::fabs(heard - expected) < 2.0);
    }
    // Les pentes de CNOSSOS ne sont pas les mêmes d'une octave à l'autre : 25,7 à 500 Hz, 37,2 à 2 kHz, soit 7,3 dB d'écart entre 30 et
    // 130 km/h. L'ancien bruit, un passe-bande fixe, avait le même spectre à toute vitesse.
    const auto tilt = [](float kmh) {
        Tyre t;
        t.run(rollingWheel(kmh), 6.0);
        const std::vector<double> s = spectrumOf(t.out, 0, t.out.size());
        return db(band(s, 1414.0, 2828.0) / band(s, 354.0, 707.0));
    };
    const double slow = tilt(30.0f), fast = tilt(130.0f);
    MESSAGE("2 kHz face à 500 Hz : " << slow << " dB à 30 km/h, " << fast << " à 130");
    CHECK(fast - slow > 4.0);
    CHECK(fast - slow < 10.0);
}

TEST_CASE("le roulement suit la charge, le sol et la route qui change") {
    const auto level = [](const ChassisWheel& w) {
        Tyre t;
        t.run(w, 4.0);
        return t.pa(0.5);
    };
    const double light = level(rollingWheel(70.0f, 2500.0f)), heavy = level(rollingWheel(70.0f, 5000.0f));
    MESSAGE("charge doublée : " << 20.0 * std::log10(heavy / light) << " dB");
    // Taryma, cité par Sandberg et Ejsmont : 0,7 à 1,5 dB par doublement, pression inchangée.
    CHECK(20.0 * std::log10(heavy / light) > 0.7);
    CHECK(20.0 * std::log10(heavy / light) < 1.5);
    const double road = level(rollingWheel(70.0f));
    CHECK(level(rollingWheel(70.0f, 3500.0f, Ground::Kerb)) > 1.2 * road);
    CHECK(level(rollingWheel(70.0f, 3500.0f, Ground::Grass)) < 0.6 * road);
    CHECK(level(rollingWheel(70.0f, 3500.0f, Ground::SmoothFloor)) < 0.85 * road);
    // La route n'est pas la même d'un mètre à l'autre : le niveau d'une octave (125 ms) bouge plus que son seul hasard.
    const auto wobble = [](float kmh) {
        Tyre t;
        t.run(rollingWheel(kmh), 12.0);
        std::vector<double> levels;
        const std::size_t frame = kRate / 8;
        for (std::size_t at = kRate; at + frame < t.out.size(); at += frame) {
            double e = 0.0;
            for (std::size_t i = at; i < at + frame; ++i) e += static_cast<double>(t.out[i]) * t.out[i];
            levels.push_back(db(e));
        }
        double mean = 0.0, var = 0.0;
        for (double l : levels) mean += l;
        mean /= static_cast<double>(levels.size());
        for (double l : levels) var += (l - mean) * (l - mean);
        return std::sqrt(var / static_cast<double>(levels.size()));
    };
    const double moving = wobble(70.0f);
    MESSAGE("le niveau d'une roue bouge de " << moving << " dB (125 ms)");
    CHECK(moving > 0.75);
    CHECK(moving < 2.0);
}

TEST_CASE("à l'arrêt, un pneu rend des zéros exacts, sur tous les sols, même après avoir crié") {
    for (int g = 0; g < kGrounds; ++g) {
        Tyre t;
        t.run(rollingWheel(60.0f, 4000.0f, static_cast<Ground>(g)), 0.3);
        t.run(lockedWheel(60.0f, 4000.0f, static_cast<Ground>(g)), 0.5);
        ChassisWheel still = rollingWheel(0.0f, 4000.0f, static_cast<Ground>(g));
        t.run(still, 2.0);
        const std::size_t from = t.out.size() - kRate / 2;
        for (std::size_t i = from; i < t.out.size(); ++i) REQUIRE(t.out[i] == 0.0f);
        // En l'air aussi, roue tournante.
        Tyre lifted;
        lifted.run(rollingWheel(60.0f, 4000.0f, static_cast<Ground>(g)), 0.3);
        ChassisWheel air = rollingWheel(60.0f, 0.0f, static_cast<Ground>(g));
        air.slipLatMs = 3.0f;
        lifted.run(air, 2.0);
        for (std::size_t i = lifted.out.size() - kRate / 2; i < lifted.out.size(); ++i) REQUIRE(lifted.out[i] == 0.0f);
    }
}

// ── Le frottement ──

TEST_CASE("le frottement monte avec la dérive bien avant tout cri, et sans marche") {
    // Sakai, fig. 9, octave de 700 Hz : de 5 (30 km/h) à 7 dB (60 km/h) de plus entre 0° et 4°, avant que le cri ne naisse.
    const auto octave = [](float kmh, float degrees) {
        double sum = 0.0;
        for (std::uint32_t salt : {1u, 2u, 3u}) {
            Tyre t(0x9E3779B9u * salt);
            t.run(corneringWheel(kmh, degrees, 5000.0f), 3.0);
            const std::vector<double> s = spectrumOf(t.out, kRate / 2, t.out.size());
            sum += band(s, 495.0, 990.0);
        }
        return db(sum);
    };
    for (const float kmh : {30.0f, 60.0f}) {
        const double rise = octave(kmh, 3.5f) - octave(kmh, 0.0f);
        MESSAGE(kmh << " km/h, 0 à 3,5° : +" << rise << " dB dans l'octave de 700 Hz");
        CHECK(rise > 3.0);
        CHECK(rise < 11.0);
    }
    // De quart de degré en quart de degré, jusqu'à deux fois la saturation : jamais plus de 6 dB d'un pas à l'autre.
    Tyre t;
    double before = 0.0, worst = 0.0;
    for (int i = 0; i <= 80; ++i) {
        Tyre u;
        u.run(corneringWheel(60.0f, 0.25f * static_cast<float>(i)), 1.2);
        const double level = 20.0 * std::log10(u.pa(0.4) + 1e-9);
        if (i > 0) worst = std::max(worst, std::fabs(level - before));
        before = level;
    }
    MESSAGE("la plus grande marche, par quart de degré : " << worst << " dB");
    CHECK(worst < 6.0);
}

TEST_CASE("freinage doux, roues à 1 % de glissement : on n'entend presque rien de plus que le roulement") {
    Tyre rolling, braking;
    rolling.run(rollingWheel(90.0f), 3.0);
    ChassisWheel w = rollingWheel(90.0f);
    w.slipLongMs = -0.25f;
    w.rollMs -= 0.25f;
    w.saturation = 0.08f;
    braking.run(w, 3.0);
    const double more = 20.0 * std::log10(braking.pa(0.5) / rolling.pa(0.5));
    MESSAGE("0,25 m/s de glissement à 90 km/h : +" << more << " dB");
    CHECK(more > 0.0);
    CHECK(more < 1.5);
    CHECK(braking.sound.squealShare() == 0.0f);
}

// ── Le cri ──

TEST_CASE("le cri franc a le niveau publié, une raie et ses harmoniques, et un frottement autour") {
    // Sakai : 1,2 Pa ramenés à 1 m ; Senda : 1,7 Pa (97 dB à 1,2 m), à 1,1 à 1,75 m/s de glissement. Roue bloquée à 50 km/h : au-delà.
    Tyre corner;
    corner.run(corneringWheel(30.0f, 15.0f, 5000.0f), 4.0);
    const Timbre c = timbreOf(corner.out, 1.5, 4.0);
    MESSAGE("30 km/h, 15° : " << c.pa << " Pa, " << c.noteHz << " Hz, 2f " << c.second << " dB, raies/reste " << c.lines << " dB");
    CHECK(c.pa > 0.8);
    CHECK(c.pa < 4.0);
    Tyre lock;
    lock.run(lockedWheel(50.0f), 3.0);
    const Timbre l = timbreOf(lock.out, 1.0, 3.0);
    MESSAGE("bloquée à 50 km/h : " << l.pa << " Pa, " << l.noteHz << " Hz, 2f " << l.second << " dB, raies/reste " << l.lines << " dB");
    CHECK(l.pa > 2.0);
    CHECK(l.pa < 6.0);
    // Les prises (docs/modele.md) : 2f de −7 à −17 dB, raies face au reste de −3 à +10 dB.
    for (const Timbre& t : {c, l}) {
        CHECK(t.second < -5.0);
        CHECK(t.second > -20.0);
        CHECK(t.lines > -6.0);
        CHECK(t.lines < 11.0);
    }
}

TEST_CASE("deux situations différentes donnent des sons mesurablement différents") {
    struct Case {
        std::string name;
        ChassisWheel wheel;
    };
    const std::array<Case, 6> cases{{
        {"dérive de 12° à 40 km/h, roue extérieure chargée", corneringWheel(40.0f, 12.0f, 5500.0f)},
        {"dérive de 14° à 90 km/h, roue peu chargée", corneringWheel(90.0f, 14.0f, 2200.0f)},
        {"bloquée à 80 km/h", lockedWheel(80.0f)},
        {"bloquée à 15 km/h", lockedWheel(15.0f)},
        {"patinage sur place, 8 m/s", spinningWheel(2.0f, 8.0f)},
        {"parking lisse, 6° à 14 km/h", corneringWheel(14.0f, 6.0f, 3500.0f, Ground::SmoothFloor)},
    }};
    std::vector<Timbre> heard;
    for (const Case& c : cases) {
        Tyre t;
        t.run(c.wheel, 2.5);
        heard.push_back(timbreOf(t.out, 1.0, 2.5));
        const Timbre& h = heard.back();
        MESSAGE(c.name << " : " << h.pa << " Pa, " << h.noteHz << " Hz, 2f " << h.second << " dB, raies/reste " << h.lines << " dB, aigus " << h.bright << " dB, finesse " << h.sharp << " dB");
    }
    // Chaque paire s'écarte d'au moins une différence franche : 3 dB de niveau, 6 % de note, 3 dB de 2f, de raies, d'aigus ou de finesse ;
    // presque toutes, d'au moins deux. L'ancien son donnait à toutes la même note et, au palier, le même niveau.
    int twice = 0, pairs = 0;
    for (std::size_t a = 0; a < heard.size(); ++a) {
        for (std::size_t b = a + 1; b < heard.size(); ++b) {
            int apart = 0;
            if (std::fabs(20.0 * std::log10(heard[a].pa / heard[b].pa)) > 3.0) ++apart;
            if (std::fabs(std::log(heard[a].noteHz / heard[b].noteHz)) > 0.06) ++apart;
            if (std::fabs(heard[a].second - heard[b].second) > 3.0) ++apart;
            if (std::fabs(heard[a].lines - heard[b].lines) > 3.0) ++apart;
            if (std::fabs(heard[a].bright - heard[b].bright) > 3.0) ++apart;
            if (std::fabs(heard[a].sharp - heard[b].sharp) > 3.0) ++apart;
            CAPTURE(cases[a].name);
            CAPTURE(cases[b].name);
            CHECK(apart >= 1);
            twice += apart >= 2 ? 1 : 0;
            ++pairs;
        }
    }
    MESSAGE(twice << " paires sur " << pairs << " s'écartent d'au moins deux façons");
    CHECK(twice >= pairs * 2 / 3);
}

TEST_CASE("le niveau et la note ne sont pas un palier : ils continuent de suivre le glissement au-delà du seuil") {
    // L'ancien son atteignait 3,5 Pa en 0,5 m/s et n'en bougeait plus, à la même note.
    std::vector<Timbre> heard;
    for (const float v : {1.5f, 3.0f, 6.0f, 12.0f, 24.0f}) {
        Tyre t;
        t.run(lockedWheel(v * 3.6f), 2.0);
        heard.push_back(timbreOf(t.out, 1.0, 2.0));
        MESSAGE(v << " m/s : " << heard.back().pa << " Pa, " << heard.back().noteHz << " Hz");
    }
    for (std::size_t i = 1; i < heard.size(); ++i) CHECK(heard[i].pa > 1.02 * heard[i - 1].pa);
    CHECK(heard.back().pa > 2.0 * heard.front().pa);
    double low = 1e9, high = 0.0;
    for (const Timbre& t : heard) {
        low = std::min(low, t.noteHz);
        high = std::max(high, t.noteHz);
    }
    CHECK(high > 1.15 * low);
}

TEST_CASE("la gomme s'échauffe : une roue bloquée voit sa note descendre, une roue qui dérive bien moins") {
    const auto glide = [](const ChassisWheel& w) {
        Tyre t;
        t.run(w, 0.12);
        const float start = t.sound.squealHz();
        t.run(w, 1.4);
        return static_cast<double>(t.sound.squealHz()) / static_cast<double>(start) - 1.0;
    };
    const double locked = glide(lockedWheel(70.0f)), turning = glide(corneringWheel(45.0f, 13.0f, 5000.0f));
    MESSAGE("en 1,4 s : " << 100.0 * locked << " % bloquée à 70 km/h, " << 100.0 * turning << " % en dérive");
    // Le frein à main de la Volvo : de 1400 à 950 Hz en une seconde ; les virages, de 1 à 24 %.
    CHECK(locked < -0.10);
    CHECK(locked > -0.40);
    CHECK(turning > -0.10);
    CHECK(turning < 0.02);
}

TEST_CASE("le cri naît et s'éteint de lui-même : ni marche, ni traîne") {
    Tyre t;
    const ChassisWheel quiet = rollingWheel(40.0f, 4500.0f), loud = corneringWheel(40.0f, 13.0f, 4500.0f);
    t.run(quiet, 1.0);
    t.run(loud, 1.5);
    t.run(quiet, 1.0);
    const auto envelope = [&](double at) {
        const std::size_t from = static_cast<std::size_t>(at * kRate), n = kRate / 200;
        double e = 0.0;
        for (std::size_t i = from; i < from + n; ++i) e += static_cast<double>(t.out[i]) * t.out[i];
        return std::sqrt(e / static_cast<double>(n));
    };
    double full = 0.0;
    for (double at = 1.8; at < 2.45; at += 0.01) full += envelope(at) / 65.0;
    // La montée : moins de la moitié au bout de 5 ms, presque tout en 400 ms.
    CHECK(envelope(1.005) < 0.5 * full);
    double late = 0.0;
    for (double at = 1.4; at < 1.5; at += 0.01) late += envelope(at) / 10.0;
    CHECK(late > 0.6 * full);
    // L'extinction : encore un peu 4 ms après, plus rien au bout de 300 ms que le roulement.
    CHECK(envelope(2.503) > 0.1 * full);
    double rest = 0.0;
    for (double at = 0.4; at < 0.9; at += 0.01) rest += envelope(at) / 50.0;
    double after = 0.0;
    for (double at = 2.85; at < 3.35; at += 0.01) after += envelope(at) / 50.0;
    MESSAGE("cri " << full << " Pa, roulement avant " << rest << " Pa, après " << after);
    CHECK(after < 1.5 * rest);
    CHECK(full > 3.0 * rest);
}

TEST_CASE("un enrobé crie moins qu'un sol lisse, et chaque roue a sa note") {
    const ChassisWheel road = corneringWheel(15.0f, 6.0f), floor = corneringWheel(15.0f, 6.0f, 4000.0f, Ground::SmoothFloor);
    Tyre a, b;
    a.run(road, 1.5);
    b.run(floor, 1.5);
    MESSAGE("6° à 15 km/h : cri " << a.sound.squealShare() << " sur l'enrobé, " << b.sound.squealShare() << " sur un sol lisse");
    CHECK(a.sound.squealShare() == 0.0f);
    CHECK(b.sound.squealShare() > 0.8f);
    ChassisSound all(static_cast<float>(kRate));
    ChassisDrive d;
    for (ChassisWheel& w : d.wheels) w = corneringWheel(40.0f, 12.0f);
    all.setDrive(d);
    std::array<float, kWheels> out{};
    float cabin = 0.0f;
    // La route les déplace toutes un peu, d'un mètre à l'autre : leur moyenne sur deux secondes.
    std::array<double, kWheels> note{};
    for (int i = 0; i < 2 * kRate; ++i) {
        all.sample(out, cabin);
        for (int k = 0; k < kWheels; ++k) note[static_cast<std::size_t>(k)] += static_cast<double>(all.squealHz(k));
    }
    for (std::size_t i = 0; i < note.size(); ++i) {
        for (std::size_t j = i + 1; j < note.size(); ++j) CHECK(std::fabs(std::log(note[i] / note[j])) > 0.03);
    }
}

// ── La brique véhicule ──

TEST_CASE("aucun cri en conduite normale : sous 0,5 g, de 20 à 130 km/h, toutes les carrosseries") {
    for (std::size_t b = 0; b < kBodies.size(); ++b) {
        for (const double kmh : {20.0, 40.0, 60.0, 90.0, 130.0}) {
            const double v = kmh / 3.6, radius = v * v / (0.47 * kG);
            Course drive(bodyCar(kBodies[b]));
            const Path path = Path::circle(radius, true);
            PathDriver pilot(path);
            pilot.setIntegral(0.005);
            pilot.setSpeed(v);
            drive.roll(v, v / radius);
            double peak = 0.0, foot = kmh > 70.0 ? 0.3 : 0.1;
            for (int ms = 0; ms < 6000; ++ms) {
                VehicleControls c = pilot.drive(*drive.car, drive.car->state(), 0.001);
                // Un conducteur calme : la régulation du pilote, elle, alterne gaz et frein, et bloque une roue arrière allégée en première.
                foot += (std::min(c.throttle, kmh > 70.0 ? 0.7 : 0.25) - foot) * 0.002;
                c.brake = 0.0;
                c.throttle = foot;
                drive.step(c);
                // Posée d'un coup dans le virage, la voiture prend son roulis : on écoute ensuite.
                if (ms == 2000) drive.cry = 0.0f;
                if (ms > 2000) peak = std::max(peak, drive.lateralG());
            }
            CAPTURE(std::string(kBodyNames[b]));
            CAPTURE(kmh);
            CHECK(peak > 0.40);
            CHECK(drive.cry == 0.0f);
        }
    }
}

TEST_CASE("aucun cri en freinant à 0,4 g, toutes les carrosseries") {
    for (std::size_t b = 0; b < kBodies.size(); ++b) {
        Course drive(bodyCar(kBodies[b]));
        const Path path = Path::straight(2000.0);
        PathDriver pilot(path);
        pilot.setSpeed(100.0 / 3.6);
        drive.roll(100.0 / 3.6, 0.0);
        double slowest = 0.0, pedal = 0.02, felt = 0.0;
        for (int ms = 0; ms < 6500; ++ms) {
            VehicleControls c = pilot.drive(*drive.car, drive.car->state(), 0.001);
            if (ms > 1500) {
                c.throttle = 0.0;
                // La pédale suit la décélération : 0,4 g, quels que soient les freins.
                pedal = std::clamp(pedal + (0.40 - felt) * 0.0006, 0.0, 0.5);
                c.brake = pedal;
            }
            if (ms == 1500) drive.cry = 0.0f;
            drive.step(c);
            felt -= (felt + dot(drive.car->acceleration(), rotate(drive.car->state().orientation, {1.0, 0.0, 0.0})) / kG) * 0.02;
            slowest = std::min(slowest, -felt);
        }
        CAPTURE(std::string(kBodyNames[b]));
        MESSAGE(std::string(kBodyNames[b]) << " : " << slowest << " g au plus");
        CHECK(slowest < -0.35);
        CHECK(slowest > -0.60);
        CHECK(drive.cry == 0.0f);
    }
}

TEST_CASE("le cri vient à la limite, et pas avant : volant serré peu à peu, de 40 à 130 km/h") {
    struct Run {
        const char* id;
        double kmh, degPerS;
    };
    for (const Run& r : {Run{"city_14", 40.0, 24.0}, {"city_14", 60.0, 12.0}, {"city_14", 90.0, 8.0}, {"flat_six", 60.0, 12.0}, {"flat_six", 90.0, 8.0}, {"inline_six", 130.0, 6.0}, {"hot_hatch_turbo", 60.0, 12.0}}) {
        Course drive(findPreset(r.id)->powertrain());
        const Path path = Path::straight(6000.0);
        PathDriver pilot(path);
        const double v = r.kmh / 3.6;
        pilot.setSpeed(v);
        drive.roll(v, 0.0);
        std::vector<double> lateral;
        double cryAt = -1.0, gripAt = 0.0;
        double steer = 0.0, smooth = 0.0;
        for (int ms = 0; ms < 20000; ++ms) {
            VehicleControls c = pilot.drive(*drive.car, drive.car->state(), 0.001);
            if (ms > 1000) steer += 0.001 * r.degPerS * kTwoPi / 360.0;
            c.steeringWheelRad = steer;
            c.brake = 0.0;
            if (ms == 1000) drive.cry = 0.0f;
            drive.step(c);
            smooth += (drive.lateralG() - smooth) * 0.005;
            lateral.push_back(smooth);
            if (cryAt < 0.0 && ms > 1000 && drive.cry > 0.5f) {
                cryAt = smooth;
                gripAt = drive.car->output().wheels[static_cast<std::size_t>(drive.wheel)].gripUsed;
            }
        }
        const double peak = *std::max_element(lateral.begin(), lateral.end());
        MESSAGE(std::string(r.id) << " à " << r.kmh << " km/h : limite " << peak << " g, premier cri à " << cryAt << " g (" << 100.0 * cryAt / peak << " %), pneu à " << gripAt << " de son sommet");
        // La contre-épreuve de l'essai d'avant : à la limite, il crie (à 130 km/h, à peine : la roue emporte presque tout).
        if (r.kmh < 120.0) REQUIRE(cryAt > 0.0);
        if (cryAt > 0.0) {
            CHECK(cryAt > 0.83 * peak);
            CHECK(gripAt > 0.83);
        }
    }
}

TEST_CASE("un freinage à fond sans ABS et un départ qui patine crient ; l'ABS crie par à-coups") {
    const auto stop = [](bool abs) {
        Course drive(findPreset("city_14")->powertrain());
        VehicleAids aids;
        aids.abs = abs;
        drive.car->setAids(aids);
        drive.roll(80.0 / 3.6, 0.0);
        int loud = 0, count = 0;
        for (int ms = 0; ms < 2500; ++ms) {
            VehicleControls c;
            if (ms > 400) c.brake = 1.0;
            drive.cry = 0.0f;
            drive.step(c);
            if (ms > 700 && length(drive.car->state().velocity) > 3.0) {
                ++count;
                loud += drive.cry > 0.5f ? 1 : 0;
            }
        }
        return static_cast<double>(loud) / std::max(count, 1);
    };
    const double locked = stop(false), antilock = stop(true);
    MESSAGE("part du temps où ça crie : " << locked << " roues bloquées, " << antilock << " sous ABS");
    CHECK(locked > 0.9);
    CHECK(antilock < 0.75);
    Course launch(findPreset("v8_cross_plane")->powertrain());
    VehicleAids aids;
    aids.tractionBrakes = false;
    aids.stability = false;
    launch.car->setAids(aids);
    launch.roll(0.0, 0.0);
    for (int ms = 0; ms < 3000; ++ms) {
        VehicleControls c;
        c.throttle = ms > 400 ? 1.0 : 0.0;
        launch.step(c);
    }
    CHECK(launch.cry > 0.6f);
}

// ── Temps réel ──

TEST_CASE("le bruit des pneus ne dépend pas de la taille des blocs, sur un vrai virage à la limite, et n'alloue rien") {
    // Les états d'abord : un virage serré jusqu'à la limite, à 1 ms.
    Course source(findPreset("city_14")->powertrain());
    const Path path = Path::straight(4000.0);
    PathDriver pilot(path);
    pilot.setSpeed(15.0);
    source.roll(15.0, 0.0);
    std::vector<ChassisDrive> states;
    double steer = 0.0;
    for (int ms = 0; ms < 3000; ++ms) {
        VehicleControls c = pilot.drive(*source.car, source.car->state(), 0.001);
        steer = std::min(steer + 0.001 * 1.6, 3.4);
        c.steeringWheelRad = steer;
        source.car->stepAlone(0.001, c, source.ground);
        states.push_back(source.car->soundDrive().chassis);
    }
    const Powertrain p = findPreset("city_14")->powertrain();
    long allocated = 0;
    const auto render = [&](int block) {
        EngineSound sound(kRate);
        sound.setProfile(p.profile());
        sound.setTargetRpm(2500.0f);
        Samples out(static_cast<std::size_t>(kRate) * 3);
        const long before = g_allocations.load();
        long done = 0;
        for (std::size_t ms = 0; ms < states.size(); ++ms) {
            sound.setRoad(states[ms].speedMs, 0.0f);
            sound.setChassis(states[ms]);
            const long until = std::min<long>(static_cast<long>(ms + 1) * kRate / 1000, static_cast<long>(out.size()));
            while (done < until) {
                const int n = static_cast<int>(std::min<long>(block, until - done));
                sound.render(out.data() + done, n);
                done += n;
            }
        }
        allocated += g_allocations.load() - before;
        return out;
    };
    const Samples a = render(5);
    const Samples b = render(1024);
    CHECK(a == b);
    CHECK(allocated == 0);
}

TEST_CASE("à une dimension, les pneus ne tournent que roues motrices près du sommet : en dessous, rien ne change au bit près") {
    const EngineProfile p = findPreset("inline_six")->profile();
    const auto render = [&](float speed, float slip) {
        EngineSound sound(kRate);
        sound.setProfile(p);
        sound.setTargetRpm(3000.0f);
        sound.setDrive(0.6f, 0.0f, false, false, 0.6f);
        Samples out(kRate);
        const long before = g_allocations.load();
        for (int i = 0; i < 100; ++i) {
            sound.setRoad(speed, slip);
            sound.render(out.data() + i * 441, 441);
        }
        CHECK(g_allocations.load() == before);
        return out;
    };
    // 3 % de glissement à 72 km/h, ou 0,5 m/s au démarrage : rien.
    CHECK(render(20.0f, 0.6f) == render(20.0f, 0.0f));
    CHECK(render(1.0f, 0.5f) == render(1.0f, 0.0f));
    // 20 % à 36 km/h : les pneus crient.
    CHECK(render(10.0f, 2.0f) != render(10.0f, 0.0f));
    // Une propulsion : les roues arrière, pas l'avant.
    EngineSound sound(kRate);
    sound.setProfile(p);
    sound.setTargetRpm(3000.0f);
    sound.setRoad(5.0f, 8.0f);
    std::vector<std::vector<float>> tracks(kSources, std::vector<float>(kRate));
    std::vector<float*> pointers;
    for (auto& t : tracks) pointers.push_back(t.data());
    sound.renderSources(pointers.data(), kRate);
    const double front = rms(tracks[static_cast<std::size_t>(wheelSource(0))]), rear = rms(tracks[static_cast<std::size_t>(wheelSource(2))]);
    MESSAGE("propulsion qui patine : " << front << " Pa devant, " << rear << " derrière");
    CHECK(front == 0.0);
    CHECK(rear > 1.0);
}
