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
using driving::toOmega;
using driving::toRpm;

namespace {

constexpr double kGravity = 9.81;
// L'accord du moteur aux roues : le calculateur vise leur régime en cette constante de temps, en avance de phase sur le collecteur
// (deux fois l'écart), à ce régime près ; au-delà de ce temps, l'embrayage mord quand même (un moteur coupé, à bout de souffle).
constexpr double kMatchTauS = 0.1;
constexpr double kMatchLead = 2.0;
constexpr double kMatchedRpm = 100.0;
constexpr double kMatchGiveUpS = 0.6;
// Le moteur que ses roues tirent vers le calage (un choc) : ce qu'il perd, filtré, au-delà de ce qu'aucun passage ni frein moteur ne lui
// prend, et le temps qu'il faut au robot pour ouvrir (supposés).
constexpr double kDragRpmPerS = 3000.0;
constexpr double kDragFilterS = 0.01;
constexpr double kDragLeadS = 0.1;
constexpr double kDumpS = 0.04;
// Les roues motrices bloquées ou qui patinent ne disent plus le régime : le moteur suit la voiture à cette part près.
constexpr double kMatchSlip = 0.15;
// Un embrayage qui glisse ramène le moteur au régime des roues en ce temps, pied léger ou pied au plancher ; à ce régime près, les
// disques tournent ensemble, et il serre (comme le robot du départ).
constexpr double kBiteGentleS = 0.3;
constexpr double kBiteUrgentS = 0.1;
constexpr double kBiteSyncRpm = 150.0;
// Pied léger, l'embrayage serre à cette part de sa capacité par seconde : serré en quinze millisecondes, il vrillait les arbres de
// roue, et le pneu glissait deux fois plus que ne le demandait le couple (supposé).
constexpr double kBiteGentlePerS = 3.0;
// Un pontage ramène le moteur au régime de la turbine en ce temps, et ne colle qu'à ce régime près (supposés).
constexpr double kBridgeS = 0.1;
constexpr double kBridgeRpm = 20.0;
constexpr double kBridgeHoldShare = 0.8;
// Un pied qui s'enfonce d'au moins cela en ce temps (une pédale au plancher en une seconde) n'a pas fini de demander : on attend (supposé).
constexpr double kPressStep = 0.04;
constexpr double kPressWindowS = 0.04;
constexpr double kPressHoldS = 0.3;
constexpr double kKickHoldFoot = 0.5;
// Ce que la route oppose à la voiture, lu sur ses roues, se lisse sur ce temps.
constexpr double kFeltRoadS = 1.0;

}  // namespace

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
    foot_ = throttle_;
    footMark_ = foot_;
    footMarkS_ = 0.0;
    pressingS_ = 0.0;
    kickHoldS_ = 0.0;
    matching_ = false;
    wheelsHeld_ = false;
    engineRate_ = 0.0;
    omegaSeen_ = omega_;
    feltResistanceN_ = 0.0;
    drivenGripN_ = tyreGrip_ * static_cast<double>(powertrain_.car.massKg) * kGravity;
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
    matching_ = false;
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
    if (cvtBox_) settleVariator();
    if (rollerBox_) settleRollers();
    // Ce qui tient aux roues les suit. Resté à son ancienne vitesse, il rendait son élan aux roues au sous-pas suivant : un à-coup de
    // transmission, et des pneus qui glissaient de plusieurs mètres par seconde, pour une voiture qu'on a seulement remise en place.
    if (powertrain_.electric) {
        omega_ = inputOmega_ = std::max(wheelOmega_ * ratio(1), 0.0);
    } else if (rollerBox_) {
        // Au-dessus du régime des masselottes, elles tiennent la cloche : le moteur est au régime de la route. En dessous, il tourne libre.
        inputOmega_ = std::max(wheelOmega_ * ratio(1), 0.0);
        locked_ = !crankingNow() && omega_ > toOmega(0.5 * idle_) && inputOmega_ / cvtRatio_ > gearing_.box.roller.clutchInOmega && toRpm(inputOmega_) <= redline_;
        if (locked_) omega_ = inputOmega_;
        secondaryOmega_ = omega_ / cvtRatio_;
        twist_ = 0.0;
    } else if (meshed_ && gear_ != 0) {
        inputOmega_ = std::max(wheelOmega_ * ratio(gear_), 0.0);
        twist_ = 0.0;
        if (locked_ && toRpm(inputOmega_) >= idle_ && toRpm(inputOmega_) <= redline_) {
            omega_ = inputOmega_;
        } else if (locked_) {
            // Un régime que ce moteur ne tient pas : l'embrayage s'ouvre, et une boîte automatique reprend du point mort, d'où elle
            // engage le rapport de la nouvelle vitesse.
            locked_ = false;
            clutch_ = 0.0;
            if (!manual_ && step_ == ShiftStep::None) {
                gear_ = 0;
                pendingGear_ = 0;
                meshed_ = false;
            }
        }
    }
    // Le régime a sauté avec les roues : ce n'est pas un choc.
    engineRate_ = 0.0;
    omegaSeen_ = omega_;
}

void DrivingModel::wheelSubstep(const WheelControls& controls, const std::array<WheelInput, kWheels>& wheels, const WheelSubstep* external) {
    sinceShift_ += kStep;
    piloted_ = false;
    double pedal = clamp(controls.pedal, 0.0, 1.0);
    foot_ = approach(foot_, pedal, (pedal > foot_ ? kPedalUpPerS : kPedalDownPerS) * kStep);
    // Le pied s'enfonce : de plus de `kPressStep` en `kPressWindowS`, ce que ne fait ni un pied calme ni le bruit d'une gâchette.
    pressingS_ = std::max(pressingS_ - kStep, 0.0);
    if (foot_ < kKickHoldFoot) kickHoldS_ = std::max(kickHoldS_ - kStep, 0.0);
    footMarkS_ += kStep;
    if (foot_ - footMark_ > kPressStep) {
        pressingS_ = kPressHoldS;
        footMark_ = foot_;
        footMarkS_ = 0.0;
    } else if (footMarkS_ >= kPressWindowS || foot_ < footMark_) {
        footMark_ = foot_;
        footMarkS_ = 0.0;
    }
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
            queuedGear_ = kNoGear;
            matching_ = false;
        } else {
            selectGear(pedal > 0.02);
            if (step_ == ShiftStep::None) matching_ = false;
            // Le passage à fond garde le pied au plancher : c'est le calculateur qui coupe. Un rétrogradage accordé rend le pied dès que
            // l'embrayage mord : lever encore, c'était un trou d'un cinquième de seconde dans la reprise.
            const bool given = step_ == ShiftStep::Reclutch && downshifting_ && !matching_;
            if (shiftLiftsPedal() && !flatUpshift_ && !given) pedal = 0.0;
        }
        // Un rapport engagé ou sorti peut changer le sens de marche.
        syncWheelFrame();
    }
    // Les freins tiennent les roues motrices sous ce qui ferait caler le moteur : le robot débraye, comme une boîte pilotée qui sent
    // le moteur tomber. Le modèle interne n'a pas ce cas : ses freins agissent sur la caisse, et ses roues ne se bloquent jamais.
    // Un mur, une marche, une autre voiture les arrêtent aussi, sans frein, et tirent le moteur vers le calage plus vite que le robot
    // n'ouvre : il le voit tomber, et ouvre d'un coup, au régime où le moteur calerait le temps d'ouvrir.
    const bool braking = brake_ > 0.02 || controls.handbrake > 0.02;
    const bool piloted = !manual_ && !powertrain_.electric && !converterBox() && !rollerBox_ && meshed_ && gear_ != 0;
    engineRate_ += ((omega_ - omegaSeen_) / kStep - engineRate_) * (kStep / (kDragFilterS + kStep));
    omegaSeen_ = omega_;
    // Un moteur léger que son propre rupteur coupe tombe aussi vite, sans que rien ne le tire : ce n'est pas un calage.
    const bool dragged = piloted && step_ == ShiftStep::None && !limiterCut_ && engineRate_ < -toOmega(kDragRpmPerS) &&
                         toRpm(omega_ + engineRate_ * kDragLeadS) < idle_ * 0.8;
    wheelsHeld_ = piloted && (dragged || (braking && toRpm(std::fabs(wheelOmega_ * ratio(gear_))) < idle_ * 0.8));
    updateClutch(pedal > 0.02);
    // Un pontage s'ouvre d'un coup quand les freins retiennent les roues bien sous la voiture : resté fermé, il calait le moteur.
    if (braking && converterBox() && meshed_ && gear_ != 0) {
        const double turbine = toRpm(wheelOmega_ * ratio(gear_));
        if (turbine < idle_ || turbine < rpmInGear(gear_) * kBridgeHoldShare) {
            clutch_ = 0.0;
            locked_ = false;
        }
    }
    if (wheelsHeld_) {
        clutch_ = approach(clutch_, 0.0, kStep / (dragged ? kDumpS : std::max(stepSeconds(ShiftStep::Declutch), 0.04)));
        if (dragged || clutch_ <= 0.5) locked_ = false;
    }
    // Rev-match : au rétrogradage, ou sur un rapport engagé en roulant, le calculateur accorde le moteur au nouveau rapport. Le modèle
    // interne ouvre le papillon aux trois quarts tant que le moteur est dessous : la synchronisation durant plus que la montée, le
    // moteur dépasse de plusieurs centaines de tours, et l'embrayage passe cet écart aux roues.
    const bool accorded = revMatching();
    if (accorded) pedal = revMatchPedal();
    throttle_ = approach(throttle_, pedal, (accorded || pedal < throttle_ ? kPedalDownPerS : kPedalUpPerS) * kStep);
    // Accordé, l'embrayage mord, et le pied reprend le papillon.
    if (matching_ && (step_ == ShiftStep::Reclutch || step_ == ShiftStep::Handover) && mayBite()) matching_ = false;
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
            const double peak = tyreGrip_ * std::max(in.surfaceGrip, 0.0) * std::max(in.loadN, 0.0);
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
    } else if (cvtBox_) {
        cvtWheels();
    } else if (rollerBox_) {
        rollerWheels();
    } else if (converterBox()) {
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
    double drivenForce = 0.0, grip = 0.0;
    double slipMs = -1e300, slipRatio = -1e300, leastRatio = 1e300, error = -1e300, road = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const double slip = driveline_.omega(i) * r - contact_[k];
        if (std::fabs(slip) > std::fabs(road)) road = dir * slip;
        if (!drivenWheel(spec.drive, i)) continue;
        const double ahead = dir * slip;
        slipMs = std::max(slipMs, ahead);
        const double ratioNow = dir * tyreSlipRatio(driveline_.omega(i) * r, contact_[k]);
        slipRatio = std::max(slipRatio, ratioNow);
        leastRatio = std::min(leastRatio, ratioNow);
        error = std::max(error, ahead - tractionTarget_ * std::max(std::fabs(contact_[k]), kTyreLowSpeedMs));
        drivenForce += driveline_.reactionUsedNm(i) / r;
        grip += limits[k] > 0.0 ? limits[k] / r : tyreGrip_ * wheels[k].loadN;
    }
    drivenGripN_ = grip;
    drivenSlipMs_ = slipMs;
    drivenSlipRatio_ = slipRatio;
    drivenLeastSlipRatio_ = leastRatio;
    tractionError_ = error;
    roadSlipMs_ = road;
    tyreUsed_ = dir * drivenForce;
    feelRoad(tyreUsed_, handbrake);
}

void DrivingModel::feelRoad(double drivenForceN, double handbrake) {
    // Ce que les roues motrices poussent, moins ce que la voiture en prend : la pente, l'air, le roulement, ce qu'un virage coûte. Aux
    // freins, ou embrayage ouvert, la voiture ne le dit plus : on garde le dernier.
    if (brake_ > 0.0 || handbrake > 0.0 || step_ != ShiftStep::None || gear_ < 1) return;
    // Un choc n'est pas une route : l'accélération est bornée comme celle du modèle interne.
    const double mass = bodyMassKg_ > 0.0 ? bodyMassKg_ : static_cast<double>(powertrain_.car.massKg) + trailerKg_;
    feltResistanceN_ += (drivenForceN - mass * clamp(acceleration_, -12.0, 12.0) - feltResistanceN_) * kStep / kFeltRoadS;
}

// ── La boîte : un moteur accordé, un embrayage qui ne passe pas plus que le pied ──

double DrivingModel::matchOmega() const {
    const double g = ratio(step_ != ShiftStep::None && pendingGear_ > 0 ? pendingGear_ : gear_);
    const double car = speedMs_ / radius_;
    return clamp(wheelOmega_, car * (1.0 - kMatchSlip), car * (1.0 + kMatchSlip)) * g;
}

bool DrivingModel::revMatching() const {
    if (!matching_) return false;
    // L'embrayage encore fermé, le moteur pousse l'ancien rapport : le pied est levé, on attend qu'il s'ouvre.
    if (step_ == ShiftStep::Declutch || step_ == ShiftStep::PullOut) return clutch_ <= 0.05;
    return true;
}

double DrivingModel::revMatchPedal() const {
    const double rpmNow = toRpm(omega_);
    const double net = inertia_ * (matchOmega() - omega_) / kMatchTauS;
    const double indicated = std::max(fullLoadTorqueNm(powertrain_, rpmNow, boost_) + frictionTorqueNm(powertrain_, rpmNow), 1.0);
    const double opened = clamp(manifold_ + kMatchLead * (net - torque_) / indicated, 0.0, 1.0);
    // La pédale qui donne ce remplissage : l'inverse de `updateEngine`.
    const double softness = driving::pedalSoftness(rpmNow, redline_);
    const double pedal = clamp(opened * softness / (1.0 + softness - opened), 0.0, 1.0);
    // Un convertisseur pousse déjà pendant que le moteur monte : le pied garde la main s'il demande plus.
    return converterBox() ? std::max(pedal, foot_) : pedal;
}

bool DrivingModel::mayBite() const {
    if (!matching_) return true;
    const double target = matchOmega();
    const double gap = omega_ - target;
    if (converterBox() && gap > 0.0) return true;
    return std::fabs(gap) <= toOmega(kMatchedRpm) || target < toOmega(idle_) || stepHeld_ > kMatchGiveUpS;
}

double DrivingModel::footTorqueNm() const {
    const double rpmNow = toRpm(omega_);
    const double softness = driving::pedalSoftness(rpmNow, redline_);
    return foot_ * (1.0 + softness) / (foot_ + softness) * std::max(fullLoadTorqueNm(powertrain_, rpmNow, boost_), 0.0);
}

double DrivingModel::biteShare() const {
    if (!assisted() || locked_ || gearing_.box.kind == GearboxKind::Sequential) return 1.0;
    if (wheelsHeld_ || !mayBite()) return 0.0;
    const double slip = omega_ - inputOmega_;
    if (std::fabs(slip) <= toOmega(kBiteSyncRpm)) return 1.0;
    // Le moteur tourne trop vite : ce que l'embrayage passe pousse la voiture, pas plus que le pied, ou de quoi ramener le moteur.
    // Trop lentement : ce qu'il passe la retient, et c'est de quoi monter le moteur.
    const double settle = inertia_ * std::fabs(slip) / (kBiteGentleS + (kBiteUrgentS - kBiteGentleS) * foot_);
    const double passed = slip > 0.0 ? std::max(footTorqueNm(), torque_ + settle) : std::max(settle - torque_, 0.0);
    return clamp(passed / clutchCapacity_, 0.0, 1.0);
}

double DrivingModel::biteRate(double boxPerS) const { return kBiteGentlePerS + (boxPerS - kBiteGentlePerS) * foot_; }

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
    // Pendant un passage, l'embrayage interne qui arrive glisse : il ne passe pas plus que le pied ne demande, ou que de quoi ramener
    // le moteur ; le reste s'y dissipe.
    if (step_ == ShiftStep::Handover) turbine = std::min(turbine, biteShare() * clutchCapacity_);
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
    // Le pontage qui se ferme glisse : il passe de quoi ramener le moteur au régime de la turbine, dans sa capacité. Le modèle
    // interne les réunit d'un coup, ce qu'une roue unique intégrée avec la caisse encaisse ; quatre roues, non.
    const double bite = driving ? clutchCapacity_ * clutch_ : 0.0;
    const double bridge = clamp(torque_ - pump + inertia_ * (omega_ - inputOmega_) / kBridgeS, -bite, bite);
    omega_ = std::max(omega_ + (torque_ - pump - bridge) / inertia_ * kStep, 0.0);
    if (driving) {
        // La turbine pousse le primaire, lié aux roues par le rapport : son inertie s'ajoute à la tête des différentiels.
        const double E = g * efficiency_ * (turbine + bridge - drag + J * inputOmega_ / kStep);
        const double K = g * g * efficiency_ * J / kStep;
        driveline_.solve(dir * E, K);
        driveline_.commit();
        wheelOmega_ = dir * driveline_.rootOmega();
        inputOmega_ = wheelOmega_ * g;
        trackOverload(turbine + bridge - drag);
        clutchSlipKw_ = 0.0;
        if (clutch_ > 0.9 && std::fabs(omega_ - inputOmega_) <= toOmega(kBridgeRpm)) {
            // Le pontage colle : les deux roues du convertisseur se rejoignent, sans perdre leur élan. Les roues motrices,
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
