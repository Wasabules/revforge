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
const Body kBodies[] = {Body::City, Body::Compact, Body::Coupe, Body::Supercar, Body::Van, Body::Retro};
const char* const kBodyNames[] = {"citadine", "compacte", "coupé", "supercar", "fourgon", "années 80"};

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

}  // namespace

TEST_CASE("véhicule : les trois modes libres de la caisse s'amortissent") {
    for (std::size_t b = 0; b < 6; ++b) {
        const Powertrain p = bodyCar(kBodies[b]);
        const ChassisSpec c = chassisSpecOf(p);
        for (double kmh : {0.0, 50.0}) {
            for (Mode mode : {Mode::Heave, Mode::Roll, Mode::Pitch}) {
                const FreeResponse r = release(p, c, mode, kmh);
                const char* name = mode == Mode::Heave ? "pompage (mm)" : (mode == Mode::Roll ? "roulis (°)" : "tangage (°)");
                MESSAGE(std::string(kBodyNames[b]) << ", " << kmh << " km/h, " << std::string(name) << " : départ " << r.start << ", puis " << show(r) << " ; dépassement " << r.overshoot() * 100.0 << " %, sous 10 % à "
                                                   << r.settleS << " s");
                CHECK(r.overshoot() < 0.3);
                CHECK(r.swings(0.1) <= 1);
                CHECK(r.settleS < 0.8);
            }
        }
    }
}
