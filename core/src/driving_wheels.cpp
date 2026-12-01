#include "revforge/driving_model.hpp"

#include "revforge/tyre.hpp"

#include "driving_steps.hpp"

#include <algorithm>
#include <cmath>

// Les roues d'un hôte : la caisse est à lui, Revforge prend tout ce qui tourne et touche la route. Le moteur, l'embrayage, la boîte
// et sa logique sont ceux du modèle interne ; seules changent les roues (quatre, leurs freins, leurs différentiels : driveline.cpp)
// et la caisse, qui n'est plus intégrée ici. Voir « Les roues d'un hôte » dans docs/modele.md.
//
// Le modèle interne ne recule jamais : sa logique lit la vitesse dans le sens du rapport engagé. Ici, `travelSign` vaut −1 en marche
// arrière, et tout ce que lit le modèle interne (`speedMs_`, `wheelOmega_`) est ramené à ce sens ; les roues et la caisse gardent
// leur signe. Rien n'y passe par la bibliothèque mathématique, hors `sqrt` : le pneu passe par `revforge::portable` (tyre.cpp).

namespace revforge {

using driving::approach;
using driving::clamp;
using driving::kBrakeRatePerS;
using driving::kGradePerSecond;
using driving::kPedalDownPerS;
using driving::kPedalUpPerS;
using driving::kStep;
using driving::toRpm;

void DrivingModel::attachWheels(WheelLink link) {
    link_ = link;
    if (wheels_) return;
    // Le sens de marche se lit avant de basculer : une électrique part en marche avant.
    electricReverse_ = false;
    const double dir = static_cast<double>(travelSign());
    driveline_.configure(drivelineSet_ ? driveline_.spec() : drivelineSpecOf(powertrain_));
    radius_ = driveline_.spec().radiusM;
    // Les roues partent à la vitesse que le modèle avait : les motrices à la leur, les autres à celle de la caisse.
    for (int i = 0; i < kWheels; ++i) {
        const double omega = drivenWheel(powertrain_.car.drive, i) ? wheelOmega_ : speedMs_ / radius_;
        driveline_.setOmega(i, dir * omega);
    }
    carMs_ = dir * speedMs_;
    contact_.fill(carMs_);
    bodyKnown_ = false;
    lastHostDt_ = 0.0;
    bodyMassKg_ = 0.0;
    bodyGravity_ = 0.0;
    bodyShift_ = 0.0;
    bodyOut_ = {};
    impulse_.fill(0.0);
    driveImpulse_.fill(0.0);
    brakeImpulse_.fill(0.0);
    lastForce_.fill(0.0);
    lastDrive_.fill(0.0);
    lastBrake_.fill(0.0);
    wheelOut_ = {};
    pending_ = 0.0;
    wheels_ = true;
}

void DrivingModel::detachWheels() {
    if (!wheels_) return;
    const double dir = static_cast<double>(travelSign());
    wheels_ = false;
    speedMs_ = std::max(dir * carMs_, 0.0);
    wheelOmega_ = std::max(dir * driveline_.rootOmega(), 0.0);
    radius_ = wheelRadiusM(powertrain_.car);
    electricReverse_ = false;
    pending_ = 0.0;
}

void DrivingModel::setDriveline(const DrivelineSpec& spec) {
    drivelineSet_ = true;
    driveline_.configure(spec);
    if (wheels_) radius_ = spec.radiusM;
}

void DrivingModel::reconfigureWheels() {
    // Une autre voiture : ses roues et ses différentiels, aux vitesses qu'elles avaient. Une retouche (`setDriveline`) reste.
    driveline_.configure(drivelineSet_ ? driveline_.spec() : drivelineSpecOf(powertrain_));
    radius_ = driveline_.spec().radiusM;
    syncWheelFrame();
}

int DrivingModel::travelSign() const {
    if (powertrain_.electric) return electricReverse_ ? -1 : 1;
    return gear_ < 0 ? -1 : 1;
}

void DrivingModel::syncWheelFrame() {
    // Ce que lit le modèle interne : la vitesse dans le sens du rapport, jamais négative, et les roues motrices dans ce sens.
    const double dir = static_cast<double>(travelSign());
    speedMs_ = std::max(dir * carMs_, 0.0);
    wheelOmega_ = dir * driveline_.rootOmega();
}

double DrivingModel::wheelsInputDrag() const {
    // Le primaire peut tourner à l'envers quand la voiture recule sur un rapport de marche avant : sa traînée s'oppose toujours.
    if (inputOmega_ >= 0.0) return inputDrag();
    const GearboxSpec& box = gearing_.box;
    return -box.dragNm + box.dragPerRad * inputOmega_;
}

void DrivingModel::stepWheels(double dt, const WheelControls& controls, const HostBody& body, const std::array<WheelInput, kWheels>& wheels) {
    if (!wheels_ || dt <= 0.0) return;
    clock_ += dt;
    // Ce que l'hôte a fait de sa caisse depuis son pas précédent : l'accélération que lit la logique de passage, dans le sens du
    // rapport.
    if (bodyKnown_ && lastHostDt_ > 0.0) acceleration_ = static_cast<double>(travelSign()) * (body.speedMs - lastBodyMs_) / lastHostDt_;
    bodyKnown_ = true;
    lastBodyMs_ = body.speedMs;
    lastHostDt_ = dt;
    // La copie de la caisse, recalée sur celle de l'hôte : elle part de sa vitesse, et ne gagnera que ce que lui donnent les pneus
    // et la gravité. Ce que l'hôte y ajoute pendant son pas (l'air, un choc), elle l'ignore jusqu'au pas suivant.
    bodyMassKg_ = body.massKg > 0.0 ? body.massKg : 0.0;
    bodyGravity_ = body.gravityMs2;
    bodyShift_ = 0.0;
    // La vitesse des roues que l'hôte a lue pour calculer ses réactions (`WheelLink::Torque`) : celle du début de son pas.
    for (int i = 0; i < kWheels; ++i) hostOmega_[static_cast<std::size_t>(i)] = driveline_.omega(i);

    // L'impulsion de chaque roue sur ce pas de l'hôte. Revforge est en retard de `pending_` sur lui : la part déjà rendue au pas
    // précédent, prolongée à la dernière force, se retire ; la part qui manque à la fin se prolonge de même. La somme des pas
    // retrouve exactement l'impulsion des sous-pas : rien ne se perd entre la roue et la caisse.
    const double lagBefore = pending_;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        impulse_[k] = -lastForce_[k] * lagBefore;
        driveImpulse_[k] = -lastDrive_[k] * lagBefore;
        brakeImpulse_[k] = -lastBrake_[k] * lagBefore;
    }
    pending_ += dt;
    const double r = driveline_.spec().radiusM;
    while (pending_ >= kStep) {
        pending_ -= kStep;
        wheelSubstep(controls, wheels);
        for (int i = 0; i < kWheels; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);
            lastForce_[k] = driveline_.reactionUsedNm(i) / r;
            lastDrive_[k] = driveline_.driveNm(i);
            lastBrake_[k] = driveline_.brakeNm(i);
            impulse_[k] += lastForce_[k] * kStep;
            driveImpulse_[k] += lastDrive_[k] * kStep;
            brakeImpulse_[k] += lastBrake_[k] * kStep;
        }
    }
    bodyOut_.forceN = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        impulse_[k] += lastForce_[k] * pending_;
        driveImpulse_[k] += lastDrive_[k] * pending_;
        brakeImpulse_[k] += lastBrake_[k] * pending_;
        WheelOutput& out = wheelOut_[k];
        out.forceN = impulse_[k] / dt;
        out.driveNm = driveImpulse_[k] / dt;
        out.brakeNm = brakeImpulse_[k] / dt;
        out.omega = driveline_.omega(i);
        out.slipRatio = tyreSlipRatio(out.omega * r, contact_[k]);
        bodyOut_.forceN += out.forceN;
    }
    bodyOut_.speedMs = body.speedMs + bodyShift_;
}

void DrivingModel::substepWheels(const WheelControls& controls, const WheelSubstep& ground) {
    if (!wheels_) return;
    clock_ += kStep;
    // L'accélération que lit la logique de passage, dans le sens du rapport : celle de la caisse de la brique.
    acceleration_ = static_cast<double>(travelSign()) * ground.accelerationMs2;
    const std::array<WheelInput, kWheels> none{};
    wheelSubstep(controls, none, &ground);
    // Ce que rendent les roues : le dernier sous-pas, sans moyenne (la brique moyenne elle-même ce qu'elle rend à l'hôte).
    const double r = driveline_.spec().radiusM;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        WheelOutput& out = wheelOut_[k];
        out.forceN = driveline_.reactionUsedNm(i) / r;
        out.driveNm = driveline_.driveNm(i);
        out.brakeNm = driveline_.brakeNm(i);
        out.omega = driveline_.omega(i);
        out.slipRatio = tyreSlipRatio(out.omega * r, contact_[k]);
    }
}

void DrivingModel::setWheelOmegas(const std::array<double, kWheels>& omega) {
    if (!wheels_) return;
    const double r = driveline_.spec().radiusM;
    double sum = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        driveline_.setOmega(i, omega[k]);
        contact_[k] = omega[k] * r;
        sum += contact_[k];
    }
    carMs_ = 0.25 * sum;
    syncWheelFrame();
}

void DrivingModel::wheelSubstep(const WheelControls& controls, const std::array<WheelInput, kWheels>& wheels, const WheelSubstep* external) {
    sinceShift_ += kStep;
    piloted_ = false;
    // La vitesse de chaque contact à ce sous-pas : celle que l'hôte a donnée, plus ce que la copie de la caisse a gagné depuis ; ou
    // celle que donne la brique véhicule.
    double sum = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        contact_[k] = external != nullptr ? external->contactMs[k] : wheels[k].contactMs + bodyShift_;
        sum += contact_[k];
    }
    carMs_ = 0.25 * sum;
    // Une électrique change de sens presque arrêtée, comme le levier d'une automatique.
    if (powertrain_.electric) {
        const bool reverse = selector_ == Selector::Reverse;
        if (reverse != electricReverse_ && std::fabs(carMs_) < kReverseEngageMs) electricReverse_ = reverse;
    }
    syncWheelFrame();
    grade_ = approach(grade_, gradeTarget_, kGradePerSecond * kStep);
    updateDemand();

    double pedal = clamp(controls.pedal, 0.0, 1.0);
    const double brakePedal = clamp(controls.brake, 0.0, 1.0);
    const bool off = controls.ignitionOff;
    const bool neutral = selector_ == Selector::Neutral;
    if (!powertrain_.electric) {
        // Contact coupé, ou le levier d'une automatique au point mort : comme `stepOff` et `stepNeutral`, sans leur frein.
        if (off || (neutral && !manual_)) {
            gear_ = 0;
            pendingGear_ = 0;
            step_ = ShiftStep::None;
            meshed_ = false;
            ignitionCut_ = false;
            torqueScale_ = 1.0;
            queuedShift_ = 0;
        } else {
            selectGear(pedal > 0.02);
            // Le passage à fond garde le pied au plancher : c'est le calculateur qui coupe.
            if (shiftLiftsPedal() && !flatUpshift_) pedal = 0.0;
        }
        // Un rapport engagé ou sorti peut changer le sens de marche.
        syncWheelFrame();
    }
    updateClutch(pedal > 0.02);
    // Les freins tiennent les roues motrices sous ce qui ferait caler le moteur : le robot débraye, comme une boîte pilotée qui sent
    // le moteur tomber. Le modèle interne n'a pas ce cas : ses freins agissent sur la caisse, et ses roues ne se bloquent jamais.
    const bool braking = brake_ > 0.02 || controls.handbrake > 0.02;
    if (braking && !manual_ && !powertrain_.electric && gearing_.box.kind != GearboxKind::Converter && meshed_ && gear_ != 0 &&
        toRpm(std::fabs(wheelOmega_ * ratio(gear_))) < idle_ * 0.8) {
        clutch_ = approach(clutch_, 0.0, kStep / std::max(stepSeconds(ShiftStep::Declutch), 0.04));
        if (clutch_ <= 0.5) locked_ = false;
    }
    // Rev-match : au rétrogradage, un coup de gaz cale le moteur sur le nouveau rapport.
    if (step_ != ShiftStep::None && downshifting_ && assisted() && gear_ > 0 && toRpm(omega_) < rpmInGear(gear_) - 80.0) pedal = 0.75;
    throttle_ = approach(throttle_, pedal, (pedal > throttle_ ? kPedalUpPerS : kPedalDownPerS) * kStep);
    brake_ = approach(brake_, brakePedal, kBrakeRatePerS * kStep);
    // Une électrique au point mort ne pousse ni ne récupère : son onduleur est coupé.
    updateEngine(throttle_, off || (powertrain_.electric && neutral));
    integrateWheels(clamp(controls.handbrake, 0.0, 1.0), wheels, external);
    // La copie de la caisse avance sous les quatre pneus et la gravité : le sous-pas suivant lira son contact.
    if (external == nullptr && bodyMassKg_ > 0.0) {
        const double r = driveline_.spec().radiusM;
        double force = 0.0;
        for (int i = 0; i < kWheels; ++i) force += driveline_.reactionUsedNm(i) / r;
        bodyShift_ += (force / bodyMassKg_ + bodyGravity_) * kStep;
    }
    meterConsumption();
    if (thermalEngine_) stepThermal();
}

void DrivingModel::integrateWheels(double handbrake, const std::array<WheelInput, kWheels>& wheels, const WheelSubstep* external) {
    const DrivelineSpec& spec = driveline_.spec();
    const double r = spec.radiusM;
    std::array<double, kWheels> reaction{};
    std::array<double, kWheels> stiffness{};
    std::array<double, kWheels> limits{};
    std::array<double, kWheels> brakes{};
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const WheelInput& in = wheels[k];
        if (external != nullptr) {
            // Le pneu de la brique véhicule (TMeasy, sa carcasse comprise), linéarisé par elle à ce sous-pas, et ses freins.
            reaction[k] = external->reactionNm[k];
            stiffness[k] = external->reactionNmPerRad[k];
            limits[k] = external->reactionMaxNm[k];
            brakes[k] = external->brakeNm[k];
            continue;
        }
        if (link_ == WheelLink::Tyre) {
            // Le pneu du modèle interne (tyre.hpp), roue par roue : sa force à ce glissement, et sa pente, que la roue intègre
            // implicitement. La charge, l'adhérence et la vitesse du contact sont celles de l'hôte. Recalculé à chaque sous-pas,
            // il n'a pas besoin de borne.
            const double peak = kTyreGrip * std::max(in.surfaceGrip, 0.0) * std::max(in.loadN, 0.0);
            const TyreContact tyre = tyreContact(peak, driveline_.omega(i) * r, contact_[k]);
            reaction[k] = tyre.forceN * r;
            stiffness[k] = tyre.perWheelMs * r * r;
            limits[k] = 0.0;
        } else {
            // Les pneus de l'hôte : son couple de réaction, pris au début de son pas, linéarisé par sa pente s'il la donne, borné s'il
            // le dit. Il suit le glissement ωr − v : ce que la copie de la caisse a gagné depuis le début du pas le réduit d'autant que
            // la roue l'augmente (supposé).
            stiffness[k] = std::max(in.reactionNmPerRad, 0.0);
            reaction[k] = in.reactionNm + stiffness[k] * (driveline_.omega(i) - hostOmega_[k] - bodyShift_ / r);
            limits[k] = in.reactionMaxNm;
            if (limits[k] > 0.0) reaction[k] = clamp(reaction[k], -limits[k], limits[k]);
        }
        brakes[k] = brake_ * spec.brakeMaxNm[k] + (i >= kRearLeft ? handbrake * spec.handbrakeMaxNm : 0.0);
    }
    driveline_.prepare(reaction, stiffness, limits, brakes, kStep);
    if (powertrain_.electric) {
        electricWheels();
    } else if (gearing_.box.kind == GearboxKind::Converter) {
        converterWheels();
    } else if (meshed_ && gear_ != 0) {
        drivenWheels();
    } else {
        freeWheels();
    }
    guardStall();

    // Ce que lisent l'antipatinage, la logique de passage et le son : la roue motrice qui patine le plus, dans le sens de la marche,
    // chacune face à son propre contact ; et le plus fort glissement des quatre, dans le sens de la marche (négatif : elle se bloque).
    const double dir = static_cast<double>(travelSign());
    double drivenForce = 0.0;
    double slipMs = -1e300, slipRatio = -1e300, error = -1e300, road = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const double slip = driveline_.omega(i) * r - contact_[k];
        if (std::fabs(slip) > std::fabs(road)) road = dir * slip;
        if (!drivenWheel(spec.drive, i)) continue;
        const double ahead = dir * slip;
        slipMs = std::max(slipMs, ahead);
        slipRatio = std::max(slipRatio, dir * tyreSlipRatio(driveline_.omega(i) * r, contact_[k]));
        error = std::max(error, ahead - tractionTarget_ * std::max(std::fabs(contact_[k]), kTyreLowSpeedMs));
        drivenForce += driveline_.reactionUsedNm(i) / r;
    }
    drivenSlipMs_ = slipMs;
    drivenSlipRatio_ = slipRatio;
    tractionError_ = error;
    roadSlipMs_ = road;
    tyreUsed_ = dir * drivenForce;
}

/** Un rapport en prise : les arbres de roue, tordus entre la sortie de boîte et la tête des différentiels, poussent les roues. */
void DrivingModel::drivenWheels() {
    const double dir = static_cast<double>(travelSign());
    const double g = ratio(gear_);
    const double drag = wheelsInputDrag();
    const double shaft = shaftTorque(g);
    // Le primaire peut tourner à l'envers : la voiture recule sur un rapport de marche avant, embrayage ouvert.
    const double transmitted = clutchStep(shaft / (g * efficiency_), drag, -1e300);
    driveline_.solve(dir * shaft, 0.0);
    driveline_.commit();
    wheelOmega_ = dir * driveline_.rootOmega();
    twist_ += (inputOmega_ / g - wheelOmega_) * kStep;
    trackOverload(transmitted - drag);
}

/** Aucun rapport en prise : les roues ne reçoivent que la réaction des cônes. */
void DrivingModel::freeWheels() {
    const double dir = static_cast<double>(travelSign());
    const double coneOnWheels = freeShafts();
    driveline_.solve(-dir * coneOnWheels, 0.0);
    driveline_.commit();
    wheelOmega_ = dir * driveline_.rootOmega();
}

/**
 * Le moteur électrique, relié aux roues sans glissement : T = g·η·(couple + I·ω/dt) − g²·η·I/dt·ω_roues, dans le sens de la marche.
 * Il ne tourne pas à l'envers du sens choisi : si les roues l'y entraînaient, elles restent arrêtées avec lui.
 */
void DrivingModel::electricWheels() {
    const double dir = static_cast<double>(travelSign());
    const double g = ratio(1);
    const double E = g * efficiency_ * (torque_ + inertia_ * omega_ / kStep);
    const double K = g * g * efficiency_ * inertia_ / kStep;
    double next = dir * driveline_.solve(dir * E, K);
    if (next < 0.0) next = dir * driveline_.solveHeld(0.0);
    driveline_.commit();
    const double motorNext = std::max(next * g, 0.0);
    gearTorque_ = torque_ - inertia_ * (motorNext - omega_) / kStep;
    omega_ = motorNext;
    inputOmega_ = omega_;
    wheelOmega_ = dir * driveline_.rootOmega();
}

/** Le convertisseur (voir `converterStep`) : ponté, le moteur et les roues ensemble ; sinon, la turbine pousse le primaire. */
void DrivingModel::converterWheels() {
    const double dir = static_cast<double>(travelSign());
    const double J = gearing_.box.inputInertia;
    const double drag = wheelsInputDrag();
    double pump = 0.0, turbine = 0.0;
    converterTorque(pump, turbine);
    const bool driving = meshed_ && gear_ != 0;
    const double g = driving ? ratio(gear_) : 1.0;
    if (locked_) {
        if (driving) {
            const double locked = inertia_ + J;
            const double E = g * efficiency_ * (torque_ - drag + locked * omega_ / kStep);
            const double K = g * g * efficiency_ * locked / kStep;
            double next = dir * driveline_.solve(dir * E, K);
            if (next < 0.0) next = dir * driveline_.solveHeld(0.0);
            const double engineNext = std::max(next * g, 0.0);
            const double transmitted = torque_ - inertia_ * (engineNext - omega_) / kStep;
            if (std::fabs(transmitted) <= clutchCapacity_ * clutch_) {
                driveline_.commit();
                omega_ = engineNext;
                inputOmega_ = omega_;
                wheelOmega_ = dir * driveline_.rootOmega();
                trackOverload(transmitted - drag);
                return;
            }
        }
        locked_ = false;
    }
    omega_ = std::max(omega_ + (torque_ - pump) / inertia_ * kStep, 0.0);
    if (driving) {
        // La turbine pousse le primaire, lié aux roues par le rapport : son inertie s'ajoute à la tête des différentiels.
        const double E = g * efficiency_ * (turbine - drag + J * inputOmega_ / kStep);
        const double K = g * g * efficiency_ * J / kStep;
        driveline_.solve(dir * E, K);
        driveline_.commit();
        wheelOmega_ = dir * driveline_.rootOmega();
        inputOmega_ = wheelOmega_ * g;
        trackOverload(turbine - drag);
        clutchSlipKw_ = 0.0;
        if (clutch_ > 0.9) {
            // Le pontage referme : les deux roues du convertisseur se rejoignent, sans perdre leur élan. Les roues motrices,
            // vues du primaire, pèsent leur inertie, comme la roue unique du modèle interne.
            const double wheelSide = driveline_.drivenInertia() / (g * g * efficiency_) + J;
            const double shared = (inertia_ * omega_ + wheelSide * inputOmega_) / (inertia_ + wheelSide);
            driveline_.shiftDriven(dir * (shared / g - wheelOmega_));
            omega_ = shared;
            inputOmega_ = shared;
            wheelOmega_ = shared / g;
            locked_ = true;
        }
    } else {
        inputOmega_ = std::max(inputOmega_ + (turbine - drag) / J * kStep, 0.0);
        driveline_.solve(0.0, 0.0);
        driveline_.commit();
        wheelOmega_ = dir * driveline_.rootOmega();
        gearTorque_ = 0.0;
    }
}

}  // namespace revforge
