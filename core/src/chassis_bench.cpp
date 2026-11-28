#include "revforge/chassis_bench.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "portable_math.hpp"

namespace revforge {

namespace {

constexpr double kG = 9.81;
// La compacte de docs/vehicule.md, § 3 : masse non suspendue, pneu, ressort, amortisseur (compression et détente),
// course en compression et engagement de la butée.
constexpr double kUnsprungKg = 41.0;
constexpr double kTyreNPerM = 230000.0;
constexpr double kSpringNPerM = 22000.0;
constexpr double kDamperBump = 1029.0;
constexpr double kDamperRebound = 2316.0;
constexpr double kBumpStopFromM = 0.070;
// La butée : la raideur du ressort à l'engagement, dix fois plus vingt millimètres plus loin (brevet DuPont, forme seulement).
constexpr double kBumpLinear = 20000.0;
constexpr double kBumpCubic = 1.5e8;
constexpr double kCgHeightM = 0.55;
constexpr double kTrackM = 1.55;
constexpr double kFrontShare = 0.6;
// Une bosse prise trop vite : 8 cm sur 1,2 m, en sinus carré (supposé, l'ordre d'un ralentisseur court).
constexpr double kBumpHeightM = 0.08;
constexpr double kBumpLengthM = 1.2;
// Les épaisseurs de gomme : l'avant s'use plus vite ; un dixième de millimètre de gauche à droite, pour que les roues ne
// chantent pas à l'unisson (supposé).
constexpr std::array<float, kWheels> kTreadMm{7.2f, 7.3f, 7.8f, 7.9f};

const char* const kNames[kChassisBenchKinds] = {"turn", "lockup", "kerb", "rumble", "gravel_trap", "gravel_road", "grass", "bottoming"};

double smooth(double x) {
    const double t = x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x);
    return t * t * (3.0 - 2.0 * t);
}

double defaultKmh(ChassisBenchKind kind) {
    switch (kind) {
        case ChassisBenchKind::Turn: return 55.0;
        case ChassisBenchKind::LockUp: return 90.0;
        case ChassisBenchKind::Kerb: return 60.0;
        case ChassisBenchKind::RumbleStrip: return 100.0;
        case ChassisBenchKind::GravelTrap: return 80.0;
        case ChassisBenchKind::GravelRoad: return 50.0;
        case ChassisBenchKind::Grass: return 60.0;
        case ChassisBenchKind::Bottoming: return 50.0;
    }
    return 60.0;
}

}  // namespace

const char* chassisBenchName(ChassisBenchKind kind) { return kNames[static_cast<int>(kind)]; }

bool chassisBenchOf(const char* name, ChassisBenchKind& kind) {
    for (int i = 0; i < kChassisBenchKinds; ++i) {
        if (std::strcmp(name, kNames[i]) == 0) {
            kind = static_cast<ChassisBenchKind>(i);
            return true;
        }
    }
    return false;
}

ChassisBench::ChassisBench(ChassisBenchKind kind, const CarAcoustics& car, double kmh, double massKg)
    : kind_(kind), drive_(restingChassis(car)), kmh_(kmh > 0.0 ? kmh : defaultKmh(kind)), massKg_(massKg) {
    wheelbaseM_ = static_cast<double>(drive_.wheels[0].at.x - drive_.wheels[2].at.x);
    if (wheelbaseM_ < 1.0) wheelbaseM_ = 2.6;
    startMs_ = kmh_ / 3.6;
    speedMs_ = startMs_;
    for (int k = 0; k < kWheels; ++k) {
        Corner& c = corners_[static_cast<std::size_t>(k)];
        const double share = k < 2 ? kFrontShare : 1.0 - kFrontShare;
        c.staticN = massKg_ * kG * share * 0.5;
        c.bodyKg = c.staticN / kG - kUnsprungKg;
        ChassisWheel& w = drive_.wheels[static_cast<std::size_t>(k)];
        w.loadN = static_cast<float>(c.staticN);
        w.treadMm = kTreadMm[static_cast<std::size_t>(k)];
        w.unsprungKg = static_cast<float>(kUnsprungKg);
        w.tyreNPerM = static_cast<float>(kTyreNPerM);
        w.springNPerM = static_cast<float>(kSpringNPerM);
        w.damperNsPerM = static_cast<float>(0.5 * (kDamperBump + kDamperRebound));
    }
    drive_.speedMs = static_cast<float>(speedMs_);
}

double ChassisBench::duration() const {
    switch (kind_) {
        case ChassisBenchKind::Turn: return 10.0;
        case ChassisBenchKind::LockUp: return 7.0;
        case ChassisBenchKind::GravelTrap: return 8.0;
        case ChassisBenchKind::Bottoming: return 5.0;
        default: return 7.0;
    }
}

double ChassisBench::groundUnder(int k, double distanceM) const {
    if (kind_ == ChassisBenchKind::Bottoming) {
        // Une bosse en travers de la route.
        const double from = 2.0 * startMs_;
        const double u = (distanceM - from) / kBumpLengthM;
        if (u > 0.0 && u < 1.0) {
            const double s = portable::sin(portable::kPi * u);
            return kBumpHeightM * s * s;
        }
        return 0.0;
    }
    const Ground g = drive_.wheels[static_cast<std::size_t>(k)].ground;
    const Relief& relief = reliefOf(g);
    if (relief.shape == ReliefShape::Flat) return 0.0;
    // Le relief commence et finit sur trois pas, comme le son l'entend : pas de marche à l'entrée ni à la sortie.
    const double from = 2.0 * startMs_;
    const double pitch = 3.0 * static_cast<double>(relief.pitchM);
    const double fade = std::min(std::clamp((distanceM - from) / pitch, 0.0, 1.0), std::clamp((from + 2.0 * startMs_ - distanceM) / pitch, 0.0, 1.0));
    return fade * static_cast<double>(reliefHeightM(relief, distanceM));
}

void ChassisBench::corner(int k, double groundM, double extraLoadN) {
    Corner& c = corners_[static_cast<std::size_t>(k)];
    c.ground = groundM;
    // Le pneu ne tire pas : sa force (en plus de la charge statique et des transferts) ne descend pas sous zéro.
    const double carried = c.staticN + extraLoadN;
    double tyre = kTyreNPerM * (groundM - c.hub);
    if (carried + tyre < 0.0) tyre = -carried;
    const double compression = c.hub - c.body;
    const double rate = c.hubV - c.bodyV;
    const double damper = (rate > 0.0 ? kDamperBump : kDamperRebound) * rate;
    const double into = compression - kBumpStopFromM;
    const double bump = into > 0.0 ? kBumpLinear * into + kBumpCubic * into * into * into : 0.0;
    const double suspension = kSpringNPerM * compression + damper + bump;
    // Semi-implicite, au pas de 1 ms : la roue bat vers 12 Hz, la butée la raidit, tout reste loin de la limite.
    c.hubV += (tyre - suspension) / kUnsprungKg * kDt;
    c.hub += c.hubV * kDt;
    c.bodyV += suspension / c.bodyKg * kDt;
    c.body += c.bodyV * kDt;
    c.bumpN = bump;
    c.tyreN = carried + tyre;
    c.travel = compression;
}

void ChassisBench::step() {
    time_ += kDt;
    const double t = time_;
    double ax = 0.0;   // accélération longitudinale (m/s², négative en freinant)
    double ay = 0.0;   // latérale, vers la gauche : le virage tourne à gauche
    double slipLong = 0.0;
    std::array<double, kWheels> slipLat{};
    std::array<Ground, kWheels> ground{Ground::Asphalt, Ground::Asphalt, Ground::Asphalt, Ground::Asphalt};
    brake_ = 0.0;
    bool locked = false;

    switch (kind_) {
        case ChassisBenchKind::Turn: {
            // On serre le volant : l'accélération latérale monte au plafond du pneu, puis l'avant, et l'arrière, glissent de plus
            // en plus ; la voiture perd un peu de vitesse en frottant, puis on redresse.
            const double grip = t < 8.0 ? smooth((t - 1.0) / 3.0) : 1.0 - smooth((t - 8.0) / 1.5);
            ay = 0.95 * kG * grip;
            const double releasing = t < 8.0 ? 1.0 : 1.0 - smooth((t - 8.0) / 1.5);
            const double front = (2.0 + 10.0 * smooth((t - 2.5) / 4.5)) * releasing;
            const double rear = (1.5 + 7.0 * smooth((t - 4.0) / 4.0)) * releasing;
            ax = t > 2.0 && t < 8.0 ? -(8.0 / 3.6) / 6.0 : 0.0;
            for (int k = 0; k < kWheels; ++k) {
                const double angle = (k < 2 ? front : rear) * portable::kPi / 180.0;
                slipLat[static_cast<std::size_t>(k)] = speedMs_ * portable::sin(angle);
            }
            break;
        }
        case ChassisBenchKind::LockUp:
            if (t > 1.5 && speedMs_ > 0.0) {
                ax = -7.5;
                locked = true;
                brake_ = 1.0;
            } else if (t > 1.5) {
                brake_ = 0.3;
            }
            break;
        case ChassisBenchKind::Kerb:
        case ChassisBenchKind::RumbleStrip: {
            // Les roues gauches montent dessus pendant deux secondes de route, l'arrière un empattement plus tard.
            const Ground on = kind_ == ChassisBenchKind::Kerb ? Ground::Kerb : Ground::RumbleStrip;
            const double from = 2.0 * startMs_;
            for (int k : {0, 2}) {
                const double at = travelledM_ - (k < 2 ? 0.0 : wheelbaseM_);
                if (at > from && at < from + 2.0 * startMs_) ground[static_cast<std::size_t>(k)] = on;
            }
            break;
        }
        case ChassisBenchKind::GravelTrap: {
            // Hors de la piste : le bac freine à lui seul de 0,3 g, le pilote freine aussi, les roues glissent un peu.
            const double from = 2.0 * startMs_;
            for (int k = 0; k < kWheels; ++k) {
                const double at = travelledM_ - (k < 2 ? 0.0 : wheelbaseM_);
                if (at > from) ground[static_cast<std::size_t>(k)] = Ground::GravelTrap;
            }
            if (ground[0] == Ground::GravelTrap && speedMs_ > 0.0) {
                ax = -0.55 * kG;
                brake_ = 0.4;
                slipLong = -std::min(2.0, 0.15 * speedMs_);
            }
            break;
        }
        case ChassisBenchKind::GravelRoad:
            for (int k = 0; k < kWheels; ++k) {
                const double at = travelledM_ - (k < 2 ? 0.0 : wheelbaseM_);
                if (at > 1.0 * startMs_) ground[static_cast<std::size_t>(k)] = Ground::Gravel;
            }
            break;
        case ChassisBenchKind::Grass:
            for (int k : {1, 3}) {
                const double at = travelledM_ - (k < 2 ? 0.0 : wheelbaseM_);
                if (at > 2.0 * startMs_ && at < 5.0 * startMs_) ground[static_cast<std::size_t>(k)] = Ground::Grass;
            }
            break;
        case ChassisBenchKind::Bottoming:
            break;
    }

    speedMs_ += ax * kDt;
    if (speedMs_ < 0.0) speedMs_ = 0.0;
    travelledM_ += speedMs_ * kDt;
    drive_.speedMs = static_cast<float>(speedMs_);

    // Les transferts de charge : en long sur l'empattement, en travers sur la voie (à parts égales entre essieux, supposé).
    const double longitudinal = -massKg_ * ax * kCgHeightM / wheelbaseM_ * 0.5;
    const double lateral = massKg_ * ay * kCgHeightM / kTrackM * 0.5;
    for (int k = 0; k < kWheels; ++k) {
        ChassisWheel& w = drive_.wheels[static_cast<std::size_t>(k)];
        w.ground = ground[static_cast<std::size_t>(k)];
        const double at = travelledM_ - (k < 2 ? 0.0 : wheelbaseM_);
        // Un virage à gauche charge les roues droites (indices impairs).
        const double extra = (k < 2 ? longitudinal : -longitudinal) + (k % 2 == 1 ? lateral : -lateral);
        corner(k, groundUnder(k, at), extra);
        const Corner& c = corners_[static_cast<std::size_t>(k)];
        w.loadN = static_cast<float>(c.tyreN > 0.0 ? c.tyreN : 0.0);
        w.reliefM = at;
        w.travelM = static_cast<float>(c.travel);
        w.bumpStopN = static_cast<float>(c.bumpN);
        // Dans le bac, seules les roues qui y sont glissent un peu ; roues bloquées, toutes glissent à la vitesse de la voiture.
        const double own = kind_ == ChassisBenchKind::GravelTrap && w.ground != Ground::GravelTrap ? 0.0 : slipLong;
        const double sliding = locked ? -speedMs_ : own;
        w.slipLongMs = static_cast<float>(sliding);
        w.slipLatMs = static_cast<float>(slipLat[static_cast<std::size_t>(k)]);
        w.rollMs = static_cast<float>(locked ? 0.0 : speedMs_ + own);
    }
}

}  // namespace revforge
