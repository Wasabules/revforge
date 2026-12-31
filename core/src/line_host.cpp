#include "revforge/line_host.hpp"

#include "revforge/tyre.hpp"

#include <algorithm>
#include <cmath>

namespace revforge {

namespace {

constexpr double kGravity = 9.81;

}  // namespace

LineHost::LineHost(const Powertrain& p) : powertrain_(p) {
    const BodySpec& body = bodySpec(p.car.body);
    massKg_ = static_cast<double>(p.car.massKg);
    frontShare_ = frontShareOf(p.car);
    // Le report de charge du modèle interne : m·a·h/L, pris à l'avant et donné à l'arrière.
    transferPerMs2_ = massKg_ * body.cgHeightM / body.wheelbaseM;
    radiusM_ = wheelRadiusM(p.car);
    tyreGrip_ = kTyreGrip * tyreGradeGrip(p.car.tyre);
}

std::array<WheelInput, kWheels> LineHost::contacts(const std::array<WheelOutput, kWheels>& wheels) {
    std::array<WheelInput, kWheels> in{};
    const double transfer = transferPerMs2_ * accelerationMs2_;
    const double front = 0.5 * (massKg_ * kGravity * frontShare_ - transfer);
    const double rear = 0.5 * (massKg_ * kGravity * (1.0 - frontShare_) + transfer);
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        WheelInput& w = in[k];
        w.loadN = std::max(i < kRearLeft ? front : rear, 0.0);
        w.contactMs = speedMs_;
        w.surfaceGrip = grip_[k];
        if (ownTyres_) {
            // Ses pneus à elle : la loi de tyre.hpp, sur la vitesse de roue rendue au pas précédent.
            const TyreContact tyre = tyreContact(tyreGrip_ * grip_[k] * w.loadN, wheels[k].omega * radiusM_, speedMs_);
            w.reactionNm = tyre.forceN * radiusM_;
            w.reactionNmPerRad = derivative_ ? tyre.perWheelMs * radiusM_ * radiusM_ : 0.0;
            w.reactionMaxNm = derivative_ ? tyreGrip_ * grip_[k] * w.loadN * radiusM_ : 0.0;
        }
    }
    return in;
}

void LineHost::setGrade(double percent) {
    const double grade = percent / 100.0;
    gravityMs2_ = -kGravity * grade / std::sqrt(1.0 + grade * grade);
}

HostBody LineHost::body() const {
    HostBody b;
    b.massKg = massKg_;
    b.speedMs = speedMs_;
    b.gravityMs2 = gravityMs2_;
    return b;
}

void LineHost::advance(double dt, const BodyOutput& body) {
    double force = body.forceN + massKg_ * gravityMs2_;
    // La résistance à l'avancement s'oppose au mouvement, dans un sens comme dans l'autre.
    const double resistance = roadLoadN(powertrain_, std::fabs(speedMs_));
    if (speedMs_ > 0.0) force -= resistance;
    else if (speedMs_ < 0.0) force += resistance;
    // Une caisse intégrée simplement : la copie que Revforge en tient pendant ses sous-pas la garde stable.
    accelerationMs2_ = force / massKg_;
    speedMs_ += accelerationMs2_ * dt;
    distanceM_ += speedMs_ * dt;
}

}  // namespace revforge
