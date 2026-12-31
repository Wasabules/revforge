#include "revforge/roller_variator.hpp"

#include <algorithm>
#include <cmath>

#include "portable_math.hpp"

namespace revforge {

namespace {

constexpr double kPi = 3.141592653589793;
constexpr double kPerRpm = kPi / 30.0;

// ── La courroie de référence : celle d'un scooter de 49 cm³ et 3,5 kW, mesurée par Łatas et Kot (2023) : 17,5 × 765 mm, 0,13 kg/m, raideur de flexion
//    8,99·10⁻³ N·m², 255 mm entre les poulies. Le couple de ce moteur : 5 Nm. ──
constexpr double kReferenceNm = 5.0;
constexpr double kReferenceCenterM = 0.255;
constexpr double kReferenceBeltM = 0.765;
constexpr double kReferenceWidthMm = 17.5;
constexpr double kReferenceKgPerM = 0.13;
constexpr double kReferenceBendNm2 = 8.99e-3;
// Le pas des crans, sous la courroie : l'ordre de grandeur de ces courroies (supposé).
constexpr double kReferenceCogMm = 9.0;
// Des flasques à 15° de part et d'autre (Honda R&D, 17-1).
constexpr double kTanHalfAngle = 0.26794919243112270;
// Le frottement dans la gorge : μ/sin 15°, avec 0,26 de caoutchouc sur acier (supposé).
constexpr double kGripPerRad = 1.0;

// ── Ce que la courroie dissipe ──
// Un même coefficient rend les 500, 750 et 1000 W mesurés à 3150, 4560 et 6000 tr/min (Łatas et Kot) : la part de la tension qui se perd à entrer dans la
// gorge et à en sortir.
constexpr double kWedgeLoss = 0.122;
// La part de l'énergie de flexion qui ne revient pas (supposée).
constexpr double kBendLoss = 0.5;
// Elle glisse de 8 % au rapport court et de 2 % au long, à pleine charge (Honda R&D, 17-1) : la puissance 3/2 de l'arc utile rend les deux.
constexpr double kCreep = 0.118;

// ── Le dimensionnement ──
// La marge avant que la courroie glisse, et la part de la came dans la poussée au rapport le plus court (supposées).
constexpr double kSlipMargin = 1.3;
constexpr double kCamShare = 0.5;
// Le ressort de la poulie menée, comprimé par la courroie qui y descend (supposé).
constexpr double kSpringRise = 1.6;
// Les galets roulent de 27 à 39,5 mm de l'axe, sur la taille de référence (supposé) : leur masse s'en déduit par l'énergie.
constexpr double kRollerInnerM = 0.027;
constexpr double kRollerOuterM = 0.0395;
constexpr int kRollers = 6;
// Inerties de la poulie menée avec ses masselottes, et de la cloche, sur la taille de référence (supposées : 1,2 kg sur 50 mm, 0,6 kg sur 45, 0,5 kg sur 55).
constexpr double kSecondaryInertia = 2.7e-3;
constexpr double kDrumInertia = 1.5e-3;
// L'embrayage prend à cette part du régime de puissance (3200 ± 300 tr/min sur un scooter de série), et passe tout le couple à mi-chemin de ce régime (supposé).
constexpr double kClutchInShare = 0.44;
constexpr double kClutchInOverIdle = 1.5;
constexpr double kClutchFullShare = 0.5;

double clampTo(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

/** L'écart des rayons (menée moins menante) que laisse la longueur de la courroie, au second ordre. */
double gapFor(double centerM, double beltM, double primary) {
    const double k = 4.0 * (2.0 * kPi * primary + 2.0 * centerM - beltM) / centerM;
    return 0.5 * centerM * (std::sqrt(std::max(kPi * kPi - k, 0.0)) - kPi);
}

/** L'arc embrassé (rad) sur la poulie menante ; l'autre a le reste du tour. */
double primaryArc(double centerM, const CvtRadii& radii) { return kPi - 2.0 * portable::asin(clampTo((radii.secondary - radii.primary) / centerM, -0.99, 0.99)); }

/**
 * Le brin mou, pour une poulie serrée par `thrustN` autour de laquelle la courroie passe l'effort `pullN`. L'arc a deux parties : l'une au repos, à la
 * tension du brin qui y entre, l'autre où elle change (Euler) ; la poussée porte les deux.
 */
double slackFor(double thrustN, double arc, double pullN) {
    const double held = 2.0 * kTanHalfAngle * thrustN;
    const double upper = held / arc;
    if (pullN <= 0.0) return upper;
    const double lower = pullN / (portable::exp(kGripPerRad * arc) - 1.0);
    if (upper <= lower) return lower;
    double low = lower, high = upper;
    for (int i = 0; i < 24; ++i) {
        const double t = 0.5 * (low + high);
        const double working = portable::log(1.0 + pullN / t) / kGripPerRad;
        (t * (arc - working) + pullN / kGripPerRad < held ? low : high) = t;
    }
    return 0.5 * (low + high);
}

double secondaryThrustN(const RollerSpec& spec, double travelM, double ratio, double torqueNm) {
    // La came ne serre que quand le moteur tire. En frein moteur, il ne reste que le ressort.
    return spec.springN + spec.springNPerM * travelM + spec.camNPerNm * std::max(torqueNm, 0.0) * ratio;
}

RollerBelt beltAt(const RollerSpec& spec, double ratio, double travelM, double torqueNm) {
    RollerBelt belt;
    const CvtRadii radii = rollerRadii(spec, ratio);
    const double arc1 = primaryArc(spec.centerMm * 1e-3, radii);
    const double arc2 = 2.0 * kPi - arc1;
    const double pull = std::fabs(torqueNm) / radii.primary;
    const double thrust2 = secondaryThrustN(spec, travelM, ratio, torqueNm);
    const double slack = slackFor(thrust2, arc2, pull);
    const double working = pull > 0.0 ? portable::log(1.0 + pull / slack) / kGripPerRad : 0.0;
    belt.slackN = slack;
    belt.tightN = slack + pull;
    // Le brin qui entre sur la poulie menante est le tendu quand le moteur tire, le mou quand il retient.
    const double entering = torqueNm >= 0.0 ? belt.tightN : belt.slackN;
    belt.thrustN = (entering * std::max(arc1 - working, 0.0) + pull / kGripPerRad) / (2.0 * kTanHalfAngle);
    belt.arcShare = clampTo(working / std::min(arc1, arc2), 0.0, 1.0);
    return belt;
}

double rampAt(const RollerSpec& spec, double travelM) {
    const double at = clampTo(travelM / spec.travelM, 0.0, 1.0) * (RollerSpec::kRampPoints - 1);
    const int low = std::min(static_cast<int>(at), RollerSpec::kRampPoints - 2);
    const double share = at - low;
    return spec.rampM[static_cast<std::size_t>(low)] * (1.0 - share) + spec.rampM[static_cast<std::size_t>(low + 1)] * share;
}

}  // namespace

CvtRadii rollerRadii(const RollerSpec& spec, double ratio) {
    // La longueur de la courroie, comme sur une CVT : 2c + π(r₁ + r₂) + (r₂ − r₁)²/c.
    const double center = spec.centerMm * 1e-3;
    const double a = (ratio - 1.0) * (ratio - 1.0) / center;
    const double b = kPi * (1.0 + ratio);
    const double c = spec.beltMm * 1e-3 - 2.0 * center;
    const double primary = 2.0 * c / (b + std::sqrt(b * b + 4.0 * a * c));
    return {primary, primary * ratio};
}

double rollerTravelAt(const RollerSpec& spec, double ratio) {
    return 2.0 * kTanHalfAngle * (rollerRadii(spec, ratio).primary - rollerRadii(spec, spec.low).primary);
}

double rollerRatioAt(const RollerSpec& spec, double travelM) {
    const double primary = rollerRadii(spec, spec.low).primary + travelM / (2.0 * kTanHalfAngle);
    return clampTo(1.0 + gapFor(spec.centerMm * 1e-3, spec.beltMm * 1e-3, primary) / primary, spec.high, spec.low);
}

RollerSpec designRollers(const GearboxConfig& config, double low, double high, double torqueNm, double topTorqueNm, double topRpm, double idleRpm) {
    RollerSpec spec;
    spec.fitted = true;
    spec.low = low;
    spec.high = high;
    // D'un 50 à un 250, la courroie grandit moins vite que le couple : 17,5, 22,5 puis 23 mm de large. La racine quatrième passe entre les trois.
    const double size = std::sqrt(std::sqrt(std::max(torqueNm, 0.5) / kReferenceNm));
    spec.size = size;
    spec.centerMm = kReferenceCenterM * size * 1000.0;
    spec.beltMm = kReferenceBeltM * size * 1000.0;
    spec.beltWidthMm = kReferenceWidthMm * size;
    spec.beltKgPerM = kReferenceKgPerM * size * size;
    spec.cogMm = kReferenceCogMm * size;
    spec.cogs = static_cast<int>(spec.beltMm / spec.cogMm + 0.5);
    spec.travelM = rollerTravelAt(spec, high);
    const double size5 = size * size * size * size * size;
    spec.secondaryInertia = kSecondaryInertia * size5;
    spec.drumInertia = kDrumInertia * size5;

    // ── Le ressort et la came : au rapport le plus court, à plein couple, la courroie garde sa marge avant de glisser ──
    const CvtRadii radii = rollerRadii(spec, low);
    const double arc1 = primaryArc(spec.centerMm * 1e-3, radii);
    const double arc2 = 2.0 * kPi - arc1;
    const double pull = torqueNm / radii.primary;
    const double slack = pull / (portable::exp(kGripPerRad * arc1 / kSlipMargin) - 1.0);
    const double working = portable::log(1.0 + pull / slack) / kGripPerRad;
    const double thrust = (slack * (arc2 - working) + pull / kGripPerRad) / (2.0 * kTanHalfAngle);
    spec.camNPerNm = kCamShare * thrust / (torqueNm * low);
    const double stockSpring = (1.0 - kCamShare) * thrust;
    spec.springN = stockSpring;
    spec.springNPerM = (kSpringRise - 1.0) * stockSpring / spec.travelM;

    // ── Les galets d'origine : la rampe est taillée pour que, moteur à sa puissance maximale, ils tiennent le même régime à tous les rapports. Leur masse
    //    vient de l'énergie : ½·M·ω²·(R₁² − R₀²) est le travail de la poussée sur toute la course. ──
    const double omega = std::max(topRpm, 1000.0) * kPerRpm;
    std::array<double, RollerSpec::kRampPoints> needed{};
    double work = 0.0;
    for (int i = 0; i < RollerSpec::kRampPoints; ++i) {
        const double travel = spec.travelM * i / (RollerSpec::kRampPoints - 1);
        needed[static_cast<std::size_t>(i)] = beltAt(spec, rollerRatioAt(spec, travel), travel, topTorqueNm).thrustN;
        const double end = i == 0 || i == RollerSpec::kRampPoints - 1 ? 0.5 : 1.0;
        work += end * needed[static_cast<std::size_t>(i)] * spec.travelM / (RollerSpec::kRampPoints - 1);
    }
    const double inner = kRollerInnerM * size;
    const double outer = kRollerOuterM * size;
    const double stockKg = 2.0 * work / (omega * omega * (outer * outer - inner * inner));
    for (int i = 0; i < RollerSpec::kRampPoints; ++i) spec.rampM[static_cast<std::size_t>(i)] = needed[static_cast<std::size_t>(i)] / (stockKg * omega * omega);
    spec.rollers = kRollers;
    spec.stockRollerG = stockKg * 1000.0 / kRollers;
    spec.rollerG = config.rollerG > 0.0f ? static_cast<double>(config.rollerG) : spec.stockRollerG;

    // Un autre ressort se monte à la place : la came, la rampe et les galets restent.
    if (config.contraSpring > 0.0f) {
        const double share = static_cast<double>(config.contraSpring) / 100.0;
        spec.springN *= share;
        spec.springNPerM *= share;
    }

    // ── L'embrayage : C·(ω² − ω₀²) à la poulie menée ──
    const double stockIn = std::max(kClutchInShare * topRpm, kClutchInOverIdle * idleRpm);
    spec.stockClutchInRpm = stockIn;
    spec.clutchInRpm = config.clutchInRpm > 0.0f ? std::max(static_cast<double>(config.clutchInRpm), 1.15 * idleRpm) : stockIn;
    const double in = stockIn * kPerRpm / low;
    const double full = (stockIn + kClutchFullShare * std::max(topRpm - stockIn, 500.0)) * kPerRpm / low;
    // Des ressorts plus durs retardent la prise ; les masselottes, elles, restent les mêmes.
    spec.clutchNmPerRad2 = torqueNm * low / (full * full - in * in);
    spec.clutchInOmega = spec.clutchInRpm * kPerRpm / low;
    return spec;
}

RollerBelt rollerBelt(const RollerSpec& spec, double ratio, double torqueNm) { return beltAt(spec, ratio, rollerTravelAt(spec, ratio), torqueNm); }

double rollerThrustN(const RollerSpec& spec, double travelM, double omega) {
    // L'énergie des galets : leur poussée sur la course est M·ω²·R·dR/dx, et la rampe donne R·dR/dx.
    return spec.rollers * spec.rollerG * 1e-3 * omega * omega * rampAt(spec, travelM);
}

double rollerBalanceRpm(const RollerSpec& spec, double ratio, double torqueNm) {
    const double travel = rollerTravelAt(spec, ratio);
    const double perOmega2 = rollerThrustN(spec, travel, 1.0);
    return std::sqrt(beltAt(spec, ratio, travel, torqueNm).thrustN / std::max(perOmega2, 1e-9)) / kPerRpm;
}

double rollerLossNm(const RollerSpec& spec, double ratio, const RollerBelt& belt) {
    const CvtRadii radii = rollerRadii(spec, ratio);
    const double size2 = spec.size * spec.size;
    const double bend = kBendLoss * kReferenceBendNm2 * size2 * size2 * (1.0 / (radii.primary * radii.primary) + 1.0 / (radii.secondary * radii.secondary));
    return radii.primary * (kWedgeLoss * (belt.tightN + belt.slackN) + bend);
}

double rollerCreep(const RollerBelt& belt) { return kCreep * belt.arcShare * std::sqrt(belt.arcShare); }

double rollerCapacityNm(const RollerSpec& spec, double limitNm, double ratio) {
    return limitNm * rollerRadii(spec, ratio).primary / rollerRadii(spec, spec.low).primary;
}

double rollerClutchNm(const RollerSpec& spec, double secondaryOmega) {
    return spec.clutchNmPerRad2 * std::max(secondaryOmega * secondaryOmega - spec.clutchInOmega * spec.clutchInOmega, 0.0);
}

}  // namespace revforge
