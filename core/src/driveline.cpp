#include "revforge/driveline.hpp"

#include "revforge/tyre.hpp"

#include <cmath>

namespace revforge {

// Rien ici ne passe par la bibliothèque mathématique : des sommes, des produits et des divisions, au résultat identique partout.

namespace {

constexpr double kGravity = 9.81;
// L'inertie d'une roue motrice : celle du modèle interne, « deux roues et le pont » (1,6 kg·m²), partagée entre les deux.
constexpr double kDrivenWheelInertia = 0.8;
// Une roue libre : jante en acier et pneu 195/60R15, 0,774 kg·m² (Ubysz, « Problems of rotational mass in passenger vehicles »,
// Transport Problems 5(1), 2010, tableau 3), pour toutes les jantes (supposé).
constexpr double kFreeWheelInertia = 0.774;
// Sous cette inertie, une roue sans charge n'aurait plus rien pour la tenir : un plancher numérique, sans effet sur la voiture.
constexpr double kMinInertia = 0.01;
// Pédale au fond, les freins donnent une fois et demie ce que tiennent les pneus sur le sec : un conducteur qui écrase la pédale
// bloque ses roues, sans ABS (supposé).
constexpr double kBrakeAuthority = 1.5;
// En dessous, deux vitesses sont égales : un frein tient sa roue, des disques collent.
constexpr double kStillOmega = 1e-9;

double clampShare(double share) { return share < 0.0 ? 0.0 : (share > 1.0 ? 1.0 : share); }

}  // namespace

DiffSpec diffSpecOf(Differential kind) {
    DiffSpec d;
    d.kind = kind;
    switch (kind) {
        case Differential::ClutchPack:
            // Un autobloquant de série : 25 % de blocage (BMW E30, « Limited-slip differential 25% locking value » ; de 25 à 40 % sur
            // la plupart, Wünsche, auto motor und sport, 2019), les mêmes rampes en traction et en frein moteur (supposé), et 50 Nm
            // de décollement (BMW E34 : 50 à 75 Nm, une planétaire tenue, l'autre tournée).
            d.preloadNm = 50.0;
            d.driveLock = 0.25;
            d.coastLock = 0.25;
            break;
        case Differential::Torsen:
            // Un Torsen de type 1 : de 2,8 à 4 (Torsen, FAQ). En central à 50:50, 3 envoie jusqu'à 75 % à un essieu, comme celui de
            // l'Audi 80 quattro de 1986.
            d.biasRatio = 3.0;
            break;
        case Differential::Viscous:
            // Un visqueux : 250 Nm à 75 tr/min d'écart (brevet Ford US 7 653 471 B2, coupleur central), soit 31,8 N·m·s/rad entre
            // les deux sorties. Le même pour un essieu (supposé). `drivelineSpecOf` le ramène aux roues pour un central.
            d.viscousNmsPerRad = 250.0 / (75.0 * 2.0 * 3.141592653589793 / 60.0);
            break;
        case Differential::Open:
        case Differential::Locked:
            break;
    }
    return d;
}

double diffTransferLimit(const DiffSpec& spec, double inputNm, bool towardFirst) {
    const double magnitude = std::fabs(inputNm);
    switch (spec.kind) {
        case Differential::ClutchPack: {
            // S = (T_haut − T_bas)/(T_haut + T_bas) = 2Δ/T : le blocage des rampes, plus la précharge, qui ne dépend pas du couple.
            const double lock = inputNm >= 0.0 ? spec.driveLock : spec.coastLock;
            return spec.preloadNm + 0.5 * lock * magnitude;
        }
        case Differential::Torsen: {
            // Les couples par sortie, rapportés à la répartition s, restent dans le rapport R : (τ₁/s)/(τ₂/(1−s)) ≤ R.
            const double r = spec.biasRatio;
            if (r <= 1.0) return 0.0;
            const double s = clampShare(spec.firstShare);
            const double toward = towardFirst ? s : 1.0 - s;
            const double away = 1.0 - toward;
            if (toward <= 0.0 || away <= 0.0) return 0.0;
            return (r - 1.0) * magnitude / (1.0 / toward + r / away);
        }
        case Differential::Locked: return 1e300;
        case Differential::Open:
        case Differential::Viscous: break;
    }
    return 0.0;
}

bool drivenWheel(Drive drive, int wheel) {
    if (drive == Drive::All) return true;
    const bool front = wheel == kFrontLeft || wheel == kFrontRight;
    return drive == Drive::Front ? front : !front;
}

DrivelineSpec drivelineSpecOf(const Powertrain& p) {
    const CarConfig& car = p.car;
    DrivelineSpec s;
    s.drive = car.drive;
    s.front = diffSpecOf(car.frontDiff);
    s.rear = diffSpecOf(car.rearDiff);
    s.center = diffSpecOf(car.centerDiff);
    s.center.firstShare = clampShare(static_cast<double>(car.centerFrontShare));
    // Le central est à la sortie de boîte, avant les ponts : ramené aux roues, son couple se multiplie par le pont, son écart de
    // vitesse se divise par lui. La précharge d'un central à disques, donnée à la sortie de boîte, se multiplie donc par le pont,
    // un coefficient visqueux par son carré. Les rapports de couples (blocage, Torsen) ne changent pas.
    if (car.drive == Drive::All) {
        const double finalDrive = gearingOf(p).box.finalDrive;
        if (finalDrive > 0.0) {
            s.center.preloadNm *= finalDrive;
            s.center.viscousNmsPerRad *= finalDrive * finalDrive;
        }
    }
    s.radiusM = wheelRadiusM(car);
    for (int i = 0; i < kWheels; ++i) s.inertia[static_cast<std::size_t>(i)] = drivenWheel(car.drive, i) ? kDrivenWheelInertia : kFreeWheelInertia;
    // Une carrosserie dont les roues ne sont pas celles d'une voiture : un scooter.
    if (const double own = bodySpec(car.body).wheelInertia; own > 0.0) s.inertia.fill(0.5 * own);
    // Les freins : leur répartition est celle qui bloque les deux essieux ensemble au sommet du pneu sur le sec, report de charge
    // compris ; en dessous, l'avant se bloque le premier, comme l'exige le règlement ONU n° 13-H (annexe 5 : la courbe d'adhérence
    // utilisée de l'arrière ne passe pas au-dessus de celle de l'avant, de 0,15 à 0,8 g).
    const BodySpec& body = bodySpec(car.body);
    const double weight = static_cast<double>(car.massKg) * kGravity;
    const double grip = kTyreGrip * tyreGradeGrip(car.tyre);
    const double frontBrake = clampShare(frontShareOf(car) + grip * body.cgHeightM / body.wheelbaseM);
    const double total = kBrakeAuthority * grip * weight * s.radiusM;
    s.brakeMaxNm = {0.5 * frontBrake * total, 0.5 * frontBrake * total, 0.5 * (1.0 - frontBrake) * total, 0.5 * (1.0 - frontBrake) * total};
    // Le levier tiré à fond bloque les roues arrière, comme la pédale au fond bloque les quatre : une fois et demie ce que tient le
    // pneu arrière sous sa charge à l'arrêt (supposé). Bien plus que les 20 % de pente que le règlement lui demande de tenir.
    s.handbrakeMaxNm = kBrakeAuthority * grip * 0.5 * weight * (1.0 - frontShareOf(car)) * s.radiusM;
    return s;
}

void Driveline::configure(const DrivelineSpec& spec) {
    spec_ = spec;
    for (int i = 0; i < kWheels; ++i) {
        const double inertia = spec.inertia[static_cast<std::size_t>(i)];
        wheels_[static_cast<std::size_t>(i)].inertia = inertia > kMinInertia ? inertia : kMinInertia;
    }
    // Un essieu partage toujours moitié-moitié : seule la répartition du central se règle.
    nodes_[0].spec = spec.front;
    nodes_[0].spec.firstShare = 0.5;
    nodes_[0].first = kFrontLeft;
    nodes_[0].second = kFrontRight;
    nodes_[1].spec = spec.rear;
    nodes_[1].spec.firstShare = 0.5;
    nodes_[1].first = kRearLeft;
    nodes_[1].second = kRearRight;
    nodes_[2].spec = spec.center;
    nodes_[2].spec.firstShare = clampShare(spec.center.firstShare);
    nodes_[2].first = 10;
    nodes_[2].second = 11;
    root_ = spec.drive == Drive::Front ? 0 : (spec.drive == Drive::Rear ? 1 : 2);
    nodes_[0].used = spec.drive != Drive::Rear;
    nodes_[1].used = spec.drive != Drive::Front;
    nodes_[2].used = spec.drive == Drive::All;
}

double Driveline::rootOmega() const {
    const Node& n = nodes_[static_cast<std::size_t>(root_)];
    const double s = n.spec.firstShare;
    auto speed = [this](int child) {
        if (child < 10) return wheels_[static_cast<std::size_t>(child)].omega;
        const Node& m = nodes_[static_cast<std::size_t>(child - 10)];
        const double t = m.spec.firstShare;
        return t * wheels_[static_cast<std::size_t>(m.first)].omega + (1.0 - t) * wheels_[static_cast<std::size_t>(m.second)].omega;
    };
    return s * speed(n.first) + (1.0 - s) * speed(n.second);
}

double Driveline::drivenInertia() const {
    double sum = 0.0;
    for (int i = 0; i < kWheels; ++i) {
        if (drivenWheel(spec_.drive, i)) sum += wheels_[static_cast<std::size_t>(i)].inertia;
    }
    return sum;
}

void Driveline::prepare(const std::array<double, kWheels>& reactionNm, const std::array<double, kWheels>& stiffness, const std::array<double, kWheels>& limitNm,
                        const std::array<double, kWheels>& brakeNm, double dt) {
    dt_ = dt;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        Wheel& w = wheels_[k];
        w.reaction = reactionNm[k];
        w.stiffness = stiffness[k] > 0.0 ? stiffness[k] : 0.0;
        w.limit = limitNm[k] > 0.0 ? limitNm[k] : 1e300;
        w.brake = brakeNm[k] > 0.0 ? brakeNm[k] : 0.0;
        w.saturated = 0;
    }
}

void Driveline::guess() {
    // Chaque frottement part du régime que dit l'état : un frein tient une roue arrêtée, des disques collent à la même vitesse.
    for (Wheel& w : wheels_) {
        if (w.brake <= 0.0) w.sense = 1;
        else w.sense = w.omega > kStillOmega ? 1 : (w.omega < -kStillOmega ? -1 : 0);
    }
    for (Node& n : nodes_) {
        if (!n.used) continue;
        auto speed = [this](int child) {
            if (child < 10) return wheels_[static_cast<std::size_t>(child)].omega;
            const Node& m = nodes_[static_cast<std::size_t>(child - 10)];
            return m.spec.firstShare * wheels_[static_cast<std::size_t>(m.first)].omega + (1.0 - m.spec.firstShare) * wheels_[static_cast<std::size_t>(m.second)].omega;
        };
        const double rel = speed(n.second) - speed(n.first);
        const double scale = 1.0 + std::fabs(speed(n.first));
        n.mode = std::fabs(rel) <= kStillOmega * scale ? 0 : (rel > 0.0 ? 1 : -1);
    }
}

void Driveline::respondWheel(Wheel& w) const {
    // La roue intégrée implicitement face à son contact : (I + dt·dR/dω)·Δω = dt·(τ − R − frein). À sa borne, la réaction ne
    // dépend plus de la roue : la pente s'efface.
    w.gain = dt_ / (w.inertia + (w.saturated != 0 ? 0.0 : dt_ * w.stiffness));
    if (w.brake > 0.0 && w.sense == 0) {
        // Tenue par son frein : elle reste arrêtée, quoi qu'on lui donne (dans la limite que vérifie `checkWheel`).
        w.a = 0.0;
        w.b = 0.0;
        return;
    }
    const double braking = w.brake > 0.0 ? static_cast<double>(w.sense) * w.brake : 0.0;
    w.a = w.omega - (reactionOf(w) + braking) * w.gain;
    w.b = w.gain;
}

double Driveline::reactionOf(const Wheel& w) { return w.saturated != 0 ? static_cast<double>(w.saturated) * w.limit : w.reaction; }

void Driveline::childResponse(int child, double& a, double& b) const {
    if (child < 10) {
        a = wheels_[static_cast<std::size_t>(child)].a;
        b = wheels_[static_cast<std::size_t>(child)].b;
    } else {
        a = nodes_[static_cast<std::size_t>(child - 10)].a;
        b = nodes_[static_cast<std::size_t>(child - 10)].b;
    }
}

void Driveline::respondNode(Node& n) {
    double a1 = 0.0, b1 = 0.0, a2 = 0.0, b2 = 0.0;
    childResponse(n.first, a1, b1);
    childResponse(n.second, a2, b2);
    const double s = n.spec.firstShare;
    // Le transfert Δ = d0 + d1·T, puis la réponse du porte-satellites, ω = s·ω₁ + (1 − s)·ω₂ :
    // ω₁ = a₁ + b₁·(s·T + Δ), ω₂ = a₂ + b₂·((1 − s)·T − Δ).
    bool stick = false;
    n.d0 = 0.0;
    n.d1 = 0.0;
    switch (n.spec.kind) {
        case Differential::Open: break;
        case Differential::Locked: stick = true; break;
        case Differential::Viscous: {
            // Δ = c·(ω₂ − ω₁) en fin de pas : implicite, sans limite de raideur.
            const double c = n.spec.viscousNmsPerRad;
            const double den = 1.0 + c * (b1 + b2);
            n.d0 = c * (a2 - a1) / den;
            n.d1 = c * (b2 * (1.0 - s) - b1 * s) / den;
            break;
        }
        case Differential::ClutchPack:
        case Differential::Torsen:
            if (n.mode == 0) {
                stick = true;
            } else if (n.spec.kind == Differential::ClutchPack) {
                // Il glisse : Δ = ±(précharge + S·|T|/2), la rampe de traction ou de frein moteur selon le signe supposé de T.
                const double lock = n.torqueSign > 0 ? n.spec.driveLock : n.spec.coastLock;
                n.d0 = static_cast<double>(n.mode) * n.spec.preloadNm;
                n.d1 = static_cast<double>(n.mode * n.torqueSign) * 0.5 * lock;
            } else {
                n.d1 = static_cast<double>(n.mode * n.torqueSign) * diffTransferLimit(n.spec, 1.0, n.mode > 0);
            }
            break;
    }
    if (stick) {
        // Les deux sorties à la même vitesse : le transfert est celui qu'il faut pour cela.
        const double sum = b1 + b2;
        if (sum > 0.0) {
            n.d0 = (a2 - a1) / sum;
            n.d1 = (b2 * (1.0 - s) - b1 * s) / sum;
        }
    }
    const double m = s * b1 - (1.0 - s) * b2;
    n.a = s * a1 + (1.0 - s) * a2 + m * n.d0;
    n.b = s * s * b1 + (1.0 - s) * (1.0 - s) * b2 + m * n.d1;
}

void Driveline::distribute(int child, double torque) {
    if (child < 10) {
        Wheel& w = wheels_[static_cast<std::size_t>(child)];
        w.torque = torque;
        w.next = w.a + w.b * torque;
        return;
    }
    Node& n = nodes_[static_cast<std::size_t>(child - 10)];
    const double s = n.spec.firstShare;
    n.torque = torque;
    n.transfer = n.d0 + n.d1 * torque;
    distribute(n.first, s * torque + n.transfer);
    distribute(n.second, (1.0 - s) * torque - n.transfer);
    n.next = s * childNext(n.first) + (1.0 - s) * childNext(n.second);
}

double Driveline::childNext(int child) const {
    if (child < 10) return wheels_[static_cast<std::size_t>(child)].next;
    return nodes_[static_cast<std::size_t>(child - 10)].next;
}

bool Driveline::checkWheel(Wheel& w) {
    // La réaction linéarisée reste sous sa borne, ou y reste tant qu'elle la dépasserait.
    if (w.limit < 1e299) {
        const double linear = w.reaction + w.stiffness * (w.next - w.omega);
        if (w.saturated == 0 && std::fabs(linear) > w.limit) {
            w.saturated = linear > 0.0 ? 1 : -1;
            return false;
        }
        if (w.saturated != 0 && static_cast<double>(w.saturated) * linear < w.limit) {
            w.saturated = 0;
            return false;
        }
    }
    if (w.brake <= 0.0) {
        w.braking = 0.0;
        return true;
    }
    if (w.sense == 0) {
        // Tenue : le frein doit fournir ce qui la garde arrêtée, (I + dt·dR/dω)·ω/dt = τ − R − frein.
        const double needed = w.torque - reactionOf(w) + w.omega / w.gain;
        if (std::fabs(needed) <= w.brake) {
            w.braking = needed;
            return true;
        }
        w.sense = needed > 0.0 ? 1 : -1;
        return false;
    }
    w.braking = static_cast<double>(w.sense) * w.brake;
    // Le frein l'arrêterait en cours de pas : il la tient.
    if (static_cast<double>(w.sense) * w.next < 0.0) {
        w.sense = 0;
        return false;
    }
    return true;
}

bool Driveline::checkNode(Node& n) {
    if (n.spec.kind != Differential::ClutchPack && n.spec.kind != Differential::Torsen) return true;
    const double T = n.torque;
    if (n.mode == 0) {
        const double limit = diffTransferLimit(n.spec, T, n.transfer >= 0.0);
        if (std::fabs(n.transfer) <= limit * (1.0 + 1e-12) + 1e-9) return true;
        n.mode = n.transfer > 0.0 ? 1 : -1;
        n.torqueSign = T >= 0.0 ? 1 : -1;
        return false;
    }
    // Il glisse : la seconde sortie doit rester plus rapide si le transfert va vers la première, sinon elles collent.
    const double rel = childNext(n.second) - childNext(n.first);
    if (static_cast<double>(n.mode) * rel < 0.0) {
        n.mode = 0;
        return false;
    }
    const int sign = T >= 0.0 ? 1 : -1;
    if (sign != n.torqueSign) {
        n.torqueSign = sign;
        return false;
    }
    return true;
}

double Driveline::run(double E, double K, bool held, double heldOmega) {
    guess();
    Node& root = nodes_[static_cast<std::size_t>(root_)];
    for (int pass = 1; pass <= kMaxPasses; ++pass) {
        passes_ = pass;
        for (Wheel& w : wheels_) respondWheel(w);
        // Les essieux d'abord, le central ensuite : il lit leurs réponses.
        if (nodes_[0].used) respondNode(nodes_[0]);
        if (nodes_[1].used) respondNode(nodes_[1]);
        if (nodes_[2].used) respondNode(nodes_[2]);
        double omega = 0.0;
        double torque = 0.0;
        if (held) {
            // La tête tenue : le couple qu'il faut pour cela, si quelque chose peut encore la faire tourner.
            omega = heldOmega;
            torque = root.b > 0.0 ? (heldOmega - root.a) / root.b : 0.0;
        } else {
            omega = (root.a + root.b * E) / (1.0 + root.b * K);
            torque = E - K * omega;
        }
        rootTorque_ = torque;
        rootGain_ = root.b;
        distribute(10 + root_, torque);
        for (int i = 0; i < kWheels; ++i) {
            if (!drivenWheel(spec_.drive, i)) distribute(i, 0.0);
        }
        bool consistent = true;
        for (Wheel& w : wheels_) consistent = checkWheel(w) && consistent;
        for (Node& n : nodes_) {
            if (n.used) consistent = checkNode(n) && consistent;
        }
        if (consistent) break;
    }
    rootNext_ = root.next;
    return rootNext_;
}

double Driveline::solve(double E, double K) { return run(E, K, false, 0.0); }

double Driveline::solveHeld(double omega) { return run(0.0, 0.0, true, omega); }

void Driveline::commit() {
    for (Wheel& w : wheels_) {
        w.used = w.saturated != 0 ? reactionOf(w) : w.reaction + w.stiffness * (w.next - w.omega);
        w.omega = w.next;
    }
}

void Driveline::shiftDriven(double delta) {
    for (int i = 0; i < kWheels; ++i) {
        if (drivenWheel(spec_.drive, i)) wheels_[static_cast<std::size_t>(i)].omega += delta;
    }
}

}  // namespace revforge
