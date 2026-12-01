#include "revforge/steering_assist.hpp"

#include "portable_math.hpp"

#include <cmath>

// Les aides du clavier et de la manette : voir steering_assist.hpp. Rien ici n'agit sur la physique.

namespace revforge {

namespace {

constexpr double kDeg = portable::kPi / 180.0;
constexpr double kGravity = 9.81;
/** Sous cette vitesse (m/s), la dérive ne veut plus rien dire : les bornes qui la lisent s'effacent de 4 à 2 m/s. */
constexpr double kSlipFadeLowMs = 2.0;
constexpr double kSlipFadeHighMs = 4.0;
/** L'adhérence du sol, lue sur les roues avant, suit en ce temps (s). */
constexpr double kGripFollowS = 0.15;

double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }
double approach(double from, double to, double step) {
    const double delta = to - from;
    return std::fabs(delta) <= step ? to : from + (delta > 0.0 ? step : -step);
}

/** La force latérale d'un essieu (N) à cette dérive : ses deux pneus, inégalement chargés de ±`transferN`, au sol `grip`. */
double axleForce(const AxleSpec& axle, double slip, double transferN, double grip) {
    double sum = 0.0;
    for (double side : {-1.0, 1.0}) {
        const double load = axle.staticLoadN + side * transferN;
        if (load <= 0.0) continue;
        const TmeasyPoints p = tmeasyPoints(axle.tyre, true, load, axle.tyre.grip * grip);
        sum += tmeasyGeneralized(slip, p.slope, p.peakSlip, p.peak, p.slideSlip, p.slide);
    }
    return sum;
}

/** Le report de charge de chaque essieu (N par roue) à cette accélération latérale : le roulis par les raideurs, le reste par les bras. */
void loadTransfer(const ChassisSpec& c, double ms2, double* front, double* rear) {
    const double axis = c.front.rollCenterM + (c.rear.rollCenterM - c.front.rollCenterM) * c.front.xM / c.wheelbaseM;
    const double moment = c.sprungKg * ms2 * (c.sprungCgHeightM - axis);
    const double stiffness[2] = {2.0 * c.front.springNPerM * c.front.halfTrackM * c.front.halfTrackM + c.front.antiRollNmPerRad,
                                 2.0 * c.rear.springNPerM * c.rear.halfTrackM * c.rear.halfTrackM + c.rear.antiRollNmPerRad};
    double* out[2] = {front, rear};
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& axle = k == 0 ? c.front : c.rear;
        const double own = 2.0 * axle.staticLoadN / kGravity * ms2 * axle.rollCenterM;
        *out[k] = (moment * stiffness[k] / (stiffness[0] + stiffness[1]) + own) / (2.0 * axle.halfTrackM);
    }
}

/** La dérive (rad) d'un essieu qui porte cette accélération latérale, au plus celle de son sommet (dichotomie). */
double axleSlip(const AxleSpec& axle, double ms2, double transferN, double grip, double peakSlip) {
    const double wanted = 2.0 * axle.staticLoadN * ms2 / kGravity;
    double low = 0.0, high = peakSlip;
    for (int i = 0; i < 24; ++i) {
        const double mid = 0.5 * (low + high);
        (axleForce(axle, mid, transferN, grip) < wanted ? low : high) = mid;
    }
    return portable::atan(0.5 * (low + high));
}

}  // namespace

SteeringAssist::Road SteeringAssist::read(const Vehicle& vehicle, double dt) {
    const ChassisSpec& c = vehicle.spec();
    Road r;
    const RigidState& s = vehicle.state();
    const Vec3 local = unrotate(s.orientation, s.velocity);
    r.v = local.x;
    r.speed = std::fabs(local.x);
    r.yaw = unrotate(s.orientation, s.angularVelocity).z;
    const double vx = r.speed > 0.5 ? local.x : (local.x < 0.0 ? -0.5 : 0.5);
    r.frontTravel = portable::atan((local.y + r.yaw * c.front.xM) / vx);
    r.rearSlip = -portable::atan((local.y + r.yaw * c.rear.xM) / vx);

    // L'adhérence du sol sous les roues avant, rapportée à celle de leurs pneus : ce que dit leur ellipse à leur charge.
    double peak = 0.0, dry = 0.0;
    for (int i = 0; i < kRearLeft; ++i) {
        const WheelState& w = vehicle.output().wheels[static_cast<std::size_t>(i)];
        if (!w.contact || w.loadN <= 0.0) continue;
        peak += w.peakForceY;
        dry += tmeasyPoints(c.front.tyre, true, w.loadN, c.front.tyre.grip).peak;
    }
    if (dry > 0.0) grip_ += (clamp(peak / dry, 0.05, 2.0) - grip_) * clamp(dt / kGripFollowS, 0.0, 1.0);
    // La dérive au sommet de chaque essieu : celle de son pneu extérieur, qui porte l'essentiel, au report de charge de la limite. Ce que
    // l'essieu avant y tient fait l'accélération à la limite.
    const double mu = c.front.tyre.y[0].peak * c.front.tyre.grip * grip_;
    double transfer[2];
    loadTransfer(c, 0.9 * mu * kGravity, &transfer[0], &transfer[1]);
    double peaks[2];
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& axle = k == 0 ? c.front : c.rear;
        peaks[k] = tmeasyPoints(axle.tyre, true, axle.staticLoadN + std::fmin(transfer[k], axle.staticLoadN), axle.tyre.grip * grip_).peakSlip;
    }
    r.frontPeak = portable::atan(peaks[0]);
    r.rearPeak = portable::atan(peaks[1]);
    r.limitMs2 = axleForce(c.front, peaks[0], transfer[0], grip_) / (2.0 * c.front.staticLoadN) * kGravity;
    const double ordinary = spec_.ordinaryMs2 * portable::exp(-spec_.ordinaryPerKmh * r.speed * 3.6);
    // Sur un sol glissant, le virage ordinaire reste à l'écart de la limite : 60 % (supposé).
    r.ordinaryMs2 = std::fmin(clamp(ordinary, spec_.ordinaryLeastMs2, spec_.ordinaryMostMs2), 0.6 * r.limitMs2);
    return r;
}

double SteeringAssist::roadAngle(const Vehicle& vehicle, const Road& road, double demandMs2) const {
    const ChassisSpec& c = vehicle.spec();
    const double a = std::fabs(demandMs2);
    if (a < 1e-6) return 0.0;
    const double v2 = std::fmax(road.speed * road.speed, 1.0);
    double angle = portable::atan(c.wheelbaseM * a / v2);
    // La dérive que demande cette accélération à chaque essieu, et ce que les élasticités du train reprennent.
    double transfer[2];
    loadTransfer(c, a, &transfer[0], &transfer[1]);
    const double roll = rollGradientDegPerG(c) * kDeg * a / kGravity;
    double slip[2];
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& axle = k == 0 ? c.front : c.rear;
        slip[k] = axleSlip(axle, a, transfer[k], grip_, portable::tan(k == 0 ? road.frontPeak : road.rearPeak));
        const double fy = axle.staticLoadN * a / kGravity;
        const double trail = tmeasyTrailM(axle.tyre, axle.staticLoadN, portable::tan(slip[k]), axle.tyre.grip * grip_) + axle.casterTrailM;
        // Le sous-virage des bras et de la direction : à l'avant il demande plus de braquage ; à l'arrière, il en épargne.
        const double steer = axle.lateralSteer * fy + axle.rollSteer * roll + (k == 0 ? 1.0 : -1.0) * axle.alignSteer * trail * fy;
        // Le carrossage du roulis : une dérive de plus pour la même force.
        const double camber = axle.rollCamber * roll * axle.tyre.camberPerLoad / axle.tyre.y[0].slope;
        slip[k] += k == 0 ? steer + camber : camber - steer;
    }
    angle += clamp(slip[0] - slip[1], 0.0, road.frontPeak);
    angle = std::fmin(angle, c.steering.maxRoadAngle);
    return demandMs2 < 0.0 ? -angle : angle;
}

double SteeringAssist::steer(const Vehicle& vehicle, const Road& road, double counterSteer, double dt) {
    const SteeringSpec& st = vehicle.spec().steering;
    double angle = roadAngle(vehicle, road, demand_);
    double sliding = 0.0;
    const double fade = clamp((road.speed - kSlipFadeLowMs) / (kSlipFadeHighMs - kSlipFadeLowMs), 0.0, 1.0);
    if (fade > 0.0) {
        // L'arrière qui part : le contre-braquage d'un volant lâché, au-delà de la dérive d'un virage à la limite. En marche arrière, la
        // chasse ferait l'inverse : pas d'aide.
        const double excess = std::fabs(road.rearSlip) - road.rearPeak;
        if (road.v > 0.0 && excess > 0.0) {
            sliding = fade * clamp(excess / (3.0 * kDeg), 0.0, 1.0);
            angle -= fade * counterSteer * (road.rearSlip > 0.0 ? excess : -excess);
        }
        // La dérive des roues avant, bornée des deux côtés : δ − β_avant, l'angle de la roue avec le chemin qu'elle suit.
        if (spec_.limitToPeak) {
            const double band = spec_.peakShare * road.frontPeak + (1.0 - fade) * st.maxRoadAngle;
            angle = clamp(angle, road.frontTravel - band, road.frontTravel + band);
        }
    }
    angle = clamp(angle, -st.maxRoadAngle, st.maxRoadAngle);
    const double slow = 1.0 / (1.0 + road.speed / spec_.rateHalfSpeedMs);
    const double rate = spec_.wheelRateDegPerS * kDeg * (slow + (1.0 - slow) * sliding);
    angle_ = approach(angle_, angle * st.ratio, rate * dt);
    return angle_;
}

double SteeringAssist::apply(double input, double dt, const Vehicle& vehicle) {
    const SteeringSpec& st = vehicle.spec().steering;
    const double x = clamp(input, -1.0, 1.0);
    if (!spec_.enabled) {
        angle_ = x * st.maxRoadAngle * st.ratio;
        demand_ = 0.0;
        return angle_;
    }
    const Road road = read(vehicle, dt);
    // La zone morte, puis deux pentes : le virage ordinaire, et de là à la limite.
    const double magnitude = clamp((std::fabs(x) - spec_.deadzone) / (1.0 - spec_.deadzone), 0.0, 1.0);
    const double limit = std::fmax(spec_.limitShare * road.limitMs2, road.ordinaryMs2);
    const double knee = clamp(spec_.stickOrdinary, 0.01, 0.99);
    const double wanted = magnitude <= knee ? road.ordinaryMs2 * magnitude / knee : road.ordinaryMs2 + (limit - road.ordinaryMs2) * (magnitude - knee) / (1.0 - knee);
    demand_ = approach(demand_, x < 0.0 ? -wanted : wanted, road.limitMs2 / spec_.stickRiseS * dt);
    held_ = 0.0;
    // L'aide au contre-braquage s'efface quand le pilote commande (AGA : 1 − |commande|).
    return steer(vehicle, road, spec_.counterSteerStick * (1.0 - magnitude), dt);
}

double SteeringAssist::applyKeys(double key, double dt, const Vehicle& vehicle) {
    if (!spec_.enabled) return apply(key, dt, vehicle);
    const Road road = read(vehicle, dt);
    const double ordinary = road.ordinaryMs2;
    const double limit = std::fmax(spec_.limitShare * road.limitMs2, ordinary);
    const double sense = key > 0.0 ? 1.0 : (key < 0.0 ? -1.0 : 0.0);
    const double back = std::fmax(std::fabs(demand_), ordinary) / spec_.keyReturnS * dt;
    if (sense == 0.0) {
        // Lâchée : tout droit, au même rythme d'où qu'on parte.
        held_ = 0.0;
        demand_ = approach(demand_, 0.0, back);
    } else if (demand_ * sense < 0.0) {
        // L'autre sens : revenir d'abord, plus vite que touche lâchée.
        held_ = 0.0;
        demand_ = approach(demand_, 0.0, spec_.keyOpposite * back);
    } else if (std::fabs(demand_) < 0.98 * ordinary) {
        demand_ = approach(demand_, sense * ordinary, ordinary / spec_.keyRiseS * dt);
    } else {
        // Le virage ordinaire est atteint : il se tient un moment, puis une touche encore tenue cherche la limite, de plus en plus
        // lentement à mesure que la voiture appuie (BeamNG : 1 − 0,7·a_y/g).
        held_ += dt;
        if (held_ > spec_.keyHoldS) demand_ = approach(demand_, sense * limit, spec_.keyPushMs3 * std::fmax(1.0 - 0.7 * std::fabs(demand_) / kGravity, 0.3) * dt);
        else demand_ = approach(demand_, sense * ordinary, ordinary / spec_.keyRiseS * dt);
    }
    demand_ = clamp(demand_, -limit, limit);
    return steer(vehicle, road, sense == 0.0 ? spec_.counterSteerKeys : 0.5 * spec_.counterSteerKeys, dt);
}

}  // namespace revforge
