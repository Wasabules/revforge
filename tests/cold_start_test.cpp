#include <algorithm>
#include <string>

#include "doctest.h"
#include "revforge/driving_model.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"

using namespace revforge;

namespace {

struct ColdRun {
    double idleLowRpm = 1e9;   // le plus bas au ralenti, une fois le moteur pris
    double driveLowRpm = 1e9;  // le plus bas en partant
    bool stalled = false;
    double kmh = 0.0;
};

/**
 * Par ce froid, départ à froid : au démarreur ou moteur posé au ralenti, 10 s de ralenti, puis on part, pied à 30 %, 5 s.
 * Démarreur (froid-démarreur) : le démarrage prend maintenant son temps réel (préchauffage d'un diesel, lancement mesuré en
 * tours, explosions une à une) ; le ralenti se juge 2 s après que le moteur a pris, et non 2 s après la clé.
 */
ColdRun coldRun(const Powertrain& base, double ambientC, bool starter, double pedal = 0.3) {
    Powertrain p = base;
    p.engine.startTemp = StartTemp::Cold;
    p.engine.ambientC = static_cast<float>(ambientC);
    DrivingModel model(p);
    int offset = 0;
    if (starter) {
        model.halt();
        model.crank();
        // Le conducteur tient la clé jusqu'à ce que le moteur prenne (le calculateur, au plus 10 s).
        while (offset < 15000 && (model.cranking() || model.preheatLeft() > 0.0)) {
            model.stepNeutral(0.001, 0.0);
            ++offset;
        }
    }
    ColdRun run;
    for (int i = 0; i < 15000; ++i) {
        const bool driving = i >= 10000;
        if (driving) model.stepPedal(0.001, pedal, 0.0);
        else model.stepNeutral(0.001, 0.0);
        if (i > 2000 && !driving) run.idleLowRpm = std::min(run.idleLowRpm, model.rpm());
        if (driving) run.driveLowRpm = std::min(run.driveLowRpm, model.rpm());
        run.stalled = run.stalled || model.stalled();
    }
    run.kmh = model.speedKmh();
    return run;
}

}  // namespace

// Démarreur (froid-démarreur) : chaque moteur a l'huile de son époque. Une monograde d'été (SAE 30, la Cadillac de 1930) n'a
// pas de classe d'hiver : par −20 °C, elle est cent fois plus épaisse qu'une 5W-30, et ce moteur ne démarre pas (voir
// demarreur_test.cpp) ; ni par −30 °C, posé au ralenti, il ne tient. Ces deux essais ne demandent ce froid qu'aux huiles classées
// pour l'hiver.
TEST_CASE("démarrage à froid : chaque préréglage démarre par -20 °C, tient son ralenti et part sans caler") {
    std::size_t count = 0;
    const Preset* all = presets(count);
    for (std::size_t k = 0; k < count; ++k) {
        const Powertrain p = all[k].powertrain();
        if (p.electric || p.engine.oilGrade == OilGrade::Sae30) continue;
        // Une Formule 1 ne démarre pas froide : on fait circuler de l'eau à 80 °C dans son bloc avant de la lancer. Elle n'est essayée qu'à 20 °C (plus bas).
        if (p.car.body == Body::Formula) continue;
        // Le méthanol ne s'évapore presque pas à froid : un moteur qui en brûle ne prend pas sous 0 °C. Celui-ci démarre à 20 °C (essai suivant).
        if (p.engine.fuelGrade == FuelGrade::Methanol) continue;
        // L'E85 d'été non plus par ce froid-là (demarreur_test.cpp) ; il prend à 15 °C (plus bas).
        if (p.engine.fuelGrade == FuelGrade::E85) continue;
        for (const bool starter : {true, false}) {
            CAPTURE(std::string(all[k].id));
            CAPTURE(starter);
            // Des masselottes ne serrent qu'au-dessus de leur régime : par ce froid, un filet de gaz n'y mène pas un 50 cm³.
            const ColdRun run = coldRun(p, -20.0, starter, p.gearbox.kind == GearboxKind::Rollers ? 1.0 : 0.3);
            CHECK_FALSE(run.stalled);
            // Le ralenti accéléré du froid le tient au-dessus du ralenti chaud.
            CHECK(run.idleLowRpm > 0.95 * idleRpmOf(p));
            CHECK(run.driveLowRpm > 0.6 * idleRpmOf(p));
            CHECK(run.kmh > 5.0);
        }
    }
}

TEST_CASE("démarrage à froid : le moteur au méthanol démarre après une nuit à 20 °C, et pas par -20 °C") {
    const Powertrain p = findPreset("iron_six_warhorse")->powertrain();
    const ColdRun mild = coldRun(p, 20.0, true);
    CHECK_FALSE(mild.stalled);
    CHECK(mild.idleLowRpm > 0.9 * idleRpmOf(p));
    CHECK(mild.kmh > 5.0);
    CHECK(coldRun(p, -20.0, true).kmh == 0.0);
}

TEST_CASE("démarrage à froid : un moteur à l'E85 démarre à 15 et à 20 °C, et pas par -20 °C") {
    const Powertrain p = findPreset("sedan_record")->powertrain();
    for (const double air : {15.0, 20.0}) {
        CAPTURE(air);
        const ColdRun mild = coldRun(p, air, true);
        CHECK_FALSE(mild.stalled);
        CHECK(mild.idleLowRpm > 0.9 * idleRpmOf(p));
        CHECK(mild.kmh > 5.0);
    }
    CHECK(coldRun(p, -20.0, true).kmh == 0.0);
}

TEST_CASE("démarrage à froid : une Formule 1 démarre après une nuit à 20 °C, tient son ralenti et part") {
    for (const char* id : {"formula_v6", "formula_v10"}) {
        CAPTURE(std::string(id));
        const Powertrain p = findPreset(id)->powertrain();
        const ColdRun mild = coldRun(p, 20.0, true);
        CHECK_FALSE(mild.stalled);
        CHECK(mild.idleLowRpm > 0.9 * idleRpmOf(p));
        CHECK(mild.kmh > 5.0);
    }
}

TEST_CASE("démarrage à froid : par -30 °C aussi, moteur posé au ralenti") {
    std::size_t count = 0;
    const Preset* all = presets(count);
    for (std::size_t k = 0; k < count; ++k) {
        const Powertrain p = all[k].powertrain();
        if (p.electric || p.engine.oilGrade == OilGrade::Sae30 || p.car.body == Body::Formula) continue;
        CAPTURE(std::string(all[k].id));
        const ColdRun run = coldRun(p, -30.0, false);
        CHECK_FALSE(run.stalled);
        CHECK(run.idleLowRpm > 0.95 * idleRpmOf(p));
    }
}
