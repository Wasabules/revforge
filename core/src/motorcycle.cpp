#include "revforge/vehicle.hpp"

#include "portable_math.hpp"
#include "vehicle_parts.hpp"

#include <cmath>
#include <limits>

// La moto, dans la brique véhicule : voir motorcycle.hpp, et « La moto qui roule » dans docs/modele.md.
//
// Un solide (cadre, moteur, pilote), la fourche qui pivote et coulisse, le bras arrière, deux roues qui tournent, et le buste du pilote
// qui se déplace. Le tout s'écrit pour l'ensemble : les seules forces du dehors sont la pesanteur, l'air, les deux pneus et le pied à terre ;
// ce qui tourne ou pivote dedans entre par la dérivée de son moment cinétique, d'où les gyroscopes. Mêmes règles que vehicle.cpp : rien n'alloue,
// et tout sinus passe par `revforge::portable`.

namespace revforge {

namespace {

using parts::approach;
using parts::clamp;
using parts::kStep;
constexpr double kPi = portable::kPi;
constexpr Vec3 kForward{1.0, 0.0, 0.0};
constexpr Vec3 kLeft{0.0, 1.0, 0.0};
constexpr Vec3 kUp{0.0, 0.0, 1.0};
constexpr int kFrontWheel = kFrontLeft;
constexpr int kRearWheel = kRearLeft;

/** De 0 à 1 entre `low` et `high`, sans angle. */
double smooth(double v, double low, double high) {
    const double t = clamp((v - low) / (high - low), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
double arcsin(double v) { return portable::asin(clamp(v, -1.0, 1.0)); }

// ── Le pneu ──
/** Ce que la ceinture ponte de part et d'autre du contact, face à sa longueur : comme dans les sons du châssis (supposé). */
constexpr double kBeltBridging = 1.5;
/**
 * Le relief sous la roue : sa moyenne sur la longueur qu'elle enveloppe, 2·√(r₀·Δz) à sa charge statique (Rill), et la part que ponte la ceinture. Lu
 * en un point, chaque vague d'un vibreur la décollait du sol, et la moto se couchait dès qu'elle y montait penchée.
 */
double envelopedRelief(const Relief& relief, double positionM, const TmeasySpec& tyre, double loadN) {
    if (relief.shape == ReliefShape::Flat) return 0.0;
    const double length = kBeltBridging * 2.0 * std::sqrt(tyre.radiusM * loadN / tyre.verticalNPerM);
    constexpr int kPoints = 9;
    double sum = 0.0;
    for (int i = 0; i < kPoints; ++i) sum += static_cast<double>(reliefHeightM(relief, positionM + length * (static_cast<double>(i) / (kPoints - 1) - 0.5)));
    return sum / kPoints;
}

// ── Le pilote ──
/** Son retour d'inclinaison (1/s², 1/s, 1/s³) : une boucle à 9 rad/s, plus vive que la moto qui tombe (4,5 rad/s), et son intégrale. */
constexpr double kLeanGain = 75.0;
constexpr double kLeanDamping = 16.0;
constexpr double kLeanIntegral = 60.0;
constexpr double kLeanIntegralMax = 4.0;
/** La part de la force de ses bras qu'il met à coucher la moto contre le gyroscope de sa roue avant. */
constexpr double kBarForRoll = 0.6;
/** Couché à la limite des pneus, il se relève quand même, à cette accélération (rad/s²). */
constexpr double kRiseLeast = 1.2;
/** La part de l'adhérence qu'il met à coucher la moto. */
constexpr double kLayShare = 0.6;
/** L'inclinaison où il est décalé autant qu'il le peut (rad). */
constexpr double kHangLean = 0.75;
/** La part de ce qu'il sait relever qu'il compte pour arrêter le mouvement. */
constexpr double kStopShare = 0.5;
/** Et celle qu'il garde pour retenir le guidon que le freinage braque, en virage. */
constexpr double kBarForBrake = 0.6;
/** À basse vitesse : sa vitesse de roulis, face au temps que la moto met à parcourir son empattement. */
constexpr double kFollowShare = 0.3;
/** Le bras qui tient le guidon à l'angle voulu : amortissement réduit. */
constexpr double kArmDamping = 0.8;
/** Le guidon tient la moto à partir de la première vitesse, tout à fait à la seconde ; le pied la porte jusqu'à la troisième, puis se relève (m/s).
 *  Les deux se recouvrent : entre les deux, ni l'un ni l'autre ne suffirait à moitié. */
constexpr double kBalanceMs = 0.8;
constexpr double kBalancedMs = 2.4;
constexpr double kFootDownMs = 2.2;
constexpr double kFootUpMs = 3.8;
/** Sous la première de ces vitesses, il tourne le guidon à l'angle du virage ; au-delà de la seconde, il commande la force du pneu avant (m/s). */
constexpr double kPathMs = 3.0;
constexpr double kForceMs = 5.0;
/** À l'arrêt, elle s'appuie de ce côté (rad), sur une jambe : raideur et amortissement du roulis tenu (1/s², 1/s). */
constexpr double kRestLean = 0.055;
constexpr double kFootGain = 60.0;
constexpr double kFootDamping = 14.0;
/** Roue avant en l'air, où il met son buste (m) selon l'inclinaison (rad), la place et la vitesse du buste. */
constexpr double kBodyLean = 4.0;
constexpr double kBodyPlace = 1.0;
constexpr double kBodySpeed = 0.5;
/** Et ce qu'il donne au guidon (rad) : la roue avant tourne encore, et la braquer du côté où la moto tombe la redresse, par son gyroscope.
 *  Selon l'inclinaison (rad) et sa vitesse (rad/s) ; cherchés pour tenir en roue arrière de 0 à 130 km/h, à 60 et à 120 pas par seconde. */
constexpr double kAirBar = 8.0;
constexpr double kAirBarRate = 2.6;
constexpr double kAirBarMost = 0.3;
/** L'inclinaison qu'il prend au plus, roue avant en l'air (rad) : au-delà, il la repose pour tourner. */
constexpr double kAirLean = 0.09;
/** Une roue avant qui tourne à peine ne redresse rien : entre ces deux vitesses, elle le fait de mieux en mieux ; à la troisième, il la lève
 *  haut. D'ici là, il lui laisse cette part de son poids, pour qu'elle se lance (m/s). */
constexpr double kSlowSpinMs = 2.0;
constexpr double kSpinMs = 6.0;
constexpr double kLiftMs = 9.0;
constexpr double kSpinUpLoad = 0.12;
/** La part de son poids qu'il laisse à la roue avant tant qu'il n'a pas l'inclinaison qu'il veut : une roue qui rase la route ne tourne rien.
 *  Entre ces deux écarts (rad) ; une fois penchée, il la reprend pour accélérer. */
constexpr double kTurnInLoad = 0.25;
constexpr double kTurnInFrom = 0.08;
constexpr double kTurnInFull = 0.25;
/** L'assiette à partir de laquelle il referme les gaz en douceur (rad). */
constexpr double kCarefulPitch = 0.12;
/** Tout cela ne vaut que presque droite (rad) : couchée, une roue avant qui s'allège un instant garde son cap. */
constexpr double kAirUpright = 0.3;
/** Au pas, la part du braquage qu'il demande : le reste lui sert à tenir l'équilibre. */
constexpr double kTightShare = 0.8;
/** Ce qu'il prend de l'adhérence latérale pour s'incliner, ce qu'il en prend au plus pour se rattraper, et ce qu'il laisse sous le repose-pied (rad). */
constexpr double kGripShare = 0.88;
constexpr double kGripSpare = 0.09;
constexpr double kGripLeast = 0.02;
/** Ce qu'il réserve au frein, serré à fond, de ce que tient un pneu : le reste le tient penché. */
constexpr double kTrailShare = 0.65;
constexpr double kGripMost = 0.99;
/** Le guidon qu'il rend quand la roue avant glisse (N·m par unité de dérive au-delà du sommet). */
constexpr double kSlideBar = 500.0;
/** La part d'inclinaison qu'il garde en réserve, lentement, et les vitesses où elle s'efface (m/s). */
constexpr double kSlowMargin = 0.2;
constexpr double kSlowMs = 7.0;
constexpr double kFastMs = 12.0;
constexpr double kPegMargin = 0.05;
/** L'aide en tangage (1/s², 1/s) : une roue qui se lève à 5,5 rad/s. */
constexpr double kPitchGain = 30.0;
constexpr double kPitchDamping = 10.0;
/** Penché au-delà de la première inclinaison, il ne lève plus la roue avant ; passé la seconde, il la garde au sol (rad), et l'assiette qu'il vise alors. */
constexpr double kLevelLean = 0.03;
constexpr double kCrookedLean = 0.09;
constexpr double kPlantedPitch = -0.02;
/** Les mêmes inclinaisons, son poids en arrière : tant de fois de plus. */
constexpr double kHeldLean = 1.4;
/** Il lève la roue avant, et la repose, au plus à cette allure (rad/s). */
constexpr double kRaiseRate = 2.0;
constexpr double kLowerRate = 0.6;
/** Au freinage, l'assiette qu'il vise penché : celle que donne la fourche enfoncée, roue arrière au sol (rad). */
constexpr double kPlantedDive = 0.05;
/** La marge que l'ABS garde, penché, sur l'adhérence que le virage demande. */
constexpr double kCornerMargin = 1.25;
/** La même marge, quand c'est la roue arrière qui pousse ou retient : elle part moins vite que l'avant. */
constexpr double kDriveMargin = 1.08;
/** Ce que la vitesse peut porter d'inclinaison, face à celle de la moto : il lâche les freins à la première valeur, les garde au-delà de la seconde. */
constexpr double kCarriedLeast = 1.1;
constexpr double kCarriedFull = 2.2;
/** Le filet de gaz qu'il remet, trop penché pour son allure, et les mêmes valeurs où il le donne entier, puis plus du tout. */
constexpr double kCarryGas = 0.35;
constexpr double kCarryLeast = 1.2;
constexpr double kCarryNone = 1.8;
constexpr double kCarryPerS = 4.0;
/** L'antipatinage de la moto : le glissement qu'il vise, en part de celui du sommet. */
constexpr double kSlipShare = 0.75;
/** Au freinage : le glissement de la roue arrière, en part de celui du sommet, qu'il laisse, et les gaz que le calculateur rouvre au plus. */
constexpr double kDragSlipShare = 0.6;
/** La poignée (1/s) : d'une butée à l'autre en un douzième de seconde, debout ; en deux tiers, penché. Supposé. */
constexpr double kWristPerS = 12.0;
constexpr double kWristLeantPerS = 1.5;
constexpr double kCarefulLean = 0.2;
constexpr double kMostCarefulLean = 0.7;
/** Le levier de frein, de même. */
constexpr double kLeverPerS = 12.0;
constexpr double kLeverLeantPerS = 2.0;
constexpr double kGentleLean = 0.1;
constexpr double kMostGentleLean = 0.5;
/** Ce que la roue arrière garde au moins de sa charge au plus fort du freinage (part de ce qui la lèverait). */
constexpr double kRearSpare = 0.08;
/** Roue arrière en l'air, la dérive (rad) où il commence à relâcher le frein, et celle où il l'a lâché. */
constexpr double kYawedFrom = 0.03;
constexpr double kYawedMost = 0.12;
/** Ce que pèse la vitesse de roulis dans la charge qu'il garde sur la roue arrière au freinage (s). */
constexpr double kRollPlanted = 0.3;
/** La roue avant reposée, le temps qu'il met à la croire (s). */
constexpr double kLandingS = 0.3;
constexpr double kSlipperOpenS = 0.010;
constexpr double kSlipperCloseS = 0.15;
/** Au-delà de ces angles depuis la route, il est par terre (rad) : 68° sur le côté, 80° en arrière, 62° par-dessus le guidon. */
constexpr double kFallLean = 1.187;
constexpr double kFallBack = 1.396;
constexpr double kFallOver = 1.082;
/** Un choc qui change d'autant la vitesse de la moto en un pas l'arrache de la selle (m/s ; supposé). */
constexpr double kFallBlowMs = 5.0;
/** En marche arrière, il pousse des pieds : sa force (N) et son pas (m/s). */
constexpr double kPaddleN = 160.0;
constexpr double kPaddleMs = 1.4;
/** Moteur au ralenti : il ne fait que pousser. */
constexpr double kPaddleGas = 0.1;

// ── La carcasse au sol, pour le châssis de référence : un ressort amorti et un frottement de métal et de plastique (supposés) ──
constexpr double kHullNPerM = 70000.0;
constexpr double kHullNsPerM = 1800.0;
constexpr double kHullFriction = 0.45;

}  // namespace

/** Ce que le pilote voit, en début de sous-pas. */
struct Vehicle::RiderView {
    Vec3 up;           // la verticale (monde)
    Vec3 com;          // le centre de gravité de l'ensemble (monde)
    double massKg = 0.0;
    double g = 9.81;
    double speed = 0.0;  // en avant, à l'horizontale (m/s)
    const Contact* front = nullptr;
    const Contact* rear = nullptr;
    Vec3 frontAt, rearAt;  // les points de contact (monde)
    double spinPerMs = 0.0;  // le moment cinétique des roues, par m/s
    double steerNm = 0.0;    // ce que la route et les gyroscopes mettent autour du pivot (N·m)…
    double frontMs = 0.0;   // ce que déroule la roue avant, en l'air comme au sol (m/s)
    double steerPerN = 0.0;  // …et la part de chaque newton latéral du pneu avant : la chasse (m)
    double steerPerBrakeN = 0.0;  // ce que chaque newton de freinage braque la roue avant penchée (m)
};

struct Vehicle::RiderAction {
    double barNm = 0.0;
    double footN = 0.0;
    double throttle = 0.0;
    double brake = 0.0;
    double frontShare = 1.0;  // la part de la pression qu'il garde à l'avant, à l'arrière
    double rearShare = 1.0;
    Vec3 upper;               // où il veut son buste
    double upperRate = 6.5;
};

void Vehicle::configureMotorcycle() {
    const Vec3 slide[2] = {{-portable::sin(spec_.moto.rake), 0.0, portable::cos(spec_.moto.rake)}, kUp};
    double m[6][6] = {};
    m[0][0] = m[1][1] = m[2][2] = spec_.sprungKg;
    m[3][3] = spec_.inertia.x;
    m[4][4] = spec_.inertia.y;
    m[5][5] = spec_.inertia.z;
    for (int i = 0; i < kWheels; ++i) {
        const AxleSpec& a = spec_.axle(i);
        zStatic_[i] = a.tyre.radiusM - a.staticLoadN / a.tyre.verticalNPerM - spec_.sprungCgHeightM;
        corners_[static_cast<std::size_t>(i)].z = zStatic_[i];
    }
    // Le même système que celui d'une voiture (vehicle.cpp), pour deux roues : chacune coulisse le long de son axe, la fourche ou la verticale, et
    // suit le cadre dans les deux autres directions. P = 1 − e·eᵀ.
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& a = k == 0 ? spec_.front : spec_.rear;
        const double mu = a.unsprungKg;
        const double e[3] = {slide[k].x, slide[k].y, slide[k].z};
        const double c[3] = {a.xM, 0.0, zStatic_[2 * k]};
        const double cx[3][3] = {{0.0, -c[2], c[1]}, {c[2], 0.0, -c[0]}, {-c[1], c[0], 0.0}};
        double p[3][3], pcx[3][3];
        for (int r = 0; r < 3; ++r)
            for (int j = 0; j < 3; ++j) p[r][j] = (r == j ? 1.0 : 0.0) - e[r] * e[j];
        for (int r = 0; r < 3; ++r) {
            for (int j = 0; j < 3; ++j) {
                pcx[r][j] = 0.0;
                for (int n = 0; n < 3; ++n) pcx[r][j] += p[r][n] * cx[n][j];
            }
        }
        for (int r = 0; r < 3; ++r) {
            for (int j = 0; j < 3; ++j) {
                m[r][j] += mu * p[r][j];
                m[r][3 + j] -= mu * pcx[r][j];
                m[3 + j][r] -= mu * pcx[r][j];
                double b = 0.0;
                for (int n = 0; n < 3; ++n) b += cx[r][n] * pcx[n][j];
                m[3 + r][3 + j] -= mu * b;
            }
        }
    }
    parts::factor6(m, chol_);
    place(RigidState{{0.0, 0.0, spec_.sprungCgHeightM}, Quat{}, {}, {}});
}

void Vehicle::placeRider() {
    const double shift = bike_.shift;
    bike_ = Bike{};
    bike_.shift = shift;
    bike_.road = rotate(body_.orientation, kUp);
    bike_.leanRef = bike_.out.lean = arcsin(-rotate(body_.orientation, kLeft).z);
    bike_.crankRadS = model_.rpm() * kPi / 30.0;
}

void Vehicle::setRiderShift(double shift) { bike_.shift = clamp(shift, -1.0, 1.0); }

void Vehicle::feelBlow(const RigidState& body) {
    // L'hôte a changé la vitesse de la moto entre deux pas : un choc. Fort, le pilote ne reste pas dessus.
    const Vec3 blow = body.velocity - out_.end.velocity;
    if (dot(blow, blow) > kFallBlowMs * kFallBlowMs) bike_.out.fallen = true;
}

double Vehicle::leanLimit() const {
    return std::fmin(portable::atan(std::fmax(kGripShare * bike_.grip - kGripSpare, kGripLeast)), spec_.moto.clearance - kPegMargin);
}

Vec3 Vehicle::bikeWheel(bool front) const {
    if (!front) return {spec_.rear.xM, 0.0, corners_[kRearWheel].z};
    // L'axe de la roue est devant le pivot, du déport : le guidon tourné, il passe de l'autre côté.
    const MotorcycleSpec& m = spec_.moto;
    const double s = portable::sin(m.rake), c = portable::cos(m.rake);
    const Vec3 pivot{-s, 0.0, c}, ahead{c, 0.0, s};
    const double travel = corners_[kFrontWheel].z - zStatic_[kFrontWheel];
    const double turn = portable::cos(bike_.steer) - 1.0;
    return Vec3{spec_.front.xM, 0.0, zStatic_[kFrontWheel]} + pivot * travel + (ahead * turn + kLeft * portable::sin(bike_.steer)) * m.forkOffsetM;
}

void Vehicle::ride(const VehicleControls& asked, const RiderView& view, RiderAction& act) {
    const MotorcycleSpec& m = spec_.moto;
    Bike& b = bike_;
    RiderState& s = b.out;
    const Quat q = body_.orientation;
    const Vec3 ahead = rotate(q, kForward), side = rotate(q, kLeft), spin = rotate(q, omegaBody_);
    const Vec3 up = view.up;
    const Vec3 forward = normalized(ahead - up * dot(ahead, up));
    const Vec3 left = cross(up, forward);
    const bool frontOn = view.front->contact_, rearOn = view.rear->contact_;

    // ── Ce qu'il sent : la route sous lui, son inclinaison, son assiette ──
    if (frontOn || rearOn) {
        Vec3 n{};
        if (frontOn) n += view.front->n;
        if (rearOn) n += view.rear->n;
        b.road += (normalized(n) - b.road) * (kStep / 0.05);
        b.road = normalized(b.road);
        // L'adhérence en travers : le plus petit des deux sommets, rapporté à sa charge.
        double grip = 10.0;
        for (const Contact* c : {view.front, view.rear}) {
            if (c->contact_ && c->load > 50.0) grip = std::fmin(grip, c->tyre.steady.peakY / c->load);
        }
        // Il l'apprend en un septième de seconde ; posé sur la route, il la connaît.
        if (grip < 10.0) b.grip += (grip - b.grip) * (b.ridingS < 0.05 ? 1.0 : kStep / 0.15);
        b.ridingS += kStep;
    }
    const double sinSide = dot(side, up);
    s.lean = arcsin(-sinSide);
    const double cosLean = std::fmax(portable::cos(s.lean), 0.15);
    const double leanRate = -dot(cross(spin, side), up) / cosLean;
    const double bank = arcsin(dot(b.road, left));
    const double relative = arcsin(-dot(side, b.road));
    s.pitch = arcsin(dot(ahead, b.road));
    const double pitchRate = dot(cross(spin, ahead), b.road) / std::fmax(portable::cos(s.pitch), 0.15);
    // À l'envers, l'arc sinus ne le voit plus : c'est le haut de la caisse qui le dit.
    const bool upside = dot(rotate(q, kUp), b.road) < 0.0;
    if (std::fabs(relative) > kFallLean || s.pitch > kFallBack || s.pitch < -kFallOver || upside) s.fallen = true;

    act.throttle = clamp(asked.throttle, 0.0, 1.0);
    act.brake = clamp(asked.brake, 0.0, 1.0);
    act.upperRate = m.bodyRate;
    s.wheelieHeld = s.stoppieHeld = false;
    if (s.fallen) {
        act.throttle = act.brake = b.wrist = b.lever = 0.0;
        model_.setRiderForceN(0.0);
        s.barNm = s.foot = s.leanTarget = 0.0;
        return;
    }

    // Sa main droite : penché, il ouvre et referme en douceur. Refermée d'un coup à 45°, la poignée ferait passer la roue arrière de la poussée au
    // frein moteur, et elle partirait.
    if (aids_.tractionBrakes) {
        // Roue avant en l'air, il referme plus doucement encore, pour la reposer au lieu de la laisser s'écraser ; s'il freine, il coupe.
        const double lowering = asked.brake < 0.05 ? smooth(s.pitch, kCarefulPitch, 2.0 * kCarefulPitch) : 0.0;
        const double care = std::fmax(smooth(std::fabs(relative), kCarefulLean, kMostCarefulLean), lowering);
        const double quickest = kWristPerS + care * (kWristLeantPerS - kWristPerS);
        b.wrist += clamp(act.throttle - b.wrist, -quickest * kStep, quickest * kStep);
        act.throttle = b.wrist;
    } else {
        b.wrist = act.throttle;
    }
    if (aids_.abs && spec_.brakes.abs) {
        // Le levier aussi : penché, un pneu avant qu'on charge d'un coup de freinage perd ce qui tient le virage.
        const double care = smooth(std::fabs(relative), kGentleLean, kMostGentleLean);
        const double quickest = kLeverPerS + care * (kLeverLeantPerS - kLeverPerS);
        b.lever += clamp(act.brake - b.lever, -kLeverPerS * kStep, quickest * kStep);
        act.brake = b.lever;
    } else {
        b.lever = act.brake;
    }

    // ── La demande : une inclinaison. Au pas, une moto ne se couche pas : la même demande tourne le guidon ──
    const double v = view.speed, v2 = v * v;
    // Le frein prend sa part du pneu : plus il freine, moins il peut pencher.
    const double shared = kTrailShare * clamp(asked.brake, 0.0, 1.0);
    b.trail += (std::sqrt(1.0 - shared * shared) - b.trail) * (kStep / 0.12);
    // Lentement, la roue arrière met un quart de seconde à suivre l'avant : il garde de quoi se relever à temps.
    const double slowly = 1.0 - kSlowMargin * (1.0 - smooth(v, kSlowMs, kFastMs));
    const double limit = std::fmin(portable::atan(portable::tan(leanLimit()) * b.trail * slowly), leanLimit());
    const double wanted = clamp(asked.steeringWheelRad, -limit, limit);
    const double cr = portable::cos(m.rake);
    const double wheelbase = spec_.wheelbaseM;
    const double tightest = portable::tan(m.maxSteer) * cr / wheelbase;  // la courbure, guidon en butée (1/m)
    const double full = portable::tan(limit);
    const double turning = kTightShare * tightest * v2 / view.g;  // la tangente de l'inclinaison que tient le guidon presque en butée
    const double slow = clamp(turning / full, 0.0, 1.0);
    double target = portable::atan(portable::tan(wanted) * slow);
    target = clamp(target, bank - limit, bank + limit);
    const double toLean = std::fabs(target - s.lean);
    const double balance = smooth(v, kBalanceMs, kBalancedMs);
    // Roue avant en l'air, elle ne tourne qu'un peu, en penchant à peine : pour prendre un virage, il la repose d'abord (plus bas).
    const double light = (1.0 - smooth(view.front->load, 60.0, 400.0)) * balance;
    // Reposée, elle met un instant à reprendre sa charge avant qu'il ne la couche.
    b.landing = std::fmax(light, b.landing - kStep / kLandingS);
    const double nearUpright = 1.0 - smooth(std::fabs(relative), kAirUpright, 2.0 * kAirUpright);
    target += b.landing * nearUpright * (clamp(target, bank - kAirLean, bank + kAirLean) - target);
    // À l'arrêt, sur un pied : du côté où elle penche déjà. Prêt à partir, il la redresse.
    if (std::fabs(s.lean) > 0.02) b.footSide = s.lean > 0.0 ? 1.0 : -1.0;
    target += (1.0 - balance) * (b.footSide * kRestLean * (1.0 - smooth(act.throttle, 0.05, 0.3)) - target);
    s.leanTarget = target;
    // Il y va à son allure, sans à-coup.
    // Vite, la roue avant est un gyroscope : la coucher demande au guidon son moment cinétique fois la vitesse de roulis, et ses bras ont une limite.
    const double rate = m.leanRate;
    const double gyro = m.wheelInertiaFront * std::fmax(v, 1.0) / spec_.wheelRadiusM;
    // Au pas, c'est la roue arrière qui met un empattement à suivre l'avant : il n'enchaîne pas plus vite qu'elle.
    const double rollMost = std::fmin(std::fmin(m.maxRollRate, kBarForRoll * m.barMaxNm / gyro), kFollowShare * std::fmax(v, 1.0) / wheelbase);
    const double accelMost = m.maxRollAccel * rollMost / m.maxRollRate;
    // Et pour se relever il faut tourner plus fort encore que l'inclinaison ne le demande : ce que les pneus ont en réserve en décide.
    const double height = std::fmax(spec_.cgHeightM * cosLean, 0.2);
    const double perG = view.g * view.massKg * height / (spec_.inertia.x + view.massKg * spec_.cgHeightM * spec_.cgHeightM);
    const double leant = std::fabs(portable::tan(relative));
    const double riseMost = std::fmin(std::fmax((kGripMost * b.grip - leant) * perG, kRiseLeast * std::fmin(b.grip, 1.0)), accelMost);
    // La coucher demande aussi au pneu : la moto sort d'abord de sous elle-même.
    const double layMost = std::fmin(kLayShare * (b.grip + leant) * perG, accelMost);
    const double refAccel = clamp(rate * rate * (target - b.leanRef) - 2.0 * rate * b.leanRefRate, relative > 0.0 ? -riseMost : -layMost, relative > 0.0 ? layMost : riseMost);
    // Et il ne la couche pas plus vite qu'il ne saura l'arrêter : sur un sol glissant, une moto lancée dépasse son inclinaison, et ne revient pas.
    const double remaining = target - b.leanRef;
    const double stoppable = remaining * relative > 0.0 ? std::fmin(rollMost, std::sqrt(2.0 * kStopShare * riseMost * std::fabs(remaining)) + 0.01) : rollMost;
    b.leanRefRate = clamp(b.leanRefRate + refAccel * kStep, -stoppable, stoppable);
    b.leanRef += b.leanRefRate * kStep;
    // Ce qu'il n'arrive pas à suivre, il ne le demande plus.
    b.leanRef += clamp(s.lean - b.leanRef, -1.0, 1.0) * (kStep / 0.35);
    const double error = b.leanRef - s.lean;
    if (frontOn && balance > 0.5) b.leanIntegral = clamp(b.leanIntegral + kLeanIntegral * error * kStep, -kLeanIntegralMax, kLeanIntegralMax);
    else b.leanIntegral = approach(b.leanIntegral, 0.0, 8.0 * kStep);
    const double rolling = refAccel + kLeanDamping * (b.leanRefRate - leanRate) + kLeanGain * error + b.leanIntegral;

    // ── Le guidon : la moto se couche si elle tourne moins que son poids ne le demande, et se redresse si elle tourne plus ──
    // m·g·y − a·(m·z + H/v) = J·φ̈, y et z le centre de gravité vu de la ligne des contacts, H le moment cinétique des roues.
    Vec3 base = rearOn || !frontOn ? view.rearAt : view.frontAt;
    if (frontOn && rearOn) {
        const double span = dot(view.frontAt - view.rearAt, forward);
        const double share = span > 0.1 ? clamp(dot(view.com - view.rearAt, forward) / span, 0.0, 1.0) : 0.5;
        base = view.rearAt + (view.frontAt - view.rearAt) * share;
    }
    const double y = dot(view.com - base, left);
    const double z = std::fmax(dot(view.com - base, up), 0.2);
    const double inertia = spec_.inertia.x + view.massKg * (y * y + z * z);
    const double held = 1.1 * b.grip * view.g;
    double turn = (view.massKg * view.g * y - inertia * rolling) / (view.massKg * z + view.spinPerMs);
    turn = clamp(turn, -held, held);
    const auto barOf = [&](double ground) { return clamp(portable::atan(portable::tan(ground) * cosLean / cr), -m.maxSteer, m.maxSteer); };
    // Au pas, le chemin suffit : l'angle du virage. La roue avant se décale avant que la moto ne tourne, il l'anticipe d'autant.
    const double lead = -spec_.rear.xM / std::fmax(v, 1.0);
    const double path = barOf(portable::atan(wheelbase * turn / std::fmax(v2, 1.0)));
    b.steerWanted += (path - b.steerWanted) * (kStep / (lead + kStep));
    // Roue avant en l'air, il s'équilibre au guidon : le gyroscope de la roue pousse la moto de l'autre côté. Droite, il le tient droit, et la roue
    // se repose dans l'axe.
    const double fromPath = barOf(portable::atan(wheelbase * portable::tan(wanted) / full * std::fmin(kTightShare * tightest, view.g * full / std::fmax(v2, 0.01))));
    const double inAir = smooth(std::fabs(view.frontMs), kSlowSpinMs, kSpinMs) * clamp(kAirBar * (s.lean - target) + kAirBarRate * leanRate, -kAirBarMost, kAirBarMost);
    const double angle = (fromPath + balance * (b.steerWanted - fromPath)) * (1.0 - light) + light * nearUpright * inAir;
    // Ses bras mènent le guidon à cet angle, contre ce que la route y rend, tel qu'il le sent.
    b.feelNm += (view.steerNm - b.feelNm) * (kStep / m.armFeelS);
    const double arm = m.armRate;
    double bar = m.steerInertia * (arm * arm * (angle - b.steer) - 2.0 * kArmDamping * arm * b.steerRate) - b.feelNm;
    // Plus vite, il ne pense plus à un angle : il appuie, et la chasse fait de son couple la force du pneu avant. Il demande celle que l'arrière
    // ne donne pas encore, et compense tout le reste de ce qu'il sent au guidon.
    const double quick = frontOn ? smooth(v, kPathMs, kForceMs) * (1.0 - light) : 0.0;
    if (quick > 0.0) {
        const Contact& f = *view.front;
        const Contact& a = *view.rear;
        const double fromRear = rearOn ? a.tyre.forceY * dot(a.ey, left) + a.load * dot(a.n, left) : 0.0;
        const double most = kGripMost * f.tyre.steady.peakY;
        const double force = clamp((view.massKg * turn - fromRear - f.load * dot(f.n, left)) / std::fmax(dot(f.ey, left), 0.2), -most, most);
        // Ce reste, il ne le sent pas dans l'instant : compensé sans retard, le guidon n'aurait plus d'appui et se mettrait à battre, à 9 Hz.
        b.restNm += (view.steerNm - view.steerPerN * f.tyre.forceY - b.restNm) * (kStep / m.armSettleS);
        // Moins la roue avant porte, moins elle répond : il appuie d'autant plus.
        const double lever = clamp(spec_.front.staticLoadN / std::fmax(f.load, 1.0), 1.0, 4.0);
        const double push = -b.restNm - view.steerPerN * (f.tyre.forceY + lever * (force - f.tyre.forceY)) - m.armDamping * b.steerRate;
        // Au-delà de son sommet, le pneu avant ne donne plus rien de plus : il rend l'angle au lieu de braquer encore.
        const double beyond = std::fmax(std::fabs(f.tyre.sy) - tmeasyPoints(spec_.front.tyre, true, f.load, f.lambda).peakSlip, 0.0);
        const double back = -kSlideBar * std::fmin(beyond, 0.35) * (f.tyre.forceY > 0.0 ? 1.0 : -1.0);
        bar += quick * (push + back - bar);
    }
    act.barNm = clamp(bar, -m.barMaxNm, m.barMaxNm);
    s.barNm = act.barNm;

    // ── Le pied à terre ──
    const double down = 1.0 - smooth(std::fabs(v), kFootDownMs, kFootUpMs);
    if (down > 0.0 && (frontOn || rearOn)) {
        const double hold = inertia * (kFootGain * (target - s.lean) - kFootDamping * leanRate);
        // Le pied ne fait que pousser, du côté où la moto s'appuie : il retient ce que la pesanteur et le virage ne tiennent pas.
        const double lift = view.massKg * view.g * y - hold;
        // L'autre pied la fait pencher du bon côté, sans forcer.
        act.footN = clamp(b.footSide * lift / m.footM, -0.2 * down * m.footMaxN, down * m.footMaxN);
    }
    s.foot = approach(s.foot, down > 0.35 ? b.footSide : 0.0, 5.0 * kStep);

    // Il se décale autant que la moto penche : sur un sol glissant, où elle penche peu, son poids de côté coûterait l'adhérence qui manque.
    // ── Son buste : dans le virage, en avant à l'accélération, en arrière au freinage, couché sur le réservoir à grande vitesse ──
    const double lateral = clamp((target - bank) / kHangLean, -1.0, 1.0);
    act.upper.y = m.hangM * clamp(lateral, -1.0, 1.0) * balance;
    // Roue avant en l'air, il s'équilibre aussi de son poids, sans hâte : chaque geste pousse d'abord la moto de l'autre côté.
    if (light > 0.0) {
        const double back = -(kBodyLean * (s.lean - target) + kBodyPlace * b.upper.y + kBodySpeed * b.upperRate.y);
        act.upper.y += light * (clamp(back, -1.4 * m.hangM, 1.4 * m.hangM) - act.upper.y);
    }
    const double braking = act.brake * smooth(v, 2.0, 8.0);
    act.upper.x = m.slideM * clamp(0.6 * act.throttle - 0.8 * braking - b.shift, -1.0, 1.0);
    const bool tucking = v > 33.0 && act.throttle > 0.5 && braking < 0.05 && std::fabs(relative) < 0.35 && b.shift <= 0.0;
    s.tuck += ((tucking ? 1.0 : 0.0) - s.tuck) * (kStep / 0.45);
    act.upper.z = -0.12 * s.tuck + 0.05 * braking;

    // Ce que le virage laisse au pneu pour pousser ou freiner (0 à 1) : ce que l'inclinaison lui demande, même s'il ne le donne pas encore.
    const double leaning = std::fabs(portable::tan(relative));
    const auto spare = [leaning](const Contact& c, double margin) {
        const double top = c.tyre.steady.peakY;
        const double across = top > 0.0 ? clamp(std::fmax(std::fabs(c.tyre.forceY), margin * leaning * c.load) / top, 0.0, 0.98) : 0.0;
        return std::sqrt(1.0 - across * across);
    };

    // ── Sa main droite : ce que la roue arrière peut pousser sans que la moto se retourne ──
    const double inf = std::numeric_limits<double>::infinity();
    const double crooked = smooth(std::fabs(relative), kLevelLean, kCrookedLean);
    const Vec3 along = normalized(ahead - b.road * dot(ahead, b.road));
    const double weight = view.massKg * view.g * dot(up, b.road);
    double limitN = inf;
    // Trop penché pour son allure, au pas, elle ne se relèverait plus : il remet un filet de gaz, et la vitesse la redresse.
    const double sinking = turning / std::fmax(leaning, 1e-3);
    const double carrying = aids_.stability && !model_.reversing() && v > kFootDownMs ? crooked * (1.0 - smooth(sinking, kCarryLeast, kCarryNone)) : 0.0;
    b.carry += clamp(carrying - b.carry, -kCarryPerS * kStep, kCarryPerS * kStep);
    act.throttle = std::fmax(act.throttle, kCarryGas * b.carry);
    if (rearOn && aids_.stability) {
        const double l = dot(view.com - view.rearAt, along), h = std::fmax(dot(view.com - view.rearAt, b.road), 0.2);
        const double about = spec_.inertia.y + view.massKg * (l * l + h * h);
        // La roue avant garde le poids qu'il lui faut pour tenir sa part du virage.
        // Et de quoi se lancer : il ne la lève haut qu'une fois qu'elle tourne, car c'est elle qui le tient d'aplomb.
        const double spun = smooth(std::fabs(view.frontMs), kSpinMs, kLiftMs);
        // Et pour se coucher, de quoi tourner.
        const double kept = (1.0 - std::fmin(leaning / std::fmax(b.grip, 0.05), 1.0)) * (1.0 - kSpinUpLoad * (1.0 - spun)) * (1.0 - kTurnInLoad * smooth(toLean, kTurnInFrom, kTurnInFull));
        // Son poids en arrière, il la tient sur la roue arrière plus penchée : c'est voulu.
        const double wide = 1.0 + kHeldLean * std::fmax(b.shift, 0.0);
        const double crooked = smooth(std::fabs(relative), kLevelLean * wide, kCrookedLean * wide);
        const double level = b.shift > 0.0 ? m.wheelieAngle + b.shift * (m.wheelieHeld - m.wheelieAngle) : m.wheelieAngle * (1.0 + b.shift);
        // Roue avant en l'air, il n'a plus de guidon : penché, il la repose.
        const double turnIn = smooth(std::fabs(wanted), kAirLean, 3.0 * kAirLean);
        const double released = 1.0 - smooth(asked.throttle, 0.05, 0.3);
        const double allowed = level + std::fmax(std::fmax(crooked, turnIn), std::fmax(1.0 - spun, released)) * (kPlantedPitch - level);
        // Il l'y amène : lâchée d'un coup, la roue avant s'écraserait, et la moto rebondirait de travers.
        b.pitchAim += clamp(allowed - b.pitchAim, -kLowerRate * kStep, kRaiseRate * kStep);
        // Les trois quarts de l'angle visé servent de marge : la roue monte sans qu'il coupe, puis il la tient.
        limitN = std::fmax((weight * l * kept + about * (kPitchGain * (b.pitchAim - s.pitch) - kPitchDamping * pitchRate)) / h, 0.0);
        s.wheelieHeld = s.pitch > 0.5 * allowed && s.pitch > 0.03;
    }
    if (rearOn && aids_.tractionBrakes) {
        const TmeasySteady& t = view.rear->tyre.steady;
        const double room = t.peakX * spare(*view.rear, kDriveMargin);
        // Le glissement combiné, face à celui du sommet : au-delà de la part visée, il rend la main.
        const double slip = view.rear->tyre.sx > 0.0 ? t.slip : 0.0;
        const double peak = tmeasyPoints(spec_.rear.tyre, false, view.rear->load, view.rear->lambda).peakSlip;
        limitN = std::fmin(limitN, room * clamp(1.0 + 2.0 * (kSlipShare - slip / std::fmax(2.0 * peak, 1e-3) * 2.0), 0.0, 1.1));
    }
    if (model_.reversing()) {
        // Une sportive n'a pas de marche arrière : il pousse des pieds.
        limitN = std::fmin(limitN, kPaddleN * clamp((v + kPaddleMs) / 0.5, 0.0, 1.0));
        act.throttle = std::fmin(act.throttle, kPaddleGas);
    }
    model_.setRiderForceN(limitN);

    // ── Sa main gauche et son pied droit : les freins ──
    // Une roue avant en l'air ne se freine pas : bloquée, elle se reposerait sans rien tenir.
    if (!frontOn && aids_.abs && spec_.brakes.abs) act.frontShare = 0.0;
    if (frontOn && aids_.stability && act.brake > 0.0 && v > 1.0) {
        const double l = dot(view.frontAt - view.com, along), h = std::fmax(dot(view.com - view.frontAt, b.road), 0.2);
        const double about = spec_.inertia.y + view.massKg * (l * l + h * h);
        // Il ne lève la roue arrière que le poids en avant, et droit. Autrement elle garde un peu de charge : en l'air, plus rien n'empêche la moto de
        // tourner autour de sa roue avant.
        const double lifting = std::fmax(-b.shift, 0.0) * (1.0 - crooked);
        const double allowed = kPlantedDive + lifting * (3.0 * m.stoppieAngle - kPlantedDive);
        // Penchée, ou en train de se coucher, elle a besoin de ses deux roues : l'arrière garde sa part du poids. Levée, elle retomberait de travers.
        const double needed = std::fmax(std::fmax(leaning, std::fabs(portable::tan(target - bank))), kRollPlanted * std::fabs(leanRate));
        const double kept = 1.0 - std::fmax(std::fmin(needed / std::fmax(b.grip, 0.05), 1.0), kRearSpare * (1.0 - lifting));
        const double most = std::fmax((weight * l * kept + about * (kPitchGain * (allowed + s.pitch) + kPitchDamping * pitchRate)) / h, 0.0);
        // De travers, il relâche : la roue arrière reposée ramène la moto dans l'axe.
        const double across = std::fabs(portable::atan2(dot(body_.velocity, left), std::fmax(v, 1.0)));
        const double straight = rearOn ? 1.0 : 1.0 - smooth(across, kYawedFrom, kYawedMost);
        act.frontShare = std::fmin(act.frontShare, straight * most * spec_.wheelRadiusM / spec_.front.brakeMaxNm);
        s.stoppieHeld = s.pitch < -0.5 * allowed;
    }
    if (aids_.abs && spec_.brakes.abs) {
        // L'ABS sur l'angle : ce que le virage prend au pneu, le frein ne l'a plus.
        for (int k = 0; k < 2; ++k) {
            const Contact& c = k == 0 ? *view.front : *view.rear;
            const AxleSpec& axle = k == 0 ? spec_.front : spec_.rear;
            if (!c.contact_ || c.tyre.steady.peakY <= 0.0) continue;
            const double left = spare(c, kCornerMargin);
            const double room = c.tyre.steady.peakX * left * spec_.wheelRadiusM / axle.brakeMaxNm;
            double& share = k == 0 ? act.frontShare : act.rearShare;
            if (left < 0.99) share = std::fmin(share, room);
            // Penchée, la roue avant touche à côté de son plan : le freinage la braque, et ses bras doivent la retenir.
            if (k == 0 && view.steerPerBrakeN > 1e-3) share = std::fmin(share, kBarForBrake * m.barMaxNm / view.steerPerBrakeN * spec_.wheelRadiusM / axle.brakeMaxNm);
        }
    }
    if (aids_.stability && crooked > 0.0) {
        // Penchée, une moto qui s'arrête tombe : il relâche avant que la vitesse ne suffise plus à la porter, la redresse, puis reprend.
        const double lean = std::fmax(std::fabs(portable::tan(relative)), 1e-3);
        const double carried = 1.0 - crooked * (1.0 - smooth(turning / lean, kCarriedLeast, kCarriedFull));
        act.frontShare *= carried;
        act.rearShare *= carried;
    }
    if (rearOn && aids_.tractionBrakes && v > kFootUpMs) {
        // La roue arrière, délestée ou sur un sol glissant, ne porte même plus le frein moteur : il lâche le frein arrière, puis l'embrayage à glissement
        // s'ouvre, et elle roule.
        const double peak = tmeasyPoints(spec_.rear.tyre, false, view.rear->load, view.rear->lambda).peakSlip;
        // Ce que le virage prend au pneu, le frein moteur ne l'a plus.
        const double over = clamp(-view.rear->tyre.sx / std::fmax(peak * spare(*view.rear, kDriveMargin), 1e-3) - kDragSlipShare, 0.0, 2.0);
        act.rearShare = std::fmin(act.rearShare, std::fmax(1.0 - 2.0 * over, 0.0));
        const double open = clamp(2.5 * over, 0.0, 1.0);
        b.dragCut += (open - b.dragCut) * (kStep / (open > b.dragCut ? kSlipperOpenS : kSlipperCloseS));
    } else if (aids_.tractionBrakes && !rearOn && v > kFootUpMs) {
        // En l'air, elle continue de tourner : bloquée, elle retomberait de travers.
        act.rearShare = 0.0;
        b.dragCut += (1.0 - b.dragCut) * (kStep / kSlipperOpenS);
    } else {
        b.dragCut = 0.0;
    }
}

void Vehicle::substepMotorcycle(const VehicleControls& controls, const Vec3& gravity, const Terrain* ground) {
    clock_ += kStep;
    const MotorcycleSpec& m = spec_.moto;
    Bike& b = bike_;
    const Quat q = body_.orientation;
    const Vec3 w = omegaBody_;
    const double r = spec_.wheelRadiusM;
    const Vec3 gBody = unrotate(q, gravity);
    const Vec3 vBody = unrotate(q, body_.velocity);
    const Driveline& line = model_.drivelineState();

    // ── La géométrie : l'axe du pivot, les deux roues, leurs axes et ce qui les porte ──
    const double sr = portable::sin(m.rake), cr = portable::cos(m.rake);
    const double sd = portable::sin(b.steer), cd = portable::cos(b.steer);
    const Vec3 pivot{-sr, 0.0, cr}, ahead{cr, 0.0, sr};
    const Vec3 slide[2] = {pivot, kUp};
    const Vec3 center[2] = {bikeWheel(true), bikeWheel(false)};
    const Vec3 axleOf[2] = {kLeft * cd - ahead * sd, kLeft};
    const Vec3 swing = (kLeft * cd - ahead * sd) * (m.forkOffsetM * b.steerRate);
    const Vec3 centerRate[2] = {pivot * corners_[kFrontWheel].zRate + swing, kUp * corners_[kRearWheel].zRate};
    const Vec3 carrier[2] = {w + pivot * b.steerRate, w};
    /** Un point de l'axe du pivot : là où il passe à la hauteur de l'axe de la roue. */
    const Vec3 onPivot = Vec3{spec_.front.xM, 0.0, zStatic_[kFrontWheel]} - ahead * m.forkOffsetM;

    // ── Chaque roue : son sol, son pneu rond ──
    std::array<Contact, kWheels> work{};
    std::array<double, kWheels> sx{}, vx{};
    double rolling[2] = {r, r};
    for (int k = 0; k < 2; ++k) {
        const int i = 2 * k;
        const std::size_t at = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        Corner& c = corners_[at];
        Contact& wk = work[at];
        wk.center = center[k];
        wk.axle = axleOf[k];
        const Vec3 centerWorld = body_.position + rotate(q, center[k]);
        const Vec3 axleWorld = rotate(q, wk.axle);
        Plane& plane = planes_[at];
        if (ground != nullptr) {
            const Vec3 origin = body_.position + rotate(q, attachment(i));
            const GroundContact g = ground->probe(origin, rotate(q, {0.0, 0.0, -1.0}), rayLength());
            plane.hit = g.hit;
            plane.point = g.point;
            plane.normal = normalized(g.normal);
            plane.velocity = g.velocity;
            plane.surface = g.surface;
            plane.grip = g.grip;
        }
        const SurfaceSpec& surface = surfaceSpec(plane.surface);
        wk.relief = plane.hit ? envelopedRelief(reliefOf(plane.surface), c.relief, axle.tyre, axle.staticLoadN) : 0.0;
        const Vec3 n = plane.normal;
        wk.n = n;
        // Un tore : l'âme du pneu, un cercle dans le plan de la roue, et la bande de roulement autour, de rayon `crown`. Le point bas du cercle
        // porte la bande : penchée, la roue s'appuie sur son flanc, à `crown`·sin φ de son plan, et elle roule sur un rayon plus court.
        const double crown = k == 0 ? m.crownFrontM : m.crownRearM;
        const double an = dot(axleWorld, n);
        const double across = std::sqrt(std::fmax(1.0 - an * an, 0.0));
        const Vec3 down = across > 1e-3 ? (axleWorld * an - n) * (1.0 / across) : rotate(q, {0.0, 0.0, -1.0});
        const Vec3 core = down * (axle.tyre.radiusM - crown);
        const double height = plane.hit ? dot(centerWorld + core - plane.point, n) - wk.relief : 1e9;
        const double deflection = crown - height;
        wk.contact_ = plane.hit && deflection > 0.0 && deflection < 3.0 * crown;
        rolling[k] = r - crown * (1.0 - across);
        wk.camber = -arcsin(an);
        wk.ex = normalized(cross(axleWorld, n));
        wk.ey = cross(n, wk.ex);
        const Vec3 reach = core - n * (height < 1e8 ? height : crown);
        wk.contact = center[k] + unrotate(q, reach);
        const Vec3 turning = rotate(q, carrier[k]);
        const Vec3 vCenter = body_.velocity + rotate(q, cross(w, center[k]) + centerRate[k]) - plane.velocity;
        const Vec3 rel = vCenter + cross(turning, reach);
        const double sinking = dot(vCenter + cross(turning, core), n);
        wk.load = wk.contact_ ? std::fmax(axle.tyre.verticalNPerM * deflection - axle.tyre.verticalNsPerM * sinking, 0.0) : 0.0;
        wk.vx = dot(rel, wk.ex);
        wk.vy = dot(rel, wk.ey);
        wk.lambda = axle.tyre.grip * surface.grip * plane.grip;
        TyreContactInput in;
        in.loadN = wk.load;
        in.vx = wk.vx;
        in.vy = wk.vy;
        in.rollingMs = line.omega(i) * rolling[k];
        in.camber = wk.camber;
        in.lambda = wk.lambda;
        wk.tyre = tyreSubstep(axle.tyre, c.carcass, in, kStep);
        const double fr = surface.rolling > 0.0 ? surface.rolling : tmeasyRolling(axle.tyre, wk.vx);
        wk.rolling = wk.load * fr * rolling[k];
        // Pour l'ABS et la transmission, qui ne connaissent qu'un rayon : la vitesse du sol, ramenée au rayon de la roue droite.
        for (int half = i; half < i + 2; ++half) {
            const std::size_t h = static_cast<std::size_t>(half);
            sx[h] = wk.tyre.sx;
            vx[h] = wk.vx * r / rolling[k];
            corners_[h].state.contact = wk.contact_;
        }
    }
    const Contact& front = work[kFrontWheel];
    const Contact& rear = work[kRearWheel];

    // ── Le pilote ──
    const double gravityNow = length(gravity);
    RiderView view;
    view.up = gravityNow > 0.0 ? gravity * (-1.0 / gravityNow) : kUp;
    view.g = gravityNow > 0.0 ? gravityNow : 9.81;
    view.massKg = spec_.massKg;
    const Vec3 comBody = (center[0] * spec_.front.unsprungKg + center[1] * spec_.rear.unsprungKg + b.upper * m.upperKg) * (1.0 / spec_.massKg);
    view.com = body_.position + rotate(q, comBody);
    {
        const Vec3 x = rotate(q, kForward);
        view.speed = dot(body_.velocity, normalized(x - view.up * dot(x, view.up)));
    }
    view.front = &front;
    view.rear = &rear;
    view.frontAt = body_.position + rotate(q, front.contact);
    view.rearAt = body_.position + rotate(q, rear.contact);
    view.frontMs = line.omega(kFrontWheel) * r;
    view.spinPerMs = 2.0 * (spec_.wheelInertia[kFrontWheel] + spec_.wheelInertia[kRearWheel]) / r;
    // Ce que la route met autour du pivot, au début de ce sous-pas : la force du pneu (en long, celle d'avant), son autoalignement, et le
    // gyroscope de la roue, qui braque du côté où la moto penche.
    const double wheelKg = spec_.front.unsprungKg;
    const double inertiaFront = 2.0 * spec_.wheelInertia[kFrontWheel];
    const auto aroundPivot = [&](double fx) {
        double nm = -inertiaFront * line.omega(kFrontWheel) * dot(pivot, cross(w, axleOf[0]));
        const Vec3 arm = center[0] - onPivot;
        const Vec3 carried = gBody - accelBody_ - cross(alphaBody_, center[0]) - cross(w, cross(w, center[0]));
        nm += dot(pivot, cross(arm, carried * wheelKg));
        if (front.contact_) {
            const Vec3 force = unrotate(q, front.ex * fx + front.ey * front.tyre.forceY + front.n * front.load);
            nm += dot(pivot, cross(front.contact - onPivot, force)) + dot(pivot, unrotate(q, front.n)) * front.tyre.alignNm;
        }
        return nm;
    };
    view.steerNm = aroundPivot(corners_[kFrontWheel].state.tyreForceX);
    view.steerPerN = dot(pivot, cross(front.contact - onPivot, unrotate(q, front.ey))) - dot(pivot, unrotate(q, front.n)) * front.tyre.trailM;
    view.steerPerBrakeN = std::fabs(dot(pivot, cross(front.contact - onPivot, unrotate(q, front.ex))));
    RiderAction act;
    act.upperRate = m.bodyRate;
    ride(controls, view, act);

    // ── Les freins et la transmission, qui voient chaque roue comme deux moitiés jumelles ──
    VehicleControls hands = controls;
    hands.throttle = act.throttle;
    hands.brake = act.brake;
    updateBrakes(hands, sx, vx);
    if (b.out.fallen) handbrake_ = 0.0;
    WheelSubstep ws;
    for (int i = 0; i < kWheels; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        const int a = i / 2;
        const Contact& wk = work[static_cast<std::size_t>(2 * a)];
        const AxleSpec& axle = spec_.axle(i);
        const double pressure = std::fmin(corners_[k].pressure, a == 0 ? act.frontShare : act.rearShare);
        corners_[k].state.brakePressure = pressure;
        const double radius = rolling[a];
        ws.contactMs[k] = wk.contact_ ? vx[k] : line.omega(i) * r;
        ws.reactionNm[k] = 0.5 * wk.tyre.forceX * radius;
        ws.reactionNmPerRad[k] = 0.5 * wk.tyre.slopeX * radius * radius;
        ws.reactionMaxNm[k] = 0.5 * wk.tyre.limitX * radius;
        ws.brakeNm[k] = 0.5 * (pressure * axle.brakeMaxNm + wk.rolling + (a == 1 ? handbrake_ * spec_.brakes.handbrakeNm : 0.0));
    }
    ws.accelerationMs2 = accelBody_.x;
    const double omegaBefore[2] = {line.omega(kFrontWheel), line.omega(kRearWheel)};
    WheelControls wc;
    wc.pedal = act.throttle;
    model_.setSlipperClutch(b.dragCut > 0.02 ? b.dragCut : 0.0);
    model_.setEager(b.shift > 0.5);
    wc.brake = act.brake;
    wc.handbrake = handbrake_;
    wc.ignitionOff = controls.ignitionOff;
    model_.substepWheels(wc, ws);

    // ── Les forces : la caisse, puis chaque roue ──
    Vec3 force = gBody * spec_.sprungKg;
    Vec3 moment;
    std::array<double, kWheels> stops{};
    Vec3 tyreBody[2];
    double along[2] = {};  // ce que le ressort et l'amortisseur poussent le long de leur axe, vers la caisse (N)
    double omegaNext[2] = {};
    for (int k = 0; k < 2; ++k) {
        const int i = 2 * k;
        const std::size_t at = static_cast<std::size_t>(i);
        const AxleSpec& axle = spec_.axle(i);
        Corner& c = corners_[at];
        Contact& wk = work[at];
        omegaNext[k] = line.omega(i);
        wk.fx = wk.contact_ ? 2.0 * line.reactionUsedNm(i) / rolling[k] : 0.0;
        commitTyre(axle.tyre, c.carcass, wk.tyre, omegaNext[k] * rolling[k], wk.fx, line.reactionSaturated(i), kStep);
        const double fy = wk.contact_ ? wk.tyre.forceY : 0.0;
        tyreBody[k] = unrotate(q, wk.ex * wk.fx + wk.ey * fy + wk.n * wk.load);
        const double travel = c.z - zStatic_[i];
        const double damper = parts::damperOf(axle, c.zRate);
        stops[at] = parts::bumpStopN(axle, travel);
        c.damperN = damper + c.friction;
        // La chaîne tire le bras arrière vers le bas et porte une part du report de charge ; l'étrier arrière le tire un peu aussi.
        const double brakeNm = 2.0 * line.brakeNm(i);
        const double geometry = wk.contact_ && k == 1 ? tyreBody[k].x * axle.driveTan - brakeNm / r * (axle.brakeTan - axle.driveTan) : 0.0;
        along[k] = axle.springPreloadN + axle.springNPerM * travel + damper + c.friction + stops[at] + geometry;

        const double mu = axle.unsprungKg;
        const Vec3 e = slide[k];
        const Vec3 spin = cross(w, cross(w, center[k]));
        const Vec3 pushed = tyreBody[k] + (gBody - spin) * mu;
        const Vec3 onBody = pushed - e * dot(pushed, e) + e * along[k];
        force += onBody;
        moment += cross(wk.contact, tyreBody[k]) + cross(center[k], onBody - tyreBody[k]);
        if (wk.contact_) moment += unrotate(q, wk.n * wk.tyre.alignNm);
        // La roue qui accélère, et son axe qui tourne avec ce qui la porte.
        const double inertia = 2.0 * spec_.wheelInertia[i];
        moment -= axleOf[k] * (inertia * (omegaNext[k] - omegaBefore[k]) / kStep);
        moment -= cross(carrier[k], axleOf[k]) * (inertia * omegaNext[k]);
    }
    // Le vilebrequin, en travers du cadre, qui tourne comme les roues : un coup de gaz lève le nez.
    {
        const double crank = model_.rpm() * kPi / 30.0;
        const double inertia = model_.engineInertiaKgM2();
        moment -= kLeft * (inertia * (crank - b.crankRadS) / kStep);
        moment -= cross(w, kLeft) * (inertia * crank);
        b.crankRadS = crank;
    }

    // ── Le guidon : la route, les gyroscopes, l'amortisseur, le pilote ──
    double steerNm = aroundPivot(front.fx) - m.steerDamping * b.steerRate + act.barNm;
    if (std::fabs(b.steer) > m.maxSteer) steerNm -= 4000.0 * (b.steer - (b.steer > 0.0 ? m.maxSteer : -m.maxSteer)) + 40.0 * b.steerRate;
    const double steerAccel = steerNm / m.steerInertia - dot(alphaBody_, pivot);
    moment -= pivot * (m.steerInertia * steerAccel) + cross(w, pivot) * (m.steerInertia * b.steerRate);

    // ── Le buste du pilote : il se déplace, la moto recule d'autant ──
    {
        const double rate = act.upperRate;
        const Vec3 accel = (act.upper - b.upper) * (rate * rate) - b.upperRate * (2.0 * rate);
        const Vec3 at = m.upper + b.upper;
        const Vec3 seat = accelBody_ + cross(alphaBody_, m.upper) + cross(w, cross(w, m.upper)) - gBody;
        const Vec3 more = cross(alphaBody_, b.upper) + cross(w, cross(w, b.upper)) + cross(w, b.upperRate) * 2.0 + accel;
        force -= more * m.upperKg;
        moment -= (cross(b.upper, seat) + cross(at, more)) * m.upperKg;
        b.upperRate += accel * kStep;
        b.upper += b.upperRate * kStep;
    }

    // ── Le pied à terre, puis, sur le châssis de référence, ce qui racle : repose-pieds, guidon, selle ──
    if (act.footN != 0.0) {
        const Contact& on = rear.contact_ ? rear : front;
        const Vec3 at{0.5 * (front.contact.x + rear.contact.x), (act.footN > 0.0 ? b.footSide : -b.footSide) * m.footM, 0.5 * (front.contact.z + rear.contact.z)};
        const Vec3 push = unrotate(q, on.n * std::fabs(act.footN));
        force += push;
        moment += cross(at, push);
    }
    if (ground != nullptr) {
        // Couchée, les rayons des roues partent à l'horizontale : le sol se cherche ici à la verticale.
        const GroundContact p = ground->probe(body_.position + view.up, view.up * -1.0, 3.0);
        const double cg = spec_.sprungCgHeightM;
        const Vec3 hull[9] = {{-0.05, 0.28, 0.356 - cg}, {-0.05, -0.28, 0.356 - cg}, {0.45, 0.36, 0.86 - cg}, {0.45, -0.36, 0.86 - cg}, {-0.75, 0.14, 0.84 - cg},
                              {-0.75, -0.14, 0.84 - cg}, {0.68, 0.0, 0.95 - cg}, {-0.98, 0.0, 0.80 - cg}, {0.10, 0.0, 1.02 - cg}};
        const Vec3 normal = normalized(p.normal);
        for (const Vec3& at : hull) {
            if (!p.hit) break;
            const Vec3 where = body_.position + rotate(q, at);
            const double depth = dot(p.point - where, normal);
            if (depth <= 0.0) continue;
            const Vec3 speed = body_.velocity + rotate(q, cross(w, at)) - p.velocity;
            const double sinking = -dot(speed, normal);
            const double push = std::fmax(kHullNPerM * std::fmin(depth, 0.15) + kHullNsPerM * sinking, 0.0);
            const Vec3 sliding = speed + normal * sinking;
            const Vec3 rub = sliding * (-kHullFriction * push / std::fmax(length(sliding), 0.3));
            const Vec3 total = unrotate(q, normal * push + rub);
            force += total;
            moment += cross(at, total);
        }
    }

    // ── L'air : couché sur le réservoir, il passe ; redressé, il freine ──
    {
        const double speed = length(vBody);
        const double area = spec_.dragArea * (1.0 + m.uprightDrag * (1.0 - b.out.tuck));
        const Vec3 drag = vBody * (-0.5 * spec_.airDensity * area * speed);
        force += drag;
        moment += cross(Vec3{0.0, 0.0, spec_.pressureHeightM - spec_.sprungCgHeightM}, drag);
    }
    const Vec3 inertiaW{spec_.inertia.x * w.x, spec_.inertia.y * w.y, spec_.inertia.z * w.z};
    moment -= cross(w, inertiaW);

    // ── La caisse ──
    double rhs[6] = {force.x, force.y, force.z, moment.x, moment.y, moment.z};
    parts::solve6(chol_, rhs);
    const Vec3 a{rhs[0], rhs[1], rhs[2]};
    const Vec3 alpha{rhs[3], rhs[4], rhs[5]};
    const Vec3 inertiaAlpha{spec_.inertia.x * alpha.x, spec_.inertia.y * alpha.y, spec_.inertia.z * alpha.z};
    lastForce_ = rotate(q, a * spec_.sprungKg) - gravity * spec_.sprungKg;
    lastTorque_ = rotate(q, inertiaAlpha + cross(w, inertiaW));
    impulse_ += lastForce_ * kStep;
    angular_ += lastTorque_ * kStep;

    // ── Les roues le long de leur axe, et ce qu'elles transmettent ──
    double slideAccel[2] = {};
    for (int k = 0; k < 2; ++k) {
        const std::size_t at = static_cast<std::size_t>(2 * k);
        const double mu = spec_.axle(2 * k).unsprungKg;
        const Vec3 e = slide[k];
        const Vec3 carried = a + cross(alpha, center[k]) + cross(w, cross(w, center[k]));
        const Vec3 pushed = tyreBody[k] + gBody * mu;
        slideAccel[k] = (dot(pushed, e) - along[k]) / mu - dot(carried, e);
        const Vec3 passed = pushed - carried * mu;
        lastWheelForce_[at] = rotate(q, passed - e * dot(passed, e) + e * along[k]);
        wheelImpulse_[at] += lastWheelForce_[at] * kStep;
        for (int half = 2 * k; half < 2 * k + 2; ++half) {
            const std::size_t h = static_cast<std::size_t>(half);
            lastDrive_[h] = line.driveNm(half);
            lastBrake_[h] = line.brakeNm(half);
            driveImpulse_[h] += lastDrive_[h] * kStep;
            brakeImpulse_[h] += lastBrake_[h] * kStep;
        }
    }
    steerTorque_ += act.barNm;

    // ── Intégration : Euler semi-implicite ──
    b.steerRate += steerAccel * kStep;
    b.steer += b.steerRate * kStep;
    b.out.steer = b.steer;
    b.out.lateralM = b.upper.y;
    b.out.forwardM = b.upper.x;
    if (copy_) {
        body_.velocity += rotate(q, a) * kStep;
        omegaBody_ += alpha * kStep;
        body_.position += body_.velocity * kStep;
        const Quat spinQ{0.0, omegaBody_.x, omegaBody_.y, omegaBody_.z};
        const Quat dq = q * spinQ;
        body_.orientation = normalized(Quat{q.w + 0.5 * kStep * dq.w, q.x + 0.5 * kStep * dq.x, q.y + 0.5 * kStep * dq.y, q.z + 0.5 * kStep * dq.z});
        body_.angularVelocity = rotate(body_.orientation, omegaBody_);
    }
    for (int k = 0; k < 2; ++k) {
        Corner& c = corners_[static_cast<std::size_t>(2 * k)];
        const AxleSpec& axle = spec_.axle(2 * k);
        c.zRate += slideAccel[k] * kStep;
        const double dz = c.zRate * kStep;
        c.z += dz;
        const double slope = axle.frictionN / axle.frictionSlideM;
        c.friction = axle.frictionN > 0.0 ? (c.friction + slope * dz) / (1.0 + std::fabs(dz) / axle.frictionSlideM) : 0.0;
    }
    accelBody_ = a;
    alphaBody_ = alpha;
    accel_ = rotate(q, a);
    lastSpeedAlong_ = vBody.x;

    // ── L'état des roues. La moitié droite de chaque paire tourne avec l'autre, et ne porte rien : ni charge, ni trace, ni bruit ──
    const int slot = substeps_ < kMaxSubsteps ? substeps_ : kMaxSubsteps - 1;
    for (int k = 0; k < 2; ++k) {
        const std::size_t l = static_cast<std::size_t>(2 * k);
        recordWheel(2 * k, slot, q, work[l], rolling[k], k == 0 ? b.steer : 0.0, stops[l]);
        Corner& twin = corners_[l + 1];
        const bool abs = twin.state.absActive;
        const double pressure = twin.state.brakePressure;
        twin.z = corners_[l].z;
        twin.zRate = corners_[l].zRate;
        twin.state = WheelState{};
        twin.state.centerBody = corners_[l].state.centerBody;
        twin.state.pointM = corners_[l].state.pointM;
        twin.state.spinAngle = corners_[l].state.spinAngle;
        twin.state.omega = corners_[l].state.omega;
        twin.state.steer = corners_[l].state.steer;
        twin.state.camber = corners_[l].state.camber;
        twin.state.travelM = corners_[l].state.travelM;
        twin.state.travelMs = corners_[l].state.travelMs;
        twin.state.absActive = abs;
        twin.state.brakePressure = pressure;
        WheelSoundState& t = trace_[static_cast<std::size_t>(slot)][l + 1];
        t = trace_[static_cast<std::size_t>(slot)][l];
        t.loadN = 0.0f;
        t.slipLongMs = t.slipLatMs = t.saturation = 0.0f;
        t.bumpStopN = t.damperN = 0.0f;
        t.ground = Ground::Asphalt;
    }
    if (substeps_ < kMaxSubsteps) ++substeps_;
}

}  // namespace revforge
