#include "revforge/cvt.hpp"

#include <algorithm>
#include <cmath>

#include "revforge/consumption.hpp"
#include "revforge/powertrain.hpp"

namespace revforge {

namespace {

constexpr double kPi = 3.141592653589793;

// ── La boîte de référence : Jatco CVT8 de 2013, mesurée au banc par FEV pour l'EPA (« 2013 Nissan Jatco CVT8 Transmission - Test Data Package »,
//    2019-07). Le variateur va de 2,65 à 0,38. ──
/** Couple d'entrée admissible au rapport le plus court (Nm) : la classe de couple du moteur (250 Nm), et ce que le convertisseur y multiplie. */
constexpr double kReferenceLimitNm = 550.0;
// Un entraxe de 171 mm et un plus petit rayon de 32,5 mm : l'ordre de grandeur de ces boîtes (supposé, l'EPA ne les publie pas).
constexpr double kReferenceCenterM = 0.171;
constexpr double kReferenceSmallM = 0.0325;
// Les éléments d'une courroie récente font 1,5 mm (2,2 mm sur les premières, Honda) ; il y en a plusieurs centaines.
constexpr double kElementMm = 1.5;
/** Inertie de la poulie secondaire et de ce qu'elle entraîne (kg·m²) : ce que la boîte mesurée gagne d'inertie à l'entrée quand le rapport s'allonge. */
constexpr double kSecondaryInertia = 0.045;

// Le serrage (bar) : la pression mesurée à la poulie secondaire, ajustée sur les 294 points à 1 bar près (écart type). Un plancher qui suit le rapport,
// puis T/R de la poulie primaire, avec plus de marge aux rapports courts.
constexpr double kClampFloorBar = 5.12;
constexpr double kClampFloorLowBar = 2.0;
constexpr double kClampFloorHighBar = 11.0;
constexpr double kClampPerNmPerM = 3.77e-3;
constexpr double kClampShortMargin = 0.469;
// La ligne est au-dessus de la plus serrée des deux poulies : la primaire dépasse la secondaire d'un bar quand le rapport est long.
constexpr double kLineOverBar = 1.7;
constexpr double kPrimaryOverBar = 1.0;

// La pompe seule, mesurée à 85 °C (13,76 cm³ par tour, 5 à 40 bar, 500 à 5000 tr/min) : 0,11 Nm d'écart type.
constexpr double kPumpNm = 0.676;
constexpr double kPumpNmPerBar = 0.2407;
constexpr double kPumpNmPerOmega2 = 5.23e-6;
// Le reste, une fois la pompe retirée, ajusté sur les mêmes points par des termes tous positifs : 0,74 Nm d'écart type, 1,5 point de rendement.
constexpr double kSpinNm = 0.42;
constexpr double kSpinNmPerSecondary = 0.0075;
// Les anneaux et les éléments ne vont pas à la même vitesse sur deux rayons différents : ils frottent, d'autant plus qu'on les serre.
constexpr double kBeltNmPerBarM = 4.47;

// Les flasques, à 11° (Honda R&D, 31-2) : un déplacement x change le rayon de x / (2·tan 11°).
constexpr double kTwoTanHalfAngle = 0.38876;
// Surfaces des pistons (m²), déduites du serrage mesuré avec un frottement de 0,09 et 30 % de marge (supposés).
constexpr double kPrimaryPistonM2 = 0.0235;
constexpr double kSecondaryPistonM2 = 0.019;
constexpr double kPumpM3PerRad = 13.76e-6 / (2.0 * kPi);
// Au-delà, la pompe ne débite plus davantage (43,8 l/min à 4000 tr/min, 42,4 à 5000).
constexpr double kPumpFullOmega = 4000.0 * kPi / 30.0;
// Ce qu'il en reste pour bouger les poulies, une fois servis la lubrification, l'embrayage et les fuites (supposé).
constexpr double kShiftFlowShare = 0.6;
// La courroie ne change de rayon qu'en tournant (Ide) : sous 500 tr/min de la poulie, d'autant moins vite (seuil supposé).
constexpr double kRollingOmega = 500.0 * kPi / 30.0;

// Le plancher de régime : 1150 tr/min au-dessus de 40 km/h sur la même voiture (EPA, SAE 2016-01-1141), pour un ralenti vers 650 et un régime maximal de 6200.
constexpr double kFloorOfRedline = 0.185;
constexpr double kFloorOfIdle = 1.3;
constexpr double kBelowLimiter = 0.965;

double clampTo(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

double cubeRoot(double v) {
    double x = v > 1.0 ? v : 1.0;
    for (int i = 0; i < 40; ++i) x = (2.0 * x + v / (x * x)) / 3.0;
    return x;
}

/** ln(v), v > 0, sans bibliothèque mathématique : la série de l'argument tangente, après réduction par racines carrées. */
double logOf(double v) {
    double scale = 2.0;
    for (int i = 0; i < 4; ++i) {
        v = std::sqrt(v);
        scale *= 2.0;
    }
    const double y = (v - 1.0) / (v + 1.0);
    const double y2 = y * y;
    return scale * y * (1.0 + y2 * (1.0 / 3.0 + y2 * (1.0 / 5.0 + y2 / 7.0)));
}

double expOf(double v) {
    double x = v / 64.0;
    double sum = 1.0 + x * (1.0 + x * (1.0 / 2.0 + x * (1.0 / 6.0 + x * (1.0 / 24.0 + x / 120.0))));
    for (int i = 0; i < 6; ++i) sum *= sum;
    return sum;
}

/** Longueur de courroie, au second ordre de l'écart des rayons (0,1 % au rapport extrême) : le rayon primaire s'en tire par une racine carrée. */
double beltLength(double centerM, double primary, double secondary) {
    const double gap = secondary - primary;
    return 2.0 * centerM + kPi * (primary + secondary) + gap * gap / centerM;
}

double primaryRadius(double centerM, double lengthM, double ratio) {
    const double a = (ratio - 1.0) * (ratio - 1.0) / centerM;
    const double b = kPi * (1.0 + ratio);
    const double c = lengthM - 2.0 * centerM;
    // La forme qui ne perd rien quand les deux rayons sont égaux.
    return 2.0 * c / (b + std::sqrt(b * b + 4.0 * a * c));
}

/** La boîte de référence, à ce rapport : ses rayons ne dépendent que de lui. */
CvtRadii referenceRadii(double ratio) {
    constexpr double kLow = 2.65;
    const double length = beltLength(kReferenceCenterM, kReferenceSmallM, kReferenceSmallM * kLow);
    const double primary = primaryRadius(kReferenceCenterM, length, ratio);
    return {primary, primary * ratio};
}

}  // namespace

CvtSpec designCvt(double low, double high, int steps, double limitNm) {
    CvtSpec spec;
    spec.fitted = true;
    spec.low = low;
    spec.high = high;
    spec.steps = steps;
    spec.scale = limitNm / kReferenceLimitNm;
    // Le couple passe comme le cube des dimensions : la force suit la surface des pistons, le bras de levier la longueur.
    const double size = cubeRoot(spec.scale);
    const double length = beltLength(kReferenceCenterM, kReferenceSmallM, kReferenceSmallM * 2.65);
    spec.centerMm = kReferenceCenterM * size * 1000.0;
    spec.beltMm = length * size * 1000.0;
    spec.elementMm = kElementMm * (size > 1.2 ? 1.2 : 1.0);
    spec.elements = static_cast<int>(spec.beltMm / spec.elementMm);
    spec.secondaryInertia = kSecondaryInertia * spec.scale;
    return spec;
}

CvtRadii cvtRadii(const CvtSpec& spec, double ratio) {
    CvtRadii radii = referenceRadii(ratio);
    const double size = spec.centerMm * 1e-3 / kReferenceCenterM;
    radii.primary *= size;
    radii.secondary *= size;
    return radii;
}

double cvtStepRatio(const CvtSpec& spec, int step) {
    if (step <= 1 || spec.steps < 2) return spec.low;
    if (step >= spec.steps) return spec.high;
    return spec.low * expOf(logOf(spec.high / spec.low) * (step - 1) / (spec.steps - 1));
}

double cvtClampBar(const CvtSpec& spec, double ratio, double torqueNm) {
    // i^1,19, la pente mesurée du plancher.
    const double root = std::sqrt(std::sqrt(ratio));
    const double floor = clampTo(kClampFloorBar * ratio * std::sqrt(root * std::sqrt(root)), kClampFloorLowBar, kClampFloorHighBar);
    const double margin = 1.0 + kClampShortMargin * clampTo((ratio - 1.0) / 0.9, 0.0, 1.0);
    const double load = kClampPerNmPerM * std::fabs(torqueNm) / spec.scale / referenceRadii(ratio).primary * margin;
    return std::max(floor, load);
}

double cvtLossNm(const CvtSpec& spec, double ratio, double torqueNm, double primaryOmega) {
    const double clamp = cvtClampBar(spec, ratio, torqueNm);
    const double line = clamp + kLineOverBar + kPrimaryOverBar * clampTo((1.0 - ratio) / 0.3, 0.0, 1.0);
    const CvtRadii radii = referenceRadii(ratio);
    const double pump = kPumpNm + kPumpNmPerBar * line + kPumpNmPerOmega2 * primaryOmega * primaryOmega;
    const double spin = kSpinNm + kSpinNmPerSecondary * primaryOmega / ratio;
    const double belt = kBeltNmPerBarM * clamp * std::fabs(radii.secondary - radii.primary);
    return spec.scale * (pump + spin + belt);
}

double cvtCapacityNm(const CvtSpec& spec, double limitNm, double ratio) {
    return limitNm * referenceRadii(ratio).primary / referenceRadii(spec.low).primary;
}

double cvtShiftRate(const CvtSpec& spec, double ratio, bool shorter, double engineOmega, double primaryOmega) {
    static_cast<void>(spec);
    // Débit, puis course du piston, puis rayon : à toutes les tailles, les mêmes parts.
    const double flow = kShiftFlowShare * kPumpM3PerRad * clampTo(engineOmega, 0.0, kPumpFullOmega) * clampTo(primaryOmega / kRollingOmega, 0.0, 1.0);
    constexpr double kNear = 0.01;
    const CvtRadii here = referenceRadii(ratio);
    const CvtRadii next = referenceRadii(ratio * (1.0 + kNear));
    // Vers le court, c'est la poulie secondaire qui se ferme ; vers le long, la primaire.
    const double metres = shorter ? std::fabs(next.secondary - here.secondary) : std::fabs(next.primary - here.primary);
    const double radial = flow / ((shorter ? kSecondaryPistonM2 : kPrimaryPistonM2) * kTwoTanHalfAngle);
    return kNear * radial / std::max(metres, 1e-6);
}

double CvtLine::rpmFor(double watts) const {
    const double at = clampTo(watts / peakW, 0.0, 1.0) * (kPoints - 1);
    const int low = std::min(static_cast<int>(at), kPoints - 2);
    const double share = at - low;
    return rpm[static_cast<std::size_t>(low)] * (1.0 - share) + rpm[static_cast<std::size_t>(low + 1)] * share;
}

double CvtLine::availableAt(double rpmLimit) const {
    // Sous le plancher, la puissance suit à peu près le régime : c'est le convertisseur qui travaille.
    if (rpmLimit <= floorRpm) return availableW[0] * std::max(rpmLimit, 0.0) / floorRpm;
    const double at = clampTo((rpmLimit - floorRpm) / std::max(topRpm - floorRpm, 1.0), 0.0, 1.0) * (kPoints - 1);
    const int low = std::min(static_cast<int>(at), kPoints - 2);
    const double share = at - low;
    return availableW[static_cast<std::size_t>(low)] * (1.0 - share) + availableW[static_cast<std::size_t>(low + 1)] * share;
}

CvtLine cvtLineOf(const Powertrain& p, const ConsumptionModel& consumption, double limiterRpm) {
    CvtLine line;
    const PowerSummary peak = powerSummary(p);
    // Un moteur qui donne le plus au rupteur se tient juste dessous, là où une autre boîte passerait le rapport.
    const double redline = kBelowLimiter * std::min(redlineRpmOf(p), limiterRpm);
    line.floorRpm = std::max(kFloorOfIdle * idleRpmOf(p), kFloorOfRedline * redline);
    line.topRpm = clampTo(peak.peakPowerRpm, line.floorRpm * 1.2, redline);
    // Le moteur, régime par régime : son couple au frein, ses frottements, sa pleine charge.
    constexpr int kSpeeds = 65;
    std::array<double, kSpeeds> speed{}, torque{}, friction{}, gross{};
    for (int i = 0; i < kSpeeds; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        speed[k] = line.floorRpm + (line.topRpm - line.floorRpm) * i / (kSpeeds - 1);
        torque[k] = std::max(torqueCurveNm(p, speed[k]), 0.0);
        friction[k] = frictionTorqueNm(p, speed[k]);
        gross[k] = torque[k] + friction[k];
    }
    double best = 1.0;
    for (int i = 0; i < CvtLine::kPoints; ++i) {
        const std::size_t k = static_cast<std::size_t>(i * (kSpeeds - 1) / (CvtLine::kPoints - 1));
        best = std::max(best, torque[k] * speed[k] * kPi / 30.0);
        line.availableW[static_cast<std::size_t>(i)] = best;
    }
    line.peakW = best;
    double before = line.floorRpm;
    for (int i = 0; i < CvtLine::kPoints; ++i) {
        const double watts = line.peakW * i / (CvtLine::kPoints - 1);
        double chosen = line.topRpm;
        double least = 1e300;
        for (std::size_t k = 0; k < static_cast<std::size_t>(kSpeeds); ++k) {
            const double brake = watts / (speed[k] * kPi / 30.0);
            if (brake > torque[k]) continue;
            const double fuel = consumption.fuelGps(speed[k], brake, friction[k], gross[k]);
            if (fuel < least) {
                least = fuel;
                chosen = speed[k];
            }
        }
        // Plus on demande, plus le moteur tourne : une boîte qui redescendrait en appuyant serait incompréhensible.
        before = std::max(before, chosen);
        line.rpm[static_cast<std::size_t>(i)] = before;
    }
    return line;
}

}  // namespace revforge
