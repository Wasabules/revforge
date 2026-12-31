#include "revforge/vehicle.hpp"

#include "portable_math.hpp"

#include <cmath>

// La brique véhicule : voir vehicle.hpp, et « La dynamique du véhicule » dans docs/modele.md. Rien n'y passe par la bibliothèque
// mathématique hors `sqrt`, `fabs`, `floor` et `fmod`, exacts partout : sinus, cosinus et arcs tangentes par `revforge::portable`.
// Rien n'alloue pendant un pas.

namespace revforge {

namespace {

constexpr double kStep = 0.001;
constexpr double kPi = portable::kPi;
constexpr double kLn10 = 2.302585092994046;

double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }
double approach(double from, double to, double maxStep) {
    const double delta = to - from;
    return std::fabs(delta) <= maxStep ? to : from + (delta > 0.0 ? maxStep : -maxStep);
}
/** +1 à gauche, −1 à droite. */
double sideOf(int wheel) { return wheel % 2 == 0 ? 1.0 : -1.0; }

// ── L'ABS, l'antipatinage par les freins, l'ESP (docs/vehicule.md, § 5) ──
// L'ABS d'une roue, sur ce qu'il mesure : son glissement au freinage, λ = 1 − r·Ω/v, et son accélération. Il lâche quand la roue
// décélère bien plus vite que la voiture en glissant déjà, ou quand elle glisse trop ; il tient dès qu'elle réaccélère franchement, puis
// remonte d'un coup près de la pression qui l'avait fait lâcher, et lentement ensuite, de plus en plus vite tant que rien ne glisse. Il
// ignore la charge et le contact : une roue en l'air se défend comme les autres. Les seuils d'accélération, les vitesses de pression et
// leur allure sont ceux de l'ABS de Bosch relevé sur une BMW Série 5 (Gérard, thèse, TU Delft 2011, § 4.6 : −40, +20 et +50 m/s² ; −275,
// +275, puis +15 bar/s, estimés) ; la baisse à 500 bar/s est celle du frein hydraulique de son banc, et de son algorithme à cinq phases ;
// les seuils de glissement encadrent le sommet du pneu (λ = 0,10 à 0,14 selon le pneu, supposés).
constexpr double kAbsSlipLow = 0.09;
constexpr double kAbsSlipHigh = 0.17;
constexpr double kAbsSlipBack = 0.10;
constexpr double kAbsDecelMs2 = 40.0;
constexpr double kAbsRecoverMs2 = 20.0;
constexpr double kAbsAccelFilterS = 0.004;
// Il ne travaille qu'au-dessus de cette vitesse (m/s) : en dessous, les roues peuvent se bloquer pour arrêter la voiture (supposé).
constexpr double kAbsMinSpeedMs = 1.5;
// En part de la pression maximale (104 bar, chassis.hpp) par seconde. La montée lente part de 15 bar/s et croît avec le temps passé sans
// que rien ne glisse (supposé : sans cela, un report de charge qui s'établit laisserait la roue sous-freinée une demi-seconde).
constexpr double kAbsDumpPerS = 500.0 / 104.0;
constexpr double kAbsStepPerS = 275.0 / 104.0;
constexpr double kAbsRampPerS = 15.0 / 104.0;
constexpr double kAbsRampGrowS = 0.03;
constexpr double kAbsStepShare = 0.90;
constexpr double kAbsHoldMaxS = 0.06;
// L'antipatinage par les freins : au-delà de ce glissement d'une roue motrice, il la freine (part de la pression par seconde).
// La vitesse de débattement où l'amortisseur travaille, pour le son d'un relief : en moyenne sur quelques battements de la roue (supposé).
constexpr double kDamperSpeedS = 0.05;
constexpr double kTcsSlip = 0.2;
constexpr double kTcsRisePerS = 4.0;
constexpr double kTcsDropPerS = 8.0;
constexpr double kTcsMaxPressure = 0.6;
// L'ESP : consigne r = v·δ/(L·(1 + v²/v_ch²)), bornée par 0,85·μ·g/v (forme de Rajamani, de mémoire ; la borne vient du brevet US 5
// 671 143). v_ch tirée d'un gradient de sous-virage de 3 °/g, celui des voitures mesurées (docs/vehicule.md, § 7) ; seuils et gain
// supposés.
constexpr double kEspGradientRadPerG = 3.0 * kPi / 180.0;
constexpr double kEspThreshold = 0.05;  // rad/s
constexpr double kEspShare = 0.10;      // part de la consigne tolérée
constexpr double kEspGain = 2.5;        // pression par rad/s d'écart
constexpr double kEspSideslip = 5.0 * kPi / 180.0;
constexpr double kEspMinSpeedMs = 5.0;

/** L'amortisseur bilinéaire, à la roue (N), à cette vitesse (m/s, positive) : sa pente des basses vitesses, puis l'autre. */
double damperForce(double rate, double low, double high, double knee) {
    return rate <= knee ? low * rate : low * knee + high * (rate - knee);
}

}  // namespace

const SurfaceSpec& surfaceSpec(Ground ground) {
    // Bitume ou béton sec : la référence (Wong, tableaux 1.1 et 1.2, d'après Taborek 1957 et Bosch). Une bande rugueuse et un vibreur
    // restent une route : aucune adhérence publiée (supposé) ; leur relief est celui de chassis_drive.hpp (`reliefOf`).
    static const SurfaceSpec road{1.0, 0.0};
    // Herbe sèche : μ 0,45 (Cenek, Jamieson et McLarin) ; f_R 0,10, au bas des 0,1 à 0,35 d'un champ (Wong ; supposé pour un gazon).
    static const SurfaceSpec grass{0.45, 0.10};
    // Gravier de route tassé : μ 0,6 au sommet (Wong) ; λ 0,7, f_R 0,03 (entre 0,02 roulé et 0,05 non revêtu).
    static const SurfaceSpec gravel{0.7, 0.03};
    // Bac à graviers : ≈ 0,3 g en roue libre (Ambrož, Trajkovski et Kunc, 2020), l'enfoncement traduit en roulement (supposé).
    static const SurfaceSpec trap{0.6, 0.30};
    switch (ground) {
        case Ground::Grass: return grass;
        case Ground::Gravel: return gravel;
        case Ground::GravelTrap: return trap;
        case Ground::Asphalt:
        case Ground::RumbleStrip:
        case Ground::SmoothFloor:
        case Ground::Kerb: break;
    }
    return road;
}

Quat quatFromAxisAngle(const Vec3& axis, double angle) {
    const Vec3 a = normalized(axis);
    const double s = portable::sin(0.5 * angle);
    return {portable::cos(0.5 * angle), a.x * s, a.y * s, a.z * s};
}

double headingOf(const Quat& q) {
    const Vec3 x = rotate(q, {1.0, 0.0, 0.0});
    return portable::atan2(x.y, x.x);
}

Vehicle::Vehicle(const Powertrain& powertrain, Memo* memo) : Vehicle(powertrain, chassisSpecOf(powertrain), memo) {}

Vehicle::Vehicle(const Powertrain& powertrain, const ChassisSpec& chassis, Memo* memo) : spec_(chassis), model_(powertrain, memo) { configure(); }

void Vehicle::configure() {
    // La transmission de l'étape 2 : ses différentiels, ses inerties de roue (celles du châssis), le rayon de roulement.
    model_.attachWheels(WheelLink::Tyre);
    DrivelineSpec line = model_.driveline();
    line.radiusM = spec_.wheelRadiusM;
    for (int i = 0; i < kWheels; ++i) line.inertia[static_cast<std::size_t>(i)] = spec_.wheelInertia[i];
    model_.setDriveline(line);

    // Le repère acoustique de la voiture (carAcousticsOf) : au sol, au milieu de sa longueur ; l'essieu arrière à rearAxleM de l'arrière.
    {
        const BodySpec& body = bodySpec(spec_.body);
        acousticX_ = -0.5 * static_cast<double>(body.lengthM) + static_cast<double>(body.rearAxleM) - spec_.rear.xM;
    }
    // Chaque coin à l'équilibre statique : la roue au rayon chargé, la caisse à la hauteur de son centre de gravité suspendu.
    for (int i = 0; i < kWheels; ++i) {
        const AxleSpec& a = spec_.axle(i);
        const double loaded = a.tyre.radiusM - a.staticLoadN / a.tyre.verticalNPerM;
        zStatic_[i] = loaded - spec_.sprungCgHeightM;
        corners_[static_cast<std::size_t>(i)].z = zStatic_[i];
    }

    // Le système de la caisse et de ses coins, qui la suivent en travers : [m_s + Σm_u·P, −Σm_u·P[c]× ; Σm_u·[c]×P, I − Σm_u·[c]×P[c]×],
    // P la projection sur le plan de la caisse (les coins coulissent librement le long de leur axe). Factorisé une fois (Cholesky).
    double m[6][6] = {};
    const double ms = spec_.sprungKg;
    m[0][0] = m[1][1] = m[2][2] = ms;
    m[3][3] = spec_.inertia.x;
    m[4][4] = spec_.inertia.y;
    m[5][5] = spec_.inertia.z;
    for (int i = 0; i < kWheels; ++i) {
        const AxleSpec& a = spec_.axle(i);
        const double mu = a.unsprungKg;
        const double c[3] = {a.xM, sideOf(i) * a.halfTrackM, zStatic_[i]};
        // [c]× et P·[c]×.
        const double cx[3][3] = {{0.0, -c[2], c[1]}, {c[2], 0.0, -c[0]}, {-c[1], c[0], 0.0}};
        double pcx[3][3];
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k) pcx[r][k] = r < 2 ? cx[r][k] : 0.0;
        m[0][0] += mu;
        m[1][1] += mu;
        for (int r = 0; r < 3; ++r) {
            for (int k = 0; k < 3; ++k) {
                m[r][3 + k] -= mu * pcx[r][k];
                m[3 + k][r] -= mu * pcx[r][k];
                double b = 0.0;
                for (int j = 0; j < 3; ++j) b += cx[r][j] * pcx[j][k];
                m[3 + r][3 + k] -= mu * b;
            }
        }
    }
    for (int r = 0; r < 6; ++r) {
        for (int k = 0; k <= r; ++k) {
            double sum = m[r][k];
            for (int j = 0; j < k; ++j) sum -= chol_[r][j] * chol_[k][j];
            chol_[r][k] = r == k ? std::sqrt(sum) : sum / chol_[k][k];
        }
    }
    place(RigidState{{0.0, 0.0, spec_.sprungCgHeightM}, Quat{}, {}, {}});
}

double driverTorqueNm(const SteeringSpec& s, double wheelNm, double speedMs) {
    if (!s.assist) return wheelNm;
    // La carte : l'effort au volant (N·m) pour une force de crémaillère (N), à chaque vitesse (km/h). Volvo, « untuned » (Ljungberg, KTH, fig.
    // 20, lu sur la figure ; la ligne de 100 km/h interpolée) ; linéaire entre ses points, sa dernière pente prolongée.
    constexpr int kForces = 11, kSpeeds = 8;
    static constexpr double forces[kForces] = {0.0, 100.0, 200.0, 350.0, 500.0, 750.0, 1250.0, 2000.0, 3500.0, 5000.0, 8000.0};
    static constexpr double speeds[kSpeeds] = {0.0, 10.0, 25.0, 50.0, 80.0, 100.0, 120.0, 230.0};
    static constexpr double map[kSpeeds][kForces] = {
        {0.0, 0.06, 0.24, 0.52, 0.75, 1.07, 1.39, 1.49, 1.49, 1.49, 1.49}, {0.0, 0.22, 0.45, 0.76, 1.01, 1.34, 1.78, 2.27, 2.92, 3.14, 3.58},
        {0.0, 0.28, 0.57, 0.92, 1.16, 1.54, 1.98, 2.52, 3.27, 3.54, 4.06}, {0.0, 0.53, 1.03, 1.63, 1.85, 2.21, 2.64, 2.97, 3.57, 3.86, 4.44},
        {0.0, 0.75, 1.33, 1.90, 2.12, 2.47, 2.85, 3.26, 3.89, 4.25, 4.95}, {0.0, 0.89, 1.50, 2.10, 2.33, 2.69, 3.10, 3.55, 4.28, 4.73, 5.64},
        {0.0, 1.03, 1.66, 2.30, 2.53, 2.90, 3.35, 3.85, 4.66, 5.22, 6.33}, {0.0, 1.39, 2.01, 2.71, 3.07, 3.65, 4.33, 5.02, 5.99, 6.48, 7.42}};
    const double force = std::fabs(wheelNm) / s.pinionRadiusM;
    const double kmh = std::fabs(speedMs) * 3.6;
    int f = 0, v = 0;
    while (f < kForces - 2 && force > forces[f + 1]) ++f;
    while (v < kSpeeds - 2 && kmh > speeds[v + 1]) ++v;
    const double a = (force - forces[f]) / (forces[f + 1] - forces[f]);
    const double b = clamp((kmh - speeds[v]) / (speeds[v + 1] - speeds[v]), 0.0, 1.0);
    const double low = map[v][f] + a * (map[v][f + 1] - map[v][f]);
    const double high = map[v + 1][f] + a * (map[v + 1][f + 1] - map[v + 1][f]);
    // L'assistance n'ajoute jamais d'effort : sous ce que rend la route, rien.
    const double driver = std::fmin(low + b * (high - low), std::fabs(wheelNm));
    return wheelNm < 0.0 ? -driver : driver;
}

Vec3 Vehicle::cornerBody(int wheel) const {
    const AxleSpec& a = spec_.axle(wheel);
    return {a.xM, sideOf(wheel) * a.halfTrackM, corners_[static_cast<std::size_t>(wheel)].z};
}

Vec3 Vehicle::attachment(int wheel) const {
    const AxleSpec& a = spec_.axle(wheel);
    return {a.xM, sideOf(wheel) * a.halfTrackM, zStatic_[wheel] + a.bumpTravelM};
}

double Vehicle::rayLength() const {
    double reach = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const AxleSpec& a = spec_.axle(i);
        reach = std::fmax(reach, a.bumpTravelM + a.reboundTravelM + a.tyre.radiusM + 0.1);
    }
    return reach;
}

double Vehicle::rideHeightM() const { return spec_.sprungCgHeightM; }

void Vehicle::place(const RigidState& body) {
    body_ = body;
    body_.orientation = normalized(body.orientation);
    omegaBody_ = unrotate(body_.orientation, body.angularVelocity);
    accel_ = {};
    accelBody_ = {};
    alphaBody_ = {};
    const Vec3 forward = unrotate(body_.orientation, body.velocity);
    for (int i = 0; i < kWheels; ++i) {
        Corner& c = corners_[static_cast<std::size_t>(i)];
        c = Corner{};
        c.z = zStatic_[i];
    }
    std::array<double, kWheels> omega{};
    omega.fill(forward.x / spec_.wheelRadiusM);
    model_.setWheelOmegas(omega);
    pending_ = 0.0;
    pedalPressure_ = 0.0;
    handbrake_ = 0.0;
    impulse_ = angular_ = lastForce_ = lastTorque_ = {};
    wheelImpulse_.fill({});
    lastWheelForce_.fill({});
    driveImpulse_.fill(0.0);
    brakeImpulse_.fill(0.0);
    lastDrive_.fill(0.0);
    lastBrake_.fill(0.0);
    lastSpeedAlong_ = forward.x;
    wheelAngle_ = 0.0;
    steeringFriction_ = 0.0;
    out_ = VehicleOutput{};
    out_.end = body_;
}

void Vehicle::steerAngles(double steeringWheel, std::array<double, kWheels>& steer) const {
    const SteeringSpec& s = spec_.steering;
    const double L = spec_.wheelbaseM;
    const double half = spec_.front.halfTrackM;
    // La crémaillère : l'angle moyen, borné pour que la roue intérieure ne dépasse pas son braquage maximal.
    double rack = steeringWheel / s.ratio;
    const double limit = s.maxRoadAngle;
    rack = clamp(rack, -limit, limit);
    const double t = portable::tan(rack);
    // L'épure d'Ackermann, en partie : tan δ = L·tan δ₀/(L ∓ e·tan δ₀), la roue intérieure braquant plus.
    const double left = portable::atan(L * t / (L - half * t));
    const double right = portable::atan(L * t / (L + half * t));
    steer[kFrontLeft] = rack + s.ackermann * (left - rack);
    steer[kFrontRight] = rack + s.ackermann * (right - rack);
    // La roue intérieure s'arrête à son braquage maximal.
    const double inner = rack >= 0.0 ? steer[kFrontLeft] : -steer[kFrontRight];
    if (inner > limit) {
        const double scale = limit / inner;
        steer[kFrontLeft] *= scale;
        steer[kFrontRight] *= scale;
    }
    steer[kRearLeft] = 0.0;
    steer[kRearRight] = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const AxleSpec& a = spec_.axle(i);
        const Corner& c = corners_[static_cast<std::size_t>(i)];
        const double side = sideOf(i);
        // Sous-vireur à l'avant : la roue braque à l'opposé du virage ; à l'arrière, dans son sens. Le roulis de l'essieu est
        // négatif quand la caisse penche à droite (virage à gauche), la force latérale positive vers la gauche.
        const double under = i < kRearLeft ? 1.0 : -1.0;
        // La pince, le braquage au roulis et sous la force latérale, et l'élasticité sous le moment autour du pivot.
        steer[static_cast<std::size_t>(i)] += -side * a.staticToe + under * a.rollSteer * axleRoll(i) - under * a.lateralSteer * c.forceY + c.compliance;
    }
}

double Vehicle::axleRoll(int wheel) const {
    const int left = wheel < kRearLeft ? kFrontLeft : kRearLeft;
    const AxleSpec& a = spec_.axle(wheel);
    const double cl = corners_[static_cast<std::size_t>(left)].z - zStatic_[left];
    const double cr = corners_[static_cast<std::size_t>(left + 1)].z - zStatic_[left + 1];
    return (cl - cr) / (2.0 * a.halfTrackM);
}

void Vehicle::updateBrakes(const VehicleControls& controls, const std::array<double, kWheels>& sx, const std::array<double, kWheels>& vx) {
    const BrakeSpec& b = spec_.brakes;
    const double demand = clamp(controls.brake, 0.0, 1.0);
    // La pression suit la pédale en `riseSeconds` ; elle retombe deux fois plus vite (supposé).
    const double rise = b.riseSeconds > 0.0 ? kStep / b.riseSeconds : 1.0;
    pedalPressure_ = approach(pedalPressure_, demand, demand > pedalPressure_ ? rise : 2.0 * rise);
    handbrake_ = clamp(controls.handbrake, 0.0, 1.0);
    const bool abs = aids_.abs && b.abs;
    const double radius = spec_.wheelRadiusM;
    out_.absActive = false;
    out_.tractionActive = false;
    enum { Free = 0, Dump = 1, Hold = 2, Rebuild = 3 };
    for (int i = 0; i < kWheels; ++i) {
        Corner& c = corners_[static_cast<std::size_t>(i)];
        const bool contact = c.state.contact;
        const double v = vx[static_cast<std::size_t>(i)];
        const double omega = model_.drivelineState().omega(i);
        // L'accélération de la roue dans le sens de la marche (m/s²), filtrée comme celle d'un capteur dentelé.
        const double sense = v < 0.0 ? -1.0 : 1.0;
        const double accel = sense * (omega - c.lastOmega) * radius / kStep;
        c.lastOmega = omega;
        c.wheelAccel += (accel - c.wheelAccel) * (kStep / (kAbsAccelFilterS + kStep));
        if (!abs || std::fabs(v) < kAbsMinSpeedMs || pedalPressure_ <= 0.0) {
            c.pressure = pedalPressure_;
            c.absPhase = Free;
            c.state.absActive = false;
        } else {
            const double slip = 1.0 - omega * radius / v;
            int next = c.absPhase;
            switch (c.absPhase) {
                case Free:
                case Rebuild:
                    if ((slip > kAbsSlipLow && c.wheelAccel < -kAbsDecelMs2) || slip > kAbsSlipHigh) {
                        next = Dump;
                        c.absLock = c.pressure;
                    }
                    break;
                case Dump:
                    if (c.wheelAccel > kAbsRecoverMs2 || slip < kAbsSlipLow) next = Hold;
                    break;
                case Hold:
                    // La roue revenue, ou qui n'accélère plus sans glisser trop : remonter ; elle replonge : relâcher.
                    if (slip < kAbsSlipBack) next = Rebuild;
                    else if (slip > kAbsSlipHigh && (c.wheelAccel < 0.0 || c.absTime > kAbsHoldMaxS)) next = Dump;
                    else if (c.absTime > kAbsHoldMaxS) next = Rebuild;
                    break;
            }
            if (next != c.absPhase) {
                c.absPhase = next;
                c.absTime = 0.0;
            }
            c.absTime += kStep;
            switch (c.absPhase) {
                case Free: c.pressure = approach(c.pressure, pedalPressure_, rise); break;
                case Dump: c.pressure = approach(c.pressure, 0.0, kAbsDumpPerS * kStep); break;
                case Rebuild: {
                    const double step = std::fmin(kAbsStepShare * c.absLock, pedalPressure_);
                    if (c.pressure < step) c.pressure = approach(c.pressure, step, kAbsStepPerS * kStep);
                    else c.pressure = approach(c.pressure, pedalPressure_, kAbsRampPerS * (1.0 + c.absTime / kAbsRampGrowS) * kStep);
                    break;
                }
                default: break;
            }
            if (c.pressure > pedalPressure_) c.pressure = pedalPressure_;
            c.state.absActive = c.absPhase != Free;
            out_.absActive = out_.absActive || c.state.absActive;
        }
        // L'antipatinage par les freins : la roue motrice qui patine est freinée, comme par un différentiel qui se bloque.
        // Dans le sens de la marche : lu en marche avant, il tenait au frein, en marche arrière, la roue que la voiture entraîne déjà.
        const bool driven = drivenWheel(model_.driveline().drive, i);
        const double spin = model_.reversing() ? -sx[static_cast<std::size_t>(i)] : sx[static_cast<std::size_t>(i)];
        if (aids_.tractionBrakes && driven && contact && controls.throttle > 0.05 && spin > kTcsSlip) {
            c.tcs = approach(c.tcs, kTcsMaxPressure, kTcsRisePerS * kStep);
        } else {
            c.tcs = approach(c.tcs, 0.0, kTcsDropPerS * kStep);
        }
        if (c.tcs > 0.0) out_.tractionActive = true;
    }
}

void Vehicle::step(const VehicleInput& in) {
    if (in.dt <= 0.0) return;
    // La copie, recalée sur la caisse de l'hôte ; les coins, les roues et les pneus gardent leur état (ils sont à Revforge).
    body_ = in.body;
    body_.orientation = normalized(in.body.orientation);
    omegaBody_ = unrotate(body_.orientation, in.body.angularVelocity);
    for (int i = 0; i < kWheels; ++i) {
        const GroundContact& g = in.ground[static_cast<std::size_t>(i)];
        Plane& p = planes_[static_cast<std::size_t>(i)];
        p.hit = g.hit;
        p.point = g.point;
        p.normal = normalized(g.normal);
        p.velocity = g.velocity;
        p.surface = g.surface;
        p.grip = g.grip;
    }
    begin(in.dt);
    while (pending_ >= kStep) {
        pending_ -= kStep;
        substep(in.controls, in.gravity, nullptr);
    }
    finish(in.dt);
}

void Vehicle::stepAlone(double dt, const VehicleControls& controls, const Terrain& ground, const Vec3& gravity) {
    if (dt <= 0.0) return;
    begin(dt);
    while (pending_ >= kStep) {
        pending_ -= kStep;
        substep(controls, gravity, &ground);
    }
    finish(dt);
}

void Vehicle::begin(double dt) {
    // Revforge est en retard de `pending_` sur l'hôte : ce qui a été prolongé au pas précédent se retire (driving_wheels.cpp).
    const double lag = pending_;
    impulse_ = lastForce_ * (-lag);
    angular_ = lastTorque_ * (-lag);
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        wheelImpulse_[k] = lastWheelForce_[k] * (-lag);
        driveImpulse_[k] = -lastDrive_[k] * lag;
        brakeImpulse_[k] = -lastBrake_[k] * lag;
    }
    steerTorque_ = 0.0;
    substeps_ = 0;
    pending_ += dt;
}

void Vehicle::finish(double dt) {
    const double tail = pending_;
    out_.forceN = (impulse_ + lastForce_ * tail) * (1.0 / dt);
    out_.torqueNm = (angular_ + lastTorque_ * tail) * (1.0 / dt);
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        WheelState& w = corners_[k].state;
        w.forceN = (wheelImpulse_[k] + lastWheelForce_[k] * tail) * (1.0 / dt);
        w.driveNm = (driveImpulse_[k] + lastDrive_[k] * tail) / dt;
        w.brakeNm = (brakeImpulse_[k] + lastBrake_[k] * tail) / dt;
        out_.wheels[k] = w;
    }
    out_.end = body_;
    out_.end.angularVelocity = rotate(body_.orientation, omegaBody_);
    out_.steeringTorqueNm = substeps_ > 0 ? steerTorque_ / substeps_ : out_.steeringTorqueNm;
    out_.yawTarget = yawTarget_;
    out_.stabilityActive = stabilityActive_;
    const Vec3 local = unrotate(body_.orientation, body_.velocity);
    out_.sideslip = std::fabs(local.x) > 0.5 ? portable::atan2(local.y, std::fabs(local.x)) : 0.0;
}

void Vehicle::substep(const VehicleControls& controls, const Vec3& gravity, const Terrain* ground) {
    clock_ += kStep;
    const Quat q = body_.orientation;
    const Vec3 w = omegaBody_;
    const double r = spec_.wheelRadiusM;
    const Vec3 gBody = unrotate(q, gravity);
    const Vec3 upWorld = rotate(q, {0.0, 0.0, 1.0});
    const Vec3 vBody = unrotate(q, body_.velocity);

    std::array<double, kWheels> steer{};
    steerAngles(controls.steeringWheelRad, steer);

    // ── Chaque coin : son sol, son pneu ──
    struct Work {
        Vec3 center;      // centre de la roue (caisse)
        Vec3 contact;     // point de contact (caisse)
        Vec3 ex, ey, n;   // repère du contact (monde)
        Vec3 axle;        // axe de la roue (caisse)
        double load = 0.0;
        double vx = 0.0, vy = 0.0;
        double camber = 0.0;
        double lambda = 1.0;
        double relief = 0.0;
        double rolling = 0.0;
        bool contact_ = false;
        TyreSubstep tyre;
    };
    std::array<Work, kWheels> work{};
    std::array<double, kWheels> sx{}, vx{};
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        Corner& c = corners_[k];
        Work& wk = work[k];
        wk.center = cornerBody(i);
        const Vec3 centerWorld = body_.position + rotate(q, wk.center);
        if (ground != nullptr) {
            const Vec3 origin = body_.position + rotate(q, attachment(i));
            const GroundContact g = ground->probe(origin, -upWorld, rayLength());
            Plane& p = planes_[k];
            p.hit = g.hit;
            p.point = g.point;
            p.normal = normalized(g.normal);
            p.velocity = g.velocity;
            p.surface = g.surface;
            p.grip = g.grip;
        }
        const Plane& plane = planes_[k];
        const SurfaceSpec& surface = surfaceSpec(plane.surface);
        // Le relief fin du revêtement, sous la roue, à la place qu'elle a sur lui.
        wk.relief = plane.hit ? static_cast<double>(reliefHeightM(reliefOf(plane.surface), c.relief)) : 0.0;
        const Vec3 n = plane.normal;
        const double height = plane.hit ? dot(centerWorld - plane.point, n) - wk.relief : 1e9;
        const double deflection = axle.tyre.radiusM - height;
        wk.contact_ = plane.hit && deflection > 0.0;
        wk.n = n;

        // L'orientation de la roue : braquage autour de l'axe z de la caisse, puis carrossage autour de son cap.
        const double side = sideOf(i);
        // Le carrossage par rapport à la caisse (positif : le haut penche vers la gauche de la roue) : statique, ce que la cinématique
        // rend du roulis, et ce que la force latérale fait pencher.
        const double camberBody = side * axle.staticCamber - (1.0 - axle.rollCamber) * axleRoll(i) - axle.lateralCamber * c.forceY;
        const double cs = portable::cos(steer[k]), ss = portable::sin(steer[k]);
        const double cc = portable::cos(camberBody), sc = portable::sin(camberBody);
        const Vec3 headingBody{cs, ss, 0.0};
        const Vec3 axle0{-ss, cs, 0.0};
        wk.axle = axle0 * cc - Vec3{0.0, 0.0, 1.0} * sc;
        const Vec3 headingWorld = rotate(q, headingBody);
        const Vec3 axleWorld = rotate(q, wk.axle);
        wk.camber = -portable::asin(dot(axleWorld, n));
        wk.ex = normalized(headingWorld - n * dot(headingWorld, n));
        wk.ey = cross(n, wk.ex);

        // Le contact, et sa vitesse par rapport au sol : celle du coin, qui tourne avec la caisse.
        const Vec3 contactWorld = centerWorld - n * (height < 1e8 ? height : 0.0);
        wk.contact = unrotate(q, contactWorld - body_.position);
        const Vec3 vCenter = body_.velocity + rotate(q, cross(w, wk.center) + Vec3{0.0, 0.0, c.zRate});
        const Vec3 vContact = vCenter + cross(rotate(q, w), contactWorld - centerWorld);
        const Vec3 rel = vContact - plane.velocity;
        // La charge : le pneu, ressort et amortisseur verticaux, qui ne colle jamais au sol. L'amortissement voit la vitesse du centre de
        // la roue face au plan, sans le relief fin.
        wk.load = wk.contact_ ? std::fmax(axle.tyre.verticalNPerM * deflection - axle.tyre.verticalNsPerM * dot(vCenter - plane.velocity, n), 0.0) : 0.0;
        wk.vx = dot(rel, wk.ex);
        wk.vy = dot(rel, wk.ey);
        wk.lambda = axle.tyre.grip * surface.grip * plane.grip;
        const double omega = model_.drivelineState().omega(i);
        TyreContactInput in;
        in.loadN = wk.load;
        in.vx = wk.vx;
        in.vy = wk.vy;
        in.rollingMs = omega * r;
        in.camber = wk.camber;
        in.lambda = wk.lambda;
        wk.tyre = tyreSubstep(axle.tyre, c.carcass, in, kStep);
        // La résistance au roulement : un frottement sur la roue, celle du revêtement s'il en a une, sinon celle du pneu.
        const double fr = surface.rolling > 0.0 ? surface.rolling : tmeasyRolling(axle.tyre, wk.vx);
        wk.rolling = wk.load * fr * r;
        sx[k] = wk.tyre.sx;
        vx[k] = wk.vx;
        c.state.contact = wk.contact_;
    }

    // ── Les freins et les aides ──
    updateBrakes(controls, sx, vx);
    const double speedAlong = vBody.x;
    stabilityActive_ = false;
    std::array<double, kWheels> esp{};
    {
        const double L = spec_.wheelbaseM;
        const double v = std::fabs(speedAlong);
        const double rack = clamp(controls.steeringWheelRad / spec_.steering.ratio, -spec_.steering.maxRoadAngle, spec_.steering.maxRoadAngle);
        const double vch2 = 9.81 * L / kEspGradientRadPerG;
        // Le dévers : la pesanteur le long de la route fait une part du virage, que les pneus n'ont pas à donner, et la route relevée charge
        // davantage les roues. Sans cela, l'ESP prend un anneau de vitesse pour un survirage et freine la roue extérieure.
        lean_ = RoadLean{};
        {
            Vec3 normal{0.0, 0.0, 0.0};
            for (const Work& wk : work) {
                if (wk.contact_) normal += wk.n;
            }
            const double g = length(gravity);
            if (dot(normal, normal) > 0.25 && g > 0.0) {
                normal = normalized(normal);
                const Vec3 up = gravity * (-1.0 / g);
                const Vec3 left = normalized(cross(normal, rotate(q, {1.0, 0.0, 0.0})));
                const double turn = dot(rotate(q, w), up);
                lean_.lateralMs2 = dot(gravity, left);
                lean_.loadShare = clamp((dot(up, normal) * g + turn * dot(cross(up, body_.velocity), normal)) / g, 0.3, 4.0);
            }
        }
        const double held = lean_.loadShare;
        double target = v * (rack + kEspGradientRadPerG * lean_.lateralMs2 / (9.81 * held)) / (L * (1.0 + v * v / (vch2 * held)));
        // La borne de l'adhérence : 0,85·μ·g/v, μ celui du pneu au revêtement sous les roues avant.
        const double mu = work[0].lambda > 0.0 ? 0.85 * work[0].lambda * spec_.front.tyre.y[0].peak * 9.81 : 0.85 * 9.81;
        if (v > 0.5) target = clamp(target, std::fmin(-mu * held + lean_.lateralMs2, 0.0) / v, std::fmax(mu * held + lean_.lateralMs2, 0.0) / v);
        if (speedAlong < 0.0) target = -target;
        yawTarget_ = target;
        if (aids_.stability && v > kEspMinSpeedMs) {
            const double yaw = w.z;
            const double band = kEspThreshold + kEspShare * std::fabs(target);
            const double beta = portable::atan2(vBody.y, std::fabs(vBody.x));
            const double excess = std::fabs(yaw) - std::fabs(target);
            const bool sameSense = yaw * target >= 0.0;
            if ((sameSense && excess > band) || std::fabs(beta) > kEspSideslip) {
                // Survirage : freiner la roue avant extérieure, pour un moment qui redresse.
                const double turn = yaw >= 0.0 ? 1.0 : -1.0;
                const int outerFront = turn > 0.0 ? kFrontRight : kFrontLeft;
                const double over = std::fmax(excess - band, 0.0) + (std::fabs(beta) > kEspSideslip ? std::fabs(beta) - kEspSideslip : 0.0);
                esp[static_cast<std::size_t>(outerFront)] = clamp(kEspGain * over, 0.0, 1.0);
                stabilityActive_ = esp[static_cast<std::size_t>(outerFront)] > 0.0;
            } else if (sameSense && -excess > band && std::fabs(target) > 0.02) {
                // Sous-virage : freiner la roue arrière intérieure.
                const double turn = target >= 0.0 ? 1.0 : -1.0;
                const int innerRear = turn > 0.0 ? kRearLeft : kRearRight;
                esp[static_cast<std::size_t>(innerRear)] = clamp(kEspGain * (-excess - band), 0.0, 1.0);
                stabilityActive_ = esp[static_cast<std::size_t>(innerRear)] > 0.0;
            }
        }
    }

    // ── Les roues, avec la transmission (driveline.hpp) : le pneu linéarisé, les freins, le roulement ──
    WheelSubstep ws;
    std::array<double, kWheels> brakes{};
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        Corner& c = corners_[k];
        const Work& wk = work[k];
        double pressure = c.pressure + c.tcs + esp[k];
        if (pressure > 1.0) pressure = 1.0;
        c.state.brakePressure = pressure;
        brakes[k] = pressure * axle.brakeMaxNm + (i >= kRearLeft ? 0.5 * handbrake_ * spec_.brakes.handbrakeNm : 0.0);
        ws.contactMs[k] = wk.contact_ ? wk.vx : model_.drivelineState().omega(i) * r;
        ws.reactionNm[k] = wk.tyre.forceX * r;
        ws.reactionNmPerRad[k] = wk.tyre.slopeX * r * r;
        ws.reactionMaxNm[k] = wk.tyre.limitX * r;
        ws.brakeNm[k] = brakes[k] + wk.rolling;
    }
    ws.accelerationMs2 = accelBody_.x;
    std::array<double, kWheels> omegaBefore{};
    for (int i = 0; i < kWheels; ++i) omegaBefore[static_cast<std::size_t>(i)] = model_.drivelineState().omega(i);
    WheelControls wc;
    wc.pedal = controls.throttle;
    wc.brake = controls.brake;
    wc.handbrake = controls.handbrake;
    wc.ignitionOff = controls.ignitionOff;
    model_.substepWheels(wc, ws);
    const Driveline& line = model_.drivelineState();

    // ── Les forces de chaque coin sur la caisse ──
    Vec3 force = gBody * spec_.sprungKg;
    Vec3 moment;
    std::array<Vec3, kWheels> tyreBody{};
    std::array<double, kWheels> suspension{}, jack{}, stops{};
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        Corner& c = corners_[k];
        Work& wk = work[k];
        const double omegaNext = line.omega(i);
        const double fx = wk.contact_ ? line.reactionUsedNm(i) / r : 0.0;
        commitTyre(axle.tyre, c.carcass, wk.tyre, omegaNext * r, fx, line.reactionSaturated(i), kStep);
        const double fy = wk.contact_ ? wk.tyre.forceY : 0.0;
        const Vec3 tyreWorld = wk.ex * fx + wk.ey * fy + wk.n * wk.load;
        const Vec3 tb = unrotate(q, tyreWorld);
        tyreBody[k] = tb;

        // La suspension : ressort, amortisseur bilinéaire, butées progressives, barre antiroulis.
        const double travel = c.z - zStatic_[i];
        const double rate = c.zRate;
        double f = axle.springPreloadN + axle.springNPerM * travel;
        const double damper = rate >= 0.0 ? damperForce(rate, axle.bumpDamping, axle.bumpDampingHigh, axle.dampingKneeMs)
                                          : -damperForce(-rate, axle.reboundDamping, axle.reboundDampingHigh, axle.dampingKneeMs);
        f += damper;
        // Les butées : nulles avant l'engagement, puis une raideur qui part de celle du ressort et décuple sur la longueur
        // d'engagement, k·10^(x/e), et continue ainsi au-delà (supposé, d'après la forme du brevet DuPont US 8 657 271).
        const double e = axle.bumpStopEngageM > 0.0 ? axle.bumpStopEngageM : 0.02;
        const double bumpFrom = axle.bumpTravelM - e;
        const double reboundFrom = axle.reboundTravelM - e;
        double stop = 0.0;
        if (travel > bumpFrom) stop = axle.springNPerM * e / kLn10 * (portable::exp(kLn10 * (travel - bumpFrom) / e) - 1.0);
        else if (travel < -reboundFrom) stop = -axle.springNPerM * e / kLn10 * (portable::exp(kLn10 * (-reboundFrom - travel) / e) - 1.0);
        stops[k] = stop;
        // Le frottement sec, de l'état de la fin du sous-pas précédent, comme le ressort.
        suspension[k] = f + c.friction + stop;
        c.damperN = damper + c.friction;
        // Le report géométrique : la force latérale passe par le centre de roulis ; la longitudinale, par le chemin du train vu de côté
        // (travaux virtuels) : la force au centre de la roue par son chemin, le couple de frein, repris par le porte-moyeu, par sa rotation.
        const double y = sideOf(i) * axle.halfTrackM;
        double j = -tb.y * axle.rollCenterM / y;
        j += (i < kRearLeft ? -1.0 : 1.0) * (tb.x * axle.driveTan - line.brakeNm(i) / r * (axle.brakeTan - axle.driveTan));
        jack[k] = wk.contact_ ? j : 0.0;
    }
    // Les barres antiroulis : M = K·φ_essieu, φ = (c_g − c_d)/voie, ±M/voie sur chaque roue.
    for (int a = 0; a < 2; ++a) {
        const AxleSpec& axle = a == 0 ? spec_.front : spec_.rear;
        const int left = a == 0 ? kFrontLeft : kRearLeft;
        const int right = left + 1;
        const double track = 2.0 * axle.halfTrackM;
        const double roll = (corners_[static_cast<std::size_t>(left)].z - zStatic_[left] - (corners_[static_cast<std::size_t>(right)].z - zStatic_[right])) / track;
        const double bar = axle.antiRollNmPerRad * roll / track;
        suspension[static_cast<std::size_t>(left)] += bar;
        suspension[static_cast<std::size_t>(right)] -= bar;
    }
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        const Work& wk = work[k];
        const Vec3& tb = tyreBody[k];
        const double mu = axle.unsprungKg;
        const double vertical = suspension[k] + jack[k];
        const Vec3 spin = cross(w, cross(w, wk.center));
        force += Vec3{tb.x + mu * gBody.x - mu * spin.x, tb.y + mu * gBody.y - mu * spin.y, vertical};
        // Le pneu au contact ; le poids et la suspension du coin en son centre ; son moment d'autoalignement ; la roue qui accélère
        // sa rotation et dont l'axe tourne avec la caisse (réaction et gyroscope).
        moment += cross(wk.contact, tb);
        moment += cross(wk.center, Vec3{mu * gBody.x - mu * spin.x, mu * gBody.y - mu * spin.y, vertical - tb.z});
        moment += unrotate(q, wk.n * wk.tyre.alignNm) * (wk.contact_ ? 1.0 : 0.0);
        const double inertia = spec_.wheelInertia[i];
        const double omegaNext = line.omega(i);
        moment -= wk.axle * (inertia * (omegaNext - omegaBefore[k]) / kStep);
        moment -= cross(w, wk.axle) * (inertia * omegaNext);
    }
    // L'air : la traînée au centre de poussée, la portance à chaque essieu.
    {
        const Vec3 air = vBody;
        const double speed = length(air);
        const Vec3 drag = air * (-0.5 * spec_.airDensity * spec_.dragArea * speed);
        force += drag;
        moment += cross(Vec3{0.0, 0.0, spec_.pressureHeightM - spec_.sprungCgHeightM}, drag);
        const double q2 = 0.5 * spec_.airDensity * air.x * air.x;
        for (int a = 0; a < 2; ++a) {
            const AxleSpec& axle = a == 0 ? spec_.front : spec_.rear;
            const double lift = q2 * axle.liftArea;
            force.z += lift;
            moment += cross(Vec3{axle.xM, 0.0, 0.0}, Vec3{0.0, 0.0, lift});
        }
    }
    // Le gyroscope de la caisse elle-même.
    const Vec3 inertiaW{spec_.inertia.x * w.x, spec_.inertia.y * w.y, spec_.inertia.z * w.z};
    moment -= cross(w, inertiaW);

    // ── La caisse : le système 6×6, par la factorisation de Cholesky ──
    double rhs[6] = {force.x, force.y, force.z, moment.x, moment.y, moment.z};
    for (int r6 = 0; r6 < 6; ++r6) {
        double s = rhs[r6];
        for (int j = 0; j < r6; ++j) s -= chol_[r6][j] * rhs[j];
        rhs[r6] = s / chol_[r6][r6];
    }
    for (int r6 = 5; r6 >= 0; --r6) {
        double s = rhs[r6];
        for (int j = r6 + 1; j < 6; ++j) s -= chol_[j][r6] * rhs[j];
        rhs[r6] = s / chol_[r6][r6];
    }
    const Vec3 a{rhs[0], rhs[1], rhs[2]};
    const Vec3 alpha{rhs[3], rhs[4], rhs[5]};

    // ── Ce que la copie reçoit, hors gravité : la force et le couple que l'hôte appliquera ──
    const Vec3 inertiaAlpha{spec_.inertia.x * alpha.x, spec_.inertia.y * alpha.y, spec_.inertia.z * alpha.z};
    lastForce_ = rotate(q, a * spec_.sprungKg) - gravity * spec_.sprungKg;
    lastTorque_ = rotate(q, inertiaAlpha + cross(w, inertiaW));
    impulse_ += lastForce_ * kStep;
    angular_ += lastTorque_ * kStep;

    // ── Les coins : leur débattement, et ce qu'ils transmettent ──
    std::array<double, kWheels> zAccel{};
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        const Work& wk = work[k];
        const Vec3& tb = tyreBody[k];
        const double mu = axle.unsprungKg;
        const Vec3 attach = a + cross(alpha, wk.center) + cross(w, cross(w, wk.center));
        zAccel[k] = (tb.z + mu * gBody.z - suspension[k] - jack[k]) / mu - attach.z;
        const Vec3 transmitted{tb.x + mu * gBody.x - mu * attach.x, tb.y + mu * gBody.y - mu * attach.y, suspension[k] + jack[k]};
        lastWheelForce_[k] = rotate(q, transmitted);
        wheelImpulse_[k] += lastWheelForce_[k] * kStep;
        lastDrive_[k] = line.driveNm(i);
        lastBrake_[k] = line.brakeNm(i);
        driveImpulse_[k] += lastDrive_[k] * kStep;
        brakeImpulse_[k] += lastBrake_[k] * kStep;
    }

    // ── La direction : le moment autour des pivots, ramené au volant ; l'élasticité pour le sous-pas suivant ──
    double rack = 0.0;
    const double v = std::fabs(speedAlong);
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        Corner& c = corners_[k];
        const Work& wk = work[k];
        const double fy = wk.contact_ ? wk.tyre.forceY : 0.0;
        c.forceY = fy;
        const AxleSpec& axle = spec_.axle(i);
        c.kingpinNm = wk.contact_ ? wk.tyre.alignNm - axle.casterTrailM * fy : 0.0;
        c.compliance = axle.alignSteer * c.kingpinNm;
        if (i < kRearLeft) rack += c.kingpinNm;
    }
    const SteeringSpec& st = spec_.steering;
    // Le frottement de la direction, vu du volant : il s'oppose à ce que le conducteur vient de tourner.
    {
        const double turned = controls.steeringWheelRad - wheelAngle_;
        wheelAngle_ = controls.steeringWheelRad;
        const double stiffness = st.frictionNm / st.frictionSlideRad;
        steeringFriction_ = st.frictionNm > 0.0 ? (steeringFriction_ + stiffness * turned) / (1.0 + std::fabs(turned) / st.frictionSlideRad) : 0.0;
    }
    steerTorque_ += driverTorqueNm(st, rack / st.ratio, v) - steeringFriction_;

    // ── Intégration : Euler semi-implicite, les vitesses puis les positions ──
    for (int i = 0; i < kWheels; ++i) corners_[static_cast<std::size_t>(i)].zRate += zAccel[static_cast<std::size_t>(i)] * kStep;
    if (copy_) {
        body_.velocity += rotate(q, a) * kStep;
        omegaBody_ += alpha * kStep;
        body_.position += body_.velocity * kStep;
        const Quat spinQ{0.0, omegaBody_.x, omegaBody_.y, omegaBody_.z};
        const Quat dq = q * spinQ;
        body_.orientation = normalized(Quat{q.w + 0.5 * kStep * dq.w, q.x + 0.5 * kStep * dq.x, q.y + 0.5 * kStep * dq.y, q.z + 0.5 * kStep * dq.z});
        body_.angularVelocity = rotate(body_.orientation, omegaBody_);
    }
    for (int i = 0; i < kWheels; ++i) {
        Corner& c = corners_[static_cast<std::size_t>(i)];
        const AxleSpec& axle = spec_.axle(i);
        const double dz = c.zRate * kStep;
        c.z += dz;
        // Le frottement de Dahl, par Euler implicite : borné à F_c quel que soit le pas, un ressort raide tant qu'il n'a pas glissé.
        const double slope = axle.frictionN / axle.frictionSlideM;
        c.friction = axle.frictionN > 0.0 ? (c.friction + slope * dz) / (1.0 + std::fabs(dz) / axle.frictionSlideM) : 0.0;
    }
    accelBody_ = a;
    alphaBody_ = alpha;
    accel_ = rotate(q, a);
    lastSpeedAlong_ = speedAlong;

    // ── L'état des roues : pour dessiner, pour la fumée, et pour le son à chaque sous-pas ──
    const int slot = substeps_ < kMaxSubsteps ? substeps_ : kMaxSubsteps - 1;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        Corner& c = corners_[k];
        const Work& wk = work[k];
        const double omega = line.omega(i);
        c.spin = std::fmod(c.spin + omega * kStep, 2.0 * kPi);
        if (wk.contact_) c.relief += wk.vx * kStep;
        WheelState& s = c.state;
        s.pointM = body_.position + rotate(q, wk.contact);
        s.centerBody = cornerBody(i);
        s.spinAngle = c.spin;
        s.omega = omega;
        s.steer = steer[k];
        s.camber = wk.camber;
        s.slipRatio = tyreSlipRatio(omega * r, wk.vx);
        s.slipAngle = wk.contact_ ? portable::atan2(-wk.vy, std::fabs(wk.vx) + 1e-9) : 0.0;
        s.rillSx = wk.tyre.sx;
        s.rillSy = wk.tyre.sy;
        s.slipSpeedX = wk.contact_ ? omega * r - wk.vx : 0.0;
        s.slipSpeedY = wk.contact_ ? -wk.vy : 0.0;
        s.loadN = wk.load;
        s.tyreForceX = wk.contact_ ? line.reactionUsedNm(i) / r : 0.0;
        s.tyreForceY = wk.contact_ ? wk.tyre.forceY : 0.0;
        s.alignNm = wk.contact_ ? wk.tyre.alignNm : 0.0;
        {
            const double px = wk.tyre.steady.peakX, py = wk.tyre.steady.peakY;
            const double ux = px > 0.0 ? s.tyreForceX / px : 0.0;
            const double uy = py > 0.0 ? s.tyreForceY / py : 0.0;
            s.gripUsed = std::sqrt(ux * ux + uy * uy);
            s.peakForceX = wk.contact_ ? px : 0.0;
            s.peakForceY = wk.contact_ ? py : 0.0;
        }
        s.surface = planes_[k].surface;
        s.reliefPositionM = c.relief;
        s.reliefM = wk.relief;
        s.travelM = c.z - zStatic_[i];
        s.travelMs = c.zRate;
        s.bumpStopN = stops[k];
        // Pour les sons du châssis (chassis_drive.hpp) : le contact dans le repère acoustique de la voiture (au sol, au milieu de sa
        // longueur), ses glissements, son roulement, son sol et sa place sur le relief, la butée, le débattement, et le coin.
        const AxleSpec& axle = spec_.axle(i);
        WheelSoundState& t = trace_[static_cast<std::size_t>(slot)][k];
        t.at = Point3{static_cast<float>(wk.contact.x + acousticX_), static_cast<float>(wk.contact.y), static_cast<float>(wk.contact.z + spec_.sprungCgHeightM)};
        t.loadN = static_cast<float>(s.loadN);
        t.slipLongMs = static_cast<float>(s.slipSpeedX);
        t.slipLatMs = static_cast<float>(s.slipSpeedY);
        t.rollMs = static_cast<float>(omega * r);
        t.radiusM = static_cast<float>(axle.tyre.radiusM - s.loadN / axle.tyre.verticalNPerM);
        t.ground = planes_[k].hit ? planes_[k].surface : Ground::Asphalt;
        t.reliefM = c.relief;
        t.bumpStopN = static_cast<float>(stops[k] > 0.0 ? stops[k] : 0.0);
        // Ce que l'amortisseur et le frottement sec donnent à la caisse, en moyenne depuis le début du pas : un hôte lent ne perd pas
        // une bosse entre deux pas.
        if (substeps_ == 0) c.damperSum = c.damperSteps = 0.0;
        c.damperSum += c.damperN;
        c.damperSteps += 1.0;
        t.damperN = static_cast<float>(c.damperSum / c.damperSteps);
        // Sur un relief, la roue du son bat autour de zéro : l'amortisseur y vaut sa sécante à la vitesse où il travaille, en moyenne
        // de la compression et de la détente. Sa pente des basses vitesses le disait deux fois trop ferme sur un vibreur.
        c.rateMean += (std::fabs(c.zRate) - c.rateMean) * kStep / kDamperSpeedS;
        const double at = c.rateMean > 1e-3 ? c.rateMean : 1e-3;
        t.damperNsPerM = static_cast<float>(0.5 * (damperForce(at, axle.bumpDamping, axle.bumpDampingHigh, axle.dampingKneeMs) +
                                                   damperForce(at, axle.reboundDamping, axle.reboundDampingHigh, axle.dampingKneeMs)) / at);
        t.unsprungKg = static_cast<float>(axle.unsprungKg);
        t.tyreNPerM = static_cast<float>(axle.tyre.verticalNPerM);
        t.springNPerM = static_cast<float>(axle.springNPerM);
        // Le glissement combiné, rapporté à celui du sommet (s/s_M) : la part de l'aire de contact qui glisse, pour le bruit du pneu.
        t.saturation = 0.0f;
        if (wk.contact_ && wk.load > 0.0) {
            const double ux = wk.tyre.sx / tmeasyPoints(axle.tyre, false, wk.load, wk.lambda).peakSlip;
            const double uy = wk.tyre.sy / tmeasyPoints(axle.tyre, true, wk.load, wk.lambda).peakSlip;
            const double u = std::sqrt(ux * ux + uy * uy);
            t.saturation = static_cast<float>(u < 10.0 ? u : 10.0);
        }
    }
    if (substeps_ < kMaxSubsteps) ++substeps_;
}

SoundDrive Vehicle::soundDrive() const {
    SoundDrive d = model_.soundDrive();
    // La route : la vitesse de la caisse, et le plus fort glissement combiné des quatre contacts.
    double slip = 0.0;
    for (const Corner& c : corners_) {
        const double s = std::sqrt(c.state.slipSpeedX * c.state.slipSpeedX + c.state.slipSpeedY * c.state.slipSpeedY);
        if (s > slip) slip = s;
    }
    d.roadSpeedMs = static_cast<float>(length(body_.velocity));
    d.roadSlipMs = static_cast<float>(slip);
    // Les roues, pour les sons du châssis : leur état au dernier sous-pas.
    d.hasChassis = true;
    d.chassis.speedMs = static_cast<float>(length(body_.velocity));
    const int last = substeps_ > 0 ? substeps_ - 1 : 0;
    d.chassis.wheels = trace_[static_cast<std::size_t>(last)];
    return d;
}

}  // namespace revforge
