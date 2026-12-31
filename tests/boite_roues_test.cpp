#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "doctest.h"
#include "revforge/chassis.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/line_host.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/shift_logic.hpp"
#include "revforge/tyre.hpp"
#include "revforge/vehicle.hpp"
#include "test_support.hpp"

using namespace revforge;

// La boîte sur les roues d'un hôte et sur la brique véhicule (« La boîte sur les roues d'un hôte » dans docs/modele.md) : elle ne fait
// rien qu'elle déferait aussitôt, elle accorde le moteur aux roues avant que l'embrayage morde, et elle ne monte pas pendant que les
// roues patinent (cette règle-là, le modèle interne l'a aussi ; le reste de sa logique est d'origine).

namespace {

constexpr double kG = 9.81;

const char* const kCars[] = {"city_14", "four_cyl_sport", "inline_six", "flat_six", "diesel_four", "retro_coupe"};
constexpr ShiftMode kModes[] = {ShiftMode::Eco, ShiftMode::Normal, ShiftMode::Sport, ShiftMode::Track};
const char* const kModeNames[] = {"éco", "normal", "sport", "piste"};

Powertrain preset(const char* id) {
    const Preset* p = findPreset(id);
    REQUIRE(p != nullptr);
    return test::withMemo(p->powertrain());
}

Powertrain preset(const char* id, GearboxKind kind) {
    Powertrain p = preset(id);
    p.gearbox.kind = kind;
    return p;
}

/** Une voiture sur la brique véhicule, et ce que fait sa boîte : ses passages, ses allers-retours, l'écart à la morsure, le glissement. */
struct Trip {
    Vehicle car;
    FlatGround ground{0.0};
    Path path;
    PathDriver pilot;
    double t = 0.0;
    int gear = 0;
    int shifts = 0, ups = 0, hunts = 0;
    int lastSense = 0;
    double lastShiftS = -100.0;
    /** L'écart entre le moteur et les roues quand l'embrayage commence à mordre après un rétrogradage (tr/min). */
    double biteRpm = 0.0;
    /** Le plus fort glissement d'une roue motrice (m/s), et le régime de la voiture dans le rapport engagé, en part du régime maximal. */
    double slipMs = 0.0, carShare = 0.0;
    bool biting = false, down = false, stalled = false;

    Trip(const Powertrain& p, const Path& route) : car(p), path(route), pilot(path) { pilot.setIntegral(0.005); }
    Trip(const Trip&) = delete;

    void roll(double ms, double yawRate = 0.0) {
        RigidState s;
        s.position = {0.0, 0.0, car.rideHeightM()};
        s.velocity = {ms, 0.0, 0.0};
        s.angularVelocity = {0.0, 0.0, yawRate};
        car.place(s);
        pilot.setSpeed(ms);
    }
    double speed() const { return dot(car.state().velocity, rotate(car.state().orientation, {1.0, 0.0, 0.0})); }
    double accel() const { return dot(car.acceleration(), rotate(car.state().orientation, {1.0, 0.0, 0.0})); }
    DrivingModel& model() { return car.model(); }
    double wheelRpm(int g) const { return car.model().wheelRpm() * car.model().gearing().overall[static_cast<std::size_t>(g - 1)]; }

    /** Oublie ce qui a été mesuré jusqu'ici (la mise en route). */
    void forget() {
        shifts = ups = hunts = lastSense = 0;
        lastShiftS = -100.0;
        biteRpm = slipMs = carShare = 0.0;
    }
    VehicleControls wanted() { return pilot.drive(car, car.state(), 0.001); }
    void step(double throttle, double brake) {
        VehicleControls c = wanted();
        // Le suiveur de chemin ne sait pas reculer : volant droit.
        if (car.model().reversing()) c.steeringWheelRad = 0.0;
        c.throttle = throttle;
        c.brake = brake;
        car.stepAlone(0.001, c, ground);
        t += 0.001;
        const DrivingModel& m = car.model();
        if (m.gear() != gear) {
            if (gear > 0 && m.gear() > 0) {
                const int sense = m.gear() > gear ? 1 : -1;
                ++shifts;
                if (sense > 0) ++ups;
                // Un passage défait en moins de trois secondes, sans que rien ne l'ait demandé.
                if (lastSense != 0 && sense != lastSense && t - lastShiftS < 3.0) ++hunts;
                lastSense = sense;
                lastShiftS = t;
                down = sense < 0;
            } else {
                down = false;
            }
            gear = m.gear();
        }
        stalled = stalled || m.stalled();
        for (int i = 0; i < kWheels; ++i) {
            if (drivenWheel(m.driveline().drive, i)) slipMs = std::max(slipMs, std::fabs(car.output().wheels[static_cast<std::size_t>(i)].slipSpeedX));
        }
        if (gear > 0 && m.meshed()) carShare = std::max(carShare, speed() / m.driveline().radiusM * m.gearing().overall[static_cast<std::size_t>(gear - 1)] * 60.0 / 6.283185307179586 / m.redlineRpm());
        const bool bites = m.box().kind != GearboxKind::Converter && m.box().kind != GearboxKind::Cvt && m.meshed() && gear > 0 && m.clutch() > 0.02;
        if (bites && !biting && down) biteRpm = std::max(biteRpm, std::fabs(m.rpm() - wheelRpm(gear)));
        biting = bites;
    }
    /** Vitesse tenue, d'un pied calme : une régulation lente, sans frein. */
    void hold(double seconds, double kmh) {
        const double most = kmh > 70.0 ? 0.7 : 0.25;
        double foot = kmh > 70.0 ? 0.3 : 0.1;
        pilot.setSpeed(kmh / 3.6);
        const int n = static_cast<int>(seconds * 1000.0);
        for (int i = 0; i < n; ++i) {
            foot += (std::min(wanted().throttle, most) - foot) * 0.002;
            step(foot, 0.0);
        }
    }
    /** Freine à cette décélération (m/s²) jusqu'à cette vitesse : la pédale la suit. */
    void brakeTo(double decel, double kmh) {
        double pedal = 0.02, felt = 0.0;
        for (int i = 0; i < 20000 && speed() * 3.6 > kmh; ++i) {
            pedal = std::clamp(pedal + (decel - felt) / kG * 0.0006, 0.0, 0.9);
            step(0.0, pedal);
            felt -= (felt + accel()) * 0.02;
        }
    }
};

/** Une vitesse tenue, droit ou en virage, après deux secondes de mise en route. */
struct Held {
    int shifts = 0, hunts = 0;
    double slipMs = 0.0;
};

Held holdAt(const Powertrain& p, ShiftMode mode, double kmh, double lateralG, double seconds = 8.0) {
    const double v = kmh / 3.6, radius = lateralG > 0.0 ? std::max(v * v / (lateralG * kG), 15.0) : 0.0;
    Trip d(p, lateralG > 0.0 ? Path::circle(radius, true) : Path::straight(3000.0));
    d.model().setShiftMode(mode);
    d.roll(v, lateralG > 0.0 ? v / radius : 0.0);
    d.hold(2.0, kmh);
    d.slipMs = 0.0;
    d.hold(seconds, kmh);
    return {d.shifts, d.hunts, d.slipMs};
}

}  // namespace

TEST_CASE("boîte, roues d'un hôte : l'aller et le retour d'un passage gardent leur hystérésis, sur tous les moteurs et dans tous les modes") {
    std::size_t count = 0;
    const Preset* all = presets(count);
    int crossed = 0, engines = 0;
    for (std::size_t k = 0; k < count; ++k) {
        const Powertrain p = test::withMemo(all[k].powertrain());
        // Un variateur à galets n'a aucun rapport à passer.
        if (p.electric || p.gearbox.kind == GearboxKind::Rollers) continue;
        ++engines;
        const ShiftMap m = buildShiftMap(p, gearingOf(p));
        // La cause : en normal, la première monte sous le plancher de la seconde (`CHECK` plus bas : sur presque toutes les boîtes).
        if (upshiftPoint(m, ShiftMode::Normal, 1, 0.0) / m.stepAt(1) < downshiftFloor(m, ShiftMode::Normal)) ++crossed;
        for (const ShiftMode mode : kModes) {
            for (int gear = 1; gear < m.gears; ++gear) {
                for (int i = 0; i <= 10; ++i) {
                    const double demand = 0.1 * i;
                    const double up = heldUpshift(m, mode, gear, demand);
                    const double floor = heldFloor(m, mode, gear + 1, demand);
                    const double band = shiftHysteresis(m, gear);
                    CAPTURE(std::string(all[k].id));
                    CAPTURE(gear);
                    CAPTURE(demand);
                    // Les derniers rapports d'une moto se suivent à 7 % : la bande y est plus étroite.
                    CHECK(band > (bodySpec(p.car.body).open.open ? 1.01 : 1.02));
                    // Monté, on est au-dessus du plancher, toute l'hystérésis comprise ; redescendu, sous le point de montée d'autant.
                    CHECK(up / m.stepAt(gear) >= floor * band * (1.0 - 1e-12));
                    CHECK(up >= upshiftPoint(m, mode, gear, demand));
                    CHECK(up < m.redline * 0.998);
                    CHECK(floor <= downshiftFloor(m, mode));
                    CHECK(floor >= downshiftFloor(m, ShiftMode::Eco) * (1.0 - 1e-12));
                }
            }
        }
    }
    MESSAGE(crossed << " moteurs sur " << engines << " montent de première, en normal, sous le plancher de la seconde");
    CHECK(crossed > engines / 2);
}

TEST_CASE("boîte, véhicule : à vitesse tenue, de 10 à 130 km/h, droit comme en virage, aucun aller-retour") {
    for (const char* id : kCars) {
        const Powertrain p = preset(id);
        int shifts = 0;
        double slip = 0.0;
        for (const double kmh : {10.0, 15.0, 20.0, 25.0, 30.0, 40.0, 60.0, 90.0, 130.0}) {
            for (const double lateralG : {0.0, 0.25}) {
                const Held h = holdAt(p, ShiftMode::Normal, kmh, lateralG);
                CAPTURE(std::string(id));
                CAPTURE(kmh);
                CAPTURE(lateralG);
                CHECK(h.hunts == 0);
                CHECK(h.shifts <= 1);
                // Sous 60 km/h, un pied léger ne fait pas glisser un pneu de plus de 2 % de 60 km/h.
                if (kmh <= 60.0) CHECK(h.slipMs < 0.35);
                shifts += h.shifts;
                if (kmh <= 60.0) slip = std::max(slip, h.slipMs);
            }
        }
        MESSAGE(std::string(id) << " : " << shifts << " passages en 18 essais de 10 s, glissement de 10 à 60 km/h " << slip << " m/s au plus");
    }
}

TEST_CASE("boîte, véhicule : aucun aller-retour dans aucun mode ni sur aucune boîte") {
    for (const char* id : {"four_cyl_sport", "inline_six", "retro_coupe", "diesel_four"}) {
        for (const double kmh : {20.0, 25.0, 40.0}) {
            CAPTURE(std::string(id));
            CAPTURE(kmh);
            for (std::size_t k = 0; k < std::size(kModes); ++k) {
                CAPTURE(std::string(kModeNames[k]));
                CHECK(holdAt(preset(id), kModes[k], kmh, 0.25).hunts == 0);
            }
            for (const GearboxKind kind : {GearboxKind::Synchro, GearboxKind::Sequential, GearboxKind::DualClutch, GearboxKind::Converter, GearboxKind::Cvt}) {
                CAPTURE(static_cast<int>(kind));
                const Held h = holdAt(preset(id, kind), ShiftMode::Normal, kmh, 0.25);
                CHECK(h.hunts == 0);
                CHECK(h.slipMs < 0.35);
            }
        }
    }
}

TEST_CASE("boîte, véhicule : au freinage vers une épingle, le moteur est accordé aux roues avant que l'embrayage morde") {
    for (const char* id : kCars) {
        for (const GearboxKind kind : {GearboxKind::Synchro, GearboxKind::DualClutch, GearboxKind::Converter, GearboxKind::Cvt}) {
            for (const ShiftMode mode : {ShiftMode::Normal, ShiftMode::Track}) {
                Trip d(preset(id, kind), Path::straight(6000.0));
                d.model().setShiftMode(mode);
                d.roll(110.0 / 3.6);
                d.hold(2.5, 110.0);
                d.forget();
                d.brakeTo(0.4 * kG, 9.0);
                CAPTURE(std::string(id));
                CAPTURE(static_cast<int>(kind));
                CAPTURE(static_cast<int>(mode));
                MESSAGE(std::string(id) << ", boîte " << static_cast<int>(kind) << ", mode " << static_cast<int>(mode) << " : " << d.shifts << " passages, rapport " << d.gear << ", écart à la morsure " << d.biteRpm
                                        << " tr/min, glissement " << d.slipMs << " m/s");
                // Rapport après rapport jusqu'en bas, sans jamais remonter.
                CHECK(d.ups == 0);
                CHECK(d.gear <= 2);
                // Une CVT n'a de rapports, simulés, qu'en mode piste.
                if (kind != GearboxKind::Cvt || mode == ShiftMode::Track) CHECK(d.shifts >= 2);
                // Accordé à 100 tr/min (`kMatchedRpm`), plus ce que les roues ont bougé le temps que l'embrayage se ferme.
                CHECK(d.biteRpm < 160.0);
                // Le frein demande 0,4 g : le rapport qui entre n'ajoute pas de glissement. 1 m/s : 4 % de 90 km/h, 10 % de 36.
                CHECK(d.slipMs < 1.0);
                CHECK_FALSE(d.stalled);
            }
        }
    }
}

TEST_CASE("boîte, véhicule : une montée pied léger ne fait pas glisser les pneus, et ne se défait pas") {
    for (const char* id : kCars) {
        for (const GearboxKind kind : {GearboxKind::Synchro, GearboxKind::DualClutch, GearboxKind::Converter, GearboxKind::Cvt}) {
            Trip d(preset(id, kind), Path::straight(6000.0));
            d.pilot.setSpeed(100.0);
            // Le départ embraye depuis l'arrêt : on mesure ensuite.
            const double pedal = std::string(id) == "diesel_four" ? 0.3 : 0.2;
            for (int i = 0; i < 1500; ++i) d.step(pedal, 0.0);
            d.forget();
            for (int i = 0; i < 25000 && d.speed() * 3.6 < 60.0; ++i) d.step(pedal, 0.0);
            CAPTURE(std::string(id));
            CAPTURE(static_cast<int>(kind));
            MESSAGE(std::string(id) << ", boîte " << static_cast<int>(kind) << " : " << d.ups << " montées, glissement " << d.slipMs << " m/s");
            if (kind != GearboxKind::Cvt) CHECK(d.ups >= 1);
            CHECK(d.hunts == 0);
            CHECK(d.slipMs < 0.8);
        }
    }
}

TEST_CASE("boîte, roues d'un hôte : pas de montée pendant que les roues patinent") {
    // Au plancher, sans antipatinage, sur une route mouillée (0,6 du sec) puis glissante (0,35) : les roues patinent longtemps. L'hôte va
    // au pas de 1 ms, pour lire le glissement que lit la décision.
    for (const char* id : {"city_14", "inline_six", "flat_six", "retro_coupe"}) {
        for (const double grip : {0.6, 0.35}) {
            for (const ShiftMode mode : {ShiftMode::Normal, ShiftMode::Sport}) {
                const Powertrain p = preset(id);
                DrivingModel model(p);
                model.setShiftMode(mode);
                model.attachWheels();
                LineHost host(p);
                for (int i = 0; i < kWheels; ++i) host.setGrip(i, grip);
                WheelControls c;
                c.pedal = 1.0;
                int ups = 0, spinning = 0, last = 0;
                double spunS = 0.0, worst = 0.0;
                for (int i = 0; i < 20000; ++i) {
                    const double before = model.wheelSlipRatio();
                    model.stepWheels(0.001, c, host.body(), host.contacts(model.wheelOutputs()));
                    host.advance(0.001, model.bodyOutput());
                    if (model.gear() > 0 && before > tyrePeakSlip()) spunS += 0.001;
                    // Le passage commence : la décision vient d'être prise, sur le glissement du pas d'avant.
                    const int target = model.shifting() ? model.pendingGear() : 0;
                    if (target > model.gear() && model.gear() > 0 && target != last) {
                        ++ups;
                        worst = std::max(worst, before);
                        if (before > tyrePeakSlip() + 1e-9) ++spinning;
                    } else if (model.gear() == target && target > 1 && target != last && model.gearing().box.kind == GearboxKind::DualClutch) {
                        // Un double embrayage est déjà au rapport suivant.
                        ++ups;
                        worst = std::max(worst, before);
                        if (before > tyrePeakSlip() + 1e-9) ++spinning;
                    }
                    if (target != 0) last = target;
                }
                CAPTURE(std::string(id));
                CAPTURE(grip);
                CAPTURE(static_cast<int>(mode));
                MESSAGE(std::string(id) << ", adhérence " << grip << " : " << spunS << " s de patinage, " << ups << " montées, au pire à κ = " << worst << ", " << host.speedMs() * 3.6 << " km/h au bout de 20 s");
                CHECK(spunS > 1.0);
                CHECK(spinning == 0);
                // Elle finit par monter : le rupteur borne les roues, la voiture les rattrape.
                CHECK(ups >= 1);
            }
        }
    }
}

TEST_CASE("boîte, véhicule : le kick-down descend de suite, ne remonte pas aussitôt et ne sur-régime pas") {
    for (const char* id : {"four_cyl_sport", "inline_six", "flat_six", "diesel_four"}) {
        for (const GearboxKind kind : {GearboxKind::Synchro, GearboxKind::DualClutch, GearboxKind::Converter, GearboxKind::Cvt}) {
            Trip d(preset(id, kind), Path::straight(6000.0));
            d.model().setShiftMode(ShiftMode::Sport);
            d.roll(90.0 / 3.6);
            d.hold(6.0, 90.0);
            d.forget();
            const int from = d.gear;
            const double began = d.model().rpm() / d.model().redlineRpm();
            double first = 0.0, top = 0.0;
            for (int i = 0; i < 1500; ++i) {
                d.step(1.0, 0.0);
                if (first == 0.0 && d.gear < from) first = 0.001 * i;
                top = std::max(top, d.model().rpm() / d.model().redlineRpm());
            }
            CAPTURE(std::string(id));
            CAPTURE(static_cast<int>(kind));
            MESSAGE(std::string(id) << ", boîte " << static_cast<int>(kind) << " : de " << from << " à " << d.gear << ", au premier en " << first << " s, régime " << top << " du maximal, glissement " << d.slipMs << " m/s");
            // Les rapports d'une CVT sont plus nombreux : un diesel y tourne déjà haut.
            if (kind == GearboxKind::Cvt && began > 0.6) continue;
            CHECK(d.gear < from);
            // Le conducteur n'attend pas deux secondes et demie le rapport qu'il lui faut : en sport, deux rapports de moins à 90 km/h.
            CHECK((d.gear <= from - 2 || d.gear <= 3));
            CHECK(first < 0.6);
            CHECK(d.hunts == 0);
            CHECK(top < 1.02);
            CHECK(d.slipMs < 2.0);
        }
    }
}

TEST_CASE("boîte, véhicule : roues bloquées, la boîte suit la voiture et non ses roues") {
    // Sans ABS, pied au fond à 100 km/h : les roues s'arrêtent, la voiture non. Descendre les rapports sur des roues arrêtées mettrait
    // la première à 90 km/h, et le moteur à une fois et demie son régime maximal au lâcher du frein.
    for (const char* id : {"flat_six", "inline_six", "retro_coupe"}) {
        for (const GearboxKind kind : {GearboxKind::Synchro, GearboxKind::DualClutch}) {
            Trip d(preset(id, kind), Path::straight(6000.0));
            VehicleAids aids = d.car.aids();
            aids.abs = false;
            d.car.setAids(aids);
            d.roll(100.0 / 3.6);
            d.hold(2.0, 100.0);
            d.forget();
            for (int i = 0; i < 1200; ++i) d.step(0.0, 1.0);
            for (int i = 0; i < 1500; ++i) d.step(0.3, 0.0);
            CAPTURE(std::string(id));
            CAPTURE(static_cast<int>(kind));
            MESSAGE(std::string(id) << ", boîte " << static_cast<int>(kind) << " : rapport " << d.gear << " à " << d.speed() * 3.6 << " km/h, la voiture au plus à " << d.carShare << " du régime maximal");
            // Ce que sa vitesse demande au rapport engagé reste ce que tient un pied léger.
            CHECK(d.carShare < 0.5);
            CHECK_FALSE(d.stalled);
            CHECK(d.gear > 1);
        }
    }
}

TEST_CASE("boîte, véhicule : un mur n'étouffe pas le moteur d'une automatique") {
    // La voiture s'arrête net, le pied au plancher ou sur le frein : ses roues, sans frein, étaient un cas que le robot ne voyait pas. Il
    // restait collé, ou ouvrait trop tard : 37 de ces murs calaient le moteur, qui ne se relançait pas.
    std::size_t count = 0;
    const Preset* all = presets(count);
    int trials = 0;
    for (std::size_t n = 0; n < count; ++n) {
        const Powertrain p = test::withMemo(all[n].powertrain());
        if (p.electric) continue;
        for (double wallMs : {5.0, 12.0, 20.0}) {
            for (ShiftMode mode : {ShiftMode::Normal, ShiftMode::Sport}) {
                for (bool braking : {false, true}) {
                    Vehicle car(p);
                    car.model().setShiftMode(mode);
                    FlatGround ground;
                    RigidState s;
                    s.position = {0.0, 0.0, car.rideHeightM()};
                    car.place(s);
                    VehicleControls ctl;
                    ctl.throttle = 1.0;
                    for (int i = 0; i < 25000 && car.state().velocity.x < wallMs; ++i) car.stepAlone(0.001, ctl, ground);
                    // Le mur : l'hôte tient la caisse où elle est.
                    s = car.state();
                    s.velocity = {};
                    s.angularVelocity = {};
                    s.orientation = Quat{};
                    if (braking) {
                        ctl.throttle = 0.0;
                        ctl.brake = 1.0;
                    }
                    bool stalled = false;
                    for (int i = 0; i < 4 * 120; ++i) {
                        VehicleInput in;
                        in.dt = 1.0 / 120.0;
                        in.body = s;
                        in.controls = ctl;
                        for (int w = 0; w < kWheels; ++w) in.ground[static_cast<std::size_t>(w)] = ground.probe(s.position + car.attachment(w), {0.0, 0.0, -1.0}, car.rayLength());
                        car.step(in);
                        stalled = stalled || car.model().stalled();
                    }
                    INFO(std::string(all[n].id) << " à " << wallMs << " m/s, mode " << static_cast<int>(mode) << (braking ? ", freinée" : ", pied au plancher"));
                    CHECK_FALSE(stalled);
                    ++trials;
                }
            }
        }
    }
    MESSAGE(trials << " murs");
}

TEST_CASE("boîte, véhicule : arrêts et départs, marche arrière et boîte manuelle assistée") {
    for (const char* id : kCars) {
        CAPTURE(std::string(id));
        {
            // Trois fois : partir, rouler à 45 km/h, freiner jusqu'à l'arrêt, attendre.
            Trip d(preset(id), Path::straight(6000.0));
            d.pilot.setSpeed(30.0);
            int hunts = 0;
            double bite = 0.0;
            for (int k = 0; k < 3; ++k) {
                for (int i = 0; i < 9000 && d.speed() * 3.6 < 45.0; ++i) d.step(0.3, 0.0);
                hunts += d.hunts;
                for (int i = 0; i < 9000 && d.speed() * 3.6 > 0.3; ++i) d.step(0.0, 0.25);
                for (int i = 0; i < 1000; ++i) d.step(0.0, 0.3);
                bite = std::max(bite, d.biteRpm);
                CHECK(d.gear == 0);
                d.forget();
            }
            MESSAGE(std::string(id) << " : trois arrêts, écart à la morsure au rétrogradage " << bite << " tr/min");
            CHECK(hunts == 0);
            CHECK(bite < 160.0);
            CHECK_FALSE(d.stalled);
        }
        // Reculer, s'arrêter, repartir en avant : le même robot dans les deux sens, sans vriller les arbres de roue ni caler. (Un turbo
        // diesel à convertisseur, qu'aucun préréglage ne monte, cale même en avant.)
        for (const GearboxKind kind : {GearboxKind::Synchro, GearboxKind::DualClutch, GearboxKind::Converter, GearboxKind::Cvt}) {
            if (kind == GearboxKind::Converter && std::string(id) == "diesel_four") continue;
            Trip d(preset(id, kind), Path::straight(6000.0));
            d.pilot.setSpeed(30.0);
            d.model().setSelector(Selector::Reverse);
            // Un pied qui se pose, pas un échelon : embrayage ouvert, le moteur s'emballerait d'abord.
            for (int i = 0; i < 3000; ++i) d.step(0.3 * std::min(0.005 * i, 1.0), 0.0);
            CAPTURE(static_cast<int>(kind));
            CHECK(d.model().gear() == -1);
            CHECK(d.speed() < -1.0);
            CHECK(d.slipMs < 1.2);
            for (int i = 0; i < 6000 && std::fabs(d.speed()) > 0.05; ++i) d.step(0.0, 0.3);
            d.model().setSelector(Selector::Drive);
            for (int i = 0; i < 3000; ++i) d.step(0.3, 0.0);
            CHECK(d.speed() > 1.0);
            CHECK_FALSE(d.stalled);
        }
        {
            // La manuelle, l'embrayage assisté : les mêmes rétrogradages accordés, quand c'est le conducteur qui les demande.
            Trip d(preset(id), Path::straight(6000.0));
            d.model().setManual(true);
            d.model().requestShift(1);
            d.pilot.setSpeed(30.0);
            for (int i = 0; i < 25000 && d.speed() * 3.6 < 70.0; ++i) {
                if (!d.model().shifting() && d.gear > 0 && d.gear < d.model().gears() && d.model().clutch() > 0.9 && d.model().rpm() > 0.5 * d.model().redlineRpm()) d.model().requestShift(1);
                d.step(0.5, 0.0);
            }
            const int top = d.gear;
            d.forget();
            for (int i = 0; i < 15000 && d.speed() * 3.6 > 15.0; ++i) {
                if (!d.model().shifting() && d.gear > 1 && d.model().clutch() > 0.9 && d.model().rpm() < 0.35 * d.model().redlineRpm()) d.model().requestShift(-1);
                d.step(0.0, 0.15);
            }
            MESSAGE(std::string(id) << " : manuelle assistée, de " << top << " à " << d.gear << ", écart à la morsure " << d.biteRpm << " tr/min, glissement " << d.slipMs << " m/s");
            CHECK(d.gear < top);
            CHECK(d.biteRpm < 160.0);
            CHECK(d.slipMs < 1.0);
            CHECK_FALSE(d.stalled);
        }
    }
}

TEST_CASE("boîte, véhicule : une voiture posée en roulant prend un rapport qu'elle garde, moteur accordé") {
    for (const char* id : kCars) {
        const Powertrain p = preset(id);
        for (const double kmh : {15.0, 20.0, 25.0, 35.0, 50.0, 70.0, 100.0}) {
            Trip d(p, Path::straight(6000.0));
            d.roll(kmh / 3.6);
            double bite = -1.0;
            for (int i = 0; i < 1500; ++i) {
                d.step(0.12, 0.0);
                const DrivingModel& m = d.model();
                if (bite < 0.0 && m.meshed() && m.gear() > 0 && m.clutch() > 0.02) bite = std::fabs(m.rpm() - d.wheelRpm(m.gear()));
            }
            CAPTURE(std::string(id));
            CAPTURE(kmh);
            CHECK(d.gear > 0);
            CHECK(d.shifts == 0);
            CHECK(bite < 160.0);
            CHECK(d.slipMs < 0.7);
        }
    }
}

TEST_CASE("boîte, véhicule : au clavier, une pédale qui s'enfonce ne fait pas monter, et un kick-down garde son rapport") {
    // Un joueur : l'accélérateur au plancher ou lâché (la pédale monte en 0,2 s, descend en 0,125 s), pour tenir une vitesse à 2 km/h près.
    for (const char* id : {"city_14", "inline_six", "flat_six", "retro_coupe"}) {
        for (const double kmh : {35.0, 50.0}) {
            const double v = kmh / 3.6, radius = std::max(v * v / (0.2 * kG), 15.0);
            Trip d(preset(id), Path::circle(radius, true));
            d.roll(v, v / radius);
            bool on = false;
            double pedal = 0.0;
            int rising = 0, gear = 0;
            for (int i = 0; i < 20000; ++i) {
                if (i == 2000) d.forget();
                const double now = d.speed() * 3.6;
                if (on && now > kmh + 2.0) on = false;
                else if (!on && now < kmh - 2.0) on = true;
                const double before = pedal;
                pedal += std::clamp((on ? 1.0 : 0.0) - pedal, -0.008, 0.005);
                d.step(pedal, 0.0);
                // Le rapport change une centaine de millisecondes après la décision : c'est elle qu'on lit.
                const int target = d.model().shifting() ? d.model().pendingGear() : d.model().gear();
                if (gear > 0 && target > gear && pedal > before) ++rising;
                gear = target;
            }
            CAPTURE(std::string(id));
            CAPTURE(kmh);
            MESSAGE(std::string(id) << " à " << kmh << " km/h au clavier : " << d.shifts << " passages en 18 s, " << rising << " montées pédale montante");
            CHECK(rising == 0);
            CHECK(d.shifts <= 4);
        }
    }
}
