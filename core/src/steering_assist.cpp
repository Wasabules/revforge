#include "revforge/steering_assist.hpp"

#include "portable_math.hpp"

#include <cmath>

// Les aides du clavier et de la manette : voir steering_assist.hpp. Rien ici n'agit sur la physique.

namespace revforge {

namespace {

constexpr double kDeg = portable::kPi / 180.0;
double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

}  // namespace

double SteeringAssist::apply(double input, double dt, const Vehicle& vehicle) {
    const ChassisSpec& c = vehicle.spec();
    const double lock = c.steering.maxRoadAngle * c.steering.ratio;
    const double x = clamp(input, -1.0, 1.0);
    if (!spec_.enabled) {
        angle_ = x * lock;
        return angle_;
    }
    // 1. La zone morte, puis le gamma : une petite poussée braque peu, le bout de course braque à fond.
    const double magnitude = std::fabs(x);
    double shaped = 0.0;
    if (magnitude > spec_.deadzone) shaped = portable::pow((magnitude - spec_.deadzone) / (1.0 - spec_.deadzone), spec_.gamma);
    double target = (x < 0.0 ? -shaped : shaped) * lock;

    const RigidState& s = vehicle.state();
    const Vec3 local = unrotate(s.orientation, s.velocity);
    const double v = std::fabs(local.x);
    // 3. Le braquage borné par ce que tiennent les pneus avant à cette vitesse : le virage que permet leur adhérence, μ·g, plus leur
    // dérive au sommet. Relâché quand la commande va contre le lacet (contre-braquage).
    if (spec_.limitToPeak && v > 5.0) {
        const TmeasySpec& tyre = c.front.tyre;
        const double mu = tyre.y[0].peak * tyre.grip;
        const double peakSlip = portable::atan(tyre.y[0].peakSlip * tyre.grip);
        const double road = c.wheelbaseM * mu * 9.81 / (v * v) + peakSlip;
        const double yaw = unrotate(s.orientation, s.angularVelocity).z;
        const bool counter = target * yaw < 0.0 && std::fabs(yaw) > 0.05;
        if (!counter) {
            const double cap = road * c.steering.ratio;
            target = clamp(target, -cap, cap);
        }
    }
    // 2. La vitesse de braquage, plus lente à haute vitesse.
    const double rate = spec_.wheelRateDegPerS * kDeg / (1.0 + v / spec_.rateHalfSpeedMs);
    const double step = rate * dt;
    const double delta = target - angle_;
    angle_ += clamp(delta, -step, step);
    return angle_;
}

}  // namespace revforge
