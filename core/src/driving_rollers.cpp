// Le variateur à galets dans `DrivingModel` : les flasques que poussent les galets, la courroie, et l'embrayage centrifuge. Voir roller_variator.hpp, et
// « Le variateur à galets » dans docs/modele.md. Rien d'ici ne s'exécute sur une autre boîte.
//
// L'embrayage est après la courroie, mais tout se ramène à l'arbre du moteur, comme sur les autres boîtes : `inputOmega_` est la vitesse de la cloche vue à
// travers la courroie. L'écart entre `omega_` et elle est ce que glisse l'embrayage, et `locked_` dit qu'il ne glisse plus.

#include "revforge/driving_model.hpp"

#include <algorithm>
#include <cmath>

#include "driving_steps.hpp"
#include "revforge/roller_variator.hpp"

namespace revforge {

using namespace driving;

namespace {

// Les flasques ne bougent que si la courroie tourne : un excès de poussée de moitié leur fait faire toute leur course en une demi-seconde à 6000 tr/min
// (supposé).
constexpr double kTravelPerRad = 2.0 / (0.5 * 628.3);
// Le couple que lit l'équilibre des poulies : celui des quelques derniers tours.
constexpr double kBeltTorqueS = 0.02;
// La traînée s'oppose à un arbre qui tourne : elle s'établit sur quelques dizaines de tours.
constexpr double kDragOmega = 20.0;
// Une fois qu'elle glisse, une courroie passe un peu moins (supposé), et ce qu'elle dissipe avant d'être perdue (J, ordre de grandeur supposé).
constexpr double kSlidingShare = 0.9;
constexpr double kScuffJ = 40e3;

}  // namespace

void DrivingModel::settleRollers() {
    // Posée en roulant ou à l'arrêt : les flasques sont là où les galets les tiendraient, au régime de l'embrayage ou à celui de la route.
    const RollerSpec& v = gearing_.box.roller;
    beltTorque_ = 0.0;
    beltSliding_ = false;
    beltSlipMs_ = 0.0;
    double low = 0.0, high = v.travelM;
    for (int i = 0; i < 30; ++i) {
        const double travel = 0.5 * (low + high);
        const double at = rollerRatioAt(v, travel);
        const double omega = speedMs_ / radius_ * gearing_.box.finalDrive * at;
        (rollerThrustN(v, travel, omega) > rollerBelt(v, at, 0.0).thrustN ? low : high) = travel;
    }
    rollerTravelM_ = 0.5 * (low + high) < 1e-5 ? 0.0 : 0.5 * (low + high);
    cvtRatio_ = rollerRatioAt(v, rollerTravelM_);
    secondaryOmega_ = omega_ / cvtRatio_;
    belt_ = rollerBelt(v, cvtRatio_, 0.0);
}

double DrivingModel::rollerDragNm() const {
    return rollerLossNm(gearing_.box.roller, cvtRatio_, belt_) * clamp(omega_ / kDragOmega, 0.0, 1.0);
}

void DrivingModel::stepRollers() {
    const RollerSpec& v = gearing_.box.roller;
    beltTorque_ += (gearTorque_ - beltTorque_) * kStep / kBeltTorqueS;
    belt_ = rollerBelt(v, cvtRatio_, beltTorque_);
    // Rien ne commande le rapport : les galets poussent, la courroie résiste, et la différence déplace les flasques.
    const double excess = rollerThrustN(v, rollerTravelM_, omega_) / std::max(belt_.thrustN, 1.0) - 1.0;
    rollerTravelM_ = clamp(rollerTravelM_ + clamp(excess, -1.0, 1.0) * kTravelPerRad * omega_ * v.travelM * kStep, 0.0, v.travelM);
    cvtRatio_ = rollerRatioAt(v, rollerTravelM_);
}

/** `solve` et `commit` : voir `cvtShafts`. */
template <class Solve, class Commit>
void DrivingModel::rollerShafts(const Solve& solve, const Commit& commit) {
    stepRollers();
    const GearboxSpec& box = gearing_.box;
    const RollerSpec& v = box.roller;
    // La courroie rampe : la vitesse en perd une part, pas le couple.
    const double q = (1.0 - rollerCreep(belt_)) / cvtRatio_;
    const double speedRatio = box.finalDrive / q;
    const double torqueRatio = box.finalDrive * cvtRatio_ * efficiency_;
    const double engineSide = inertia_ + box.inputInertia;
    // La poulie menée et ses masselottes suivent la courroie ; la cloche suit les roues.
    const double A = (engineSide + v.secondaryInertia * q * q) / kStep;
    const double B = (engineSide * omega_ + v.secondaryInertia * q * secondaryOmega_) / kStep;
    const double Kw = v.drumInertia * box.finalDrive * box.finalDrive / kStep;
    const double Ew = Kw * wheelOmega_ - box.dragNm * box.finalDrive * clamp(wheelOmega_ * box.finalDrive / kDragOmega, -1.0, 1.0);
    const double in = torque_ - rollerDragNm();

    const double clutchCap = broken_ ? 0.0 : rollerClutchNm(v, secondaryOmega_) / cvtRatio_;
    const double beltCap = rollerCapacityNm(v, box.limitNm, cvtRatio_);
    clutch_ = std::min(clutchCap / clutchCapacity_, 1.0);
    clutchSlipKw_ = 0.0;

    double passed = 0.0;
    const auto together = [&] {
        const double next = solve(torqueRatio * (in + B) + Ew, torqueRatio * speedRatio * A + Kw, true);
        const double head = next * speedRatio;
        passed = in - (A * head - B);
        return head;
    };
    const auto turn = [&](double head, double drum) {
        omega_ = std::max(head, 0.0);
        secondaryOmega_ = omega_ * q;
        inputOmega_ = drum;
    };

    bool held = false;
    double needed = 0.0;
    double sign = omega_ >= inputOmega_ ? 1.0 : -1.0;
    if (locked_ && clutchCap > 0.0 && !beltSliding_) {
        const double head = together();
        needed = passed;
        if (std::fabs(passed) <= std::min(clutchCap, beltCap)) {
            turn(head, std::max(head, 0.0));
            held = true;
        } else {
            sign = passed > 0.0 ? 1.0 : -1.0;
            beltSliding_ = beltCap < clutchCap;
        }
    }
    if (!held) {
        locked_ = false;
        // Ce qui glisse : l'embrayage, ou la courroie si elle tient moins que lui.
        const double cap = beltSliding_ ? std::min(clutchCap, kSlidingShare * beltCap) : std::min(clutchCap, beltCap);
        passed = sign * cap;
        const double next = solve(torqueRatio * passed + Ew, Kw, false);
        const double head = (B + in - passed) / A;
        const double drum = next * speedRatio;
        if (cap > 0.0 && (head - drum) * sign <= 0.0) {
            // Les masselottes et la cloche se retrouvent.
            const double joined = together();
            if (std::fabs(passed) <= cap * 1.05) {
                turn(joined, std::max(joined, 0.0));
                locked_ = true;
                beltSliding_ = false;
                held = true;
            } else {
                passed = sign * cap;
                solve(torqueRatio * passed + Ew, Kw, false);
            }
        }
        if (!held) turn(head, drum);
        if (cap <= 0.0) beltSliding_ = false;
    }
    commit();

    const double gap = std::fabs(omega_ - inputOmega_);
    beltSlipMs_ = rollerCreep(belt_) * std::fabs(omega_) * rollerRadii(v, cvtRatio_).primary;
    if (beltSliding_) {
        beltSlipMs_ = gap * rollerRadii(v, cvtRatio_).primary;
        wear_ += std::fabs(passed) * gap * kStep / (kScuffJ * v.size * v.size * v.size);
        if (wear_ >= 1.0) {
            // La courroie a cassé : le moteur tourne, la roue ne reçoit plus rien.
            broken_ = true;
            locked_ = false;
            beltSliding_ = false;
            beltSlipMs_ = 0.0;
        }
    } else if (!locked_) {
        clutchSlipKw_ = std::fabs(passed) * gap / 1000.0;
    }
    gearTorque_ = passed;
    overload_ = std::fabs(needed) / std::max(beltCap, 1e-3);
}

void DrivingModel::rollerStep(const TyreContact& tyre, double wheelInertia) {
    const double own = wheelInertia / kStep + tyre.perWheelMs * radius_ * radius_;
    const double before = wheelOmega_;
    double next = before;
    rollerShafts(
        [&](double E, double K, bool) {
            next = std::max((own * before + E - tyre.forceN * radius_) / (own + K), 0.0);
            return next;
        },
        [&] { wheelOmega_ = next; });
}

void DrivingModel::rollerWheels() {
    rollerShafts(
        [&](double E, double K, bool held) {
            double next = driveline_.solve(E, K);
            if (held && next < 0.0) next = driveline_.solveHeld(0.0);
            return next;
        },
        [&] {
            driveline_.commit();
            wheelOmega_ = driveline_.rootOmega();
        });
}

}  // namespace revforge
