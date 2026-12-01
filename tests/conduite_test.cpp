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

// ═══ Les aides de direction : ce que donne une touche, un stick ═══

namespace {

/** Le virage ordinaire à cette vitesse (m/s²) : le 85ᵉ centile de Xu et al. 2015, entre le plancher et le plafond de l'aide. */
double ordinaryMs2(double kmh) { return std::clamp(6.2217 * portable::exp(-0.0134 * kmh), 1.5, 3.5); }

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

TEST_CASE("véhicule : une touche brève ou tenue donne un virage ordinaire, de 15 à 130 km/h") {
    for (const char* id : kCars) {
        for (double kmh : kSpeeds) {
            const Turn held = turn(id, kmh, 1.9, [](double) { return 1.0; }, true);
            const Turn tap = turn(id, kmh, 3.0, [](double t) { return t < 0.3 ? 1.0 : 0.0; }, true);
            const double ordinary = ordinaryMs2(kmh) / kG;
            MESSAGE(std::string(id) << ", " << kmh << " km/h : touche tenue " << held.at(0.5) << " g à 0,5 s, " << held.at(1.0) << " à 1 s, " << held.at(1.8) << " à 1,8 s (ordinaire " << ordinary << "), glissement "
                                    << held.slipSpeed << " m/s ; touche de 0,3 s, " << tap.highest() << " g au plus, " << tap.at(2.5) << " après 2,5 s");
            // À 15 km/h, la butée de direction peut borner le virage : il reste sous l'ordinaire.
            if (kmh > 15.0) CHECK(held.at(1.8) > 0.7 * ordinary);
            CHECK(held.at(1.8) < 1.25 * ordinary + 0.03);
            CHECK(held.at(0.3) < 0.8 * ordinary);
            CHECK(held.beyondPeak == 0.0);
            // L'avant, au plus à la moitié de son sommet (9 à 13°), sauf au pas, où la butée compte.
            if (kmh > 15.0) CHECK(held.frontSlipMax < 4.5 * kDeg);
            CHECK(tap.highest() < (kmh > 15.0 ? 0.6 : 0.8) * ordinary);
            CHECK(std::fabs(tap.at(2.5)) < 0.03);
            CHECK(std::fabs(tap.wheel.back()) < 0.2 * kDeg);
        }
    }
}

TEST_CASE("véhicule : la limite ne s'atteint qu'en insistant, et l'avant ne dépasse pas durablement son sommet") {
    for (const char* id : kCars) {
        for (double kmh : {50.0, 80.0, 110.0}) {
            const Turn keys = turn(id, kmh, 7.0, [](double) { return 1.0; }, true);
            const Turn stick = turn(id, kmh, 4.0, [](double) { return 1.0; }, false);
            const Turn half = turn(id, kmh, 4.0, [](double) { return 0.5; }, false);
            MESSAGE(std::string(id) << ", " << kmh << " km/h : touche tenue 7 s, " << keys.highest() << " g (" << keys.at(1.9) << " à 1,9 s), au-delà du sommet " << keys.beyondPeak << " s ; stick à fond " << stick.highest() << " g, au-delà "
                                    << stick.beyondPeak << " s ; stick à moitié " << half.at(3.0) << " g");
            CHECK(keys.highest() > 0.6);
            CHECK(keys.at(1.9) < 0.6 * keys.highest());
            CHECK(keys.beyondPeak < 0.1);
            CHECK(stick.highest() > 0.6);
            CHECK(stick.beyondPeak < 0.1);
            CHECK(half.at(3.0) < ordinaryMs2(kmh) / kG);
            CHECK(half.at(3.0) > 0.3 * ordinaryMs2(kmh) / kG);
        }
    }
}

TEST_CASE("véhicule : le volant revient au centre, l'aide contre-braque, et la marche arrière garde le sens de la touche") {
    // Le retour : lâchée d'un virage ordinaire, la touche ramène le volant tout droit en moins d'une seconde.
    const Turn back = turn("hot_hatch_turbo", 60.0, 4.0, [](double t) { return t < 1.8 ? 1.0 : 0.0; }, true);
    double centred = 0.0;
    for (std::size_t i = 1800; i < back.wheel.size(); ++i)
        if (std::fabs(back.wheel[i]) > 1.0 * kDeg) centred = static_cast<double>(i) * 0.001 - 1.8;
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
        CHECK(highest < 0.6);
    }
}
