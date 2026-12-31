#include "doctest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

#include "revforge/consumption.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/line_host.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/roller_variator.hpp"
#include "revforge/steering_assist.hpp"
#include "revforge/two_stroke.hpp"

extern std::atomic<long> g_allocations;

// Le scooter : le variateur à galets, l'embrayage centrifuge, les clapets de son deux-temps, et l'engin sous son pilote (« Le variateur à galets » et « Le
// scooter » dans docs/modele.md).

using namespace revforge;

namespace {

constexpr double kDt = 0.01;
constexpr double kPi = 3.141592653589793;
constexpr double kDegrees = 180.0 / kPi;

Powertrain scooter() { return findPreset("scooter_50")->powertrain(); }

RollerSpec rollersOf(const Powertrain& p) { return gearingOf(p).box.roller; }

void drive(DrivingModel& m, double seconds, double pedal, double brake = 0.0) {
    for (int i = 0; i < static_cast<int>(seconds / kDt + 0.5); ++i) m.stepPedal(kDt, pedal, brake);
}

struct Ride {
    Powertrain powertrain;
    Vehicle bike;
    FlatGround ground;
    RigidHost host;
    double t = 0.0;
    double hz;

    explicit Ride(double kmh, double hostHz = 120.0) : powertrain(scooter()), bike(powertrain), host(bike, ground, hostHz), hz(hostHz) {
        // Le moteur se lance à l'arrêt, puis l'engin est posé en roulant.
        RigidState s;
        s.position = {0.0, 0.0, bike.rideHeightM()};
        host.place(s);
        bike.model().crank();
        for (int i = 0; i < static_cast<int>(2.0 * hz); ++i) host.step({});
        if (kmh <= 0.0) return;
        s.velocity = {kmh / 3.6, 0.0, 0.0};
        host.place(s);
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
    double hold(double kmh) const { return std::clamp((kmh / 3.6 - speed()) * 0.8 + 0.2, 0.0, 1.0); }
};

}  // namespace

TEST_CASE("scooter : la courroie perd ce qu'on a mesuré, et ses galets pèsent ce qu'ils pèsent") {
    const Powertrain p = scooter();
    const RollerSpec v = rollersOf(p);
    REQUIRE(v.fitted);
    // Łatas et Kot (2023), un scooter de 49 cm³ et 3,5 kW : 500 à 1000 W perdus de 3150 à 6000 tr/min, une courroie à 13,85, 20,05 et 26,38 m/s.
    GearboxConfig box = p.gearbox;
    const RollerSpec measured = designRollers(box, 2.493, 0.789, 5.0, 4.5, 6500.0, 1700.0);
    const struct { double rpm, beltMs, lossW; } points[] = {{3150, 13.85, 500}, {4560, 20.05, 750}, {6000, 26.38, 1000}};
    for (const auto& at : points) {
        const double omega = at.rpm * kPi / 30.0;
        const double torque = 5.0;
        const RollerBelt belt = rollerBelt(measured, 0.9, torque);
        CAPTURE(at.rpm);
        CHECK(omega * rollerRadii(measured, 0.9).primary == doctest::Approx(at.beltMs).epsilon(0.05));
        CHECK(rollerLossNm(measured, 0.9, belt) * omega + 0.02 * torque * omega == doctest::Approx(at.lossW).epsilon(0.15));
    }
    // Ceux du commerce pour un 50 : six galets de 4 à 8 g.
    MESSAGE("galets de ", v.rollerG, " g ; embrayage à ", v.clutchInRpm, " tr/min ; poulies de ", 1000.0 * rollerRadii(v, v.low).primary, " à ",
            1000.0 * rollerRadii(v, v.high).primary, " mm");
    CHECK(v.rollerG > 4.0);
    CHECK(v.rollerG < 8.0);
    CHECK(v.rollerG == v.stockRollerG);
    // La courroie garde sa longueur, et la course ramène bien chaque rapport.
    for (double ratio = v.high; ratio < v.low; ratio += 0.1) {
        const CvtRadii r = rollerRadii(v, ratio);
        CHECK(r.secondary / r.primary == doctest::Approx(ratio).epsilon(1e-9));
        CHECK(rollerRatioAt(v, rollerTravelAt(v, ratio)) == doctest::Approx(ratio).epsilon(1e-6));
    }
}

TEST_CASE("scooter : le régime ne vient que des galets : plus légers il monte, un ressort plus dur aussi") {
    const Powertrain p = scooter();
    const RollerSpec v = rollersOf(p);
    const PowerSummary peak = powerSummary(p);
    const double torque = peak.peakPowerKw * 1000.0 / (peak.peakPowerRpm * kPi / 30.0);
    // À pleine charge, le même régime à tous les rapports, celui de la puissance : la rampe est taillée pour cela.
    for (const double ratio : {2.4, 1.8, 1.2, 0.8}) CHECK(rollerBalanceRpm(v, ratio, torque) == doctest::Approx(peak.peakPowerRpm).epsilon(0.06));
    // Des galets plus légers d'un quart : √(1/0,75), 15 % de plus.
    Powertrain light = p;
    light.gearbox.rollerG = static_cast<float>(0.75 * v.rollerG);
    const RollerSpec l = rollersOf(light);
    CHECK(rollerBalanceRpm(l, 1.2, torque) / rollerBalanceRpm(v, 1.2, torque) == doctest::Approx(std::sqrt(1.0 / 0.75)).epsilon(0.01));
    // Un ressort plus dur de moitié : plus haut, et la courroie tient plus.
    Powertrain stiff = p;
    stiff.gearbox.contraSpring = 150.0f;
    const RollerSpec s = rollersOf(stiff);
    CHECK(rollerBalanceRpm(s, 1.2, torque) > 1.03 * rollerBalanceRpm(v, 1.2, torque));
    CHECK(rollerBelt(s, 1.2, torque).arcShare < rollerBelt(v, 1.2, torque).arcShare);
    // Sans charge, les galets gagnent plus tôt : le moteur redescend quand on relâche.
    CHECK(rollerBalanceRpm(v, 1.2, 0.0) < 0.75 * rollerBalanceRpm(v, 1.2, torque));
}

TEST_CASE("scooter : arrêté il ne tire pas ; gaz en grand, le moteur tient sa note pendant que la vitesse monte") {
    const Powertrain p = scooter();
    const RollerSpec v = rollersOf(p);
    DrivingModel m(p);
    m.crank();
    drive(m, 6.0, 0.0);
    CHECK(m.speedKmh() == 0.0);
    CHECK_FALSE(m.stalled());
    CHECK(m.rpm() < 0.75 * v.clutchInRpm);
    double lowest = 1e9, highest = 0.0, biteRpm = 0.0;
    bool finished = false;
    for (int i = 0; i < 9000 && !finished; ++i) {
        m.stepPedal(kDt, 1.0, 0.0);
        if (biteRpm == 0.0 && m.speedKmh() > 0.3) biteRpm = m.rpm();
        if (m.speedKmh() > 22.0 && m.speedKmh() < 50.0) {
            lowest = std::min(lowest, m.rpm());
            highest = std::max(highest, m.rpm());
        }
        finished = m.speedKmh() > 50.0;
    }
    MESSAGE("de 22 à 50 km/h : ", lowest, " à ", highest, " tr/min ; prise à ", biteRpm);
    REQUIRE(finished);
    CHECK(biteRpm > 0.95 * v.clutchInRpm);
    CHECK(highest / lowest < 1.08);
    CHECK(m.variatorRatio() < 0.9);
    CHECK(m.gear() == 1);
    // Un scooter de 50 cm³ : une soixantaine de km/h au bout, sans limiteur de vitesse.
    drive(m, 40.0, 1.0);
    MESSAGE("au bout : ", m.speedKmh(), " km/h à ", m.rpm(), " tr/min");
    CHECK(m.speedKmh() > 54.0);
    CHECK(m.speedKmh() < 66.0);
    CHECK(m.speedKmh() == doctest::Approx(topSpeedKmh(p)).epsilon(0.05));
    // Lâché, il ralentit sur la courroie, puis l'embrayage s'ouvre et le moteur reprend son ralenti sans caler.
    drive(m, 4.0, 0.0);
    CHECK(m.rpm() < 6000.0);
    drive(m, 8.0, 0.0, 0.6);
    CHECK(m.speedKmh() < 0.1);
    CHECK_FALSE(m.stalled());
    drive(m, 2.0, 0.0);
    CHECK(m.rpm() < v.clutchInRpm);
    CHECK(m.variatorRatio() == doctest::Approx(v.low).epsilon(0.01));
}

TEST_CASE("scooter : à 30 km/h, il boit ce qu'on en publie, à un tiers près") {
    // Yamaha Technical Review 28, un 50 deux-temps de 74 kg : 60 km/L à 30 km/h, soit 1,67 L/100 km.
    DrivingModel m(scooter());
    m.crank();
    double integral = 0.0;
    const auto hold = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) {
            const double error = 30.0 - m.speedKmh();
            if (std::fabs(error) < 5.0) integral = std::clamp(integral + error * 0.02 * kDt, 0.0, 1.0);
            m.stepPedal(kDt, std::clamp(integral + 0.05 * error, 0.0, 1.0), 0.0);
        }
    };
    hold(60.0);
    m.resetTrip();
    hold(60.0);
    MESSAGE("à 30 km/h : ", m.consumption().fuelAvgLper100km(), " L/100 km à ", m.rpm(), " tr/min");
    CHECK(m.consumption().fuelAvgLper100km() > 1.3);
    CHECK(m.consumption().fuelAvgLper100km() < 2.2);
}

TEST_CASE("scooter : sur les roues d'un hôte, le même départ que le modèle interne") {
    const Powertrain p = scooter();
    DrivingModel own(p);
    own.crank();
    drive(own, 3.0, 0.0);
    double inside = 0.0;
    while (own.speedKmh() < 40.0 && inside < 60.0) {
        own.stepPedal(kDt, 1.0, 0.0);
        inside += kDt;
    }
    DrivingModel m(p);
    m.attachWheels();
    m.crank();
    LineHost host(p);
    WheelControls c;
    double t = 0.0, reached = 0.0;
    for (int i = 0; i < 120 * 60 && reached == 0.0; ++i) {
        c.pedal = t < 3.0 ? 0.0 : 1.0;
        m.stepWheels(1.0 / 120.0, c, host.body(), host.contacts(m.wheelOutputs()));
        host.advance(1.0 / 120.0, m.bodyOutput());
        t += 1.0 / 120.0;
        if (host.speedMs() * 3.6 >= 40.0) reached = t - 3.0;
    }
    MESSAGE("0 à 40 km/h : ", inside, " s en interne, ", reached, " s chez l'hôte");
    CHECK(reached == doctest::Approx(inside).epsilon(0.03));
}

TEST_CASE("scooter : une courroie qu'on force finit par lâcher, celle d'origine non") {
    Powertrain weak = scooter();
    weak.gearbox.limitNm = 2.0f;
    DrivingModel m(weak);
    m.crank();
    drive(m, 3.0, 0.0);
    drive(m, 60.0, 1.0);
    const double stuck = m.speedKmh();
    DrivingModel stock(scooter());
    stock.crank();
    drive(stock, 3.0, 0.0);
    drive(stock, 60.0, 1.0);
    CHECK(stuck < 0.8 * stock.speedKmh());
    CHECK_FALSE(stock.broken());
}

TEST_CASE("deux-temps : des clapets remplissent mieux le carter en bas, et rien ne change sans eux") {
    EngineConfig e = scooter().engine;
    REQUIRE(e.reedValves);
    EngineConfig ported = e;
    ported.reedValves = false;
    // En bas, la jupe du piston laisse repartir vers le carburateur ce que le carter vient d'avaler ; des clapets, non.
    for (const double rpm : {1600.0, 2400.0, 3200.0}) {
        CAPTURE(rpm);
        CHECK(twoStrokeFullLoad(e, rpm).charging > 1.2 * twoStrokeFullLoad(ported, rpm).charging);
    }
    // En haut, où l'inertie de la pipe suffisait, l'écart se resserre.
    const double top = twoStrokeFullLoad(e, 6400.0).charging / twoStrokeFullLoad(ported, 6400.0).charging;
    CHECK(top > 1.0);
    CHECK(top < 1.2);
    // Un quatre-temps les ignore.
    Powertrain car = findPreset("city_14")->powertrain();
    const double before = torqueCurveNm(car, 3000.0);
    car.engine.reedValves = true;
    CHECK(torqueCurveNm(car, 3000.0) == before);
}

TEST_CASE("scooter : il tient droit et penché, de 8 à 55 km/h, sous un hôte à 60 et à 120 pas par seconde") {
    for (const double hz : {60.0, 120.0}) {
        for (const double kmh : {8.0, 12.0, 20.0, 30.0, 45.0, 55.0}) {
            for (const double lean : {0.0, 20.0, 35.0}) {
                Ride r(kmh, hz);
                const double before = r.t;
                while (r.t - before < 6.0 && !r.bike.rider().fallen) r.step(r.t - before < 1.0 ? 0.0 : lean / kDegrees, r.hold(kmh), 0.0);
                CAPTURE(hz);
                CAPTURE(kmh);
                CAPTURE(lean);
                CHECK_FALSE(r.bike.rider().fallen);
                // Lentement, il garde une part de l'inclinaison en réserve.
                if (kmh >= 30.0) CHECK(r.bike.rider().lean * kDegrees == doctest::Approx(lean).epsilon(0.08));
            }
        }
    }
}

TEST_CASE("scooter : freiné à fond, sans antiblocage, il s'arrête droit") {
    for (const double kmh : {25.0, 45.0}) {
        Ride r(kmh);
        for (int i = 0; i < 60; ++i) r.step(0.0, r.hold(kmh), 0.0);
        const double v = r.speed(), x = r.host.state().position.x;
        while (r.speed() > 0.3 && r.t < 12.0) r.step(0.0, 0.0, 1.0);
        const double mean = v * v / (2.0 * (r.host.state().position.x - x)) / 9.81;
        CAPTURE(kmh);
        CHECK_FALSE(r.bike.rider().fallen);
        CHECK(mean > 0.5);
        CHECK(mean < 0.85);
    }
}

TEST_CASE("scooter : au clavier, à coups de touches, de gaz et de freins, il reste sur ses roues") {
    for (int ride = 0; ride < 24; ++ride) {
        unsigned state = 7919u * static_cast<unsigned>(ride + 1);
        const auto between = [&state](double a, double b) {
            state = state * 1664525u + 1013904223u;
            return a + (b - a) * (state >> 8) / 16777216.0;
        };
        const double fastest = between(20.0, 58.0);
        Ride r(0.7 * fastest);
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
                const double q = between(0.0, 1.0);
                pedal = kmh > fastest ? (q < 0.6 ? -1 : 0) : kmh < 10.0 ? 1 : q < 0.5 ? 1 : q < 0.8 ? -1 : 0;
                nextPedal = r.t + between(0.1, 1.4);
            }
            r.step(assist.applyKeys(key, 1.0 / r.hz, r.bike), pedal > 0 ? 1.0 : 0.0, pedal < 0 ? 1.0 : 0.0);
        }
        CAPTURE(ride);
        CHECK_FALSE(r.bike.rider().fallen);
    }
}

TEST_CASE("scooter : un pas de l'hôte n'alloue rien, et rend le même résultat à chaque fois") {
    const auto run = [] {
        Ride r(0.0, 60.0);
        const long before = g_allocations.load();
        for (int i = 0; i < 480; ++i) r.step(i > 240 ? 0.2 : 0.0, i < 420 ? 1.0 : 0.0, i < 420 ? 0.0 : 0.7);
        CHECK(g_allocations.load() == before);
        return r.host.state().position;
    };
    const Vec3 a = run();
    const Vec3 b = run();
    CHECK(a.x == b.x);
    CHECK(a.y == b.y);
    CHECK(a.z == b.z);
}

TEST_CASE("scooter : après une nuit dehors, son petit démarreur le lance, de -10 à 35 °C, et il part gaz ouverts") {
    for (const double ambient : {-10.0, 0.0, 20.0, 35.0}) {
        CAPTURE(ambient);
        Powertrain p = findPreset("scooter_50")->powertrain();
        p.engine.startTemp = StartTemp::Cold;
        p.engine.ambientC = static_cast<float>(ambient);
        DrivingModel model(p);
        model.halt();
        model.crank();
        int ms = 0;
        while (ms < 15000 && model.cranking()) {
            model.stepNeutral(0.001, 0.0);
            ++ms;
        }
        CHECK(ms < 3000);
        for (int i = 0; i < 3000; ++i) model.stepNeutral(0.001, 0.0);
        CHECK_FALSE(model.stalled());
        CHECK(model.rpm() > 0.95 * idleRpmOf(p));
        // Au ralenti accéléré, les masselottes ne touchent pas la cloche : il ne part pas tout seul.
        CHECK(std::fabs(model.speedKmh()) < 0.5);
        for (int i = 0; i < 20000; ++i) model.stepPedal(0.001, 1.0, 0.0);
        MESSAGE("par ", ambient, " °C : lancé en ", ms, " ms, ", model.speedKmh(), " km/h au bout de 20 s");
        CHECK(model.speedKmh() > 30.0);
    }
}

TEST_CASE("petit moteur : démarreur, induit et batterie suivent la cylindrée sous un demi-litre, et rien ne change au-dessus") {
    EngineConfig e = findPreset("scooter_50")->powertrain().engine;
    CHECK(e.smallEngineShare() == doctest::Approx(std::pow(e.displacementCc / 500.0, 2.0 / 3.0)));
    CHECK(e.toProfile().starter.powerKw < 0.25);
    std::size_t count = 0;
    const Preset* all = presets(count);
    for (std::size_t k = 0; k < count; ++k) {
        const Powertrain p = all[k].powertrain();
        if (p.electric || p.engine.displacementCc < 500) continue;
        CAPTURE(std::string(all[k].id));
        CHECK(p.engine.smallEngineShare() == 1.0);
    }
}

TEST_CASE("deux-temps : le froid ne le freine que par le film de son cylindre, qui chauffe avec le métal") {
    // Le même moteur, à quatre puis à deux temps : sans palier lisse, il cisaille moins d'huile.
    EngineConfig e = findPreset("two_stroke_triple")->powertrain().engine;
    EngineConfig four = e;
    four.cycle = EngineCycle::FourStroke;
    CHECK(hydrodynamicNmPerRpm(e) > 0.0);
    CHECK(hydrodynamicNmPerRpm(e) / e.sweptCcPerTwoTurns() < 0.8 * hydrodynamicNmPerRpm(four) / four.sweptCcPerTwoTurns());
    // Dix minutes de route après une nuit à 0 °C : le métal est chaud, et le froid ne coûte presque plus rien.
    Powertrain p = findPreset("scooter_50")->powertrain();
    p.engine.startTemp = StartTemp::Cold;
    p.engine.ambientC = 0.0f;
    DrivingModel model(p);
    for (int i = 0; i < 2000; ++i) model.stepPedal(0.001, 0.8, 0.0);
    const double early = model.coldFrictionNm() / std::max(model.rpm(), 1.0);
    for (int i = 0; i < 600000; ++i) model.stepPedal(0.001, 0.8, 0.0);
    const double late = model.coldFrictionNm() / std::max(model.rpm(), 1.0);
    CHECK(early > 0.0);
    CHECK(late < 0.15 * early);
}
