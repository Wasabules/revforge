#include "revforge/tyre.hpp"

#include "portable_math.hpp"

#include <cmath>

namespace revforge {

// Tout passe par `portable` : la force du pneu revient à chaque pas de `DrivingModel`, et un dernier bit d'écart entre
// plateformes y finirait par décaler un passage de rapport.

namespace {

double curved(double x) { return x - kTyreCurvature * (x - portable::atan(x)); }

/** Le glissement ramené au domaine de l'ajustement : au-delà, la force est celle du bord. */
double ranged(double slipRatio) {
    return slipRatio > kTyreSlipRange ? kTyreSlipRange : (slipRatio < -kTyreSlipRange ? -kTyreSlipRange : slipRatio);
}

}  // namespace

double tyreGradeGrip(TyreGrade grade) {
    switch (grade) {
        // Été : rapport des décélérations d'une même voiture selon ses pneus (BMW 330i, sport auto 11/2020 ; Hyundai Kona, ADAC).
        case TyreGrade::Summer: return 1.12;
        // Sport et semi-slick : tirés du skidpad de coupés et de supercars (Car and Driver), le freinage les vérifie (§ 7).
        case TyreGrade::Sport: return 1.18;
        case TyreGrade::SemiSlick: return 1.30;
        // Un pneu de dragster homologué pour la route, sur un enrobé ordinaire : supposé. Voir « Le pneu » dans docs/modele.md.
        case TyreGrade::Drag: return 1.70;
        // Un slick de circuit, en température : de 1,5 à 1,8 au sommet sur une monoplace (ordre de grandeur, supposé).
        case TyreGrade::Slick: return 1.60;
        case TyreGrade::Touring: break;
    }
    return 1.0;
}

double tyreStiffnessFactor() { return kTyreSlipStiffness / (kTyreShape * kTyreGrip); }

double tyreGripShare(double slipRatio) {
    return portable::sin(kTyreShape * portable::atan(curved(tyreStiffnessFactor() * ranged(slipRatio))));
}

double tyreGripSlope(double slipRatio) {
    if (slipRatio > kTyreSlipRange || slipRatio < -kTyreSlipRange) return 0.0;
    const double b = tyreStiffnessFactor();
    const double x = b * slipRatio;
    const double phi = curved(x);
    const double dPhi = b * (1.0 - kTyreCurvature + kTyreCurvature / (1.0 + x * x));
    return portable::cos(kTyreShape * portable::atan(phi)) * kTyreShape / (1.0 + phi * phi) * dPhi;
}

double tyrePeakSlip() {
    // sin(C · atan(φ)) vaut 1 quand φ = tan(π / 2C) ; φ croît avec Bκ tant que E < 1 : une dichotomie sur Bκ.
    const double angle = portable::kPi / (2.0 * kTyreShape);
    const double wanted = portable::sin(angle) / portable::cos(angle);
    double low = 0.0, high = wanted * 4.0 + 4.0;
    for (int i = 0; i < 80; ++i) {
        const double middle = 0.5 * (low + high);
        (curved(middle) < wanted ? low : high) = middle;
    }
    return 0.5 * (low + high) / tyreStiffnessFactor();
}

double tyreSlipForShare(double share) {
    if (share <= 0.0) return 0.0;
    double low = 0.0, high = tyrePeakSlip();
    if (share >= 1.0) return high;
    // La courbe monte jusqu'au sommet : une dichotomie, au résultat identique partout.
    for (int i = 0; i < 60; ++i) {
        const double middle = 0.5 * (low + high);
        (tyreGripShare(middle) < share ? low : high) = middle;
    }
    return 0.5 * (low + high);
}

double tyreSlipRatio(double wheelMs, double carMs) {
    const double speed = std::fabs(carMs);
    return (wheelMs - carMs) / (speed > kTyreLowSpeedMs ? speed : kTyreLowSpeedMs);
}

TyreContact tyreContact(double peakN, double wheelMs, double carMs) {
    TyreContact c;
    const double speed = std::fabs(carMs);
    const double reference = speed > kTyreLowSpeedMs ? speed : kTyreLowSpeedMs;
    c.slipRatio = (wheelMs - carMs) / reference;
    c.forceN = peakN * tyreGripShare(c.slipRatio);
    const double slope = tyreGripSlope(c.slipRatio);
    c.perWheelMs = slope > 0.0 ? peakN * slope / reference : 0.0;
    return c;
}

}  // namespace revforge
