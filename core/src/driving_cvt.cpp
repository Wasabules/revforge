// La boîte à variation continue dans `DrivingModel` : le rapport que choisit son calculateur, le variateur qui y va à la vitesse de sa pompe, et
// les arbres. Voir cvt.hpp, et « La CVT » dans docs/modele.md. Rien d'ici ne s'exécute sur une autre boîte.

#include "revforge/driving_model.hpp"

#include <algorithm>
#include <cmath>

#include "driving_steps.hpp"
#include "revforge/tyre.hpp"

namespace revforge {

using namespace driving;

namespace {

// ── Le calculateur ──
// Le mode normal garde un peu plus de régime que le plus sobre, pour répondre au pied (supposé) ; l'éco, non.
constexpr double kNormalReserve = 1.2;
// La course de la pédale où le moteur passe de retenir à pousser (supposé).
constexpr double kPedalTake = 0.04;
// Une descente, pied levé : le moteur retient à cette part du régime maximal (supposé).
constexpr double kDescentShare = 0.36;
// Le rapport visé se rejoint en ce temps, si la pompe suit.
constexpr double kRatioTauS = 0.1;
// Changer de rapport accélère ou freine le moteur, et c'est la voiture qui paie : le calculateur n'y met jamais plus que cette part du couple de
// pleine charge. Pied levé, moins encore : le moteur qui ralentit pousserait la voiture (parts supposées).
constexpr double kKickInertiaShare = 0.5;
constexpr double kLiftInertiaShare = 0.2;
// Le pontage : dès que le convertisseur ne glisse presque plus, au-dessus de l'allure du pas, et tant que le moteur ne descend pas trop bas.
constexpr double kLockSlip = 0.85;
constexpr double kLockKmh = 12.0;
constexpr double kUnlockIdleShare = 1.12;
constexpr double kBridgeS = 0.08;
constexpr double kBridgeRpm = 30.0;

// ── La courroie ──
// Une fois qu'elle glisse, l'acier sur acier dans l'huile passe un peu moins qu'à l'arrêt (supposé).
constexpr double kSlidingShare = 0.9;
// Ce qu'elle dissipe en glissant avant d'être perdue (J, ordre de grandeur supposé), sur la boîte de référence.
constexpr double kScuffJ = 60e3;
// La traînée s'oppose à un arbre qui tourne : elle s'établit sur quelques dizaines de tours.
constexpr double kDragOmega = 20.0;
// Une denture traverse son jeu quand le couple change de sens, comme sur les autres boîtes synchronisées.
constexpr double kLash = 0.006;

}  // namespace

bool DrivingModel::cvtStepped() const {
    if (manual_) return true;
    const ShiftMode mode = activeMode();
    return mode == ShiftMode::Sport || mode == ShiftMode::Track || mode == ShiftMode::Paddles;
}

double DrivingModel::cvtStepOverall(int step) const { return gearing_.overall[static_cast<std::size_t>(clamp(step, 1, gearing_.gears) - 1)]; }

int DrivingModel::cvtNearestStep() const {
    const double now = cvtRatio_ * gearing_.box.finalDrive;
    int step = 1;
    // Le milieu de deux rapports simulés, en progression géométrique.
    while (step < gearing_.gears && now * now < cvtStepOverall(step) * cvtStepOverall(step + 1)) ++step;
    return step;
}

void DrivingModel::setCvtStep(int step) {
    downshifting_ = step < cvtStep_;
    cvtStep_ = step;
    sinceShift_ = 0.0;
}

double DrivingModel::cvtRoadOmega() const {
    // Des roues qui patinent ne sont pas la voiture : le calculateur garde le rapport de sa vitesse, et le moteur monte avec elles.
    return std::max(std::min(wheelOmega_, speedMs_ / radius_ * (1.0 + tyrePeakSlip()) + 0.5), 0.0) * gearing_.box.finalDrive;
}

double DrivingModel::cvtTargetRatio() const {
    const CvtSpec& v = gearing_.box.cvt;
    if (gear_ < 0) return v.low;
    if (cvtStep_ > 0) return cvtStepOverall(cvtStep_) / gearing_.box.finalDrive;
    const double secondary = cvtRoadOmega();
    // Au point mort, en roulant, le variateur suit la voiture : la marche avant se réengage au régime du plancher.
    if (!meshed_ || gear_ == 0) return secondary > 1e-3 ? clamp(toOmega(cvtLine_.floorRpm) / secondary, v.high, v.low) : v.low;
    const double available = cvtAvailableW();
    const double reserve = activeMode() == ShiftMode::Eco ? 1.0 : kNormalReserve;
    double rpm = cvtLine_.rpmFor(throttle_ * available * reserve);
    if (grade_ < -0.02 && throttle_ < 0.02) rpm = std::max(rpm, kDescentShare * redline_);
    return secondary > 1e-3 ? clamp(toOmega(rpm) / secondary, v.high, v.low) : v.low;
}

double DrivingModel::cvtAvailableW() const {
    // Au rapport le plus court ; presque à l'arrêt, le convertisseur laisse le moteur monter jusqu'à son régime de calage.
    return cvtLine_.availableAt(std::max(toRpm(cvtRoadOmega() * gearing_.box.cvt.low), converterStallRpm_));
}

double DrivingModel::cvtBoost(double rpmNow) const {
    // L'accélérateur électronique d'une CVT : la pédale demande une part de ce que la voiture peut donner à cette vitesse, au meilleur rapport. Le moteur
    // tourne plus bas que là : il ouvre d'autant plus son papillon. Un câble (carburateur) et des rapports simulés laissent la pédale au papillon.
    if (cvtStep_ > 0 || carbEngine_ || !meshed_ || gear_ <= 0) return 0.0;
    const double here = std::max(shiftMap_.torqueAt(rpmNow) * omega_, 1.0);
    return std::max(cvtAvailableW() / here, 1.0);
}

double DrivingModel::cvtThrottle(double throttle, double rpmNow) const {
    const double boost = cvtBoost(rpmNow);
    if (boost <= 0.0 && cvtBlipNm_ <= 0.0) return throttle;
    // Le papillon qui donne ce couple au frein : l'inverse du remplissage d'`updateEngine`, frottements compris.
    const double softness = pedalSoftness(rpmNow, redline_);
    const double friction = frictionTorqueNm(powertrain_, rpmNow);
    const double full = std::max(shiftMap_.torqueAt(rpmNow), 1.0);
    const auto opening = [&](double brakeNm) {
        const double share = clamp((brakeNm + friction) / (full + friction), 0.0, 1.0);
        return std::min(share * softness / (1.0 + softness - share), 1.0);
    };
    if (boost > 0.0) {
        // Sur les premiers centièmes de course, le frein moteur s'efface sans marche.
        const double brakeNm = std::min(throttle * boost, 1.0) * full;
        return opening(brakeNm - friction * std::max(1.0 - throttle / kPedalTake, 0.0));
    }
    // Un rapport simulé de moins, pied levé : sans ce coup de gaz, ce serait aux roues de lancer le moteur.
    return std::max(throttle, opening(cvtBlipNm_));
}

void DrivingModel::stepVariator() {
    const CvtSpec& v = gearing_.box.cvt;
    // Les rapports simulés : le plus proche de là où l'on est quand on y passe, aucun quand on en sort.
    if (gear_ <= 0 || !meshed_ || !cvtStepped()) cvtStep_ = 0;
    else if (cvtStep_ == 0) cvtStep_ = cvtNearestStep();

    const double wanted = cvtTargetRatio();
    const bool shorter = wanted > cvtRatio_;
    // La courroie tourne avec les roues, la pompe avec le moteur.
    const double primary = std::fabs(wheelOmega_) * gearing_.box.finalDrive * cvtRatio_;
    double rate = cvtShiftRate(v, cvtRatio_, shorter, omega_, primary);
    const double full = shiftMap_.torqueAt(toRpm(omega_));
    cvtBlipNm_ = 0.0;
    if (locked_) {
        double spare = (shorter || throttle_ > 0.05 ? kKickInertiaShare : kLiftInertiaShare) * full;
        if (cvtStep_ > 0 && shorter) {
            // Un rapport simulé de moins : le calculateur donne un coup de gaz, et le rapport ne va qu'à l'allure de ce que le moteur donne vraiment.
            if (!carbEngine_ && wanted > 1.02 * cvtRatio_) cvtBlipNm_ = kKickInertiaShare * full;
            spare = std::min(spare, kLiftInertiaShare * full + std::max(torque_ + frictionTorqueNm(powertrain_, toRpm(omega_)), 0.0));
        }
        rate = std::min(rate, spare / (inertia_ * std::max(primary, 50.0)));
    }
    const double most = rate * cvtRatio_ * kStep;
    cvtRatio_ = clamp(cvtRatio_ + clamp((wanted - cvtRatio_) * kStep / kRatioTauS, -most, most), v.high, v.low);
}

void DrivingModel::settleVariator() {
    // Une voiture posée en roulant : son variateur est déjà là où il serait.
    cvtStep_ = 0;
    const CvtSpec& v = gearing_.box.cvt;
    const double secondary = cvtRoadOmega();
    cvtRatio_ = secondary > 1e-3 ? clamp(toOmega(cvtLine_.floorRpm) / secondary, v.high, v.low) : v.low;
    beltSliding_ = false;
    beltSlipMs_ = 0.0;
}

void DrivingModel::updateCvtBridge() {
    const double inputNow = toRpm(inputOmega_);
    const bool rolling = meshed_ && gear_ != 0 && step_ == ShiftStep::None && speedKmh() > (locked_ ? 0.6 : 1.0) * kLockKmh;
    const bool holds = locked_ ? inputNow > idle_ * kUnlockIdleShare : (omega_ > 1.0 && inputOmega_ > kLockSlip * omega_ && inputNow > idle_ * kUnlockIdleShare * 1.05);
    clutch_ = approach(clutch_, rolling && holds ? 1.0 : 0.0, (rolling && holds ? 4.0 : 12.0) * kStep);
    if (clutch_ <= 0.5) locked_ = false;
}

double DrivingModel::cvtDrag() const {
    const double loss = cvtLossNm(gearing_.box.cvt, cvtRatio_, gearTorque_, std::fabs(inputOmega_));
    return loss * clamp(inputOmega_ / kDragOmega, -1.0, 1.0);
}

void DrivingModel::trackBelt(double passed, double needed, double capacity) {
    gearTorque_ = passed;
    const bool nowDriving = passed > 0.0;
    if (nowDriving != drivingFlank_ && std::fabs(passed) > 0.03 * gearing_.box.limitNm) {
        drivingFlank_ = nowDriving;
        impacts_ += gearing_.box.inputInertia * std::fabs(torque_) / inertia_ * kLash;
    }
    overload_ = std::fabs(needed) / std::max(capacity, 1.0);
    if (!beltSliding_) return;
    // Ce que la courroie dissipe la raie, et finit par la rompre.
    const double radius = cvtRadii(gearing_.box.cvt, cvtRatio_).primary;
    wear_ += std::fabs(passed) * beltSlipMs_ / std::max(radius, 0.01) * kStep / (kScuffJ * gearing_.box.cvt.scale);
    if (wear_ >= 1.0 && !broken_) {
        broken_ = true;
        meshed_ = false;
        gear_ = 0;
        pendingGear_ = 0;
        step_ = ShiftStep::None;
        locked_ = false;
        beltSliding_ = false;
        beltSlipMs_ = 0.0;
    }
}

/**
 * Les arbres d'une CVT. `solve(E, K, held)` rend la vitesse des roues à la fin du pas, dans le sens de la marche, pour un couple E − K·ω à leur tête
 * (`held` : elles ne passent pas de l'autre côté de zéro) ; `commit` la garde. Le moteur (ou la turbine) et le primaire se retrouvent à la vitesse que
 * donne le rapport de ce pas : ce qu'il faut pour les y amener, quand le rapport change, sort donc du même calcul.
 */
template <class Solve, class Commit>
void DrivingModel::cvtShafts(const Solve& solve, const Commit& commit) {
    stepVariator();
    const GearboxSpec& box = gearing_.box;
    const double J = box.inputInertia;
    double pump = 0.0, turbine = 0.0;
    converterTorque(pump, turbine);
    clutchSlipKw_ = 0.0;
    // La poulie secondaire tourne avec les roues, à travers le pont.
    const double Kw = box.cvt.secondaryInertia * box.finalDrive * box.finalDrive / kStep;
    const double Ew = Kw * wheelOmega_;
    if (!meshed_ || gear_ == 0) {
        omega_ = std::max(omega_ + (torque_ - pump) / inertia_ * kStep, 0.0);
        inputOmega_ = std::max(inputOmega_ + (turbine - inputDrag()) / J * kStep, 0.0);
        solve(Ew, Kw, false);
        commit();
        locked_ = false;
        gearTorque_ = 0.0;
        overload_ = 0.0;
        beltSliding_ = false;
        beltSlipMs_ = 0.0;
        return;
    }
    const double g = ratio(gear_);
    const double drag = cvtDrag();
    const double capacity = cvtCapacityNm(box.cvt, box.limitNm, cvtRatio_);
    const double radius = cvtRadii(box.cvt, cvtRatio_).primary;

    // Un arbre d'inertie `inertia` et de vitesse `speed`, qui reçoit `in` : ce que la courroie passe, et où il finit.
    double head = 0.0;
    double passed = 0.0;
    const auto drive = [&](double in, double inertia, double speed, bool held) {
        double needed = 0.0;
        if (!beltSliding_) {
            const double next = solve(g * efficiency_ * (in + inertia * speed / kStep) + Ew, g * g * efficiency_ * inertia / kStep + Kw, held);
            head = next * g;
            passed = in - inertia * (head - speed) / kStep;
            needed = passed;
            if (std::fabs(passed) <= capacity) {
                beltSlipMs_ = 0.0;
                return needed;
            }
            beltSliding_ = true;
            beltSign_ = passed > 0.0 ? 1.0 : -1.0;
        }
        passed = beltSign_ * capacity * kSlidingShare;
        const double next = solve(g * efficiency_ * passed + Ew, Kw, held);
        head = speed + (in - passed) / inertia * kStep;
        if (held) head = std::max(head, 0.0);
        const double slip = head - next * g;
        if (slip * beltSign_ <= 0.0) {
            // La poulie et la courroie se retrouvent : elle ne glisse plus.
            head = next * g;
            beltSliding_ = false;
        }
        beltSlipMs_ = beltSliding_ ? std::fabs(slip) * radius : 0.0;
        return needed != 0.0 ? needed : in;
    };

    if (locked_) {
        const bool wasSliding = beltSliding_;
        const double needed = drive(torque_ - drag, inertia_ + J, omega_, true);
        const double transmitted = torque_ - inertia_ * (head - omega_) / kStep;
        if (std::fabs(transmitted) <= clutchCapacity_ * clutch_) {
            commit();
            omega_ = std::max(head, 0.0);
            inputOmega_ = omega_;
            trackBelt(passed, needed, capacity);
            return;
        }
        locked_ = false;
        beltSliding_ = wasSliding;
    }
    // Le pontage qui se ferme glisse, et ramène le moteur au régime de la turbine dans sa capacité.
    const double bite = clutchCapacity_ * clutch_;
    const double bridge = clamp(torque_ - pump + inertia_ * (omega_ - inputOmega_) / kBridgeS, -bite, bite);
    omega_ = std::max(omega_ + (torque_ - pump - bridge) / inertia_ * kStep, 0.0);
    const double needed = drive(turbine + bridge - drag, J, inputOmega_, false);
    commit();
    inputOmega_ = head;
    trackBelt(passed, needed, capacity);
    if (meshed_ && clutch_ > 0.9 && std::fabs(omega_ - inputOmega_) <= toOmega(kBridgeRpm)) {
        omega_ = std::max(inputOmega_, 0.0);
        locked_ = true;
    }
}

void DrivingModel::cvtStep(const TyreContact& tyre, double wheelInertia) {
    const double own = wheelInertia / kStep + tyre.perWheelMs * radius_ * radius_;
    const double before = wheelOmega_;
    double next = before;
    cvtShafts(
        [&](double E, double K, bool held) {
            static_cast<void>(held);
            // Dans le modèle interne, la voiture ne recule jamais.
            next = std::max((own * before + E - tyre.forceN * radius_) / (own + K), 0.0);
            return next;
        },
        [&] { wheelOmega_ = next; });
}

void DrivingModel::cvtWheels() {
    const double dir = static_cast<double>(travelSign());
    cvtShafts(
        [&](double E, double K, bool held) {
            double next = dir * driveline_.solve(dir * E, K);
            if (held && next < 0.0) next = dir * driveline_.solveHeld(0.0);
            return next;
        },
        [&] {
            driveline_.commit();
            wheelOmega_ = dir * driveline_.rootOmega();
        });
}

}  // namespace revforge
