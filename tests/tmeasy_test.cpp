#include <algorithm>
#include <cmath>

#include "doctest.h"
#include "portable_math.hpp"
#include "revforge/tmeasy.hpp"

using namespace revforge;

// Le pneu de la brique véhicule (tmeasy.hpp) face aux valeurs de l'étude docs/vehicule.md, § 2 : le jeu recommandé, tiré de
// l'exemple TNO MF 6.1 205/60R15 (calculé), de Chrono et de Rill.

namespace {

constexpr double kDeg = portable::kPi / 180.0;

/** La pente à l'origine en dérive (N/rad), par une petite dérive. */
double corneringStiffness(const TmeasySpec& spec, double load) {
    const double sy = 1e-5;
    return tmeasySteady(spec, load, 0.0, sy, 1.0).fy / sy;
}

/** Le sommet en travers, et la dérive où il tombe (rad). */
void lateralPeak(const TmeasySpec& spec, double load, double& peak, double& angle) {
    peak = 0.0;
    angle = 0.0;
    for (int i = 1; i <= 4000; ++i) {
        const double a = i * 0.005 * kDeg;
        const double f = tmeasySteady(spec, load, 0.0, portable::tan(a), 1.0).fy;
        if (f > peak) {
            peak = f;
            angle = a;
        }
    }
}

}  // namespace

TEST_CASE("TMeasy : en long, la pente, le sommet et le glissement franc du jeu recommandé") {
    const TmeasySpec spec;
    const double load = 4000.0;
    CHECK(tmeasySteady(spec, load, 1e-5, 0.0, 1.0).fx / 1e-5 == doctest::Approx(21.7 * load).epsilon(1e-3));
    double peak = 0.0, at = 0.0;
    for (int i = 1; i < 2000; ++i) {
        const double s = i * 0.0005;
        const double f = tmeasySteady(spec, load, s, 0.0, 1.0).fx;
        if (f > peak) peak = f, at = s;
    }
    CHECK(peak == doctest::Approx(1.04 * load).epsilon(1e-4));
    CHECK(at == doctest::Approx(0.12).epsilon(0.01));
    CHECK(tmeasySteady(spec, load, 0.6, 0.0, 1.0).fx == doctest::Approx(0.74 * load).epsilon(1e-9));
    // Roue bloquée : s_x → −∞, la force reste au glissement franc.
    CHECK(tmeasySteady(spec, load, -1e4, 0.0, 1.0).fx == doctest::Approx(-0.74 * load).epsilon(1e-9));
}

TEST_CASE("TMeasy : en dérive, C_α et μ_y suivent la charge comme le pneu de TNO") {
    const TmeasySpec spec;
    // TNO, calculé (docs/vehicule.md, § 2) : C_α de 32,9 / 53,4 / 60,8 / 60,6 kN/rad à 2 / 4 / 6 / 8 kN ; μ_y 0,878 à 4 kN et 0,814 à
    // 8 kN ; sommet à 9,0° et 12,8°.
    CHECK(corneringStiffness(spec, 2000.0) == doctest::Approx(32900.0).epsilon(0.03));
    CHECK(corneringStiffness(spec, 4000.0) == doctest::Approx(53400.0).epsilon(0.01));
    CHECK(corneringStiffness(spec, 6000.0) == doctest::Approx(60800.0).epsilon(0.04));
    CHECK(corneringStiffness(spec, 8000.0) == doctest::Approx(60600.0).epsilon(0.01));
    double peak = 0.0, angle = 0.0;
    lateralPeak(spec, 4000.0, peak, angle);
    CHECK(peak / 4000.0 == doctest::Approx(0.88).epsilon(0.005));
    CHECK(angle / kDeg == doctest::Approx(9.0).epsilon(0.03));
    lateralPeak(spec, 8000.0, peak, angle);
    CHECK(peak / 8000.0 == doctest::Approx(0.81).epsilon(0.005));
    CHECK(angle / kDeg == doctest::Approx(12.8).epsilon(0.03));
    // C_α plafonne vers 6 kN : au-delà de 2·F_N, la valeur par newton de 2·F_N (supposé), sans redescendre.
    CHECK(corneringStiffness(spec, 12000.0) > corneringStiffness(spec, 8000.0));
}

TEST_CASE("TMeasy : en glissement combiné, la force reste dans l'ellipse des sommets") {
    const TmeasySpec spec;
    const double load = 4000.0;
    double worst = 0.0;
    for (int i = -40; i <= 40; ++i) {
        for (int j = -40; j <= 40; ++j) {
            const TmeasySteady s = tmeasySteady(spec, load, i * 0.01, j * 0.02, 1.0);
            const double u = std::sqrt((s.fx / s.peakX) * (s.fx / s.peakX) + (s.fy / s.peakY) * (s.fy / s.peakY));
            worst = std::max(worst, u);
        }
    }
    // Le sommet combiné de TMeasy, F_M(φ) = √((F_xM·cos φ)² + (F_yM·sin φ)²), déborde à peine de l'ellipse des deux sommets.
    CHECK(worst <= 1.02);
    // Freiner en virage retire de la force latérale : à 5° de dérive, s_x = −0,1 fait perdre une bonne part de F_y.
    const double pure = tmeasySteady(spec, load, 0.0, portable::tan(5.0 * kDeg), 1.0).fy;
    const double braked = tmeasySteady(spec, load, -0.1, portable::tan(5.0 * kDeg), 1.0).fy;
    CHECK(braked < 0.8 * pure);
}

TEST_CASE("TMeasy : le revêtement mutiplie le sommet sans toucher à la pente") {
    const TmeasySpec spec;
    const double load = 4000.0;
    CHECK(tmeasySteady(spec, load, 1e-6, 0.0, 0.45).fx == doctest::Approx(tmeasySteady(spec, load, 1e-6, 0.0, 1.0).fx).epsilon(1e-3));
    double peak = 0.0;
    for (int i = 1; i < 2000; ++i) peak = std::max(peak, tmeasySteady(spec, load, i * 0.0005, 0.0, 0.45).fx);
    CHECK(peak == doctest::Approx(0.45 * 1.04 * load).epsilon(1e-3));
}

TEST_CASE("TMeasy : la chasse pneumatique, le moment d'autoalignement et la résistance au roulement") {
    TmeasySpec spec;
    spec.verticalNPerM = 210000.0;
    spec.radiusM = 0.3135;
    // TNO : 28 mm de chasse à 0,5° sous 4 kN (calculé).
    CHECK(tmeasyTrailM(spec, 4000.0, portable::tan(0.5 * kDeg)) == doctest::Approx(0.028).epsilon(0.1));
    // Elle s'annule avant le sommet de F_y, puis s'inverse, puis s'éteint.
    CHECK(tmeasyTrailM(spec, 4000.0, 0.16) == doctest::Approx(0.0).epsilon(1e-9));
    CHECK(tmeasyTrailM(spec, 4000.0, 0.3) < 0.0);
    CHECK(tmeasyTrailM(spec, 4000.0, 1.2) == 0.0);
    // Pauwelussen : 0,0095 à 80 km/h, 0,0090 à 50 km/h, 0,0110 à 130 km/h (docs/vehicule.md, § 2).
    CHECK(tmeasyRolling(spec, 80.0 / 3.6) == doctest::Approx(0.0095).epsilon(0.01));
    CHECK(tmeasyRolling(spec, 50.0 / 3.6) == doctest::Approx(0.0090).epsilon(0.01));
    CHECK(tmeasyRolling(spec, 130.0 / 3.6) == doctest::Approx(0.0110).epsilon(0.02));
}

TEST_CASE("TMeasy : la carcasse établit la force latérale sur sa longueur de relaxation") {
    // Rill : ≈ dF_y0/c_y = 0,30 m à faible dérive (53,2 kN/rad sur 180 kN/m), plus d_y·v/c_y.
    const TmeasySpec spec;
    const double v = 20.0;
    const double dt = 0.001;
    const double slipAngle = 1.0 * kDeg;
    TyreCarcass carcass;
    TyreContactInput in;
    in.loadN = 4000.0;
    in.vx = v;
    in.vy = -v * portable::tan(slipAngle);
    in.rollingMs = v;
    const double steady = tmeasySteady(spec, in.loadN, 0.0, -in.vy / (v + spec.referenceSpeedMs), 1.0).fy;
    double distance = -1.0;
    for (int i = 1; i <= 2000; ++i) {
        const TyreSubstep s = tyreSubstep(spec, carcass, in, dt);
        commitTyre(spec, carcass, s, v, s.forceX, false, dt);
        if (distance < 0.0 && s.forceY >= (1.0 - std::exp(-1.0)) * steady) distance = i * dt * v;
    }
    const double expected = 53200.0 / 180000.0 + 250.0 * v / 180000.0;
    MESSAGE("relaxation : " << distance << " m (attendu " << expected << " m)");
    CHECK(distance == doctest::Approx(expected).epsilon(0.15));
}

TEST_CASE("TMeasy : à l'arrêt, la carcasse tient sa force (variante d'arrêt), et sans elle le pneu glisse lentement") {
    // Une masse de 300 kg tenue par un pneu dont la roue est bloquée, poussée par 1 kN : le pneu doit la tenir sans qu'elle glisse.
    // Contre-épreuve : avec v_N dans le terme de transport (le modèle de base de Rill), la force se détend et la masse rampe.
    auto creep = [](bool standstill) {
        const TmeasySpec spec;
        const double mass = 300.0, push = 1000.0, dt = 0.001;
        TyreCarcass carcass;
        double v = 0.0, x = 0.0;
        double moved = 0.0;
        for (int i = 0; i < 60000; ++i) {
            TyreContactInput in;
            in.loadN = 3000.0;
            in.vx = v;
            in.rollingMs = 0.0;
            TyreSubstep s = tyreSubstep(spec, carcass, in, dt);
            if (!standstill) {
                // Le transport garde v_N : la carcasse se détend comme dans le modèle de base.
                const double vStar = spec.referenceSpeedMs;
                const double f = s.steady.perSlipX;
                s.rateX = (-f * v - vStar * spec.carcassX * carcass.x) / (vStar * spec.dampingX + f);
                s.forceX = spec.carcassX * carcass.x + (spec.carcassX * dt + spec.dampingX) * s.rateX;
            }
            const double fx = s.forceX;
            commitTyre(spec, carcass, s, 0.0, fx, false, dt);
            v += (push + fx) / mass * dt;
            x += v * dt;
            if (i == 9999) moved = x;
        }
        return x - moved;
    };
    const double held = creep(true);
    const double base = creep(false);
    MESSAGE("glissement en 50 s : variante d'arrêt " << held * 1000.0 << " mm, modèle de base " << base * 1000.0 << " mm");
    CHECK(std::fabs(held) < 1e-3);
    CHECK(std::fabs(base) > 1e-3);
}

TEST_CASE("TMeasy : roue bloquée à 20 m/s, la force reste celle du glissement franc") {
    const TmeasySpec spec;
    TyreCarcass carcass;
    TyreContactInput in;
    in.loadN = 4000.0;
    in.vx = 20.0;
    in.rollingMs = 0.0;
    TyreSubstep s;
    for (int i = 0; i < 500; ++i) {
        s = tyreSubstep(spec, carcass, in, 0.001);
        const double fx = std::max(-s.limitX, std::min(s.limitX, s.forceX));
        commitTyre(spec, carcass, s, 0.0, fx, std::fabs(s.forceX) >= s.limitX, 0.001);
    }
    CHECK(s.forceX <= -0.74 * 4000.0 * 0.999);
    CHECK(std::fabs(std::max(-s.limitX, std::min(s.limitX, s.forceX))) == doctest::Approx(0.74 * 4000.0).epsilon(1e-6));
}
