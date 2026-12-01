#include <algorithm>
#include <cmath>

#include "doctest.h"
#include "portable_math.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/ecu.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"
#include "revforge/tmeasy.hpp"
#include "revforge/tyre.hpp"

using namespace revforge;

namespace {

/** Le V8 de 7 L du calculateur : une propulsion qui patine à fond en première. */
Powertrain bigV8(TractionControl traction = TractionControl::Off) {
    Powertrain p;
    p.engine.cylinders = 8;
    p.engine.layout = Layout::CrossPlane;
    p.engine.displacementCc = 7000;
    p.engine.boreMm = 99;
    p.engine.redlineRpm = 6000;
    p.engine.exhaust = Exhaust::Sport;
    p.engine.tractionControl = traction;
    p.car = CarConfig{Body::Coupe, 1700, 19, Drive::Rear, EnginePlacement::Natural, Insulation::Standard, false};
    return p;
}

/** Le 0 à 100 d'un conducteur qui pose le pied au plancher et laisse faire la boîte : la conduite, pas la fiche. */
double flatOutZeroTo100(const Powertrain& p) {
    DrivingModel model(p);
    for (int i = 0; i < 100 && !model.meshed(); ++i) model.stepPedal(0.01, 1.0, 0.0);
    for (int i = 0; i < 4000; ++i) {
        model.stepPedal(0.01, 1.0, 0.0);
        if (model.speedKmh() >= 100.0) return i * 0.01;
    }
    return 1e9;
}

}  // namespace

TEST_CASE("pneu : l'arc tangente portable suit celle de la bibliothèque") {
    double worst = 0.0;
    for (int i = -4000; i <= 4000; ++i) {
        const double x = i * 0.0137 * (1.0 + 0.5 * (i % 5));
        worst = std::max(worst, std::fabs(portable::atan(x) - std::atan(x)));
    }
    CHECK(worst < 1e-14);
}

TEST_CASE("pneu : l'arc tangente à deux arguments, l'arc sinus et la tangente portables suivent la bibliothèque") {
    double worst = 0.0;
    for (int i = -60; i <= 60; ++i) {
        for (int j = -60; j <= 60; ++j) {
            const double y = i * 0.173 * (1.0 + 0.3 * (j % 3));
            const double x = j * 0.211 * (1.0 + 0.2 * (i % 4));
            worst = std::max(worst, std::fabs(portable::atan2(y, x) - std::atan2(y, x)));
        }
    }
    CHECK(worst < 1e-14);
    CHECK(portable::atan2(0.0, 0.0) == 0.0);
    CHECK(portable::atan2(1.0, 0.0) == doctest::Approx(portable::kPi / 2.0));
    CHECK(portable::atan2(-1.0, 0.0) == doctest::Approx(-portable::kPi / 2.0));
    double worstAsin = 0.0, worstTan = 0.0;
    for (int i = -999; i <= 999; ++i) {
        const double x = i / 1000.0;
        worstAsin = std::max(worstAsin, std::fabs(portable::asin(x) - std::asin(x)));
        const double a = x * 1.5;
        worstTan = std::max(worstTan, std::fabs(portable::tan(a) - std::tan(a)) / (1.0 + std::fabs(std::tan(a))));
    }
    CHECK(worstAsin < 1e-13);
    CHECK(worstTan < 1e-11);
}

TEST_CASE("pneu : la force culmine à 12 % de glissement, puis retombe") {
    const double peak = tyrePeakSlip();
    // L'exemple de TNO (205/60R15, 4 kN), refait ici par la bibliothèque mathématique et un balayage : sommet à 12,2 %.
    const double b = 21.687 / (1.579 * 1.0422);
    const auto published = [b](double slip) {
        const double x = b * slip;
        return std::sin(1.579 * std::atan(x - 0.11113 * (x - std::atan(x))));
    };
    double best = 0.0, bestSlip = 0.0, worst = 0.0;
    for (int i = 1; i <= 100000; ++i) {
        const double slip = i * 1e-5;
        worst = std::max(worst, std::fabs(tyreGripShare(slip) - published(slip)));
        if (published(slip) > best) {
            best = published(slip);
            bestSlip = slip;
        }
    }
    CHECK(worst < 1e-10);
    CHECK(kTyreGrip == 1.0422);
    CHECK(peak == doctest::Approx(bestSlip).epsilon(1e-3));
    CHECK(peak == doctest::Approx(0.1218).epsilon(1e-3));
    // À cette raideur (K/N de 20 à 22), les ajustements publiés lus placent le sommet entre 12 et 16 % : TNO, 12,2 à 12,5 ; le
    // 235/60R16 d'Adams, 16 ; le 185/80R14 de Chrono, 15 ; Pacejka 2002, 14,5. Un sommet de 11 % et moins va avec 27 à 38.
    CHECK(peak > 0.12);
    CHECK(peak < 0.16);
    CHECK(tyreGripShare(peak) == doctest::Approx(1.0).epsilon(1e-9));
    CHECK(tyreGripShare(0.5 * peak) < 0.95);
    CHECK(tyreGripShare(2.0 * peak) < 0.97);
    CHECK(std::fabs(tyreGripSlope(peak)) < 1e-6);
    // 90 % du sommet, la cible de l'antipatinage complet.
    CHECK(tyreSlipForShare(0.9) == doctest::Approx(0.0664).epsilon(1e-2));
    // Roue bloquée ou patinant franchement : 71 % du sommet, dans ce qui est publié (0,65 Bakker et Burckhardt à 0,88 Wong).
    CHECK(tyreGripShare(1.0) == doctest::Approx(0.7131).epsilon(1e-3));
    // La raideur de glissement à l'origine : K = 21,7 fois la charge, rapportée au sommet μ·N.
    CHECK(tyreGripSlope(0.0) * kTyreGrip == doctest::Approx(kTyreSlipStiffness).epsilon(1e-9));
    // Impaire : au frein moteur, la même courbe dans l'autre sens.
    CHECK(tyreGripShare(-0.2) == doctest::Approx(-tyreGripShare(0.2)));
    CHECK(tyreGripShare(-3.0) == doctest::Approx(-tyreGripShare(3.0)));
    // La montée est monotone : la cible de l'antipatinage s'y lit sans ambiguïté.
    for (double s = 0.1; s < 1.0; s += 0.1) CHECK(tyreGripShare(tyreSlipForShare(s)) == doctest::Approx(s).epsilon(1e-9));
    // À l'arrêt, le glissement se rapporte à 1 m/s : une roue qui tourne à 0,5 m/s sous une voiture arrêtée glisse de 50 %.
    CHECK(tyreSlipRatio(0.5, 0.0) == doctest::Approx(0.5));
    CHECK(tyreSlipRatio(22.0, 20.0) == doctest::Approx(0.1));
}

TEST_CASE("pneu : au-delà du domaine de l'ajustement, la force reste celle du bord") {
    // L'ajustement vaut pour |κ| ≤ 1. Une roue qui patine au départ va à κ = 10 et plus : la formule y descendrait à 62 %, qu'aucune
    // mesure ne dit ; la brique véhicule (TMeasy) garde son glissement franc, et MFeval et Chrono le glissement du bord.
    for (const double slip : {1.0, 1.5, 3.0, 12.0, 1e6}) {
        CHECK(tyreGripShare(slip) == tyreGripShare(1.0));
        CHECK(tyreGripShare(-slip) == tyreGripShare(-1.0));
    }
    CHECK(tyreGripSlope(1.5) == 0.0);
    CHECK(tyreGripSlope(-1.5) == 0.0);
    // La pente est celle de la courbe, partout ailleurs.
    for (double slip = -0.995; slip < 1.0; slip += 0.01) {
        const double h = 1e-6;
        CHECK(tyreGripSlope(slip) == doctest::Approx((tyreGripShare(slip + h) - tyreGripShare(slip - h)) / (2.0 * h)).epsilon(1e-5));
    }
}

TEST_CASE("pneu : la pente rendue à la roue n'est jamais négative") {
    for (int v = 0; v <= 60; ++v) {
        for (int w = -20; w <= 160; ++w) {
            const double car = v * 0.5, wheel = w * 0.25;
            const TyreContact c = tyreContact(8000.0, wheel, car);
            CHECK(c.perWheelMs >= 0.0);
            CHECK(std::fabs(c.forceN) <= 8000.0);
            // Elle n'est jamais plus forte que celle de l'origine, celle qui borne le pas implicite.
            CHECK(c.perWheelMs <= 8000.0 * tyreGripSlope(0.0) / std::max(car, kTyreLowSpeedMs) * (1.0 + 1e-12));
        }
    }
}

TEST_CASE("pneu : c'est le pneu de la brique véhicule, à la même charge") {
    // TMeasy y a la forme du même exemple de TNO, à 4 kN, tourisme (λ = 1). Les deux lois n'ont pas la même équation : leurs points
    // caractéristiques coïncident, et la courbe entière reste à 10 % en traction.
    const TmeasySpec brick;
    const double load = brick.nominalLoadN;
    const TmeasyPoints points = tmeasyPoints(brick, false, load, 1.0);
    CHECK(kTyreSlipStiffness == doctest::Approx(points.slope / load).epsilon(0.005));
    CHECK(kTyreGrip == doctest::Approx(points.peak / load).epsilon(0.005));
    CHECK(tyrePeakSlip() == doctest::Approx(points.peakSlip).epsilon(0.02));
    CHECK(tyreGripShare(1.0) * kTyreGrip == doctest::Approx(points.slide / load).epsilon(0.01));
    double worst = 0.0, worstAt = 0.0, worstSliding = 0.0;
    for (int i = 1; i <= 3000; ++i) {
        const double slip = i * 0.01;
        // Le glissement de Rill se rapporte à la roue : s_x = κ/(1 + κ) en traction.
        const double mine = kTyreGrip * tyreGripShare(slip);
        const double theirs = tmeasySteady(brick, load, slip / (1.0 + slip), 0.0, 1.0).fx / load;
        const double gap = std::fabs(mine / theirs - 1.0);
        if (gap > worst) {
            worst = gap;
            worstAt = slip;
        }
        if (slip >= 1.0) worstSliding = std::max(worstSliding, gap);
    }
    MESSAGE("écart à TMeasy en traction : " << worst * 100.0 << " % au pire (κ = " << worstAt << "), " << worstSliding * 100.0 << " % en glissement franc");
    CHECK(worst < 0.10);
    CHECK(worstSliding < 0.01);
}

TEST_CASE("pneu : la roue suit sa raideur sans osciller d'un pas à l'autre") {
    // À basse vitesse, la raideur du pneu se compte en dizaines de kN par m/s : intégrée telle quelle, la roue battrait d'un
    // pas au suivant. On compte les changements de sens du glissement, pas à pas, sur un départ à fond puis un freinage.
    DrivingModel model(bigV8());
    int flips = 0, steps = 0;
    double previous = 0.0, previousDelta = 0.0, launchedKmh = 0.0;
    for (int i = 0; i < 6000; ++i) {
        model.stepPedal(0.001, i < 4000 ? 1.0 : 0.0, i < 4000 ? 0.0 : 0.3);
        if (i == 3999) launchedKmh = model.speedKmh();
        const double now = model.wheelSlip();
        const double delta = now - previous;
        if (i > 1 && std::fabs(delta) > 1e-6 && std::fabs(previousDelta) > 1e-6 && (delta > 0.0) != (previousDelta > 0.0)) ++flips;
        if (std::fabs(delta) > 1e-6) previousDelta = delta;
        previous = now;
        ++steps;
    }
    MESSAGE("changements de sens du glissement : " << flips << " sur " << steps << " pas");
    // Les à-coups de la transmission (2 à 3 Hz) et le rupteur en donnent quelques dizaines ; un pas qui bat, des milliers.
    CHECK(flips < 300);
    CHECK(launchedKmh > 40.0);
}

TEST_CASE("pneu : la force que reçoit la caisse est celle que reçoit la roue") {
    DrivingModel model(bigV8());
    for (int i = 0; i < 3000; ++i) model.stepPedal(0.001, 1.0, 0.0);
    // Pied au plancher en première, la propulsion patine au-delà du sommet : la force retombe sous μ·N.
    const double slip = model.wheelSlipRatio();
    CHECK(slip > tyrePeakSlip());
    const double force = model.tyreForceN();
    CHECK(force > 0.0);
    CHECK(force < kTyreGrip * 1700.0 * 9.81);
}

TEST_CASE("pneu : en côte, une propulsion qui patine ne monte pas la deuxième à l'allure d'un piéton") {
    // Le départ en côte du trajet `hill_start` : 12 %, pied à 55 %, mode éco. La propulsion de 3,2 L patine au-delà du sommet ;
    // lue au régime, la deuxième entrait à 4 km/h, et le moteur calait.
    DrivingModel model(findPreset("inline_six")->powertrain());
    model.setShiftMode(ShiftMode::Eco);
    model.setRoadGrade(12.0);
    double top = 0.0, slipTop = 0.0;
    bool stalled = false;
    for (int i = 0; i < 10000; ++i) {
        model.stepPedal(0.001, 0.55, 0.0);
        top = std::max(top, model.speedKmh());
        slipTop = std::max(slipTop, model.wheelSlipRatio());
        stalled = stalled || model.stalled();
        // Tant que les roues patinent au-delà du sommet, la boîte ne monte pas.
        if (model.wheelSlipRatio() > 2.0 * tyrePeakSlip() && model.speedKmh() < 10.0) CHECK(model.gear() <= 1);
    }
    MESSAGE("départ en côte : " << top << " km/h au plus, glissement jusqu'à " << slipTop);
    CHECK(slipTop > tyrePeakSlip());
    CHECK_FALSE(stalled);
    CHECK(top > 25.0);
}

TEST_CASE("pneu : l'antipatinage tient le glissement près du sommet, et fait gagner du temps") {
    const auto meanSlip = [](const Powertrain& p) {
        DrivingModel model(p);
        double sum = 0.0;
        int n = 0;
        // Sur les premiers rapports, une fois la voiture lancée et l'embrayage serré.
        for (int i = 0; i < 6000; ++i) {
            model.stepPedal(0.001, 1.0, 0.0);
            if (model.gear() >= 1 && model.meshed() && !model.shifting() && model.speedKmh() > 5.0 && model.clutch() > 0.95) {
                sum += model.wheelSlipRatio();
                ++n;
            }
        }
        return n > 0 ? sum / n : 0.0;
    };
    const Powertrain off = bigV8(), sport = bigV8(TractionControl::Sport), full = bigV8(TractionControl::Full);
    // Sans antipatinage, la propulsion patine bien au-delà du sommet.
    CHECK(meanSlip(off) > 2.0 * tyrePeakSlip());
    // Le sport vise le sommet ; le complet, 90 % de la force, plus tôt sur la courbe.
    CHECK(tractionSlipTarget(TractionControl::Sport) == doctest::Approx(tyrePeakSlip()));
    CHECK(tractionSlipTarget(TractionControl::Full) < tractionSlipTarget(TractionControl::Sport));
    CHECK(meanSlip(sport) == doctest::Approx(tractionSlipTarget(TractionControl::Sport)).epsilon(0.25));
    CHECK(meanSlip(full) == doctest::Approx(tractionSlipTarget(TractionControl::Full)).epsilon(0.25));
    // Au-delà du sommet, le pneu perd de la force : pied au plancher, tenir le glissement fait gagner du temps, le sport plus
    // que le complet.
    const double tOff = flatOutZeroTo100(off), tSport = flatOutZeroTo100(sport), tFull = flatOutZeroTo100(full);
    MESSAGE("0-100 km/h pied au plancher, V8 7 L propulsion : " << tOff << " s sans, " << tSport << " s sport, " << tFull << " s complet");
    CHECK(tSport < tOff - 0.3);
    CHECK(tFull < tOff);
    CHECK(tSport < tFull);
}

TEST_CASE("pneu : la fiche mesure un essayeur, qui dose la pédale sans antipatinage") {
    const Powertrain off = bigV8(), sport = bigV8(TractionControl::Sport);
    // Pied au plancher, la propulsion patine ; l'essayeur choisit son régime de départ, dose la pédale et passe ses rapports.
    const double flat = flatOutZeroTo100(off);
    const double sheet = measurePerformance(off).zeroTo100S;
    const double sheetSport = measurePerformance(sport).zeroTo100S;
    MESSAGE("V8 7 L : fiche " << sheet << " s, pied au plancher " << flat << " s, fiche avec l'antipatinage sport " << sheetSport << " s");
    // La boîte ne monte plus pendant que les roues patinent : le plancher y est à 0,2 s de l'essayeur, au lieu de 1,9.
    CHECK(sheet < flat - 0.1);
    // Sur cette propulsion de 7 L, un pied humain, qui sent avec 0,2 s de retard, ne fait pas mieux que le calculateur.
    CHECK(sheet > sheetSport);
    // Avec l'antipatinage réglé, la fiche le prend tel quel : pied au plancher, la boîte laissée faire.
    CHECK(sheetSport == doctest::Approx(flatOutZeroTo100(sport)).epsilon(1e-9));
    // Une voiture qui ne patine pas : l'essayeur ne fait que poser le pied au plancher, et retrouve le chiffre d'avant.
    const Powertrain grippy = findPreset("hot_hatch_turbo")->powertrain();
    CHECK(measurePerformance(grippy).zeroTo100S == doctest::Approx(flatOutZeroTo100(grippy)).epsilon(1e-9));
}
