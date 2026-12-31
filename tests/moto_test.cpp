#include "doctest.h"

#include <cmath>
#include <limits>
#include <string>

#include "revforge.h"
#include "revforge/architecture.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/presets.hpp"
#include "revforge/sound_sheet.hpp"
#include "revforge/valve_float.hpp"
#include "test_support.hpp"

// La moto et la monoplace (« La moto », « La monoplace » dans docs/modele.md). Rien ici n'est propre à un moteur : ce sont les réglages globaux que leurs
// préréglages déplacent, manetons croisés, ralenti, masse en rotation, rappel pneumatique, turbo électrique, et deux carrosseries à ciel ouvert.

using namespace revforge;
using namespace test;

namespace {

constexpr double kPi = 3.141592653589793;

Powertrain preset(const char* id) { return withMemo(findPreset(id)->powertrain()); }

double powerAt(const Samples& x, double hz) {
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double a = 2.0 * kPi * hz * static_cast<double>(i) / kRate;
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(x.size()));
        re += x[i] * w * std::cos(a);
        im += x[i] * w * std::sin(a);
    }
    return re * re + im * im;
}

double orderPower(const Samples& x, double rpm, double order) {
    const double hz = rpm / 60.0 * order;
    double sum = 0.0;
    for (double f = hz * 0.97; f <= hz * 1.03; f += hz * 0.01) sum += powerAt(x, f);
    return sum;
}

struct Launch {
    double zeroTo100S = 0.0;
    double topPullMs2 = 0.0;
};

/** Pied au plancher depuis l'arrêt ; la plus forte accélération, moyennée sur un dixième de seconde. */
Launch launch(const Powertrain& p) {
    DrivingModel model(p);
    for (int i = 0; i < 1500; ++i) model.stepPedal(0.001, 0.0, 1.0);
    Launch out;
    double before = model.speedKmh();
    for (int i = 1; i <= 12000 && model.speedKmh() < 100.0; ++i) {
        model.stepPedal(0.001, 1.0, 0.0);
        if (i % 100 == 0) {
            out.topPullMs2 = std::max(out.topPullMs2, (model.speedKmh() - before) / 3.6 / 0.1);
            before = model.speedKmh();
        }
        out.zeroTo100S = i * 0.001;
    }
    return out;
}

/** Le temps que met la pression à passer 80 % de sa cible, pied au plancher après deux secondes pied levé. */
double boostTimeS(const Powertrain& p, double kmh) {
    DrivingModel model(p);
    for (int i = 0; i < 40000 && model.speedKmh() < kmh; ++i) model.stepPedal(0.001, 0.6, 0.0);
    REQUIRE(model.speedKmh() >= kmh);
    for (int i = 0; i < 2000; ++i) model.stepPedal(0.001, 0.0, 0.0);
    for (int i = 0; i < 6000; ++i) {
        model.stepPedal(0.001, 1.0, 0.0);
        if (model.boost() > 0.8) return i * 0.001;
    }
    return 6.0;
}

}  // namespace

// ── Les manetons croisés ──

TEST_CASE("moto : des manetons croisés allument à 270, 180, 90 et 180°, et seulement sur un deux ou un quatre cylindres en ligne") {
    EngineConfig e = findPreset("bike_crossplane")->config;
    REQUIRE(crossInline(e));
    const Architecture a = architectureOf(e);
    CHECK(a.uneven());
    const double expected[] = {270.0, 180.0, 90.0, 180.0};
    for (int s = 0; s < 4; ++s) CHECK(a.intervalAfterDeg(s) == doctest::Approx(expected[s]));
    // Le maneton de chaque cylindre passe en haut à son allumage : 1 et 4 face à face, 2 et 3 aussi, à 90° des deux autres.
    double pin[4] = {};
    for (int s = 0; s < 4; ++s) pin[a.order[static_cast<std::size_t>(s)] - 1] = std::fmod(a.firingDeg[static_cast<std::size_t>(s)], 360.0);
    CHECK(std::fabs(pin[0] - pin[3]) == doctest::Approx(180.0));
    CHECK(std::fabs(pin[1] - pin[2]) == doctest::Approx(180.0));
    CHECK(std::fmod(std::fabs(pin[0] - pin[1]), 180.0) == doctest::Approx(90.0));
    e.cylinders = 2;
    e.displacementCc = 700;
    REQUIRE(crossInline(e));
    CHECK(architectureOf(e).intervalAfterDeg(0) == doctest::Approx(270.0));
    for (int n : {3, 5, 6}) {
        e.cylinders = n;
        CHECK_FALSE(crossInline(e));
    }
    e.cylinders = 4;
    e.layout = Layout::Boxer;
    CHECK_FALSE(crossInline(e));
}

TEST_CASE("moto : à plat, les ordres impairs s'annulent ; croisés, on les entend") {
    EngineConfig e = withMemo(findPreset("bike_crossplane")->config);
    constexpr float kRpm = 6000.0f;
    const Samples crossed = steady(e.toProfile(), kRpm, 3.0f);
    e.crossPins = false;
    const Samples flat = steady(e.toProfile(), kRpm, 3.0f);
    const auto below = [&](const Samples& x) { return 10.0 * std::log10((orderPower(x, kRpm, 0.5) + orderPower(x, kRpm, 1.0) + orderPower(x, kRpm, 1.5)) / orderPower(x, kRpm, 2.0)); };
    MESSAGE("ordres 0,5 à 1,5 face à l'ordre 2 : croisés " << below(crossed) << " dB, à plat " << below(flat) << " dB");
    CHECK(below(crossed) > below(flat) + 12.0);
}

// ── Le ralenti et la masse en rotation ──

TEST_CASE("moto : le ralenti choisi est celui du moteur, et le modèle le tient") {
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged", "formula_v6", "formula_v10"}) {
        CAPTURE(std::string(id));
        const Powertrain p = preset(id);
        CHECK(idleRpmOf(p) == doctest::Approx(p.engine.idleRpm));
        DrivingModel model(p);
        double low = 1e9, high = 0.0;
        for (int i = 0; i < 6000; ++i) {
            model.stepNeutral(0.001, 0.0);
            if (i > 3000) {
                low = std::min(low, model.rpm());
                high = std::max(high, model.rpm());
            }
        }
        CHECK(low > 0.93 * p.engine.idleRpm);
        CHECK(high < 1.07 * p.engine.idleRpm);
    }
}

TEST_CASE("moto : une masse en rotation plus légère monte en régime d'autant plus vite") {
    Powertrain p = preset("bike_four");
    const double light = engineInertia(p);
    const auto climb = [](const Powertrain& q) {
        DrivingModel model(q);
        for (int i = 0; i < 2000; ++i) model.stepNeutral(0.001, 0.0);
        int i = 0;
        for (; i < 5000 && model.rpm() < 9000.0; ++i) model.stepNeutral(0.001, 1.0);
        return i * 0.001;
    };
    const double fast = climb(p);
    p.engine.flywheelPercent = 100;
    CHECK(light < 0.5 * engineInertia(p));
    const double slow = climb(p);
    MESSAGE("du ralenti à 9000 tr/min au point mort : " << fast << " s, " << slow << " s au volant d'une voiture");
    CHECK(fast < 0.6 * slow);
    CHECK(fast < 0.45);
}

// ── Le cabrage ──

TEST_CASE("moto : la roue avant ne quitte pas le sol, et c'est elle qui borne le départ") {
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged"}) {
        CAPTURE(std::string(id));
        const Powertrain p = preset(id);
        const double limit = wheelieLimitN(p.car) / static_cast<double>(p.car.massKg);
        const Launch l = launch(p);
        MESSAGE(std::string(id) << " : 0 à 100 km/h en " << l.zeroTo100S << " s, " << l.topPullMs2 << " m/s² au plus, cabrage à " << limit);
        // F = m·g·(part avant)·empattement/hauteur : autour de 1 g sur une sportive et son pilote.
        CHECK(limit > 9.0);
        CHECK(limit < 13.0);
        CHECK(l.topPullMs2 < 1.03 * limit);
        CHECK(l.topPullMs2 > 0.75 * limit);
        CHECK(l.zeroTo100S < 4.0);
        CHECK(l.zeroTo100S > 2.6);
    }
    CHECK(wheelieLimitN(preset("v10_open").car) == std::numeric_limits<double>::infinity());
}

// ── La monoplace ──

TEST_CASE("monoplace : l'air appuie avec le carré de la vitesse, et dépasse le poids avant 250 km/h") {
    const Powertrain p = preset("formula_v6");
    const double weight = 9.81 * static_cast<double>(p.car.massKg);
    CHECK(downforceN(p, 0.0) == 0.0);
    CHECK(downforceN(p, 60.0) == doctest::Approx(4.0 * downforceN(p, 30.0)));
    CHECK(downforceN(p, 150.0 / 3.6) < weight);
    CHECK(downforceN(p, 250.0 / 3.6) > weight);
    CHECK(downforceN(preset("bike_four"), 60.0) == 0.0);
    CHECK(downforceN(preset("city_14"), 60.0) == 0.0);
}

TEST_CASE("monoplace : un rappel pneumatique tient le même régime en poussant moins fort, et frotte moins") {
    EngineConfig e = findPreset("formula_v10")->config;
    CHECK(valveFloatRpm(e) > 1.05 * e.redlineRpm);
    Powertrain p = preset("formula_v10");
    const double gas = frictionTorqueNm(p, 17000.0);
    p.engine.valveSprings = e.valveSprings = ValveSprings::Stock;
    CHECK(frictionTorqueNm(p, 17000.0) > gas);
    const double steel = valveFloatRpm(e);
    e.valveSprings = ValveSprings::Pneumatic;
    CHECK(valveFloatRpm(e) >= steel);
    const double lift = 14.0;
    const double softer = valveSpringOf(e).forceN(lift);
    e.valveSprings = ValveSprings::Stock;
    CHECK(softer < 0.9 * valveSpringOf(e).forceN(lift));
}

TEST_CASE("monoplace : un moteur électrique sur l'arbre du turbo donne la pression plus tôt, et rien ne change sans lui") {
    Powertrain p = preset("formula_v6");
    const double assisted = boostTimeS(p, 120.0);
    p.engine.electricTurboKw = 0;
    const double alone = boostTimeS(p, 120.0);
    MESSAGE("80 % de la pression : " << assisted << " s avec 60 kW, " << alone << " s sans");
    CHECK(assisted < 0.6 * alone);
}

TEST_CASE("monoplace : une boîte pilotée débraye avant que le moteur ne meure") {
    // Freiné à fond jusqu'à l'arrêt en mode éco : un moteur qui ne tire rien sous son ralenti s'éteignait, l'embrayage à peine entrouvert.
    for (const char* id : {"formula_v6", "formula_v10"}) {
        for (const ShiftMode mode : {ShiftMode::Normal, ShiftMode::Eco, ShiftMode::Sport}) {
            CAPTURE(std::string(id));
            CAPTURE(static_cast<int>(mode));
            DrivingModel model(preset(id));
            model.setShiftMode(mode);
            for (int i = 0; i < 10000; ++i) model.stepPedal(0.001, 1.0, 0.0);
            CHECK(model.speedKmh() > 200.0);
            for (int i = 0; i < 8000; ++i) model.stepPedal(0.001, 0.0, 0.8);
            CHECK(model.speedKmh() < 1.0);
            CHECK_FALSE(model.stalled());
            CHECK(model.rpm() > 0.8 * idleRpmOf(preset(id)));
        }
    }
}

// ── À ciel ouvert ──

TEST_CASE("à ciel ouvert : ni isolation ni vitres, et le pilote entend ce qu'on n'entend pas dans un habitacle") {
    Powertrain p = preset("bike_four");
    p.car.insulation = Insulation::Light;
    const SoundSheet light = soundSheet(p);
    p.car.insulation = Insulation::Luxury;
    const SoundSheet luxury = soundSheet(p);
    CHECK(light.cabinFullDb == luxury.cabinFullDb);
    CHECK(light.cabinIdleDb == luxury.cabinIdleDb);
    Powertrain closed = p;
    closed.car.body = Body::Coupe;
    CHECK(light.cabinFullDb > soundSheet(closed).cabinFullDb + 10.0);
}

TEST_CASE("à ciel ouvert : la brique véhicule refuse une moto et une monoplace, au lieu de les poser sur quatre roues de voiture") {
    revforge_error error{};
    for (const char* id : {"bike_four", "formula_v6"}) {
        CHECK(revforge_vehicle_create(id, REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, &error) == nullptr);
        CHECK(error.code == REVFORGE_ERROR_ARGUMENT);
        // Leur moteur, lui, se monte dans une voiture.
        revforge_vehicle* car = revforge_vehicle_create(id, REVFORGE_BODY_SUPERCAR, REVFORGE_TYRE_BODY, &error);
        CHECK(car != nullptr);
        revforge_vehicle_destroy(car);
    }
}

// ── Les fiches, face à celles des constructeurs ──

TEST_CASE("moto et monoplace : la puissance et le régime des préréglages, face aux chiffres publiés") {
    // Publié : 128 à 150 kW entre 12 000 et 14 500 tr/min pour une sportive d'un litre, 170 kW à compresseur ; 1,6 V6 turbo hybride, environ 600 kW au
    // vilebrequin sans son moteur électrique ; V10 de trois litres, 650 à 690 kW vers 18 500 tr/min. L'écart est écrit dans docs/modele.md.
    struct Sheet { const char* id; double kw, rpm, tolerance; };
    for (const Sheet& s : {Sheet{"bike_four", 131.0, 12000.0, 0.15}, Sheet{"bike_crossplane", 147.0, 13500.0, 0.15}, Sheet{"bike_supercharged", 170.0, 11500.0, 0.15},
                           Sheet{"formula_v6", 630.0, 12000.0, 0.2}, Sheet{"formula_v10", 670.0, 18500.0, 0.2}}) {
        const PowerSummary found = powerSummary(preset(s.id));
        MESSAGE(std::string(s.id) << " : " << found.peakPowerKw << " kW à " << found.peakPowerRpm << " tr/min (publié " << s.kw << " à " << s.rpm << "), " << found.peakTorqueNm << " Nm à " << found.peakTorqueRpm);
        CHECK(found.peakPowerKw == doctest::Approx(s.kw).epsilon(s.tolerance));
        CHECK(found.peakPowerRpm == doctest::Approx(s.rpm).epsilon(0.12));
    }
}
