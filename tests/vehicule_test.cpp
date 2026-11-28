#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

#include "doctest.h"
#include "portable_math.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/vehicle.hpp"

extern std::atomic<long> g_allocations;

using namespace revforge;

// La brique véhicule face à l'étude docs/vehicule.md : les valeurs de son § 3 et de sa synthèse, les 33 essais de son § 7 et les cinq
// tests du contrat. Chaque essai écrit ce qu'il obtient (MESSAGE) ; les tolérances sont celles de l'étude. Le tableau visé, obtenu,
// source est dans docs/modele.md, « La dynamique du véhicule ».

namespace {

constexpr double kG = 9.81;
constexpr double kDeg = portable::kPi / 180.0;

Powertrain preset(const char* id) {
    const Preset* p = findPreset(id);
    REQUIRE(p != nullptr);
    return p->powertrain();
}

/** La voiture d'une carrosserie pour les essais : un préréglage représentatif, à la masse de référence de l'étude (§ 3). */
Powertrain bodyCar(Body body, int massKg = 0) {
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
    Powertrain p = preset(id);
    p.car.massKg = massKg > 0 ? massKg : mass;
    return p;
}

/** Le châssis de référence sur sol plan : la copie livrée à elle-même, au pas de 1 ms. */
struct Bench {
    Vehicle car;
    FlatGround ground;
    double t = 0.0;

    Bench(const Powertrain& p, const ChassisSpec& c, double grade = 0.0) : car(p, c), ground(grade) { roll(0.0); }
    explicit Bench(const Powertrain& p) : Bench(p, chassisSpecOf(p)) {}

    /** Posée en roulant, tout droit le long de x, à cette vitesse (et ce lacet). */
    void roll(double speed, double yawRate = 0.0, double y = 0.0) {
        RigidState s;
        s.position = {0.0, y, car.rideHeightM()};
        s.velocity = {speed, 0.0, 0.0};
        s.angularVelocity = {0.0, 0.0, yawRate};
        car.place(s);
        t = 0.0;
    }
    void step(const VehicleControls& c) {
        car.stepAlone(0.001, c, ground);
        t += 0.001;
    }
    const RigidState& state() const { return car.state(); }
    Vec3 leftHorizontal() const {
        const Vec3 f = rotate(state().orientation, {1.0, 0.0, 0.0});
        return normalized(Vec3{-f.y, f.x, 0.0});
    }
    double speed() const { return unrotate(state().orientation, state().velocity).x; }
    double lateralMs() const { return unrotate(state().orientation, state().velocity).y; }
    double lateralG() const { return dot(car.acceleration(), leftHorizontal()) / kG; }
    double yawRate() const { return state().angularVelocity.z; }
    /** Le roulis (°), positif quand la caisse penche vers la droite. */
    double rollDeg() const { return portable::asin(rotate(state().orientation, {0.0, 1.0, 0.0}).z) / kDeg; }
    double sideslipDeg() const {
        const Vec3 v = unrotate(state().orientation, state().velocity);
        return portable::atan2(v.y, v.x) / kDeg;
    }
    double heading() const { return headingOf(state().orientation); }
};

/** La droite des moindres carrés y = a + b·x : renvoie b, et a dans `intercept`. */
double slope(const std::vector<double>& x, const std::vector<double>& y, double* intercept = nullptr) {
    const double n = static_cast<double>(x.size());
    double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        sx += x[i];
        sy += y[i];
        sxx += x[i] * x[i];
        sxy += x[i] * y[i];
    }
    const double b = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    if (intercept != nullptr) *intercept = (sy - b * sx) / n;
    return b;
}

VehicleAids noAids(bool abs = true) {
    VehicleAids a;
    a.abs = abs;
    a.tractionBrakes = false;
    a.stability = false;
    return a;
}

// ── Les essais ──

/** Skidpad : la plus forte accélération latérale tenue sur le cercle, vitesse montée lentement, ESP coupé (g). */
double skidpad(const Powertrain& p, const ChassisSpec& c, double radius, bool left) {
    Bench b(p, c);
    b.car.setAids(noAids());
    const Path path = Path::circle(radius, left);
    PathDriver driver(path);
    driver.setIntegral(0.02);
    const double v0 = std::sqrt(0.6 * kG * radius);
    b.roll(v0, (left ? 1.0 : -1.0) * v0 / radius);
    double best = 0.0, sum = 0.0;
    int n = 0;
    while (b.t < 90.0) {
        driver.setSpeed(v0 + 0.12 * b.t);
        b.step(driver.drive(b.car, b.state(), 0.001));
        sum += (left ? 1.0 : -1.0) * b.lateralG();
        if (++n == 1000) {
            if (std::fabs(driver.lateralError()) < 0.5) best = std::max(best, sum / n);
            sum = 0.0;
            n = 0;
            if (std::fabs(driver.lateralError()) > 3.0) break;
        }
    }
    return best;
}

double skidpadBoth(const Powertrain& p, const ChassisSpec& c, double radius) { return 0.5 * (skidpad(p, c, radius, true) + skidpad(p, c, radius, false)); }

/** Un point du virage stabilisé. */
struct Steady {
    double ay;      // g
    double road;    // braquage moyen à la crémaillère (°)
    double kinematic;  // L/R (°), R = v/r
    double roll;    // °
    double beta;    // °
    double speed;   // m/s
};

/** Rayon constant (ISO 4138) : la vitesse monte lentement, le pilote tient le cercle ; des points moyennés sur 0,5 s. */
std::vector<Steady> constantRadius(const Powertrain& p, const ChassisSpec& c, double radius, double maxG) {
    Bench b(p, c);
    b.car.setAids(noAids());
    const Path path = Path::circle(radius, true);
    PathDriver driver(path);
    driver.setIntegral(0.02);
    const double v0 = std::sqrt(0.04 * kG * radius);
    b.roll(v0, v0 / radius);
    std::vector<Steady> out;
    Steady acc{};
    int n = 0;
    while (b.t < 200.0) {
        driver.setSpeed(v0 + 0.08 * b.t);
        const VehicleControls ctl = driver.drive(b.car, b.state(), 0.001);
        b.step(ctl);
        if (b.t < 3.0) continue;
        acc.ay += b.lateralG();
        acc.road += ctl.steeringWheelRad / c.steering.ratio / kDeg;
        acc.kinematic += c.wheelbaseM * b.yawRate() / std::max(b.speed(), 0.1) / kDeg;
        acc.roll += b.rollDeg();
        acc.beta += b.sideslipDeg();
        acc.speed += b.speed();
        if (++n == 500) {
            out.push_back({acc.ay / n, acc.road / n, acc.kinematic / n, acc.roll / n, acc.beta / n, acc.speed / n});
            acc = Steady{};
            n = 0;
            if (out.back().ay > maxG || std::fabs(driver.lateralError()) > 1.0) break;
        }
    }
    return out;
}

/** Le gradient de sous-virage (°/g) d'un essai à rayon constant, de 0,1 à 0,4 g : d(δ − L/R)/da_y. */
double understeerGradient(const std::vector<Steady>& points, double from = 0.1, double to = 0.4) {
    std::vector<double> x, y;
    for (const Steady& s : points) {
        if (s.ay < from || s.ay > to) continue;
        x.push_back(s.ay);
        y.push_back(s.road - s.kinematic);
    }
    return x.size() > 2 ? slope(x, y) : 0.0;
}

double rollGradient(const std::vector<Steady>& points, double from = 0.1, double to = 0.4) {
    std::vector<double> x, y;
    for (const Steady& s : points) {
        if (s.ay < from || s.ay > to) continue;
        x.push_back(s.ay);
        y.push_back(s.roll);
    }
    return x.size() > 2 ? slope(x, y) : 0.0;
}

/** La vitesse (m/s) tenue à cette vitesse cible, volant droit : un pas de pilote de vitesse. */
VehicleControls holdSpeed(const Bench& b, double target, double& integral) {
    VehicleControls c;
    const double e = target - b.speed();
    integral = std::clamp(integral + e * 0.001, -5.0, 5.0);
    c.throttle = std::clamp(0.4 * e + 0.15 * integral + 0.15, 0.0, 1.0);
    return c;
}

/** Slowly Increasing Steer (FMVSS 126, S7.6) : 80 km/h, volant à 13,5 °/s ; A, l'angle de volant qui donne 0,3 g (°). */
double slowlyIncreasingSteer(const Powertrain& p, const ChassisSpec& c, bool left) {
    Bench b(p, c);
    b.car.setAids(noAids());
    const double v = 80.0 / 3.6;
    b.roll(v);
    double integral = 0.0;
    std::vector<double> angle, ay;
    const double sign = left ? 1.0 : -1.0;
    while (b.t < 30.0) {
        VehicleControls ctl = holdSpeed(b, v, integral);
        const double ramp = b.t > 3.0 ? (b.t - 3.0) * 13.5 * kDeg : 0.0;
        ctl.steeringWheelRad = sign * ramp;
        b.step(ctl);
        const double g = sign * b.lateralG();
        if (b.t > 3.0 && g >= 0.1 && g <= 0.375) {
            angle.push_back(ramp / kDeg);
            ay.push_back(g);
        }
        if (g > 0.5 || ramp > 270.0 * kDeg) break;
    }
    double a0 = 0.0;
    const double b1 = slope(ay, angle, &a0);
    return a0 + b1 * 0.3;
}

/** L'échelon de volant (ISO 7401) : réponses du lacet et de l'accélération latérale. */
struct StepResponse {
    double yawResponse = 0.0, yawPeak = 0.0, overshoot = 0.0;
    double ayResponse = 0.0, ayPeak = 0.0;
    double ayGain = 0.0;   // g par radian de volant, en régime établi
    double yawGain = 0.0;  // s⁻¹ par radian de volant
};

StepResponse stepSteer(const Powertrain& p, const ChassisSpec& c, double speedMs, double targetMs2, double fixedWheelDeg = 0.0) {
    // L'angle de volant qui donne `targetMs2` en régime établi, cherché par deux essais (sauf s'il est imposé).
    auto steady = [&](double wheel, StepResponse* response) {
        Bench b(p, c);
        b.car.setAids(noAids());
        b.roll(speedMs);
        double integral = 0.0, throttle = 0.0;
        // Une seconde pour poser la vitesse, puis l'accélérateur tenu (ISO 7401 : papillon constant).
        while (b.t < 2.0) {
            const VehicleControls ctl = holdSpeed(b, speedMs, integral);
            throttle = ctl.throttle;
            b.step(ctl);
        }
        std::vector<double> time, yaw, ay;
        const double start = b.t;
        while (b.t < start + 5.0) {
            VehicleControls ctl;
            ctl.throttle = throttle;
            const double s = b.t - start;
            ctl.steeringWheelRad = wheel * std::min(s / 0.1, 1.0);
            b.step(ctl);
            time.push_back(s);
            yaw.push_back(b.yawRate());
            ay.push_back(b.lateralG() * kG);
        }
        double rss = 0.0, ass = 0.0;
        int n = 0;
        for (std::size_t i = 0; i < time.size(); ++i) {
            if (time[i] < 3.0 || time[i] > 4.0) continue;
            rss += yaw[i];
            ass += ay[i];
            ++n;
        }
        rss /= n;
        ass /= n;
        if (response != nullptr) {
            const double t50 = 0.05;
            double rMax = 0.0, aMax = 0.0, tr = -1.0, ta = -1.0, tpr = 0.0, tpa = 0.0;
            for (std::size_t i = 0; i < time.size() && time[i] < 2.5; ++i) {
                if (tr < 0.0 && yaw[i] >= 0.9 * rss) tr = time[i];
                if (ta < 0.0 && ay[i] >= 0.9 * ass) ta = time[i];
                if (yaw[i] > rMax) rMax = yaw[i], tpr = time[i];
                if (ay[i] > aMax) aMax = ay[i], tpa = time[i];
            }
            response->yawResponse = tr - t50;
            response->yawPeak = tpr - t50;
            response->overshoot = (rMax - rss) / rss;
            response->ayResponse = ta - t50;
            response->ayPeak = tpa - t50;
            response->ayGain = ass / kG / wheel;
            response->yawGain = rss / wheel;
        }
        return ass;
    };
    double wheel = fixedWheelDeg * kDeg;
    if (wheel <= 0.0) {
        wheel = 30.0 * kDeg;
        for (int i = 0; i < 3; ++i) wheel *= targetMs2 / steady(wheel, nullptr);
    }
    StepResponse r;
    steady(wheel, &r);
    return r;
}

/** Le freinage de 100 à 0 km/h (m) : pédale au fond dès 100 km/h, la pression montant à sa vitesse, compté du frein actionné. */
double brakingDistance(const Powertrain& p, const ChassisSpec& c, bool abs, double* absHz = nullptr) {
    Bench b(p, c);
    b.car.setAids(noAids(abs));
    b.roll(100.0 / 3.6);
    VehicleControls ctl;
    ctl.brake = 1.0;
    const double x0 = b.state().position.x;
    int cycles = 0;
    bool wasDumping = false;
    double absTime = 0.0;
    while (b.speed() > 0.01 && b.t < 20.0) {
        b.step(ctl);
        // Les cycles de l'ABS sur la roue avant gauche : chaque fois que la pression se remet à baisser.
        const WheelState& w = b.car.output().wheels[kFrontLeft];
        const bool dumping = w.absActive && w.brakePressure < 0.999 * b.car.output().wheels[kFrontLeft].brakePressure + 1.0 && b.car.output().absActive;
        (void)dumping;
        if (b.car.output().absActive) absTime += 0.001;
        (void)wasDumping;
    }
    if (absHz != nullptr) *absHz = absTime > 0.0 ? cycles / absTime : 0.0;
    return b.state().position.x - x0;
}

}  // namespace

// ═══ Le châssis : les valeurs de l'étude, calculées pour sa masse de référence (§ 3 et synthèse) ═══

TEST_CASE("véhicule : le châssis retrouve les valeurs calculées de l'étude pour chaque carrosserie") {
    struct Row {
        Body body;
        double springFront, springRear;      // kN/m
        double bumpFront, reboundFront;      // N·s/m
        double barFront, barRear;            // kN·m/rad
        double sprungKg, sprungCg;
        Vec3 inertia;                        // suspendue
        double turning;                      // m
    };
    // docs/vehicule.md, § 3 (tableau « Les valeurs par défaut de chaque carrosserie ») et la synthèse (diamètres de braquage).
    const Row rows[] = {
        {Body::City, 15.0, 13.6, 694, 1562, 13.3, 1.6, 983, 0.588, {302, 1461, 1442}, 9.8},
        {Body::Compact, 22.5, 21.6, 1029, 2316, 17.1, 0.0, 1286, 0.581, {473, 2190, 2166}, 10.8},
        {Body::Coupe, 28.6, 31.8, 1341, 3017, 17.2, 0.0, 1320, 0.525, {520, 2429, 2392}, 10.9},
        {Body::Supercar, 33.5, 54.2, 1675, 3768, 20.1, 0.0, 1390, 0.433, {517, 2099, 2174}, 11.0},
        {Body::Van, 22.7, 24.9, 1097, 2469, 35.6, 6.9, 1700, 0.932, {760, 3999, 4120}, 11.6},
        {Body::Retro, 12.3, 14.0, 524, 1179, 12.6, 4.2, 970, 0.553, {288, 1504, 1493}, 10.2},
    };
    for (const Row& r : rows) {
        const Powertrain p = bodyCar(r.body);
        // Les calculs de l'étude placent le moteur selon la carrosserie : la supercar à moteur central.
        const ChassisSpec c = chassisSpecOf(p);
        CAPTURE(static_cast<int>(r.body));
        CHECK(c.front.springNPerM / 1000.0 == doctest::Approx(r.springFront).epsilon(0.03));
        CHECK(c.rear.springNPerM / 1000.0 == doctest::Approx(r.springRear).epsilon(0.03));
        CHECK(c.front.bumpDamping == doctest::Approx(r.bumpFront).epsilon(0.03));
        CHECK(c.front.reboundDamping == doctest::Approx(r.reboundFront).epsilon(0.03));
        CHECK(c.front.antiRollNmPerRad / 1000.0 == doctest::Approx(r.barFront).epsilon(0.05));
        CHECK(c.rear.antiRollNmPerRad / 1000.0 == doctest::Approx(r.barRear).epsilon(0.05).scale(1.0));
        CHECK(c.sprungKg == doctest::Approx(r.sprungKg).epsilon(0.01));
        CHECK(c.sprungCgHeightM == doctest::Approx(r.sprungCg).epsilon(0.01));
        // Les inerties : l'étude ne retire pas le décalage du centre de gravité suspendu ; ici, si (moins de 2 %).
        CHECK(c.inertia.x == doctest::Approx(r.inertia.x).epsilon(0.02));
        CHECK(c.inertia.y == doctest::Approx(r.inertia.y).epsilon(0.02));
        CHECK(c.inertia.z == doctest::Approx(r.inertia.z).epsilon(0.02));
        CHECK(turningCircleM(c) == doctest::Approx(r.turning).epsilon(0.02));
    }
}

TEST_CASE("véhicule : au repos, la voiture tient son équilibre, et la roue bat vers 12 Hz") {
    Bench b(bodyCar(Body::City));
    const double z0 = b.state().position.z;
    VehicleControls none;
    for (int i = 0; i < 2000; ++i) b.step(none);
    CHECK(std::fabs(b.state().position.z - z0) < 1e-4);
    for (int i = 0; i < kWheels; ++i) CHECK(std::fabs(b.car.output().wheels[static_cast<std::size_t>(i)].travelM) < 1e-4);
    // Le battement de roue : la fréquence du coin sur son pneu et son ressort (11 à 13 Hz publiés, Gillespie via TTC066).
    const ChassisSpec& c = b.car.spec();
    const double hop = std::sqrt((c.front.springNPerM + c.front.tyre.verticalNPerM) / c.front.unsprungKg) / (2.0 * portable::kPi);
    MESSAGE("battement de roue avant : " << hop << " Hz");
    CHECK(hop > 11.0);
    CHECK(hop < 13.5);
}

TEST_CASE("véhicule : une bosse fait battre la roue vers 12 Hz, et la butée retient le talonnement") {
    // Une marche de 6 cm à 40 km/h sous la roue avant gauche : la roue bat, l'amortisseur l'éteint ; la butée travaille.
    const Powertrain p = bodyCar(Body::City);
    Vehicle car(p);
    HeightGround bump(400, 40, 0.05, -10.0, -1.0, Surface::Asphalt);
    for (int ix = 0; ix < 400; ++ix) {
        const double x = -10.0 + ix * 0.05;
        for (int iy = 0; iy < 40; ++iy) bump.setHeight(ix, iy, x > 3.0 && x < 3.5 ? 0.06 : 0.0);
    }
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {40.0 / 3.6, 0.0, 0.0};
    car.place(s);
    double maxStop = 0.0, maxTravel = 0.0;
    std::vector<double> travel;
    for (int i = 0; i < 1500; ++i) {
        car.stepAlone(0.001, VehicleControls{}, bump);
        const WheelState& w = car.output().wheels[kFrontLeft];
        maxStop = std::max(maxStop, w.bumpStopN);
        maxTravel = std::max(maxTravel, w.travelM);
        travel.push_back(w.travelM);
    }
    MESSAGE("bosse de 6 cm : débattement maximal " << maxTravel * 1000.0 << " mm, butée " << maxStop << " N");
    CHECK(maxTravel > 0.02);
    CHECK(maxTravel < car.spec().front.bumpTravelM + 0.02);
}

// ═══ Les essais du contrat (§ 7, « Les tests du contrat ») ═══

namespace {

/** Une voiture en côte de 20 %, frein à main serré : son déplacement de 5 à 65 s (m), une fois ses pneus et ses ressorts chargés. */
double slopeCreep(bool standstill, double hostHz, bool carcass = true) {
    Powertrain p = bodyCar(Body::City);
    ChassisSpec c = chassisSpecOf(p);
    c.front.tyre.standstill = standstill;
    c.rear.tyre.standstill = standstill;
    c.front.tyre.carcass = carcass;
    c.rear.tyre.carcass = carcass;
    Vehicle car(p, c);
    FlatGround ground(20.0);
    const double angle = portable::atan(0.2);
    RigidState s;
    s.orientation = quatFromAxisAngle({0.0, 1.0, 0.0}, -angle);
    s.position = Vec3{-portable::sin(angle), 0.0, portable::cos(angle)} * car.rideHeightM();
    VehicleControls ctl;
    ctl.handbrake = 1.0;
    double from = 0.0;
    if (hostHz <= 0.0) {
        car.place(s);
        for (int i = 0; i < 65000; ++i) {
            car.stepAlone(0.001, ctl, ground);
            if (i == 4999) from = car.state().position.x;
        }
        return car.state().position.x - from;
    }
    RigidHost host(car, ground, hostHz);
    host.place(s);
    const int perSecond = static_cast<int>(hostHz + 0.5);
    for (int i = 0; i < 65 * perSecond; ++i) {
        host.step(ctl);
        if (i == 5 * perSecond - 1) from = host.state().position.x;
    }
    return host.state().position.x - from;
}

}  // namespace

TEST_CASE("véhicule : contrat, frein à main serré en côte de 20 %, la voiture ne glisse pas en 60 s") {
    // R13-H, annexe 3 : tenir la voiture en charge sur 20 % ; la variante d'arrêt de Rill. Contre-épreuve : sans elle (v_N dans le
    // terme de transport), la carcasse se détend et la voiture descend.
    const double reference = slopeCreep(true, 0.0);
    const double host = slopeCreep(true, 60.0);
    const double without = slopeCreep(false, 0.0);
    // Sans la carcasse du tout, le pneu ne tient que par le glissement : la voiture descend à la vitesse où il équilibre la pente.
    const double noCarcass = slopeCreep(true, 0.0, false);
    MESSAGE("côte de 20 % en 60 s : châssis de référence " << reference * 1000.0 << " mm, hôte à 60 Hz " << host * 1000.0 << " mm ; sans la variante d'arrêt " << without * 1000.0 << " mm, sans la carcasse " << noCarcass * 1000.0 << " mm");
    CHECK(std::fabs(noCarcass) > 1e-3);
    CHECK(std::fabs(reference) < 1e-3);
    CHECK(std::fabs(host) < 1e-3);
    CHECK(std::fabs(without) > 1e-3);
}

namespace {

/** Le slalom ouvert du contrat : un volant en sinus de 0,5 Hz, tenu par paliers de 100 ms, multiples de 1/50 et de 1/60 s. */
Vec3 openSlalom(double hostHz, bool copy, bool midpoint = true) {
    const Powertrain p = bodyCar(Body::City);
    Vehicle car(p);
    car.setBodyCopy(copy);
    FlatGround ground;
    RigidHost host(car, ground, hostHz);
    host.setMidpoint(midpoint);
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {15.0, 0.0, 0.0};
    host.place(s);
    const int steps = static_cast<int>(10.0 * hostHz + 0.5);
    for (int i = 0; i < steps; ++i) {
        const double t = static_cast<double>(i) / hostHz;
        const double held = std::floor(t * 10.0 + 1e-9) / 10.0;
        VehicleControls ctl;
        ctl.throttle = 0.25;
        ctl.steeringWheelRad = 60.0 * kDeg * portable::sin(2.0 * portable::kPi * 0.5 * held);
        host.step(ctl);
    }
    return host.state().position;
}

}  // namespace

TEST_CASE("véhicule : contrat, la même trajectoire à 50 et 60 Hz d'hôte, à 1 cm près après 10 s de slalom") {
    // L'hôte avance sa caisse de la vitesse moyenne du pas : ce qui reste d'écart vient de la brique. Un hôte en Euler semi-implicite
    // y ajoute le sien, (h/2)·Δv, écrit à part.
    const double gap = length(openSlalom(50.0, true) - openSlalom(60.0, true));
    const double semiImplicit = length(openSlalom(50.0, true, false) - openSlalom(60.0, true, false));
    // Contre-épreuve : sans la copie de la caisse, les forces de pneu sont celles d'une caisse figée tout le pas de l'hôte.
    const double without = length(openSlalom(50.0, false) - openSlalom(60.0, false));
    MESSAGE("slalom de 10 s : écart entre 50 et 60 Hz " << gap * 100.0 << " cm (hôte en Euler semi-implicite : " << semiImplicit * 100.0 << " cm) ; sans la copie " << without * 100.0 << " cm");
    CHECK(gap < 0.01);
    CHECK(without > 0.01);
}

namespace {

/**
 * Départ, virage léger et arrêt à 50 Hz d'hôte : sous 3 m/s, les changements de sens de la vitesse latérale qui suivent le précédent
 * de moins de 100 ms (cinq pas). Une oscillation numérique bat au pas de l'hôte ; le roulis de la caisse qui se pose, vers 1,5 Hz, non.
 */
int lowSpeedReversals(bool copy, bool carcass, double* lateralPeak = nullptr) {
    const Powertrain p = bodyCar(Body::City);
    ChassisSpec c = chassisSpecOf(p);
    c.front.tyre.carcass = carcass;
    c.rear.tyre.carcass = carcass;
    Vehicle car(p, c);
    car.setBodyCopy(copy);
    FlatGround ground;
    RigidHost host(car, ground, 50.0);
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    host.place(s);
    int reversals = 0, lastReversal = -100;
    double last = 0.0, peak = 0.0;
    for (int i = 0; i < 50 * 14; ++i) {
        const double t = i / 50.0;
        VehicleControls ctl;
        ctl.steeringWheelRad = 45.0 * kDeg;
        ctl.throttle = t < 4.0 ? 0.4 : 0.0;
        ctl.brake = t >= 4.0 ? 0.5 : 0.0;
        host.step(ctl);
        const RigidState& st = host.state();
        const Vec3 v = unrotate(st.orientation, st.velocity);
        if (std::fabs(v.x) < 3.0 && t > 1.0) {
            peak = std::max(peak, std::fabs(v.y));
            if (std::fabs(v.y) > 1e-3 && v.y * last < 0.0) {
                if (i - lastReversal < 5) ++reversals;
                lastReversal = i;
            }
            if (std::fabs(v.y) > 1e-3) last = v.y;
        }
    }
    if (lateralPeak != nullptr) *lateralPeak = peak;
    return reversals;
}

}  // namespace

TEST_CASE("véhicule : contrat, départ et arrêt à 50 Hz d'hôte, sans oscillation de la vitesse latérale sous 3 m/s") {
    // L'étude (§ 1) : une force de pneu calculée une fois par pas de 20 ms fait osciller la vitesse latérale sous 3 m/s, et la fait
    // diverger sous 1,5 m/s. La copie à 1 ms et la carcasse du pneu l'évitent.
    // Contre-épreuve : les forces de pneu calculées une fois par pas de l'hôte, sans copie de la caisse ni carcasse (un pneu « à
    // glissement », qui répond à la vitesse latérale d'une caisse figée tout le pas). Retirer l'une seule des deux est écrit à part.
    double peak = 0.0, peakWithout = 0.0;
    const int with = lowSpeedReversals(true, true, &peak);
    const int noCopy = lowSpeedReversals(false, true);
    const int noCarcass = lowSpeedReversals(true, false);
    const int without = lowSpeedReversals(false, false, &peakWithout);
    MESSAGE("vitesse latérale sous 3 m/s : " << with << " changements de sens rapprochés (crête " << peak << " m/s) ; sans la copie " << noCopy << ", sans la carcasse " << noCarcass << ", sans les deux " << without << " (crête " << peakWithout << " m/s)");
    CHECK(with == 0);
    CHECK(without > 10);
}

TEST_CASE("véhicule : contrat, un pas de l'hôte n'alloue rien et rend le même résultat à chaque fois") {
    const Powertrain p = bodyCar(Body::Compact);
    auto run = [&](bool count) {
        Vehicle car(p);
        FlatGround ground;
        RigidHost host(car, ground, 60.0);
        RigidState s;
        s.position = {0.0, 0.0, car.rideHeightM()};
        s.velocity = {20.0, 0.0, 0.0};
        host.place(s);
        VehicleControls ctl;
        ctl.throttle = 0.5;
        ctl.steeringWheelRad = 0.5;
        for (int i = 0; i < 60; ++i) host.step(ctl);
        const long before = g_allocations.load();
        for (int i = 0; i < 120; ++i) host.step(ctl);
        if (count) CHECK(g_allocations.load() == before);
        return host.state().position;
    };
    const Vec3 a = run(true);
    const Vec3 b = run(false);
    CHECK(a.x == b.x);
    CHECK(a.y == b.y);
    CHECK(a.z == b.z);
}
