#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

#include "doctest.h"
#include "portable_math.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/steering_assist.hpp"
#include "revforge/vehicle.hpp"

using namespace revforge;

// Ce que sent un conducteur ordinaire : la caisse qui se calme (pompage, roulis, tangage, bosse, dos d'âne, arrêt), et ce que donnent une
// touche ou un stick. Les essais de validation (vehicule_test.cpp) mesurent la voiture à la limite ; aucun ne voyait une caisse qui
// rebondit, ni un pneu qui glisse au moindre virage. Voir « Ce que sent le conducteur » dans docs/modele.md.

namespace {

constexpr double kG = 9.81;
constexpr double kDeg = portable::kPi / 180.0;
const Body kBodies[] = {Body::City, Body::Compact, Body::Coupe, Body::Supercar, Body::Van, Body::Retro, Body::Sedan};
const char* const kBodyNames[] = {"citadine", "compacte", "coupé", "supercar", "fourgon", "années 80", "berline"};

/** La voiture d'une carrosserie, à la masse de référence de l'étude (comme vehicule_test.cpp). */
Powertrain bodyCar(Body body) {
    const char* id = "city_14";
    int mass = 1125;
    switch (body) {
        case Body::Compact: id = "four_cyl_sport", mass = 1450; break;
        case Body::Coupe: id = "inline_six", mass = 1500; break;
        case Body::Supercar: id = "flat_six", mass = 1600; break;
        case Body::Van: id = "diesel_four", mass = 1950; break;
        case Body::Retro: id = "retro_coupe", mass = 1100; break;
        case Body::Sedan: id = "sedan_16v", mass = 1400; break;
        case Body::City: break;
    }
    const Preset* preset = findPreset(id);
    REQUIRE(preset != nullptr);
    Powertrain p = preset->powertrain();
    p.car.massKg = mass;
    return p;
}

VehicleAids plainAids() {
    VehicleAids a;
    a.tractionBrakes = false;
    a.stability = false;
    return a;
}

double rollDeg(const Vehicle& v) { return portable::asin(rotate(v.state().orientation, {0.0, 1.0, 0.0}).z) / kDeg; }
/** La plongée (°), positive nez en bas. */
double diveDeg(const Vehicle& v) { return -portable::asin(rotate(v.state().orientation, {1.0, 0.0, 0.0}).z) / kDeg; }
double lateralG(const Vehicle& v) {
    const Vec3 f = rotate(v.state().orientation, {1.0, 0.0, 0.0});
    return dot(v.acceleration(), normalized(Vec3{-f.y, f.x, 0.0})) / kG;
}
double speedOf(const Vehicle& v) { return unrotate(v.state().orientation, v.state().velocity).x; }

/** Une réponse libre : l'écart de départ, les extrêmes successifs de part et d'autre du repos, et le temps pour rester sous 10 %. */
struct FreeResponse {
    double start = 0.0;
    std::vector<double> peaks;
    double settleS = 0.0;
    /** Le premier dépassement, en part de l'écart de départ. */
    double overshoot() const { return peaks.empty() ? 0.0 : std::fabs(peaks[0] / start); }
    /** Les oscillations qui se voient : les demi-périodes au-delà de cette part de l'écart de départ. */
    int swings(double share) const {
        int n = 0;
        for (double p : peaks) n += std::fabs(p) > share * std::fabs(start) ? 1 : 0;
        return n;
    }
};

FreeResponse analyse(const std::vector<double>& x) {
    FreeResponse r;
    const double rest = x.back();
    r.start = x.front() - rest;
    double previous = r.start;
    for (std::size_t i = 1; i + 1 < x.size(); ++i) {
        const double a = x[i - 1] - rest, b = x[i] - rest, c = x[i + 1] - rest;
        if (std::fabs(b) > std::fabs(a) && std::fabs(b) >= std::fabs(c) && b * previous < 0.0) {
            r.peaks.push_back(b);
            previous = b;
        }
        if (std::fabs(b) > 0.1 * std::fabs(r.start)) r.settleS = static_cast<double>(i) * 0.001;
    }
    return r;
}

enum class Mode { Heave, Roll, Pitch };

/**
 * La caisse lâchée d'un écart tenu : 0,25 g de plus en pompage (la gravité relâchée d'un coup), 0,25 g en travers, ou un freinage tenu
 * puis relâché en tangage. À l'arrêt (frein serré) ou en roulant.
 */
FreeResponse release(const Powertrain& p, const ChassisSpec& c, Mode mode, double kmh) {
    Vehicle car(p, c);
    car.setAids(plainAids());
    FlatGround ground;
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {kmh / 3.6, 0.0, 0.0};
    car.place(s);
    const double level = 0.25;
    const bool still = kmh <= 0.0;
    std::vector<double> x;
    for (int i = 0; i < 7000; ++i) {
        Vec3 gravity{0.0, 0.0, -kG};
        VehicleControls ctl;
        if (still) ctl.handbrake = 1.0, ctl.brake = mode == Mode::Pitch ? 1.0 : 0.0;
        if (i < 3000) {
            if (mode == Mode::Heave) gravity.z = -(1.0 + level) * kG;
            if (mode == Mode::Roll) gravity.y = -level * kG;
            if (mode == Mode::Pitch) {
                if (still) gravity.x = level * kG;
                else if (i > 1500) ctl.brake = 0.25;
            }
        }
        car.stepAlone(0.001, ctl, ground, gravity);
        if (i >= 2999) x.push_back(mode == Mode::Heave ? car.state().position.z * 1000.0 : (mode == Mode::Roll ? rollDeg(car) : diveDeg(car)));
    }
    return analyse(x);
}

std::string show(const FreeResponse& r) {
    std::string text;
    for (std::size_t i = 0; i < r.peaks.size() && i < 5; ++i) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%s%+.2f", i == 0 ? "" : " ", r.peaks[i]);
        text += buffer;
    }
    return text;
}

/** L'amortissement d'avant, pour la contre-épreuve : ζ de 0,22 à 0,40, 2/3 et 3/2 sous 0,1 m/s, 1/3 et 3/4 au-delà, sans frottement ni géométrie de côté. */
ChassisSpec formerChassis(const Powertrain& p) {
    ChassisSpec c = chassisSpecOf(p);
    double zeta = 0.25;
    switch (p.car.body) {
        case Body::Compact: zeta = 0.27; break;
        case Body::Coupe: zeta = 0.32; break;
        case Body::Supercar: zeta = 0.40; break;
        case Body::Retro: zeta = 0.22; break;
        case Body::City:
        case Body::Van: break;
    }
    for (AxleSpec* a : {&c.front, &c.rear}) {
        const double base = zeta * 2.0 * std::sqrt(a->springNPerM * a->springPreloadN / kG);
        a->bumpDamping = base * 2.0 / 3.0;
        a->reboundDamping = base * 1.5;
        a->bumpDampingHigh = base / 3.0;
        a->reboundDampingHigh = base * 0.75;
        a->dampingKneeMs = 0.1;
        a->frictionN = 0.0;
        a->tyre.verticalNsPerM = 0.0;
        a->brakeTan = a->driveTan = 0.0;
    }
    return c;
}

}  // namespace

TEST_CASE("véhicule : les trois modes libres de la caisse s'amortissent, et ceux d'avant rebondissaient") {
    // Une Mercury Tracer lâchée en roulis, à l'arrêt, dépasse de 51 % (ζ 0,21, Cameron, Penn State 2005) et n'oscille presque plus en roulant
    // (0,56 à 0,70) ; une Civic 2007 a ζ 0,69 à l'avant autour du mode de caisse (Bennett 2012) ; un contrôle technique tient pour usé un
    // amortisseur qui laisse plus d'un rebond. Ici : en roulant, au plus 15 % de dépassement et un seul passage de l'autre côté ; à l'arrêt,
    // au plus celui de la Tracer.
    int formerFails = 0, cases = 0;
    for (std::size_t b = 0; b < std::size(kBodies); ++b) {
        const Powertrain p = bodyCar(kBodies[b]);
        const ChassisSpec c = chassisSpecOf(p);
        const ChassisSpec former = formerChassis(p);
        for (double kmh : {0.0, 50.0}) {
            for (Mode mode : {Mode::Heave, Mode::Roll, Mode::Pitch}) {
                const FreeResponse r = release(p, c, mode, kmh);
                const FreeResponse old = release(p, former, mode, kmh);
                const char* name = mode == Mode::Heave ? "pompage (mm)" : (mode == Mode::Roll ? "roulis (°)" : "tangage (°)");
                MESSAGE(std::string(kBodyNames[b]) << ", " << kmh << " km/h, " << std::string(name) << " : départ " << r.start << ", puis " << show(r) << " (" << r.overshoot() * 100.0 << " %) ; avant : départ " << old.start << ", puis " << show(old)
                                                   << " (" << old.overshoot() * 100.0 << " %)");
                const double limit = kmh > 0.0 ? 0.15 : 0.51;
                // À l'arrêt, la caisse serrée par le frottement bouge encore sur ses pneus, vers 4 Hz : de quelques centièmes de degré.
                const double seen = kmh > 0.0 ? 0.1 : 0.2;
                CHECK(r.overshoot() <= limit);
                CHECK(r.swings(seen) <= 1);
                ++cases;
                if (old.overshoot() > limit || old.swings(seen) > 1) ++formerFails;
            }
        }
    }
    MESSAGE("contre-épreuve : l'amortissement d'avant échoue dans " << formerFails << " cas sur " << cases);
    CHECK(formerFails >= 32);
}

TEST_CASE("véhicule : les amortisseurs du coupé suivent les courbes de la Volvo, et son roulis s'amortit comme elle") {
    // Albinsson et Routledge, Chalmers 2013:47 : ζ moyen (détente et compression) des roues avant selon la vitesse de roue, fig. 14, et ζ de
    // roulis selon la vitesse de roulis, fig. 22 (lus sur les figures).
    const ChassisSpec c = chassisSpecOf(bodyCar(Body::Coupe));
    const AxleSpec& a = c.front;
    const double critical = 2.0 * std::sqrt(a.springNPerM * a.springPreloadN / kG);
    auto mean = [](const AxleSpec& axle, double v) {
        const double low = std::min(v, axle.dampingKneeMs), high = std::max(v - axle.dampingKneeMs, 0.0);
        return 0.5 * ((axle.bumpDamping + axle.reboundDamping) * low + (axle.bumpDampingHigh + axle.reboundDampingHigh) * high) / v;
    };
    const double speeds[] = {0.135, 0.270, 0.405, 0.540, 1.078};
    const double volvo[] = {0.71, 0.44, 0.33, 0.28, 0.21};
    for (int i = 0; i < 5; ++i) {
        const double zeta = mean(a, speeds[i]) / critical;
        MESSAGE("à " << speeds[i] << " m/s : ζ " << zeta << " (Volvo " << volvo[i] << ")");
        CHECK(std::fabs(zeta - volvo[i]) <= 0.15 * volvo[i]);
    }
    // Le roulis : deux amortisseurs par essieu, sur la raideur totale, l'inertie de la caisse autour de son axe de roulis.
    const double axis = c.front.rollCenterM + (c.rear.rollCenterM - c.front.rollCenterM) * c.front.xM / c.wheelbaseM;
    const double arm = c.sprungCgHeightM - axis;
    const double inertia = c.inertia.x + c.sprungKg * arm * arm;
    const double stiffness = c.sprungKg * kG * arm / (rollGradientDegPerG(c) * kDeg);
    const double rates[] = {10.0, 30.0, 60.0, 115.0};
    const double rolling[] = {0.78, 0.40, 0.29, 0.22};
    for (int i = 0; i < 4; ++i) {
        const double v = rates[i] * kDeg * c.front.halfTrackM;
        const double damping = 2.0 * (mean(c.front, v) + mean(c.rear, v)) * c.front.halfTrackM * c.front.halfTrackM;
        const double zeta = damping / (2.0 * std::sqrt(stiffness * inertia));
        MESSAGE("roulis à " << rates[i] << " °/s : ζ " << zeta << " (Volvo " << rolling[i] << ")");
        CHECK(std::fabs(zeta - rolling[i]) <= 0.4 * rolling[i]);
    }
}

namespace {

/** Ce que fait une voiture sur un profil en long : la hauteur de sa caisse après, ses accélérations, ses roues. */
struct Ride {
    std::vector<double> z;      // mm, écart à l'équilibre, depuis que l'essieu arrière a quitté l'obstacle
    double seatG = 0.0;         // crête de l'accélération verticale au siège avant (g)
    double airborne = 0.0;      // temps avec au moins une roue en l'air (s)
    double travelMm = 0.0;      // plus forte compression
    FreeResponse after;
};

template <typename Profile>
Ride ride(const Powertrain& p, const ChassisSpec& c, double kmh, double lengthM, Profile&& profile) {
    Vehicle car(p, c);
    car.setAids(plainAids());
    const double cell = 0.05;
    const int nx = static_cast<int>(lengthM / cell) + 5, ny = 70;
    HeightGround ground(nx, ny, cell, 10.0, -1.75);
    for (int ix = 0; ix < nx; ++ix)
        for (int iy = 0; iy < ny; ++iy) ground.setHeight(ix, iy, ix == 0 || ix == nx - 1 ? 0.0 : profile(ix * cell));
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {kmh / 3.6, 0.0, 0.0};
    car.place(s);
    Ride out;
    VehicleControls ctl;
    double integral = 0.0;
    const double front = 10.0 + lengthM;
    for (int i = 0; i < 9000; ++i) {
        const double e = kmh / 3.6 - speedOf(car);
        integral = std::clamp(integral + e * 0.001, -5.0, 5.0);
        ctl.throttle = std::clamp(0.4 * e + 0.15 * integral + 0.08, 0.0, 1.0);
        const double pitchBefore = unrotate(car.state().orientation, car.state().angularVelocity).y;
        car.stepAlone(0.001, ctl, ground);
        const double x = car.state().position.x;
        if (x < 7.0) continue;
        // Le siège avant, à peu près au milieu de l'empattement avant (supposé) : l'accélération de la caisse et celle de son tangage.
        const double pitchAccel = (unrotate(car.state().orientation, car.state().angularVelocity).y - pitchBefore) / 0.001;
        if (x + c.rear.xM < front + 1.0) out.seatG = std::max(out.seatG, std::fabs(car.acceleration().z - pitchAccel * 0.3) / kG);
        bool all = true;
        for (const WheelState& w : car.output().wheels) {
            all = all && w.contact;
            out.travelMm = std::max(out.travelMm, w.travelM * 1000.0);
        }
        if (!all) out.airborne += 0.001;
        if (x + c.rear.xM > front) out.z.push_back((car.state().position.z - car.rideHeightM()) * 1000.0);
    }
    out.after = analyse(out.z);
    return out;
}

/** Le dos d'âne de Watts (TRRL LR597) : un arc de cercle de 3,66 m de long et 0,10 m de haut. */
double wattsHump(double x) {
    constexpr double half = 1.83, height = 0.10;
    const double radius = (half * half + height * height) / (2.0 * height);
    const double u = x - half - 0.1;
    return std::fabs(u) < half ? std::sqrt(radius * radius - u * u) - (radius - height) : 0.0;
}

}  // namespace

TEST_CASE("véhicule : après un dos d'âne ou une bosse, la caisse se calme en un rebond") {
    // Le dos d'âne de Watts à 30 km/h : la caisse plonge derrière lui, remonte une fois, et c'est fini. Avant : quatre à six balancements.
    int formerFails = 0;
    for (std::size_t b = 0; b < std::size(kBodies); ++b) {
        const Powertrain p = bodyCar(kBodies[b]);
        const ChassisSpec c = chassisSpecOf(p);
        const ChassisSpec former = formerChassis(p);
        const Ride hump = ride(p, c, 30.0, 3.9, wattsHump);
        const Ride was = ride(p, former, 30.0, 3.9, wattsHump);
        // Une bosse courte : 6 cm de haut sur 0,5 m, à 50 km/h.
        auto bump = [](double x) { return x > 0.1 && x < 0.6 ? 0.03 * (1.0 - portable::cos(2.0 * portable::kPi * (x - 0.1) / 0.5)) : 0.0; };
        const Ride jolt = ride(p, c, 50.0, 0.7, bump);
        auto last = [](const Ride& r) { return r.after.peaks.size() > 2 ? std::fabs(r.after.peaks[2]) : 0.0; };
        MESSAGE(std::string(kBodyNames[b]) << " : dos d'âne " << show(hump.after) << " mm (avant : " << show(was.after) << "), bosse " << show(jolt.after) << " mm, roue en l'air " << jolt.airborne << " s");
        // Au-delà du premier rebond, plus rien qui se voie : 6 mm.
        CHECK(last(hump) < 6.0);
        CHECK(last(jolt) < 6.0);
        CHECK(hump.airborne == 0.0);
        if (last(was) > 6.0) ++formerFails;
    }
    MESSAGE("contre-épreuve : l'amortissement d'avant échoue pour " << formerFails << " carrosseries sur " << std::size(kBodies));
    CHECK(formerFails == static_cast<int>(std::size(kBodies)));
    // Watts, TRRL LR597 (1973) : une Mini Clubman sur ce dos d'âne, 0,58 g à 24 km/h et 0,93 g à 32 km/h sur les genoux du passager, sans perte de
    // contact, caisse à +89 mm, roue avant à 51 mm ; Alppivuori et Laitakari 1981, 0,5 à 0,9 g crête à crête à 30 km/h (vu cité).
    const Powertrain city = bodyCar(Body::City);
    const ChassisSpec c = chassisSpecOf(city);
    const Ride slow = ride(city, c, 24.0, 3.9, wattsHump), fast = ride(city, c, 32.0, 3.9, wattsHump);
    MESSAGE("citadine sur le dos d'âne de Watts, au siège : " << slow.seatG << " g à 24 km/h, " << fast.seatG << " à 32 ; compression " << fast.travelMm << " mm");
    CHECK(slow.seatG > 0.25);
    CHECK(slow.seatG < 0.8);
    CHECK(fast.seatG > slow.seatG);
    CHECK(fast.seatG < 1.1);
}

TEST_CASE("véhicule : au freinage la caisse plonge comme une voiture, et se repose sans se balancer à l'arrêt") {
    // VW Polo 2021 à l'IMU : 1,63 °/g au freinage, 2,53 à l'accélération (Jensen et al., MSSP 2025) ; sept voitures à 0,7-0,86 g, 2,4 à 3,4 °/g de
    // crête (AAFS 2008, calculé). Avant : 5,0 °/g sur la citadine, et cinq balancements à l'arrêt.
    int formerFails = 0;
    for (std::size_t b = 0; b < std::size(kBodies); ++b) {
        const Powertrain p = bodyCar(kBodies[b]);
        auto stop = [&](const ChassisSpec& c, double* perG) {
            Vehicle car(p, c);
            car.setAids(plainAids());
            FlatGround ground;
            RigidState s;
            s.position = {0.0, 0.0, car.rideHeightM()};
            s.velocity = {60.0 / 3.6, 0.0, 0.0};
            car.place(s);
            VehicleControls ctl;
            double dive = 0.0, decel = 0.0;
            int n = 0;
            double stoppedAt = -1.0;
            std::vector<double> pitch;
            for (int i = 0; i < 12000; ++i) {
                const double t = i * 0.001;
                ctl.brake = t > 1.0 ? 0.3 : 0.0;
                car.stepAlone(0.001, ctl, ground);
                if (t > 2.0 && t < 2.8) {
                    dive += diveDeg(car);
                    decel += -dot(car.acceleration(), rotate(car.state().orientation, {1.0, 0.0, 0.0})) / kG;
                    ++n;
                }
                if (stoppedAt < 0.0 && t > 2.0 && speedOf(car) < 0.02) stoppedAt = t;
                if (stoppedAt > 0.0 && t < stoppedAt + 4.0) pitch.push_back(diveDeg(car));
            }
            *perG = dive / decel;
            FreeResponse r = analyse(pitch);
            (void)n;
            return r;
        };
        double perG = 0.0, formerPerG = 0.0;
        const FreeResponse now = stop(chassisSpecOf(p), &perG);
        const FreeResponse was = stop(formerChassis(p), &formerPerG);
        auto swings = [](const FreeResponse& r) {
            int count = 0;
            for (double x : r.peaks) count += std::fabs(x) > 0.15 ? 1 : 0;
            return count;
        };
        MESSAGE(std::string(kBodyNames[b]) << " : plongée " << perG << " °/g (avant " << formerPerG << ") ; à l'arrêt " << show(now) << "° (avant " << show(was) << ")");
        CHECK(perG > 0.8);
        CHECK(perG < 3.4);
        CHECK(swings(now) <= 1);
        if (swings(was) > 1) ++formerFails;
    }
    MESSAGE("contre-épreuve : l'amortissement d'avant se balance à l'arrêt sur " << formerFails << " carrosseries");
    CHECK(formerFails >= 5);
}

TEST_CASE("véhicule : le frottement sec ne fige pas la voiture de travers et ne fait aucun bruit à l'arrêt") {
    for (std::size_t b = 0; b < std::size(kBodies); ++b) {
        const Powertrain p = bodyCar(kBodies[b]);
        Vehicle car(p);
        car.setAids(plainAids());
        FlatGround ground;
        RigidState s;
        s.position = {0.0, 0.0, car.rideHeightM()};
        s.velocity = {60.0 / 3.6, 0.0, 0.0};
        car.place(s);
        VehicleControls ctl;
        double integral = 0.0;
        auto run = [&](double seconds, double wheel, double brake, bool hold) {
            for (int i = 0; i < static_cast<int>(seconds * 1000.0); ++i) {
                const double e = 60.0 / 3.6 - speedOf(car);
                integral = std::clamp(integral + e * 0.001, -5.0, 5.0);
                ctl.throttle = hold ? std::clamp(0.4 * e + 0.15 * integral + 0.1, 0.0, 1.0) : 0.0;
                ctl.steeringWheelRad = wheel;
                ctl.brake = brake;
                car.stepAlone(0.001, ctl, ground);
            }
        };
        run(2.0, 0.0, 0.0, true);
        run(3.0, 0.9, 0.0, true);
        run(4.0, 0.0, 0.0, true);
        const double rollAfter = rollDeg(car), diveAfter = diveDeg(car);
        run(8.0, 0.0, 0.5, false);
        run(3.0, 0.0, 0.0, false);
        const double z0 = car.state().position.z;
        double span = 0.0;
        for (int i = 0; i < 3000; ++i) {
            car.stepAlone(0.001, ctl, ground);
            span = std::max(span, std::fabs(car.state().position.z - z0));
        }
        const double lift = (car.state().position.z - car.rideHeightM()) * 1000.0;
        MESSAGE(std::string(kBodyNames[b]) << " : après un virage, roulis " << rollAfter << "°, assiette " << diveAfter << "° ; à l'arrêt, roulis " << rollDeg(car) << "°, assiette " << diveDeg(car) << "°, hauteur " << lift << " mm, mouvement " << span * 1e6 << " µm");
        CHECK(std::fabs(rollAfter) < 0.2);
        CHECK(std::fabs(diveAfter) < 0.4);
        CHECK(std::fabs(rollDeg(car)) < 0.1);
        CHECK(std::fabs(diveDeg(car)) < 0.4);
        CHECK(std::fabs(lift) < 6.0);
        CHECK(span < 1e-4);
    }
}

// ═══ Les aides de direction : ce que donne une touche, un stick ═══

namespace {

/** Une voiture lancée, vitesse tenue, qu'une commande braque : ce qu'elle fait pendant `seconds`. */
struct Turn {
    std::vector<double> ay;       // g, à chaque milliseconde
    std::vector<double> wheel;    // angle de volant (rad)
    double frontSlipMax = 0.0;    // dérive de la roue avant extérieure (rad)
    double beyondPeak = 0.0;      // temps au-delà du sommet de son pneu, à sa charge (s)
    double slipSpeed = 0.0;       // plus fort glissement de l'aire de contact (m/s)
    double at(double t) const { return ay[static_cast<std::size_t>(t * 1000.0)]; }
    double highest() const { return *std::max_element(ay.begin(), ay.end()); }
};

template <typename Command>
Turn turn(const char* id, double kmh, double seconds, Command&& command, bool keys, const SteeringAssistSpec& spec = {}) {
    const Preset* preset = findPreset(id);
    REQUIRE(preset != nullptr);
    Vehicle car(preset->powertrain());
    FlatGround ground;
    SteeringAssist assist(spec);
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {kmh / 3.6, 0.0, 0.0};
    car.place(s);
    Turn out;
    VehicleControls ctl;
    double integral = 0.0;
    const int warm = 1000;
    for (int i = 0; i < warm + static_cast<int>(seconds * 1000.0); ++i) {
        const double t = (i - warm) * 0.001;
        // Les aides tournent à la cadence d'une image (125 Hz ici), comme dans un jeu.
        if (i % 8 == 0) {
            const double c = t >= 0.0 ? command(t) : 0.0;
            ctl.steeringWheelRad = keys ? assist.applyKeys(c, 0.008, car) : assist.apply(c, 0.008, car);
        }
        const double e = kmh / 3.6 - speedOf(car);
        integral = std::clamp(integral + e * 0.001, -5.0, 5.0);
        ctl.throttle = std::clamp(0.4 * e + 0.15 * integral + 0.1, 0.0, 1.0);
        car.stepAlone(0.001, ctl, ground);
        if (t < 0.0) continue;
        out.ay.push_back(lateralG(car));
        out.wheel.push_back(ctl.steeringWheelRad);
        const WheelState& w = car.output().wheels[kFrontRight];
        const TmeasySpec& tyre = car.spec().front.tyre;
        const double peak = portable::atan(tmeasyPoints(tyre, true, w.loadN, tyre.grip).peakSlip);
        out.frontSlipMax = std::max(out.frontSlipMax, std::fabs(w.slipAngle));
        if (std::fabs(w.slipAngle) > peak) out.beyondPeak += 0.001;
        for (const WheelState& k : car.output().wheels) out.slipSpeed = std::max(out.slipSpeed, std::sqrt(k.slipSpeedX * k.slipSpeedX + k.slipSpeedY * k.slipSpeedY));
    }
    return out;
}

const char* const kCars[] = {"city_14", "hot_hatch_turbo", "inline_six", "flat_six", "diesel_four", "retro_coupe"};
const double kSpeeds[] = {15.0, 30.0, 50.0, 80.0, 110.0, 130.0};

}  // namespace

TEST_CASE("véhicule : une touche brève corrige, une touche tenue tourne de plus en plus, sans palier, de 15 à 130 km/h") {
    // Des ordres de grandeur fixés pour le jeu, pas des valeurs publiées : une touche de 0,2 à 0,3 s corrige de 0,1 à 0,2 g au plus ; tenue, elle
    // donne 0,3 à 0,4 g vers 0,7 s et la limite vers 1,5 à 2 s, à toute vitesse, sans palier. Avant, une touche de 0,3 s donnait 0,55 à 0,65 g et
    // une touche tenue la limite en une demi-seconde, l'avant au-delà de son sommet.
    for (const char* id : kCars) {
        for (double kmh : kSpeeds) {
            const Turn held = turn(id, kmh, 4.0, [](double) { return 1.0; }, true);
            const Turn shortTap = turn(id, kmh, 2.5, [](double t) { return t < 0.2 ? 1.0 : 0.0; }, true);
            const Turn tap = turn(id, kmh, 2.5, [](double t) { return t < 0.3 ? 1.0 : 0.0; }, true);
            double limit = 0.0;
            for (std::size_t i = 3000; i < 4000; ++i) limit += held.ay[i] / 1000.0;
            double reached = 0.0;
            for (std::size_t i = 0; i < held.ay.size() && reached == 0.0; ++i)
                if (held.ay[i] > 0.9 * limit) reached = static_cast<double>(i) * 0.001;
            MESSAGE(std::string(id) << ", " << kmh << " km/h : touche de 0,2 s " << shortTap.highest() << " g, de 0,3 s " << tap.highest() << " ; tenue " << held.at(0.5) << " g à 0,5 s, " << held.at(0.7) << " à 0,7, " << held.at(1.0)
                                    << " à 1, " << held.at(1.5) << " à 1,5, " << held.at(2.0) << " à 2 ; la limite, " << limit << " g, à 90 % en " << reached << " s");
            CHECK(tap.highest() >= shortTap.highest());
            CHECK(std::fabs(tap.at(2.4)) < 0.03);
            CHECK(std::fabs(tap.wheel.back()) < 0.2 * kDeg);
            CHECK(held.beyondPeak == 0.0);
            if (kmh > 15.0) {
                CHECK(shortTap.highest() < 0.2);
                CHECK(tap.highest() > 0.1);
                CHECK(tap.highest() < 0.22);
                CHECK(held.at(0.7) > 0.27);
                CHECK(held.at(0.7) < 0.45);
                CHECK(limit > 0.6);
                CHECK(reached > 1.2);
                CHECK(reached < 2.2);
                // Sans palier : chaque cinquième de seconde ajoute, jusqu'à 85 % de la limite.
                for (double t = 0.3; t + 0.2 < reached && held.at(t) < 0.85 * limit; t += 0.1) CHECK(held.at(t + 0.2) > held.at(t) + 0.03);
            } else {
                // Au pas, la butée de direction est la limite (0,35 à 0,45 g), et la caisse se balance un peu plus que le virage : 0,25 g de crête.
                CHECK(tap.highest() < 0.27);
                CHECK(held.at(1.5) > 0.25);
            }
        }
    }
}

TEST_CASE("véhicule : le stick à fond va à la limite, à moitié il donne un virage franc, et l'avant ne dépasse pas son sommet") {
    for (const char* id : kCars) {
        for (double kmh : {30.0, 50.0, 80.0, 110.0, 130.0}) {
            const Turn keys = turn(id, kmh, 4.0, [](double) { return 1.0; }, true);
            const Turn full = turn(id, kmh, 4.0, [](double) { return 1.0; }, false);
            const Turn half = turn(id, kmh, 3.0, [](double) { return 0.5; }, false);
            const Turn little = turn(id, kmh, 3.0, [](double) { return 0.3; }, false);
            MESSAGE(std::string(id) << ", " << kmh << " km/h : stick à 30 % " << little.at(2.9) << " g, à moitié " << half.at(2.9) << ", à fond " << full.at(3.9) << " (touche tenue " << keys.at(3.9) << "), au-delà du sommet " << full.beyondPeak << " s");
            CHECK(little.at(2.9) > 0.08);
            CHECK(little.at(2.9) < 0.22);
            CHECK(half.at(2.9) > 0.25);
            CHECK(half.at(2.9) < 0.46);
            CHECK(full.at(3.9) > 0.6);
            CHECK(full.at(3.9) > 0.9 * keys.at(3.9));
            CHECK(full.beyondPeak < 0.1);
        }
    }
}

namespace {

/**
 * Un joueur au clavier, en boucle fermée, sur une ligne droite, un virage de rayon et d'angle donnés, et une ligne droite : il regarde le
 * chemin à 0,8 s devant lui, presse la touche tant que la voiture tourne moins que ce point ne le demande, la lâche sinon, avec 0,14 s de
 * retard (neuf images). Il rend son plus grand écart au chemin, la plus forte accélération et le temps où l'avant dépasse son sommet.
 */
struct Corner {
    double error = 0.0, highestG = 0.0, beyondPeak = 0.0;
    bool finished = false;
};

Corner keyboardCorner(const char* id, double kmh, double radius, double angleDeg, const SteeringAssistSpec& spec = {}) {
    const double speed = kmh / 3.6;
    const double straight = std::max(60.0, speed * 4.0), arc = radius * angleDeg * kDeg, exit = std::max(40.0, speed * 3.0);
    const double total = straight + arc + exit;
    auto at = [&](double d) {
        if (d <= straight) return Vec3{d, 0.0, 0.0};
        const double a = std::min(d - straight, arc) / radius;
        Vec3 p{straight + radius * portable::sin(a), radius * (1.0 - portable::cos(a)), 0.0};
        if (d > straight + arc) p += Vec3{portable::cos(a), portable::sin(a), 0.0} * (d - straight - arc);
        return p;
    };
    Vehicle car(findPreset(id)->powertrain());
    FlatGround ground;
    SteeringAssist assist(spec);
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {speed, 0.0, 0.0};
    car.place(s);
    Corner out;
    VehicleControls ctl;
    std::vector<double> pending(9, 0.0);
    double integral = 0.0, along = 0.0;
    for (int i = 0; i < 30000; ++i) {
        const double v = speedOf(car);
        auto far = [&](double d) {
            const Vec3 p = at(d);
            const double x = p.x - car.state().position.x, y = p.y - car.state().position.y;
            return x * x + y * y;
        };
        while (along < total && far(along + 0.1) < far(along)) along += 0.1;
        if (along > 1.0 && along < total - 5.0) out.error = std::max(out.error, std::sqrt(far(along)));
        if (along >= total - 5.0) {
            out.finished = true;
            break;
        }
        if (i % 16 == 0) {
            const Vec3 aim = at(std::min(along + std::max(0.8 * v, 4.0), total));
            const double dx = aim.x - car.state().position.x, dy = aim.y - car.state().position.y;
            double a = portable::atan2(dy, dx) - headingOf(car.state().orientation);
            while (a > portable::kPi) a -= 2.0 * portable::kPi;
            while (a < -portable::kPi) a += 2.0 * portable::kPi;
            const double wanted = 2.0 * portable::sin(a) / std::max(std::sqrt(dx * dx + dy * dy), 1.0) * v * v;
            const double now = v * unrotate(car.state().orientation, car.state().angularVelocity).z;
            const double key = wanted > 0.4 && now < wanted - 0.3 ? 1.0 : (wanted < -0.4 && now > wanted + 0.3 ? -1.0 : 0.0);
            pending.push_back(key);
            ctl.steeringWheelRad = assist.applyKeys(pending.front(), 0.016, car);
            pending.erase(pending.begin());
        }
        const double e = speed - v;
        integral = std::clamp(integral + e * 0.001, -5.0, 5.0);
        ctl.throttle = std::clamp(0.4 * e + 0.15 * integral + 0.1, 0.0, 1.0);
        car.stepAlone(0.001, ctl, ground);
        out.highestG = std::max(out.highestG, std::fabs(lateralG(car)));
        const WheelState& w = car.output().wheels[kFrontRight];
        const TmeasySpec& tyre = car.spec().front.tyre;
        if (w.loadN > 1500.0 && std::fabs(w.slipAngle) > portable::atan(tmeasyPoints(tyre, true, w.loadN, tyre.grip).peakSlip)) out.beyondPeak += 0.001;
    }
    return out;
}

}  // namespace

TEST_CASE("véhicule : au clavier, une épingle à 40 km/h et une courbe à 110 km/h se prennent") {
    // L'épingle de 18 m demande 0,70 g, la courbe de 160 m 0,59 g, dès l'entrée (aucune transition) : la voie fait une dizaine de mètres.
    for (const char* id : kCars) {
        const Corner hairpin = keyboardCorner(id, 40.0, 18.0, 180.0);
        const Corner bend = keyboardCorner(id, 110.0, 160.0, 90.0);
        MESSAGE(std::string(id) << " : épingle à 40 km/h, " << hairpin.error << " m d'écart et " << hairpin.highestG << " g ; courbe à 110 km/h, " << bend.error << " m et " << bend.highestG << " g");
        CHECK(hairpin.finished);
        CHECK(bend.finished);
        CHECK(hairpin.error < 4.5);
        CHECK(bend.error < 3.5);
        CHECK(hairpin.beyondPeak < 0.1);
        CHECK(bend.beyondPeak < 0.1);
    }
    // Contre-épreuve : une demande trois fois plus lente sort large, de plus de 10 m.
    SteeringAssistSpec slow;
    slow.keyRateMs3 = 2.5;
    const Corner late = keyboardCorner("hot_hatch_turbo", 110.0, 160.0, 90.0, slow);
    MESSAGE("contre-épreuve : à 2,5 m/s³, la courbe se prend à " << late.error << " m d'écart");
    CHECK(late.error > 10.0);
}

TEST_CASE("véhicule : le volant revient au centre, l'aide contre-braque, et la marche arrière garde le sens de la touche") {
    // Le retour : lâchée d'un virage de 0,35 g, la touche ramène le volant tout droit en moins d'une seconde.
    const Turn back = turn("hot_hatch_turbo", 60.0, 4.0, [](double t) { return t < 0.7 ? 1.0 : 0.0; }, true);
    double centred = 0.0;
    for (std::size_t i = 700; i < back.wheel.size(); ++i)
        if (std::fabs(back.wheel[i]) > 1.0 * kDeg) centred = static_cast<double>(i) * 0.001 - 0.7;
    MESSAGE("touche lâchée : volant au centre en " << centred << " s");
    CHECK(centred < 0.8);
    CHECK(centred > 0.2);

    // L'arrière parti de 14° à 70 km/h, touche lâchée, sans ESP : l'aide le rattrape ; sans elle, il part bien plus loin.
    for (const char* id : {"hot_hatch_turbo", "inline_six", "flat_six"}) {
        double worst[2] = {};
        for (int aid = 0; aid < 2; ++aid) {
            Vehicle car(findPreset(id)->powertrain());
            car.setAids(plainAids());
            FlatGround ground;
            SteeringAssistSpec spec;
            if (aid == 0) spec.counterSteerKeys = 0.0, spec.limitToPeak = false;
            SteeringAssist assist(spec);
            RigidState s;
            s.position = {0.0, 0.0, car.rideHeightM()};
            s.velocity = Vec3{portable::cos(0.24), -portable::sin(0.24), 0.0} * (70.0 / 3.6);
            s.angularVelocity = {0.0, 0.0, 0.7};
            car.place(s);
            VehicleControls ctl;
            ctl.throttle = 0.1;
            for (int i = 0; i < 4000; ++i) {
                if (i % 8 == 0) ctl.steeringWheelRad = assist.applyKeys(0.0, 0.008, car);
                car.stepAlone(0.001, ctl, ground);
                const Vec3 v = unrotate(car.state().orientation, car.state().velocity);
                worst[aid] = std::max(worst[aid], std::fabs(portable::atan2(v.y, v.x)) / kDeg);
            }
        }
        MESSAGE(std::string(id) << " : l'arrière lancé à 14°, dérive de " << worst[1] << "° au plus avec l'aide, " << worst[0] << "° sans");
        CHECK(worst[1] < 25.0);
        CHECK(worst[0] > worst[1] + 8.0);
    }

    // La marche arrière : la touche de gauche braque à gauche, la voiture tourne sur sa gauche en reculant (cap négatif), sans s'emballer.
    for (double kmh : {-8.0, -20.0, -40.0}) {
        Vehicle car(findPreset("city_14")->powertrain());
        FlatGround ground;
        SteeringAssist assist;
        RigidState s;
        s.position = {0.0, 0.0, car.rideHeightM()};
        s.velocity = {kmh / 3.6, 0.0, 0.0};
        car.place(s);
        car.model().setSelector(Selector::Reverse);
        VehicleControls ctl;
        double highest = 0.0;
        for (int i = 0; i < 2000; ++i) {
            if (i % 8 == 0) ctl.steeringWheelRad = assist.applyKeys(1.0, 0.008, car);
            car.stepAlone(0.001, ctl, ground);
            highest = std::max(highest, std::fabs(lateralG(car)));
        }
        MESSAGE("marche arrière à " << -kmh << " km/h : " << highest << " g, cap " << headingOf(car.state().orientation) / kDeg << "°");
        CHECK(ctl.steeringWheelRad > 0.0);
        CHECK(headingOf(car.state().orientation) < -0.1);
        CHECK(highest < 0.85);
    }
}

TEST_CASE("véhicule : un rapport contre la marche, refusé par défaut, s'enclenche et retourne la voiture quand l'hôte l'accepte") {
    // La compacte et la six en ligne ont des cônes, la supercar un double embrayage : un cône n'arrête pas un arbre pour le relancer à l'envers.
    for (const char* id : {"hot_hatch_turbo", "inline_six", "v10_open"}) {
        const Preset* preset = findPreset(id);
        REQUIRE(preset != nullptr);
        for (const double way : {1.0, -1.0}) {
            for (const bool counter : {false, true}) {
                Vehicle car(preset->powertrain());
                FlatGround ground;
                if (counter) car.model().setCounterEngage(30.0);
                RigidState s;
                s.position = {0.0, 0.0, car.rideHeightM()};
                s.velocity = {way * 12.0, 0.0, 0.0};
                car.model().setSelector(way > 0.0 ? Selector::Drive : Selector::Reverse);
                car.place(s);
                VehicleControls ctl;
                ctl.throttle = 0.3;
                for (int i = 0; i < 500; ++i) car.stepAlone(0.001, ctl, ground);
                car.model().setSelector(way > 0.0 ? Selector::Reverse : Selector::Drive);
                ctl.throttle = 1.0;
                for (int i = 0; i < 1200; ++i) car.stepAlone(0.001, ctl, ground);
                const double v = car.state().velocity.x * way;
                CAPTURE(std::string(id));
                CAPTURE(way);
                CAPTURE(counter);
                CHECK(v > 1.0);
                CHECK((car.model().gear() * way < 0.0) == counter);
                double turned = 0.0;
                for (int i = 0; i < 5000; ++i) {
                    car.stepAlone(0.001, ctl, ground);
                    if (turned == 0.0 && car.state().velocity.x * way < -2.0) turned = 1.2 + 0.001 * i;
                }
                MESSAGE(std::string(id) << std::string(way > 0.0 ? ", en avançant" : ", en reculant") << std::string(counter ? ", accepté" : ", refusé") << " : 43 km/h, " << v * 3.6 << " après 1,2 s, repart à l'envers à "
                                        << turned << " s");
                CHECK(car.model().rpm() > 500.0);
                CHECK((turned > 0.0) == counter);
            }
        }
    }
}

namespace {

/** Un virage relevé : un cône autour de l'origine, `radius` au milieu de la piste, qui penche de `bank` (rad) vers la corde. */
class BankedRing : public Terrain {
public:
    BankedRing(double radius, double bank) : radius_(radius), slope_(portable::tan(bank)) {}
    double heightAt(double x, double y) const { return (std::sqrt(x * x + y * y) - radius_) * slope_; }
    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override {
        const double r = std::sqrt(origin.x * origin.x + origin.y * origin.y);
        GroundContact c;
        c.normal = normalized(Vec3{-slope_ * origin.x / r, -slope_ * origin.y / r, 1.0});
        c.point = {origin.x, origin.y, heightAt(origin.x, origin.y)};
        c.distanceM = dot(c.point - origin, c.normal) / dot(direction, c.normal);
        c.hit = c.distanceM <= reach;
        return c;
    }

private:
    double radius_, slope_;
};

struct Lap {
    double widest = 0.0;      // écart à la ligne du milieu (m)
    double brakedS = 0.0;     // temps où une roue est freinée, pied levé du frein (s)
    double kmh = 0.0;         // sa vitesse, à la fin
};

/** L'anneau, vers la gauche, vitesse tenue : un pilote au stick qui revient vers la ligne, les aides de Revforge entre lui et le volant. */
Lap ringLap(const char* id, double kmh, double radius, double bank, double seconds) {
    Vehicle car(findPreset(id)->powertrain());
    BankedRing ring(radius, bank);
    SteeringAssist assist;
    RigidState s;
    s.position = {0.0, -radius, car.rideHeightM() / portable::cos(bank)};
    s.velocity = {kmh / 3.6, 0.0, 0.0};
    // La gauche descend vers la corde.
    s.orientation = {portable::cos(0.5 * bank), -portable::sin(0.5 * bank), 0.0, 0.0};
    car.place(s);
    Lap lap;
    VehicleControls ctl;
    double integral = 0.0;
    for (int i = 0; i < static_cast<int>(seconds * 1000.0); ++i) {
        const RigidState& at = car.state();
        const double r = std::sqrt(at.position.x * at.position.x + at.position.y * at.position.y);
        if (i % 8 == 0) {
            const double outward = (at.position.x * at.velocity.x + at.position.y * at.velocity.y) / r;
            ctl.steeringWheelRad = assist.apply(std::clamp(0.35 + 0.25 * (r - radius) + 0.25 * outward, -1.0, 1.0), 0.008, car);
        }
        const double e = kmh / 3.6 - speedOf(car);
        integral = std::clamp(integral + e * 0.001, -5.0, 5.0);
        ctl.throttle = std::clamp(0.4 * e + 0.15 * integral + 0.1, 0.0, 1.0);
        car.stepAlone(0.001, ctl, ring);
        lap.widest = std::max(lap.widest, std::fabs(r - radius));
        bool braked = false;
        for (const WheelState& w : car.output().wheels) braked = braked || w.brakePressure > 0.01;
        if (braked && i > 1500) lap.brakedS += 0.001;
        lap.kmh = speedOf(car) * 3.6;
        if (lap.widest > 30.0) break;
    }
    return lap;
}

}  // namespace

TEST_CASE("véhicule : un virage relevé se tient à la vitesse que son dévers permet, et l'ESP ne l'y contrarie pas") {
    // L'anneau du jeu : 170 m, 0,5 rad. À 180 km/h il faut 1,5 g, que des pneus de route ne donnent pas à plat ; le dévers en fait une part, et
    // la charge qu'il ajoute, une autre.
    for (const char* id : {"hot_hatch_turbo", "v12"}) {
        CAPTURE(id);
        for (const double kmh : {130.0, 180.0}) {
            CAPTURE(kmh);
            const Lap lap = ringLap(id, kmh, 170.0, 0.5, 20.0);
            MESSAGE(std::string(id) << " à " << lap.kmh << " km/h : " << lap.widest << " m de la ligne au plus, freinée par l'ESP " << lap.brakedS << " s");
            CHECK(lap.kmh > kmh - 5.0);
            CHECK(lap.widest < 4.0);
            CHECK(lap.brakedS < 0.2);
        }
        // À plat, la même vitesse sort de la piste : c'est bien le dévers qui tient la voiture.
        CHECK(ringLap(id, 180.0, 170.0, 0.0, 20.0).widest > 10.0);
    }
}

TEST_CASE("véhicule : dans un virage relevé, l'aide demande plus vers la corde et moins vers l'extérieur") {
    const auto asked = [](double bank, double side) {
        Vehicle car(findPreset("v12")->powertrain());
        BankedRing ring(170.0, bank);
        SteeringAssist assist;
        RigidState s;
        s.position = {0.0, -170.0, car.rideHeightM() / portable::cos(bank)};
        s.velocity = {130.0 / 3.6, 0.0, 0.0};
        s.orientation = {portable::cos(0.5 * bank), -portable::sin(0.5 * bank), 0.0, 0.0};
        car.place(s);
        VehicleControls ctl;
        double most = 0.0;
        for (int i = 0; i < 700; ++i) {
            if (i % 8 == 0) ctl.steeringWheelRad = assist.apply(side, 0.008, car);
            car.stepAlone(0.001, ctl, ring);
            most = std::max(most, side * assist.demandMs2());
        }
        return most;
    };
    const double flat = asked(0.0, 1.0), inward = asked(0.5, 1.0), outward = asked(0.5, -1.0);
    MESSAGE("demande à plat " << flat << ", vers la corde " << inward << ", vers l'extérieur " << outward << " m/s²");
    CHECK(asked(0.0, -1.0) == doctest::Approx(flat).epsilon(0.05));
    // 9,81·sin 0,5 = 4,7 m/s² : ce que la pesanteur fait du virage à la place des pneus.
    CHECK(inward > flat + 4.0);
    CHECK(outward < flat - 2.0);
}

TEST_CASE("véhicule : à plat, le dévers que lit l'aide est exactement nul") {
    Vehicle car(findPreset("city_14")->powertrain());
    FlatGround ground;
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {25.0, 0.0, 0.0};
    car.place(s);
    VehicleControls ctl;
    ctl.steeringWheelRad = 0.6;
    double lateral = 0.0;
    for (int i = 0; i < 2000; ++i) {
        car.stepAlone(0.001, ctl, ground);
        lateral = std::max(lateral, std::fabs(car.lean().lateralMs2));
        REQUIRE(car.lean().loadShare == 1.0);
    }
    CHECK(lateral == 0.0);
    CHECK(lateralG(car) > 0.2);
}
