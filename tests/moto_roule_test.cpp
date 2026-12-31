#include "doctest.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>

#include "revforge.h"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/steering_assist.hpp"
#include "test_support.hpp"

extern std::atomic<long> g_allocations;

// La moto qui roule (« La moto qui roule » dans docs/modele.md) : rien ne la tient debout que son pilote, au guidon. Ces essais disent ce qu'elle doit
// faire (tenir l'inclinaison que demande son virage, partir en contre-braquant, cabrer, lever l'arrière) et ce qu'elle doit pouvoir rater (tomber).

using namespace revforge;
using namespace test;

namespace {

constexpr double kG = 9.81;
constexpr double kDegrees = 180.0 / 3.141592653589793;

/** Une route mouillée, verglacée : la même, à une part de son adhérence. */
struct SlipperyGround final : FlatGround {
    double grip;
    explicit SlipperyGround(double share) : grip(share) {}
    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override {
        GroundContact c = FlatGround::probe(origin, direction, reach);
        c.grip *= grip;
        return c;
    }
};

/** Une vraie route : un dévers, et des bosses de quelques millimètres qui la creusent plus d'un côté que de l'autre. */
struct RoughRoad final : Terrain {
    double bank, wave, phase;
    RoughRoad(double crossfall, double share, double start) : bank(crossfall), wave(share), phase(start) {}
    double height(double x, double y) const {
        return bank * y + 0.5 * wave * (0.004 * std::sin(1.7 * x + phase) + 0.004 * std::sin(0.55 * x + 1.1 * y + 2.0 * phase) + 0.06 * std::sin(0.2 * y) * std::sin(0.31 * x + phase));
    }
    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override {
        constexpr double kStep = 0.01;
        GroundContact c;
        double x = origin.x, y = origin.y;
        for (int i = 0; i < 2; ++i) {
            const double z = height(x, y), gx = (height(x + kStep, y) - z) / kStep, gy = (height(x, y + kStep) - z) / kStep;
            const double l = std::sqrt(1.0 + gx * gx + gy * gy);
            const Vec3 normal{-gx / l, -gy / l, 1.0 / l};
            const double towards = dot(normal, direction);
            if (towards >= -1e-9) return {};
            const double t = dot(normal, Vec3{x, y, z} - origin) / towards;
            if (t < 0.0 || t > reach) return {};
            c.hit = true;
            c.distanceM = t;
            c.point = origin + direction * t;
            c.normal = normal;
            x = c.point.x;
            y = c.point.y;
        }
        return c;
    }
};

struct Ride {
    Powertrain powertrain;
    Vehicle bike;
    FlatGround ground;
    RigidHost host;
    double t = 0.0;
    double hz;

    Ride(const char* id, double kmh, double hostHz = 120.0) : powertrain(findPreset(id)->powertrain()), bike(powertrain), host(bike, ground, hostHz), hz(hostHz) {
        RigidState s;
        s.position = {0.0, 0.0, bike.rideHeightM()};
        s.velocity = {kmh / 3.6, 0.0, 0.0};
        host.place(s);
        bike.model().crank();
    }
    void step(double leanRad, double throttle, double brake) {
        VehicleControls c;
        c.steeringWheelRad = leanRad;
        c.throttle = throttle;
        c.brake = brake;
        host.step(c);
        t += 1.0 / hz;
    }
    double speed() const { return unrotate(host.state().orientation, host.state().velocity).x; }
    double hold(double kmh) const { return std::clamp((kmh / 3.6 - speed()) * 0.5 + 0.08, 0.0, 1.0); }
    /** Le virage que suit la moto (m/s²) : sa vitesse, et la rotation de sa trajectoire, moyennées sur `seconds`. */
    double turn(double leanRad, double kmh, double seconds) {
        const Vec3 before = host.state().velocity;
        const double from = std::atan2(before.y, before.x);
        double speeds = 0.0;
        const int steps = static_cast<int>(seconds * hz);
        for (int i = 0; i < steps; ++i) {
            step(leanRad, hold(kmh), 0.0);
            speeds += speed();
        }
        const Vec3 after = host.state().velocity;
        const double angle = std::remainder(std::atan2(after.y, after.x) - from, 2.0 * 3.141592653589793);
        return angle / seconds * speeds / steps;
    }
};

}  // namespace

TEST_CASE("moto : elle tient droite et penchée, de 8 à 300 km/h, sous un hôte à 60 et à 120 pas par seconde") {
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged"}) {
        for (const double hz : {60.0, 120.0}) {
            for (const double kmh : {8.0, 20.0, 50.0, 100.0, 200.0, 300.0}) {
                for (const double lean : {0.0, 25.0, 45.0}) {
                    Ride r(id, kmh, hz);
                    double shake = 0.0;
                    for (int i = 0; i < static_cast<int>(6.0 * hz) && !r.bike.rider().fallen; ++i) {
                        const double before = r.bike.rider().steer;
                        r.step(r.t < 1.0 ? 0.0 : lean / kDegrees, r.hold(kmh), 0.0);
                        if (r.t > 5.0) shake = std::max(shake, std::fabs(r.bike.rider().steer - before) * hz);
                    }
                    CAPTURE(std::string(id));
                    CAPTURE(hz);
                    CAPTURE(kmh);
                    CAPTURE(lean);
                    CHECK_FALSE(r.bike.rider().fallen);
                    // À 300 km/h et couchée, à fond de sa puissance, elle louvoie un peu : quelques dixièmes de degré au guidon.
                    CHECK(shake * kDegrees < (kmh < 250.0 ? 5.0 : 60.0));
                }
            }
        }
    }
}

TEST_CASE("moto : l'inclinaison est celle de son virage, tan φ = v²/(g·R), pneus ronds et pilote compris") {
    // En régime établi, la résultante du poids et de la force centrifuge passe par la ligne des contacts. Un pneu rond déplace le contact vers l'intérieur : il
    // faut pencher un peu plus ; un pilote qui se décale du même côté, un peu moins. Ensemble, moins d'un sixième du virage.
    for (const double kmh : {60.0, 100.0, 160.0}) {
        for (const double lean : {15.0, 30.0, 42.0}) {
            Ride r("bike_four", kmh);
            for (int i = 0; i < 480; ++i) r.step(r.t < 0.5 ? 0.0 : lean / kDegrees, r.hold(kmh), 0.0);
            const double measured = r.bike.rider().lean;
            const double turn = r.turn(lean / kDegrees, kmh, 1.0);
            CAPTURE(kmh);
            CAPTURE(lean);
            CHECK(measured * kDegrees == doctest::Approx(lean).epsilon(0.06));
            CHECK(turn == doctest::Approx(kG * std::tan(measured)).epsilon(0.17));
        }
    }
}

TEST_CASE("moto : pour partir à gauche, le guidon va d'abord à droite") {
    for (const double kmh : {60.0, 120.0}) {
        for (const double side : {1.0, -1.0}) {
            Ride r("bike_four", kmh);
            for (int i = 0; i < 120; ++i) r.step(0.0, r.hold(kmh), 0.0);
            double counter = 0.0, leanWhenItTurnsIn = 0.0;
            bool turnedIn = false;
            for (int i = 0; i < 120; ++i) {
                r.step(side * 35.0 / kDegrees, r.hold(kmh), 0.0);
                const RiderState& now = r.bike.rider();
                counter = std::min(counter, side * now.steer);
                if (!turnedIn && side * now.lean * kDegrees > 5.0) {
                    turnedIn = true;
                    leanWhenItTurnsIn = side * now.steer;
                }
            }
            CAPTURE(kmh);
            CAPTURE(side);
            CHECK(turnedIn);
            CHECK(counter * kDegrees < -0.2);
            // Le contre-braquage a déjà eu lieu quand elle penche : c'est lui qui la fait pencher.
            CHECK(leanWhenItTurnsIn < 0.02);
        }
    }
}

TEST_CASE("moto : arrêtée, le pilote pose un pied, et le relève en partant") {
    Ride r("bike_four", 0.0);
    for (int i = 0; i < 360; ++i) r.step(0.0, 0.0, 0.0);
    CHECK_FALSE(r.bike.rider().fallen);
    CHECK(std::fabs(r.bike.rider().foot) == doctest::Approx(1.0).epsilon(0.05));
    CHECK(std::fabs(r.speed()) < 0.2);
    for (int i = 0; i < 360; ++i) r.step(0.0, 0.35, 0.0);
    CHECK_FALSE(r.bike.rider().fallen);
    CHECK(r.speed() > 5.0);
    CHECK(std::fabs(r.bike.rider().foot) < 0.05);
}

TEST_CASE("moto : pleins gaz, elle cabre. L'aide retient la roue avant ; sans elle, le pilote en arrière la fait passer par-dessus") {
    // L'aide, au départ et en première : la roue avant se déleste, sans jamais emporter la moto.
    double highest = 0.0;
    Ride held("bike_four", 0.0);
    for (int i = 0; i < 360; ++i) held.step(0.0, 0.0, 0.0);
    for (int i = 0; i < 600; ++i) {
        held.step(0.0, 1.0, 0.0);
        highest = std::max(highest, held.bike.rider().pitch);
    }
    CHECK_FALSE(held.bike.rider().fallen);
    CHECK(highest * kDegrees < 15.0);
    CHECK(held.speed() * 3.6 > 100.0);

    // Demandée, elle se tient en l'air.
    Ride wheelie("bike_four", 50.0);
    wheelie.bike.setRiderShift(1.0);
    double least = 1e9;
    for (int i = 0; i < 504; ++i) {
        wheelie.step(0.0, 1.0, 0.0);
        // Partie de 50 km/h, trop bas dans les tours, elle ne se lève pour de bon que vers 100 km/h.
        if (wheelie.t > 3.2) least = std::min(least, wheelie.bike.rider().pitch);
    }
    CHECK_FALSE(wheelie.bike.rider().fallen);
    CHECK(least * kDegrees > 15.0);

    // Sans l'aide, le même geste finit par terre : c'est bien elle qui tenait la moto.
    Ride loop("bike_four", 50.0);
    VehicleAids none;
    none.abs = none.tractionBrakes = none.stability = false;
    loop.bike.setAids(none);
    loop.bike.setRiderShift(1.0);
    for (int i = 0; i < 480 && !loop.bike.rider().fallen; ++i) loop.step(0.0, 1.0, 0.0);
    CHECK(loop.bike.rider().fallen);
}

TEST_CASE("moto : en roue arrière, il s'équilibre au guidon et du buste, sur une route bosselée et en dévers, et repose la roue quand il coupe") {
    // Une moto dont la roue avant ne touche plus tombe en un quart de seconde si rien ne la retient. Ce qui la tient : le gyroscope de cette roue, si
    // elle tourne assez (il la laisse se lancer avant de la lever haut), et son poids.
    int seed = 0;
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged"}) {
        for (const double kmh : {0.0, 35.0, 70.0}) {
            for (const double cut : {2.4, 3.3, 9.0}) {
                ++seed;
                Vehicle bike(findPreset(id)->powertrain());
                const RoughRoad road(0.012 * (seed % 5 - 2), 0.5 + 0.25 * (seed % 3), seed);
                const double hz = seed % 2 == 0 ? 60.0 : 120.0;
                RigidHost host(bike, road, hz);
                RigidState s;
                s.position = {0.0, 0.0, bike.rideHeightM()};
                s.velocity = {kmh / 3.6, 0.0, 0.0};
                host.place(s);
                bike.model().crank();
                const double start = kmh > 0.0 ? 1.0 : 2.5;
                double lean = 0.0, highest = 0.0;
                for (int i = 0; i < static_cast<int>((start + 6.0) * hz) && !bike.rider().fallen; ++i) {
                    const double t = i / hz - start;
                    bike.setRiderShift(t > 0.0 ? 1.0 : 0.0);
                    VehicleControls c;
                    c.throttle = t > 0.0 ? (t < cut ? 1.0 : 0.0) : kmh > 0.0 ? 0.12 : 0.0;
                    host.step(c);
                    if (t > 0.5) lean = std::max(lean, std::fabs(bike.rider().lean));
                    highest = std::max(highest, bike.rider().pitch);
                }
                CAPTURE(std::string(id));
                CAPTURE(kmh);
                CAPTURE(cut);
                CAPTURE(hz);
                CHECK_FALSE(bike.rider().fallen);
                CHECK(lean * kDegrees < 15.0);
                // Lancée sur un rapport long, elle n'a plus le couple de se lever haut.
                if (cut > 5.0 && kmh < 50.0) CHECK(highest * kDegrees > 14.0);
            }
        }
    }
}

TEST_CASE("moto et monoplace : pied au plancher, la boîte séquentielle descend, et se tirer en arrière fait cabrer depuis 90 km/h") {
    // Croisière à 90 km/h, puis les gaz en grand. Les crabots restaient plaqués par le couple, et le rapport ne sortait jamais.
    struct Kick {
        int from = 0, lowest = 99;
        double gained = 0.0, pitch = 0.0;
        bool fallen = false;
    };
    const auto kick = [](const char* id, double shift) {
        Vehicle v(findPreset(id)->powertrain());
        FlatGround ground;
        RigidState s;
        s.position = {0.0, 0.0, v.rideHeightM()};
        s.velocity = {25.0, 0.0, 0.0};
        v.place(s);
        v.model().crank();
        Kick out;
        double held = 0.0, start = 0.0;
        for (int i = 0; i < 1300; ++i) {
            const double speed = unrotate(v.state().orientation, v.state().velocity).x;
            VehicleControls c;
            if (i < 800) {
                held = std::clamp(held + 0.0005 * (25.0 - speed), 0.0, 0.5);
                c.throttle = std::clamp(0.05 * (25.0 - speed) + held, 0.0, 1.0);
                out.from = v.model().gear();
                start = speed;
            } else {
                c.throttle = 1.0;
                v.setRiderShift(shift);
                if (v.model().gear() > 0) out.lowest = std::min(out.lowest, v.model().gear());
                out.gained = std::max(out.gained, speed - start);
                out.pitch = std::max(out.pitch, v.rider().pitch);
            }
            v.stepAlone(0.01, c, ground);
            out.fallen = out.fallen || v.rider().fallen;
        }
        return out;
    };
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged", "formula_v6", "formula_v10"}) {
        const Kick plain = kick(id, 0.0);
        INFO(std::string(id), " : du rapport ", plain.from, " au rapport ", plain.lowest, ", +", 3.6 * plain.gained, " km/h en 5 s");
        // La monoplace est déjà en deuxième à cette allure, et n'a rien à y gagner.
        if (plain.from > 2) CHECK(plain.lowest <= plain.from - 2);
        CHECK(plain.gained > 10.0);
        CHECK_FALSE(plain.fallen);
        if (std::string(id).rfind("bike", 0) != 0) continue;
        const Kick back = kick(id, 1.0);
        INFO("en arrière : rapport ", back.lowest, ", cabré ", 57.3 * back.pitch, "°");
        CHECK(back.lowest <= 2);
        CHECK(back.pitch > 0.4);
        CHECK_FALSE(back.fallen);
    }
}

TEST_CASE("moto et monoplace : gaz lâchés en première, la roue garde le moteur, qui retient la machine") {
    // La loi du départ laissait l'embrayage ouvert, et le moteur au ralenti à 75 km/h : ni frein moteur, ni son de décélération.
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged", "formula_v6", "formula_v10"}) {
        Vehicle v(findPreset(id)->powertrain());
        FlatGround ground;
        RigidState s;
        s.position = {0.0, 0.0, v.rideHeightM()};
        v.place(s);
        v.model().crank();
        v.model().setManual(true);
        int released = -1;
        double from = 0.0, least = 1e9;
        for (int i = 0; i < 1500; ++i) {
            const double kmh = 3.6 * v.state().velocity.x;
            VehicleControls c;
            if (i == 190) v.model().requestShift(1);
            if (i > 200 && released < 0) {
                c.throttle = 1.0;
                if (kmh > 75.0) {
                    released = i;
                    from = kmh;
                }
            }
            v.stepAlone(0.01, c, ground);
            if (released > 0 && i > released + 40 && i < released + 200) least = std::min(least, v.model().rpm() / (3.6 * v.state().velocity.x));
            if (released > 0 && i == released + 200) {
                INFO(std::string(id), " : de ", from, " à ", kmh, " km/h en 2 s, au moins ", least, " tr/min par km/h");
                CHECK(kmh < from - 12.0);
                CHECK(least > 60.0);
                CHECK_FALSE(v.rider().fallen);
                break;
            }
        }
        CHECK(released > 0);
    }
}

TEST_CASE("moto : gaz rendus, puis le poids en arrière et gaz en grand, un coup d'embrayage la cabre d'aussi bas que 27 km/h") {
    // Le moteur retenu par la roue tourne bas : sans ce geste, il fallait deux à trois secondes, et une moto ne levait plus du tout.
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged"}) {
        for (const double wait : {0.9, 2.0}) {
            Vehicle v(findPreset(id)->powertrain());
            FlatGround ground;
            RigidState s;
            s.position = {0.0, 0.0, v.rideHeightM()};
            v.place(s);
            v.model().crank();
            double released = -1.0, asked = -1.0, up = -1.0, from = 0.0;
            for (int i = 0; i < 2000 && (asked < 0.0 || i * 0.01 < asked + 3.0); ++i) {
                const double t = i * 0.01, kmh = 3.6 * v.state().velocity.x;
                if (t > 2.0 && released < 0.0 && kmh > 45.0) released = t;
                if (released > 0.0 && asked < 0.0 && t > released + wait) {
                    asked = t;
                    from = kmh;
                }
                VehicleControls c;
                c.throttle = t > 2.0 && (released < 0.0 || asked > 0.0) ? 1.0 : 0.0;
                v.setRiderShift(asked > 0.0 ? 1.0 : 0.0);
                v.stepAlone(0.01, c, ground);
                if (asked > 0.0 && up < 0.0 && v.rider().pitch * 57.3 > 20.0) up = t - asked;
            }
            INFO(std::string(id), " : reprise à ", from, " km/h, 20° en ", up, " s");
            CHECK(up > 0.0);
            CHECK(up < 1.6);
            CHECK_FALSE(v.rider().fallen);
        }
    }
}

TEST_CASE("moto : gaz en grand, la roue avant légère, elle se couche quand on le demande") {
    // Sans le poids qu'il laisse à la roue avant pour tourner (`kTurnInLoad`), elle rase la route : 1,0 s en moyenne, et un virage manqué en sortie d'épingle.
    double sum = 0.0;
    int rides = 0;
    for (double kmh : {25.0, 40.0}) {
        for (double straightS : {0.45, 0.70}) {
            for (double lean : {0.35, 0.9}) {
                Vehicle v(findPreset("bike_four")->powertrain());
                FlatGround ground;
                RigidState s;
                s.position = {0.0, 0.0, v.rideHeightM()};
                s.velocity = {kmh / 3.6, 0.0, 0.0};
                v.place(s);
                v.model().crank();
                double reached = 2.5;
                for (int i = 0; i < 550; ++i) {
                    const double t = 0.01 * (i - 250) - straightS;
                    VehicleControls c;
                    c.throttle = i < 250 ? std::clamp(0.05 * (kmh / 3.6 - length(v.state().velocity)) + 0.05, 0.0, 1.0) : 1.0;
                    if (t > 0.0) c.steeringWheelRad = lean;
                    v.stepAlone(0.01, c, ground);
                    if (reached > 2.4 && v.rider().lean > 0.5 * lean) reached = t;
                }
                CHECK_FALSE(v.rider().fallen);
                sum += reached;
                ++rides;
            }
        }
    }
    MESSAGE("la moitié de l'inclinaison demandée en ", sum / rides, " s");
    CHECK(sum / rides < 0.9);
}

TEST_CASE("moto : en marche arrière, elle recule au pas et reste debout, gaz ouverts en grand") {
    Ride r("bike_four", 0.0);
    r.bike.model().setSelector(Selector::Reverse);
    double fastest = 0.0;
    for (int i = 0; i < 960; ++i) {
        r.step(0.0, i > 120 ? 1.0 : 0.0, 0.0);
        fastest = std::min(fastest, r.speed());
    }
    CHECK_FALSE(r.bike.rider().fallen);
    CHECK(fastest < -0.5);
    CHECK(fastest > -3.2);
}

TEST_CASE("moto : freinée à fond, elle s'arrête droite ; sans les aides, l'arrière se lève et passe par-dessus") {
    // Publié : 0,80 à 0,86 g de moyenne au bord du retournement (essais de motos de sport, SAE 2019-01-0426), 1,35 g de pointe au mieux sur route.
    for (const double kmh : {60.0, 100.0, 200.0}) {
        Ride r("bike_four", kmh);
        for (int i = 0; i < 60; ++i) r.step(0.0, r.hold(kmh), 0.0);
        const double v = r.speed(), x = r.host.state().position.x;
        double lowest = 0.0;
        while (r.speed() > 0.3 && r.t < 12.0) {
            r.step(0.0, 0.0, 1.0);
            lowest = std::min(lowest, r.bike.rider().pitch);
        }
        const double mean = v * v / (2.0 * (r.host.state().position.x - x)) / kG;
        CAPTURE(kmh);
        CHECK_FALSE(r.bike.rider().fallen);
        CHECK(mean > 0.78);
        CHECK(mean < 1.25);
        CHECK(lowest * kDegrees > -15.0);
    }
    Ride over("bike_four", 100.0);
    VehicleAids none;
    none.abs = none.tractionBrakes = none.stability = false;
    over.bike.setAids(none);
    for (int i = 0; i < 480 && !over.bike.rider().fallen; ++i) over.step(0.0, 0.0, 1.0);
    CHECK(over.bike.rider().fallen);
}

TEST_CASE("moto : au clavier, à coups de touches, de gaz et de freins, elle reste sur ses roues") {
    // Un joueur affolé : gauche, droite, plein gaz, freins à fond, par tout ou rien et sans prévenir. Avant que l'arrière ne reste au sol au freinage, il
    // tombait toutes les vingt secondes.
    int falls = 0;
    double sideways = 0.0, seconds = 0.0;
    for (int ride = 0; ride < 24; ++ride) {
        const char* ids[] = {"bike_four", "bike_crossplane", "bike_supercharged"};
        unsigned state = 7919u * static_cast<unsigned>(ride + 1);
        const auto between = [&state](double a, double b) {
            state = state * 1664525u + 1013904223u;
            return a + (b - a) * (state >> 8) / 16777216.0;
        };
        const double fastest = between(40.0, 200.0);
        Ride r(ids[ride % 3], 0.7 * fastest);
        SteeringAssist assist;
        int key = 0, pedal = 0;
        double nextKey = 1.0, nextPedal = 0.0;
        while (r.t < 15.0 && !r.bike.rider().fallen) {
            const double kmh = 3.6 * r.speed();
            if (r.t > nextKey) {
                key = static_cast<int>(between(0.0, 3.0)) - 1;
                nextKey = r.t + between(0.1, 1.6);
            }
            if (r.t > nextPedal) {
                const double p = between(0.0, 1.0);
                pedal = kmh > fastest ? (p < 0.6 ? -1 : 0) : kmh < 30.0 ? 1 : p < 0.5 ? 1 : p < 0.8 ? -1 : 0;
                nextPedal = r.t + between(0.1, 1.4);
            }
            r.step(assist.applyKeys(key, 1.0 / r.hz, r.bike), pedal > 0 ? 1.0 : 0.0, pedal < 0 ? 1.0 : 0.0);
            if (kmh > 30.0) sideways = std::max(sideways, std::fabs(r.bike.output().sideslip));
        }
        CAPTURE(ride);
        CHECK_FALSE(r.bike.rider().fallen);
        falls += r.bike.rider().fallen;
        seconds += r.t;
    }
    MESSAGE("au clavier : ", falls, " chutes en ", seconds, " s ; dérive au pire ", sideways * kDegrees, "°");
}

TEST_CASE("moto : sur un sol glissant, il penche moins, et ne tombe pas de le demander") {
    // Le virage le plus serré qu'on lui demande, sur la neige tassée (0,3), l'herbe mouillée (0,4) et le gravier (0,7) : il se borne à ce que tiennent ses pneus.
    double previous = 0.0;
    for (const double grip : {0.15, 0.3, 0.4, 0.7, 1.0}) {
        for (const double kmh : {25.0, 40.0, 90.0}) {
            const Powertrain p = findPreset("bike_four")->powertrain();
            Vehicle bike(p);
            SlipperyGround ground(grip);
            RigidHost host(bike, ground, 120.0);
            RigidState s;
            s.position = {0.0, 0.0, bike.rideHeightM()};
            s.velocity = {kmh / 3.6, 0.0, 0.0};
            host.place(s);
            bike.model().crank();
            VehicleControls c;
            for (int i = 0; i < 720; ++i) {
                const double v = unrotate(host.state().orientation, host.state().velocity).x;
                c.steeringWheelRad = i < 60 ? 0.0 : (i / 240) % 2 == 0 ? 0.9 : -0.9;
                c.throttle = std::clamp((kmh / 3.6 - v) * 0.1 + 0.05, 0.0, 1.0);
                host.step(c);
            }
            CAPTURE(grip);
            CAPTURE(kmh);
            CHECK_FALSE(bike.rider().fallen);
            if (kmh == 40.0) {
                CHECK(bike.leanLimit() > previous);
                CHECK(std::tan(bike.leanLimit()) < 1.35 * grip);
                previous = bike.leanLimit();
            }
        }
    }
    CHECK(previous * kDegrees > 44.0);
    CHECK(previous * kDegrees < 58.0);
}

TEST_CASE("moto : le stick et les touches demandent une inclinaison, jusqu'à la limite, et la rendent") {
    Ride r("bike_four", 80.0);
    for (int i = 0; i < 60; ++i) r.step(0.0, r.hold(80.0), 0.0);
    SteeringAssist assist;
    double lean = 0.0;
    for (int i = 0; i < 240; ++i) {
        lean = assist.apply(1.0, 1.0 / 120.0, r.bike);
        r.step(lean, r.hold(80.0), 0.0);
    }
    CHECK(lean == doctest::Approx(r.bike.leanLimit()).epsilon(0.02));
    CHECK(r.bike.rider().lean * kDegrees > 40.0);
    // Une touche brève corrige, tenue elle couche, lâchée la moto se redresse ; à droite comme à gauche.
    for (const double side : {1.0, -1.0}) {
        SteeringAssist keys;
        double brief = 0.0;
        for (int i = 0; i < 18; ++i) brief = keys.applyKeys(side, 1.0 / 120.0, r.bike);
        CHECK(side * brief * kDegrees > 3.0);
        CHECK(side * brief * kDegrees < 22.0);
        for (int i = 0; i < 240; ++i) brief = keys.applyKeys(side, 1.0 / 120.0, r.bike);
        CHECK(side * brief == doctest::Approx(r.bike.leanLimit()).epsilon(0.02));
        for (int i = 0; i < 180; ++i) brief = keys.applyKeys(0.0, 1.0 / 120.0, r.bike);
        CHECK(brief == 0.0);
    }
}

TEST_CASE("moto : un pas de l'hôte n'alloue rien, et rend le même résultat à chaque fois") {
    auto run = [] {
        Ride r("bike_crossplane", 90.0, 60.0);
        for (int i = 0; i < 60; ++i) r.step(0.4, 0.4, 0.0);
        const long before = g_allocations.load();
        for (int i = 0; i < 180; ++i) r.step(i < 90 ? -0.6 : 0.2, i < 120 ? 0.8 : 0.0, i < 120 ? 0.0 : 0.7);
        CHECK(g_allocations.load() == before);
        return r.host.state().position;
    };
    const Vec3 a = run();
    const Vec3 b = run();
    CHECK(a.x == b.x);
    CHECK(a.y == b.y);
    CHECK(a.z == b.z);
}

TEST_CASE("moto : l'interface C la crée, dit son pilote, et la garde sous un moteur de moto") {
    revforge_error error{};
    revforge_vehicle* bike = revforge_vehicle_create("bike_four", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, &error);
    REQUIRE(bike != nullptr);
    revforge_vehicle_mount mount{};
    mount.size = sizeof mount;
    REQUIRE(revforge_vehicle_get_mount(bike, &mount) == REVFORGE_OK);
    CHECK(mount.body == REVFORGE_BODY_MOTORCYCLE);
    CHECK(mount.half_track_m[0] == 0.0);
    revforge_terrain* flat = revforge_terrain_create_flat(0.0, REVFORGE_GROUND_ASPHALT, &error);
    REQUIRE(flat != nullptr);
    revforge_body_state at{};
    at.position[2] = mount.ride_height_m;
    at.orientation[0] = 1.0;
    at.velocity[0] = 20.0;
    revforge_vehicle_place(bike, &at);
    revforge_vehicle_controls c{};
    c.throttle = 0.15;
    revforge_vehicle_output out{};
    for (int i = 0; i < 240; ++i) {
        c.steering_wheel_rad = revforge_vehicle_assist_steering(bike, i < 60 ? 0.0 : 0.7, 1.0 / 120.0);
        revforge_vehicle_step_alone(bike, 1.0 / 120.0, &c, flat);
    }
    out.size = sizeof out;
    REQUIRE(revforge_vehicle_get_output(bike, &out) == REVFORGE_OK);
    CHECK((out.rider.flags & REVFORGE_RIDER_ABOARD) != 0u);
    CHECK((out.rider.flags & REVFORGE_RIDER_FALLEN) == 0u);
    CHECK(out.rider.lean > 0.3);
    CHECK(out.rider.lean_limit > 0.7);
    CHECK(out.rider.lateral_m > 0.0);
    CHECK(out.wheels[0].load_n > 0.0);
    CHECK(out.wheels[1].load_n == 0.0);
    // Ni une moto sous une carrosserie de voiture, ni l'inverse.
    CHECK(revforge_vehicle_configure(bike, "bike_four", REVFORGE_BODY_COUPE, REVFORGE_TYRE_BODY, &error) == REVFORGE_ERROR_ARGUMENT);
    CHECK(revforge_vehicle_create("city_14", REVFORGE_BODY_MOTORCYCLE, REVFORGE_TYRE_BODY, &error) == nullptr);
    CHECK(error.code == REVFORGE_ERROR_ARGUMENT);
    revforge_terrain_destroy(flat);
    revforge_vehicle_destroy(bike);

    // Une voiture n'a pas de pilote à montrer.
    revforge_vehicle* car = revforge_vehicle_create("city_14", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, &error);
    REQUIRE(car != nullptr);
    out = {};
    out.size = sizeof out;
    revforge_vehicle_get_output(car, &out);
    CHECK(out.rider.flags == 0u);
    revforge_vehicle_destroy(car);
}

// ── Un vibreur pris penché ──

/** Le vibreur d'une courbe : une couronne qui monte de `rise` en 0,8 m et retombe en 0,4 m, avec le relief de son sol. */
struct KerbRing final : FlatGround {
    static constexpr double kWidth = 1.2, kRadius = 400.0;
    double rise = 0.05, x0 = 0.0, y0 = 0.0;
    bool laid = false;
    static double smooth(double u) { return u * u * u * (10.0 - 15.0 * u + 6.0 * u * u); }
    double across(double x, double y) const { return std::hypot(x - x0, y - y0) - kRadius; }
    double height(double x, double y) const {
        const double u = across(x, y) / kWidth;
        if (u <= 0.0 || u >= 1.0) return 0.0;
        return rise * (u < 0.66 ? smooth(u / 0.66) : 1.0 - smooth((u - 0.66) / 0.34));
    }
    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override {
        if (!laid) return FlatGround::probe(origin, direction, reach);
        constexpr double kStep = 0.005;
        GroundContact c;
        double x = origin.x, y = origin.y;
        for (int i = 0; i < 3; ++i) {
            const double z = height(x, y), gx = (height(x + kStep, y) - z) / kStep, gy = (height(x, y + kStep) - z) / kStep;
            const double l = std::sqrt(1.0 + gx * gx + gy * gy);
            const Vec3 normal{-gx / l, -gy / l, 1.0 / l};
            const double towards = dot(normal, direction);
            if (towards >= -1e-9) return {};
            const double t = dot(normal, Vec3{x, y, z} - origin) / towards;
            if (t < 0.0 || t > reach) return {};
            c.hit = true;
            c.distanceM = t;
            c.point = origin + direction * t;
            c.normal = normal;
            x = c.point.x;
            y = c.point.y;
        }
        if (const double s = across(x, y); s > 0.0 && s < kWidth) c.surface = Ground::Kerb;
        return c;
    }
};

TEST_CASE("moto : couchée au plus dans son virage, elle traverse un vibreur sans tomber") {
    // Le pneu suivait chaque barrette comme une pointe : penchée, la roue arrière décollait et retombait de travers, et une moto sur dix tombait. Un pneu
    // enveloppe ce qui est plus court que son empreinte (`envelopedRelief`).
    for (const char* id : {"bike_four", "bike_crossplane", "bike_supercharged"}) {
        for (const double kmh : {80.0, 140.0, 200.0}) {
            for (const double wanted : {0.55, 0.95}) {
                for (const double side : {-1.0, 1.0}) {
                    CAPTURE(id);
                    CAPTURE(kmh);
                    CAPTURE(wanted);
                    CAPTURE(side);
                    KerbRing ground;
                    Vehicle bike(findPreset(id)->powertrain());
                    RigidHost host(bike, ground, 120.0);
                    RigidState s;
                    s.position = {0.0, 0.0, bike.rideHeightM()};
                    s.velocity = {kmh / 3.6, 0.0, 0.0};
                    host.place(s);
                    bike.model().crank();
                    const double lean = std::min(wanted, bike.leanLimit());
                    const auto step = [&] {
                        VehicleControls c;
                        const double v = unrotate(host.state().orientation, host.state().velocity).x;
                        c.steeringWheelRad = lean;
                        c.throttle = std::clamp((kmh / 3.6 - v) * 0.5 + 0.12, 0.0, 1.0);
                        host.step(c);
                    };
                    for (int i = 0; i < 360; ++i) step();
                    REQUIRE_FALSE(bike.rider().fallen);
                    REQUIRE(bike.rider().lean > 0.3);
                    // Le bord est 4 m devant, coupé à 8°, par l'intérieur ou par l'extérieur du virage.
                    const Vec3 at = host.state().position, going = host.state().velocity;
                    const double v = std::hypot(going.x, going.y), ux = going.x / v, uy = going.y / v, nx = side * uy, ny = -side * ux;
                    const double cut = 0.14;
                    ground.x0 = at.x + 4.0 * ux - (nx * std::cos(cut) + ux * std::sin(cut)) * KerbRing::kRadius;
                    ground.y0 = at.y + 4.0 * uy - (ny * std::cos(cut) + uy * std::sin(cut)) * KerbRing::kRadius;
                    ground.laid = true;
                    bool crossed = false;
                    for (int i = 0; i < 420 && !bike.rider().fallen; ++i) {
                        step();
                        crossed = crossed || bike.output().wheels[kRearLeft].reliefM != 0.0;
                    }
                    CHECK(crossed);
                    CHECK_FALSE(bike.rider().fallen);
                }
            }
        }
    }
}

// ── La monoplace, dans la même brique ──

TEST_CASE("monoplace : ses ailes la plaquent, elle freine et tourne de plus en plus fort avec la vitesse") {
    for (const char* id : {"formula_v6", "formula_v10"}) {
        CAPTURE(id);
        const Powertrain p = findPreset(id)->powertrain();
        FlatGround ground;
        double previousStop = 0.0, previousTurn = 0.0;
        for (const double kmh : {80.0, 160.0, 240.0}) {
            CAPTURE(kmh);
            Vehicle car(p);
            RigidState s;
            s.position = {0.0, 0.0, car.rideHeightM()};
            s.velocity = {kmh / 3.6, 0.0, 0.0};
            car.place(s);
            car.model().crank();
            SteeringAssist assist;
            VehicleControls c;
            double turn = 0.0;
            for (int i = 0; i < 480; ++i) {
                const double v = unrotate(car.state().orientation, car.state().velocity).x;
                c.throttle = std::clamp((kmh / 3.6 - v) * 0.5 + 0.35, 0.0, 1.0);
                c.steeringWheelRad = assist.apply(i < 60 ? 0.0 : 1.0, 1.0 / 120.0, car);
                car.stepAlone(1.0 / 120.0, c, ground);
                if (i >= 240 && i < 300) turn += unrotate(car.state().orientation, car.acceleration()).y / 60.0;
            }
            Vehicle straight(p);
            straight.place(s);
            straight.model().crank();
            VehicleControls stop;
            stop.brake = 1.0;
            double best = 0.0;
            for (int i = 0; i < 60; ++i) {
                straight.stepAlone(1.0 / 120.0, stop, ground);
                best = std::max(best, -straight.acceleration().x);
            }
            CHECK(turn > previousTurn);
            CHECK(best > previousStop);
            previousTurn = turn;
            previousStop = best;
        }
        CHECK(previousTurn > 3.0 * kG);
        CHECK(previousStop > 3.2 * kG);
    }
}

TEST_CASE("monoplace : dans une grande courbe, ses ailes tournent aussi, et l'ESP ne la freine pas") {
    // Une monoplace prend 4,5 à 6 g entre 250 et 290 km/h (docs/modele.md). Elle en restait à 2,5 : l'ESP bornait son lacet à ce que tient son poids seul, et
    // freinait la roue avant extérieure dans chaque grande courbe.
    for (const char* id : {"formula_v6", "formula_v10"}) {
        CAPTURE(id);
        Vehicle car(findPreset(id)->powertrain());
        FlatGround ground;
        RigidState s;
        s.position = {0.0, 0.0, car.rideHeightM()};
        s.velocity = {250.0 / 3.6, 0.0, 0.0};
        car.place(s);
        car.model().crank();
        SteeringAssist assist;
        VehicleControls c;
        double best = 0.0, mean = 0.0, braked = 0.0;
        for (int i = 0; i < 600; ++i) {
            const double v = unrotate(car.state().orientation, car.state().velocity).x;
            c.throttle = std::clamp((250.0 / 3.6 - v) * 0.5 + 0.6, 0.0, 1.0);
            c.steeringWheelRad = assist.apply(i < 60 ? 0.0 : 1.0, 1.0 / 120.0, car);
            car.stepAlone(1.0 / 120.0, c, ground);
            mean += (unrotate(car.state().orientation, car.acceleration()).y - mean) / 24.0;
            best = std::max(best, mean);
            // À l'entrée, il retient encore un instant la voiture qui pivote. Ensuite, il ne reste que le roulement des pneus.
            if (i > 150 && v > 55.0) braked = std::max({braked, car.output().wheels[kFrontLeft].brakeNm, car.output().wheels[kFrontRight].brakeNm});
        }
        MESSAGE(std::string(id) << " : " << best / kG << " g en grande courbe, les freins avant à " << braked << " Nm");
        CHECK(best > 3.4 * kG);
        CHECK(braked < 80.0);
    }
}

TEST_CASE("monoplace : son robot d'embrayage ne prend pas une coupure du rupteur pour un calage") {
    // Le V6 perd 100 tr/min par milliseconde quand son rupteur coupe : lu comme un moteur que ses roues calent, l'embrayage s'ouvrait à chaque fois, et le 0 à
    // 100 prenait cinq secondes au lieu de trois.
    const Powertrain p = findPreset("formula_v6")->powertrain();
    Vehicle car(p);
    FlatGround ground;
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    car.place(s);
    car.model().crank();
    VehicleControls c;
    for (int i = 0; i < 200; ++i) car.stepAlone(0.01, c, ground);
    c.throttle = 1.0;
    double t = 0.0;
    while (car.state().velocity.x * 3.6 < 100.0 && t < 8.0) {
        car.stepAlone(0.01, c, ground);
        t += 0.01;
    }
    CHECK(t < 3.6);
    CHECK(t > 2.0);
}
