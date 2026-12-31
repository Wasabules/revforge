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
/** La charge des quatre roues, qu'un virage relevé, un creux ou un appui fait monter : lissée sur ce temps (s), le battement des ressorts ôté. */
constexpr double kLoadFollowS = 0.3;
constexpr double kLoadMin = 0.6;
constexpr double kLoadMax = 4.0;

double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }
double approach(double from, double to, double step) {
    const double delta = to - from;
    return std::fabs(delta) <= step ? to : from + (delta > 0.0 ? step : -step);
}

/** La force latérale d'un essieu (N) à cette dérive : ses deux pneus, à `share` de leur charge au repos ±`transferN`, au sol `grip`. */
double axleForce(const AxleSpec& axle, double slip, double transferN, double grip, double share) {
    double sum = 0.0;
    for (double side : {-1.0, 1.0}) {
        const double load = axle.staticLoadN * share + side * transferN;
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
double axleSlip(const AxleSpec& axle, double ms2, double transferN, double grip, double peakSlip, double share) {
    const double wanted = 2.0 * axle.staticLoadN * ms2 / kGravity;
    double low = 0.0, high = peakSlip;
    for (int i = 0; i < 24; ++i) {
        const double mid = 0.5 * (low + high);
        (axleForce(axle, mid, transferN, grip, share) < wanted ? low : high) = mid;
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
    // La charge que portent les roues, face au poids : un virage relevé, une compression ou un appui la font monter, et la limite avec.
    double carried = 0.0;
    for (const WheelState& w : vehicle.output().wheels) carried += w.contact ? w.loadN : 0.0;
    const double weight = 2.0 * (c.front.staticLoadN + c.rear.staticLoadN);
    if (carried > 0.0) load_ += (clamp(carried / weight, kLoadMin, kLoadMax) - load_) * clamp(dt / kLoadFollowS, 0.0, 1.0);
    r.load = load_;
    r.lateralMs2 = vehicle.lean().lateralMs2;
    // La dérive au sommet de chaque essieu : celle de son pneu extérieur, qui porte l'essentiel, au report de charge de la limite. Ce que
    // l'essieu avant y tient fait l'accélération à la limite.
    const double mu = c.front.tyre.y[0].peak * c.front.tyre.grip * grip_;
    double transfer[2];
    loadTransfer(c, 0.9 * mu * kGravity * load_, &transfer[0], &transfer[1]);
    double peaks[2];
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& axle = k == 0 ? c.front : c.rear;
        const double own = axle.staticLoadN * load_;
        peaks[k] = tmeasyPoints(axle.tyre, true, own + std::fmin(transfer[k], own), axle.tyre.grip * grip_).peakSlip;
    }
    r.frontPeak = portable::atan(peaks[0]);
    r.rearPeak = portable::atan(peaks[1]);
    r.limitMs2 = axleForce(c.front, peaks[0], transfer[0], grip_, load_) / (2.0 * c.front.staticLoadN) * kGravity;
    return r;
}

double SteeringAssist::roadAngle(const Vehicle& vehicle, const Road& road, double demandMs2) const {
    const ChassisSpec& c = vehicle.spec();
    const double v2 = std::fmax(road.speed * road.speed, 1.0);
    const double path = portable::atan(c.wheelbaseM * std::fabs(demandMs2) / v2);
    double angle = demandMs2 < 0.0 ? -path : path;
    // Ce que les pneus ont à donner : le virage, moins ce que la route relevée en fait.
    const double byTyres = demandMs2 - road.lateralMs2;
    const double a = std::fabs(byTyres);
    if (a < 1e-6) return clamp(angle, -c.steering.maxRoadAngle, c.steering.maxRoadAngle);
    // La dérive que demande cette accélération à chaque essieu, et ce que les élasticités du train reprennent.
    double transfer[2];
    loadTransfer(c, a, &transfer[0], &transfer[1]);
    const double roll = rollGradientDegPerG(c) * kDeg * a / kGravity;
    double slip[2];
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& axle = k == 0 ? c.front : c.rear;
        slip[k] = axleSlip(axle, a, transfer[k], grip_, portable::tan(k == 0 ? road.frontPeak : road.rearPeak), road.load);
        const double fy = axle.staticLoadN * a / kGravity;
        const double trail = tmeasyTrailM(axle.tyre, axle.staticLoadN * road.load, portable::tan(slip[k]), axle.tyre.grip * grip_) + axle.casterTrailM;
        // Le sous-virage des bras et de la direction : à l'avant il demande plus de braquage ; à l'arrière, il en épargne.
        const double steer = axle.lateralSteer * fy + axle.rollSteer * roll + (k == 0 ? 1.0 : -1.0) * axle.alignSteer * trail * fy;
        // Le carrossage du roulis : une dérive de plus pour la même force.
        const double camber = axle.rollCamber * roll * axle.tyre.camberPerLoad / axle.tyre.y[0].slope;
        slip[k] += k == 0 ? steer + camber : camber - steer;
    }
    const double more = clamp(slip[0] - slip[1], 0.0, road.frontPeak);
    angle += byTyres < 0.0 ? -more : more;
    return clamp(angle, -c.steering.maxRoadAngle, c.steering.maxRoadAngle);
}

double SteeringAssist::sideLimit(const Road& road, double side) const {
    // Une route qui penche plus que les pneus ne tiennent laisse encore de quoi braquer.
    const double tyres = spec_.limitShare * road.limitMs2;
    return std::fmax(tyres + (side < 0.0 ? -road.lateralMs2 : road.lateralMs2), 0.2 * tyres);
}

double SteeringAssist::steer(const Vehicle& vehicle, const Road& road, double counterSteer, double wheelRateDegPerS, double dt) {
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
    const double rate = wheelRateDegPerS * kDeg * (slow + (1.0 - slow) * sliding);
    angle_ = approach(angle_, angle * st.ratio, rate * dt);
    return angle_;
}

double SteeringAssist::leanStick(double input, double dt, const Vehicle& vehicle) {
    const double x = clamp(input, -1.0, 1.0);
    const double limit = vehicle.leanLimit();
    if (!spec_.enabled) {
        angle_ = x * limit;
    } else {
        const double magnitude = clamp((std::fabs(x) - spec_.deadzone) / (1.0 - spec_.deadzone), 0.0, 1.0);
        const double wanted = limit * (magnitude <= 0.0 ? 0.0 : portable::pow(magnitude, spec_.leanGamma));
        angle_ = clamp(approach(angle_, x < 0.0 ? -wanted : wanted, limit / spec_.leanStickS * dt), -limit, limit);
    }
    demand_ = kGravity * portable::tan(angle_);
    return angle_;
}

double SteeringAssist::leanKeys(double key, double dt, const Vehicle& vehicle) {
    const double sense = key > 0.0 ? 1.0 : (key < 0.0 ? -1.0 : 0.0);
    const double limit = vehicle.leanLimit();
    const bool opposite = angle_ * sense < 0.0;
    if (sense == 0.0 || opposite) {
        angle_ = approach(angle_, 0.0, (opposite ? spec_.keyOpposite : 1.0) * std::fmax(std::fabs(angle_), 0.35 * limit) / spec_.leanReturnS * dt);
    } else {
        const double ease = clamp(spec_.keyEase, 0.0, 0.99);
        const double longest = ease > 0.0 ? -portable::log(1.0 - ease) / ease : 1.0;
        angle_ = approach(angle_, sense * limit, limit * longest / spec_.leanKeyS * std::fmax(1.0 - ease * std::fabs(angle_) / limit, 1.0 - ease) * dt);
    }
    angle_ = clamp(angle_, -limit, limit);
    demand_ = kGravity * portable::tan(angle_);
    return angle_;
}

double SteeringAssist::apply(double input, double dt, const Vehicle& vehicle) {
    if (vehicle.twoWheels()) return leanStick(input, dt, vehicle);
    const SteeringSpec& st = vehicle.spec().steering;
    const double x = clamp(input, -1.0, 1.0);
    if (!spec_.enabled) {
        angle_ = x * st.maxRoadAngle * st.ratio;
        demand_ = 0.0;
        return angle_;
    }
    const Road road = read(vehicle, dt);
    // La zone morte, puis une part de la limite : le bout de course la demande tout entière.
    const double magnitude = clamp((std::fabs(x) - spec_.deadzone) / (1.0 - spec_.deadzone), 0.0, 1.0);
    const double shaped = spec_.gamma == 1.0 || magnitude <= 0.0 ? magnitude : portable::pow(magnitude, spec_.gamma);
    const double limit = sideLimit(road, x);
    const double wanted = shaped * limit;
    demand_ = approach(demand_, x < 0.0 ? -wanted : wanted, std::fmax(limit / spec_.limitShare, road.limitMs2) / spec_.stickRiseS * dt);
    // L'aide au contre-braquage s'efface quand le pilote commande (AGA : 1 − |commande|).
    return steer(vehicle, road, spec_.counterSteerStick * (1.0 - magnitude), spec_.wheelRateDegPerS, dt);
}

double SteeringAssist::applyKeys(double key, double dt, const Vehicle& vehicle) {
    if (!spec_.enabled) return apply(key, dt, vehicle);
    if (vehicle.twoWheels()) return leanKeys(key, dt, vehicle);
    const Road road = read(vehicle, dt);
    const double sense = key > 0.0 ? 1.0 : (key < 0.0 ? -1.0 : 0.0);
    const double limit = sideLimit(road, sense != 0.0 ? sense : demand_);
    // Un virage relevé se prend plus serré qu'une route plate : la touche y mène dans le même temps.
    const double steep = std::fmax(limit * road.load / (spec_.limitShare * road.limitMs2), 1.0);
    const double held = std::fabs(demand_);
    const double back = std::fmax(held, spec_.keyReturnMs2) / spec_.keyReturnS * dt;
    const bool opposite = demand_ * sense < 0.0;
    if (sense == 0.0 || opposite) {
        // Lâchée, tout droit ; l'autre sens, revenir d'abord, plus vite.
        demand_ = approach(demand_, 0.0, opposite ? spec_.keyOpposite * back : back);
    } else {
        // Tenue : toujours plus, de moins en moins vite, sans palier ni marche. Sur un sol glissant, la limite prend au moins `keyLimitS`.
        const double ease = clamp(spec_.keyEase, 0.0, 0.99);
        const double longest = ease > 0.0 ? -portable::log(1.0 - ease) / ease : 1.0;
        const double slow = spec_.keyRateStill + (1.0 - spec_.keyRateStill) * clamp(road.speed / spec_.keyRateFullMs, 0.0, 1.0);
        const double start = std::fmin(spec_.keyRateMs3 * slow * steep, limit * longest / spec_.keyLimitS);
        demand_ = approach(demand_, sense * limit, start * std::fmax(1.0 - ease * held / std::fmax(limit, 1e-6), 1.0 - ease) * dt);
    }
    demand_ = clamp(demand_, -sideLimit(road, -1.0), sideLimit(road, 1.0));
    // Le volant d'une touche tourne moins vite, sauf pour contre-braquer ou revenir.
    const bool turning = sense != 0.0 && !opposite;
    return steer(vehicle, road, sense == 0.0 ? spec_.counterSteerKeys : 0.5 * spec_.counterSteerKeys, turning ? spec_.keyWheelRateDegPerS : spec_.wheelRateDegPerS, dt);
}

}  // namespace revforge
