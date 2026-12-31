#pragma once

#include <array>

#include "revforge/chassis.hpp"
#include "revforge/chassis_drive.hpp"
#include "revforge/driveline.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/sound_drive.hpp"
#include "revforge/vec3.hpp"

namespace revforge {

/**
 * La brique véhicule (étape 3) : tout ce qui tourne et touche la route, sous une caisse tenue par le moteur physique d'un jeu. Voir
 * « La dynamique du véhicule » dans docs/modele.md, et l'étude docs/vehicule.md, dont le § 1 fixe ce contrat.
 *
 * Revforge intègre à 1 ms, pour chaque roue, son débattement (la masse non suspendue est un degré de liberté), sa rotation (avec la
 * transmission de `DrivingModel` et ses différentiels, driveline.hpp), la déformation de son pneu (TMeasy, tmeasy.hpp), et une copie
 * de la caisse à six degrés de liberté, recalée sur celle de l'hôte au début de chacun de ses pas. Il rend la force et le couple
 * moyens appliqués à la copie autour de son centre de gravité, gravité exclue, que l'hôte applique une fois dans ce même pas.
 *
 * Repères : le monde est celui de l'hôte, z vers le haut (l'hôte convertit ses axes à l'entrée et à la sortie) ; la caisse est
 * celle de l'ISO 8855, x vers l'avant, y vers la gauche, z vers le haut, l'origine au centre de gravité de la caisse suspendue.
 * Mètres, secondes, newtons, radians. Les roues : avant gauche, avant droite, arrière gauche, arrière droite (driveline.hpp).
 */

/**
 * Ce que porte un sol pour le pneu (docs/vehicule.md, § 2, « Les revêtements ») : son adhérence et sa résistance au roulement. Le sol
 * lui-même, `Ground`, et son relief fin (`reliefOf`, `reliefHeightM`) sont ceux de chassis_drive.hpp : une seule définition, pour la
 * physique qui fait bouger la roue et pour le son. Le mouillé, la neige et la glace sont hors champ.
 */
struct SurfaceSpec {
    /** λ_μ du revêtement, rapporté au bitume sec (il multiplie s_M, F_M, s_S et F_S du pneu). */
    double grip = 1.0;
    /** Résistance au roulement f_R ; 0 : celle du pneu. */
    double rolling = 0.0;
};
const SurfaceSpec& surfaceSpec(Ground ground);

/** L'état d'un solide, au centre de gravité de la caisse suspendue : position, orientation, vitesses (repère du monde). */
struct RigidState {
    Vec3 position;
    Quat orientation;
    Vec3 velocity;
    Vec3 angularVelocity;
};

/** Le sol sous une roue, tel que l'hôte l'a trouvé (un rayon, ou mieux le balayage d'une sphère, le long de l'axe de suspension). */
struct GroundContact {
    bool hit = false;
    /** Distance le long de l'axe de suspension, depuis le point d'attache (m) : pour l'affichage, Revforge lit le plan. */
    double distanceM = 0.0;
    /** Le plan du sol pendant ce pas : un point et sa normale (unitaire, vers le haut). */
    Vec3 point;
    Vec3 normal{0.0, 0.0, 1.0};
    /** Vitesse du sol au contact (m/s) : une plateforme mobile ; zéro d'ordinaire. */
    Vec3 velocity;
    Ground surface = Ground::Asphalt;
    /** Un facteur d'adhérence que l'hôte ajoute au revêtement (1 : rien). */
    double grip = 1.0;
};

/** Les commandes, à chaque pas. Le levier et les rapports d'une manuelle passent par `model()` (`setSelector`, `requestShift`). */
struct VehicleControls {
    /**
     * Angle du volant (rad), positif à gauche : la démultiplication et l'Ackermann en tirent le braquage des roues. Sur un deux-roues,
     * l'inclinaison demandée au pilote (`Vehicle::twoWheels`).
     */
    double steeringWheelRad = 0.0;
    double throttle = 0.0;
    double brake = 0.0;
    double handbrake = 0.0;
    bool ignitionOff = false;
};

/** Les aides, chacune désactivable. L'antipatinage par le moteur est celui du calculateur (`EngineConfig::tractionControl`). */
struct VehicleAids {
    bool abs = true;
    /** Antipatinage par les freins : il freine la roue motrice qui patine, comme un différentiel qui se bloque. */
    bool tractionBrakes = true;
    /** Contrôle de stabilité : un lacet de consigne, et une roue freinée pour le rejoindre. */
    bool stability = true;
};

/** Ce que l'hôte donne à chacun de ses pas. */
struct VehicleInput {
    /** Le pas de l'hôte (s). */
    double dt = 1.0 / 60.0;
    /** Sa caisse au début de son pas. */
    RigidState body;
    /** La gravité (m/s²), que la copie applique ; l'hôte l'applique seul à sa caisse. */
    Vec3 gravity{0.0, 0.0, -9.81};
    std::array<GroundContact, kWheels> ground;
    VehicleControls controls;
    /** Le vent (m/s, repère du monde), facultatif. */
    Vec3 wind;
};

/**
 * L'état d'une roue. Les grandeurs du son (glissements, charge, relief, butée, débattement) sont celles du dernier sous-pas ; les
 * forces, moyennées sur le pas. Le son les reçoit aussi à chaque sous-pas (`substepCount`, `substepWheel`).
 */
struct WheelState {
    /** La force que ce coin applique à la caisse (N, repère du monde), moyennée, et son point d'application : le contact. */
    Vec3 forceN;
    Vec3 pointM;
    /** Le centre de la roue dans le repère de la caisse (m), son angle de rotation (rad), son braquage et son carrossage (rad). */
    Vec3 centerBody;
    double spinAngle = 0.0;
    double omega = 0.0;
    double steer = 0.0;
    double camber = 0.0;
    /** Glissements : κ (SAE J670), α (rad, positif quand le contact glisse vers la droite de la roue), et ceux de Rill. */
    double slipRatio = 0.0;
    double slipAngle = 0.0;
    double rillSx = 0.0;
    double rillSy = 0.0;
    /** Vitesse de glissement dans l'aire de contact, en long et en travers (m/s) : r·Ω − v_x, et −v_y. */
    double slipSpeedX = 0.0;
    double slipSpeedY = 0.0;
    /** Charge (N), forces du pneu dans son repère (N), moment d'autoalignement (N·m), part de l'adhérence utilisée. */
    double loadN = 0.0;
    double tyreForceX = 0.0;
    double tyreForceY = 0.0;
    double alignNm = 0.0;
    double gripUsed = 0.0;
    bool contact = false;
    Ground surface = Ground::Asphalt;
    /** La position de la roue sur le relief de son revêtement (m, le chemin roulé), et la hauteur du relief sous elle (m). */
    double reliefPositionM = 0.0;
    double reliefM = 0.0;
    /** Le débattement depuis l'équilibre (m, positif en compression), sa vitesse (m/s), et la force des butées (N, positive en compression). */
    double travelM = 0.0;
    double travelMs = 0.0;
    double bumpStopN = 0.0;
    /** Couples de la transmission et du frein sur la roue (N·m), moyennés ; pression de frein (0 à 1) après l'ABS et l'ESP. */
    double driveNm = 0.0;
    double brakeNm = 0.0;
    double brakePressure = 0.0;
    bool absActive = false;
    /** Ce que le pneu peut donner au plus en long et en travers à cette charge, sur ce sol (N) : le cercle d'adhérence, pour l'affichage. */
    double peakForceX = 0.0;
    double peakForceY = 0.0;
};

/** Ce que le son reçoit d'une roue (chassis_drive.hpp), à chaque sous-pas : glissements, charge, roulement, sol et relief, butée, débattement, et le coin. */
using WheelSoundState = ChassisWheel;

/** Ce que Revforge rend à chaque pas de l'hôte. */
struct VehicleOutput {
    /** Force et couple moyens autour du centre de gravité de la caisse suspendue (N, N·m, repère du monde), gravité exclue. */
    Vec3 forceN;
    Vec3 torqueNm;
    std::array<WheelState, kWheels> wheels;
    /** La copie en fin de pas : l'hôte y voit s'il s'en est écarté. */
    RigidState end;
    /** Le couple que la route renvoie au volant (N·m, positif à gauche), assistance déduite, frottement de la direction compris. */
    double steeringTorqueNm = 0.0;
    /** Ce que les aides font en ce moment. */
    bool absActive = false;
    bool tractionActive = false;
    bool stabilityActive = false;
    /** Le lacet de consigne de l'ESP (rad/s), et l'angle de dérive au centre de gravité (rad). */
    double yawTarget = 0.0;
    double sideslip = 0.0;
};

/**
 * Le sol, pour le châssis de référence et les hôtes de test : un rayon depuis `origin`, le long de `direction` (unitaire), jusqu'à
 * `reach`. C'est ce que ferait le moteur physique d'un jeu.
 */
class Terrain {
public:
    virtual ~Terrain() = default;
    virtual GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const = 0;
};

/**
 * Le couple que sent le conducteur (N·m, au volant) quand la route en renvoie `wheelNm` au volant sans assistance, à cette vitesse :
 * ce qui reste une fois l'assistance déduite (`SteeringSpec`).
 */
double driverTorqueNm(const SteeringSpec& steering, double wheelNm, double speedMs);

class Vehicle {
public:
    /** Plus de sous-pas qu'un pas de l'hôte n'en fait gardés pour le son : 1/16 s au plus. */
    static constexpr int kMaxSubsteps = 64;

    explicit Vehicle(const Powertrain& powertrain, Memo* memo = nullptr);
    Vehicle(const Powertrain& powertrain, const ChassisSpec& chassis, Memo* memo = nullptr);

    const ChassisSpec& spec() const { return spec_; }
    /** Le moteur, la boîte, les différentiels, le son : le modèle de conduite, aux roues branchées. */
    DrivingModel& model() { return model_; }
    const DrivingModel& model() const { return model_; }
    void setAids(const VehicleAids& aids) { aids_ = aids; }
    const VehicleAids& aids() const { return aids_; }
    /**
     * Pour la contre-épreuve des essais du contrat : sans copie, la caisse reste figée à l'état de l'hôte pendant ses sous-pas, et
     * ses forces de pneu sont celles d'une caisse qui ne bouge pas, comme si elles étaient calculées une fois par pas de l'hôte.
     */
    void setBodyCopy(bool enabled) { copy_ = enabled; }

    /** Une fois, au montage : la masse et le tenseur d'inertie (diagonal, repère de la caisse) que l'hôte donne à son solide. */
    double sprungMassKg() const { return spec_.sprungKg; }
    Vec3 sprungInertia() const { return spec_.inertia; }
    /** Le point d'attache d'une roue (repère de la caisse), et l'axe de suspension (vers le bas) : d'où partent les rayons. */
    Vec3 attachment(int wheel) const;
    Vec3 suspensionAxis() const { return {0.0, 0.0, -1.0}; }
    /** Ce que les rayons doivent couvrir depuis le point d'attache (m) : course, rayon, marge. */
    double rayLength() const;

    /**
     * Pose la voiture : sa caisse à cet état, les suspensions à l'équilibre statique, les roues roulant à sa vitesse, les pneus
     * détendus, la boîte au point mort (le robot engage le rapport que tient la vitesse). Sur sol plan, le centre de gravité
     * suspendu se pose à `rideHeightM()` au-dessus du sol pour être à l'équilibre.
     */
    void place(const RigidState& body);
    /** La hauteur d'équilibre du centre de gravité suspendu au-dessus du sol (m). */
    double rideHeightM() const;

    /** Un pas de l'hôte, avant son propre pas physique : il applique ensuite `output()` dans ce même pas. */
    void step(const VehicleInput& in);
    const VehicleOutput& output() const { return out_; }

    /**
     * Le châssis de référence (docs/vehicule.md, § 9) : la copie livrée à elle-même. Elle n'est recalée sur rien, et son sol est
     * sondé à chaque sous-pas. Les essais de validation et la ligne de commande la font rouler.
     */
    void stepAlone(double dt, const VehicleControls& controls, const Terrain& ground, const Vec3& gravity = {0.0, 0.0, -9.81});
    /** La copie de la caisse, maintenant. */
    const RigidState& state() const { return body_; }
    /**
     * Ce que la pente de la route sous la voiture change à un virage. `lateralMs2` : la part de la pesanteur le long de la route, en travers de
     * la voiture (positive vers sa gauche ; un virage relevé tire vers sa corde). `loadShare` : ce que la route porte face à une route plate,
     * le virage relevé y ajoutant ce qu'il faut pour tourner. Sur une route plate, exactement 0 et 1.
     */
    struct RoadLean {
        double lateralMs2 = 0.0;
        double loadShare = 1.0;
    };
    const RoadLean& lean() const { return lean_; }
    // ── Un deux-roues (motorcycle.hpp) ──
    /**
     * Une moto n'a pas de volant : `VehicleControls::steeringWheelRad` y est l'inclinaison demandée au pilote (rad, positive à gauche), et
     * c'est lui qui la prend, au guidon. Au pas, où l'on ne penche pas, la même demande tourne le guidon.
     */
    bool twoWheels() const { return spec_.moto.fitted; }
    const RiderState& rider() const { return bike_.out; }
    /** L'inclinaison (rad, depuis la route) que ses pneus et ses repose-pieds lui laissent sur ce sol. */
    double leanLimit() const;
    /** Le poids du pilote en arrière (1 : il cabre, et tient la roue avant en l'air) ou en avant (−1 : il la plaque). */
    void setRiderShift(double shift);
    /** L'accélération de la caisse au dernier sous-pas (m/s², repère du monde, gravité comprise). */
    const Vec3& acceleration() const { return accel_; }

    /** Les sous-pas du dernier pas, pour le son : leur nombre, et l'état de chaque roue à chacun. */
    int substepCount() const { return substeps_; }
    const WheelSoundState& substepWheel(int substep, int wheel) const { return trace_[static_cast<std::size_t>(substep)][static_cast<std::size_t>(wheel)]; }
    /**
     * Ce que le son doit savoir : celui du modèle, la route lue sur les quatre roues (vitesse, plus fort glissement combiné), et les
     * sons du châssis (`hasChassis`, `chassis`) remplis par les roues du dernier sous-pas.
     */
    SoundDrive soundDrive() const;

private:
    struct Corner {
        double z = 0.0;       // centre de la roue, hauteur dans le repère de la caisse (m)
        double zRate = 0.0;   // sa vitesse (m/s)
        TyreCarcass carcass;
        double relief = 0.0;  // position sur le relief (m)
        double spin = 0.0;    // angle de rotation (rad)
        double friction = 0.0;  // frottement sec de la suspension (N, à la roue, positif en compression)
        // Pour les sons : amortisseur et frottement au dernier sous-pas, leur somme depuis le début du pas (N) et son nombre de
        // sous-pas, et la vitesse moyenne de débattement (m/s).
        double damperN = 0.0;
        double damperSum = 0.0;
        double damperSteps = 0.0;
        double rateMean = 0.0;
        double pressure = 0.0;
        // L'ABS : sa phase, le temps passé dedans (s), la pression du dernier relâcher, et l'accélération filtrée de la roue (m/s²).
        int absPhase = 0;
        double absTime = 0.0;
        double absLock = 1.0;
        double wheelAccel = 0.0;
        double lastOmega = 0.0;
        double tcs = 0.0;     // pression de l'antipatinage par les freins
        double compliance = 0.0;  // braquage dû aux élasticités (rad)
        // Le dernier sous-pas, pour le suivant et pour l'état rendu.
        double kingpinNm = 0.0;
        double forceY = 0.0;
        WheelState state;
    };
    struct Plane {
        bool hit = false;
        Vec3 point;
        Vec3 normal{0.0, 0.0, 1.0};
        Vec3 velocity;
        Ground surface = Ground::Asphalt;
        double grip = 1.0;
    };

    /** Le contact d'une roue pendant un sous-pas : où, dans quel repère, ce que voit et ce que rend le pneu. */
    struct Contact {
        Vec3 center;      // centre de la roue (caisse)
        Vec3 contact;     // point de contact (caisse)
        Vec3 ex, ey, n;   // repère du contact (monde)
        Vec3 axle;        // axe de la roue (caisse)
        double load = 0.0;
        double vx = 0.0, vy = 0.0;
        double camber = 0.0;
        double lambda = 1.0;
        double relief = 0.0;
        double rolling = 0.0;
        double fx = 0.0;  // la force en long, une fois la roue avancée (N)
        bool contact_ = false;
        TyreSubstep tyre;
    };

    void configure();
    void begin(double dt);
    void substep(const VehicleControls& controls, const Vec3& gravity, const Terrain* ground);
    void finish(double dt);
    void steerAngles(double steeringWheel, std::array<double, kWheels>& steer) const;
    void updateBrakes(const VehicleControls& controls, const std::array<double, kWheels>& sx, const std::array<double, kWheels>& vx);
    Vec3 cornerBody(int wheel) const;
    /** L'état d'une roue en fin de sous-pas, pour l'hôte et pour le son : `r` son rayon de roulement, `stop` la force de ses butées. */
    void recordWheel(int wheel, int slot, const Quat& q, const Contact& contact, double r, double steer, double stop);

    // ── Un deux-roues (motorcycle.cpp) ──
    /** Ce que le pilote voit de la route et de sa moto, et ce qu'il décide : son couple au guidon, ses freins, sa poignée, son pied, son buste. */
    struct RiderView;
    struct RiderAction;
    /** Ce qui s'ajoute à l'état d'une voiture. */
    struct Bike {
        double steer = 0.0, steerRate = 0.0;            // le guidon, autour du pivot (rad, rad/s)
        Vec3 upper, upperRate, upperAccel;              // le buste du pilote, depuis sa place (caisse)
        double leanRef = 0.0, leanRefRate = 0.0;        // l'inclinaison qu'il s'est fixée pour maintenant
        double leanIntegral = 0.0;
        double steerWanted = 0.0;
        double feelNm = 0.0;                            // ce que la route rend au guidon, tel qu'il le sent
        double restNm = 0.0;                            // …hors la force latérale du pneu avant, à la longue
        double footSide = 1.0, foot = 0.0;
        double ridingS = 0.0;                           // depuis quand il roule (s)
        double trail = 1.0;                             // ce que le frein laisse d'inclinaison (1 : tout)
        double wrist = 0.0;                             // l'ouverture de la poignée, telle que sa main la tient (0 à 1)
        double lever = 0.0;                             // ce qu'il serre des freins, de même
        double carry = 0.0;                             // le filet de gaz qu'il remet pour se relever, au pas (0 à 1)
        double landing = 0.0;                           // roue avant en l'air, ou tout juste reposée (0 à 1)
        double pitchAim = 0.0;                          // l'assiette qu'il vise, roue avant en l'air, amenée sans à-coup (rad)
        double dragCut = 0.0;                           // le frein moteur que le calculateur efface, roue arrière qui glisse (0 à 1)
        double grip = 1.0;                              // l'adhérence en travers (sommet sur charge), lissée
        double shift = 0.0;                             // le poids porté en arrière que l'hôte demande
        double crankRadS = 0.0;
        Vec3 road{0.0, 0.0, 1.0};
        RiderState out;
    };
    void configureMotorcycle();
    void placeRider();
    void feelBlow(const RigidState& body);
    Vec3 bikeWheel(bool front) const;
    void ride(const VehicleControls& asked, const RiderView& view, RiderAction& action);
    void substepMotorcycle(const VehicleControls& controls, const Vec3& gravity, const Terrain* ground);
    /** Le roulis de l'essieu de cette roue : (c_gauche − c_droite)/voie, les débattements comptés en compression. */
    double axleRoll(int wheel) const;

    ChassisSpec spec_;
    DrivingModel model_;
    VehicleAids aids_;
    bool copy_ = true;
    RigidState body_;
    Vec3 omegaBody_;  // vitesse angulaire, repère de la caisse
    Vec3 accel_;
    Vec3 accelBody_;
    Vec3 alphaBody_;
    std::array<Corner, kWheels> corners_{};
    std::array<Plane, kWheels> planes_{};
    // Le système 6×6 de la caisse et de ses coins (en travers), factorisé une fois.
    double chol_[6][6] = {};
    double zStatic_[kWheels] = {};
    double pending_ = 0.0;
    double pedalPressure_ = 0.0;
    double handbrake_ = 0.0;
    double clock_ = 0.0;
    // L'ESP : son intégrale et sa roue.
    double yawTarget_ = 0.0;
    RoadLean lean_;
    Bike bike_;
    bool stabilityActive_ = false;
    // L'impulsion du pas, et la dernière force, prolongée sur le reste (comme les roues d'un hôte, driving_wheels.cpp).
    Vec3 impulse_, angular_, lastForce_, lastTorque_;
    std::array<Vec3, kWheels> wheelImpulse_{}, lastWheelForce_{};
    std::array<double, kWheels> driveImpulse_{}, brakeImpulse_{}, lastDrive_{}, lastBrake_{};
    double steerTorque_ = 0.0;
    // L'angle du volant au dernier sous-pas, et le frottement de la direction, vu de la jante (N·m).
    double wheelAngle_ = 0.0;
    double steeringFriction_ = 0.0;
    VehicleOutput out_;
    int substeps_ = 0;
    std::array<std::array<WheelSoundState, kWheels>, kMaxSubsteps> trace_{};
    double lastSpeedAlong_ = 0.0;
    // Du repère de la caisse au repère acoustique de la voiture (carAcousticsOf), en long (m).
    double acousticX_ = 0.0;
};

}  // namespace revforge
