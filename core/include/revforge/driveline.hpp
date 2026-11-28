#pragma once

#include <array>

#include "revforge/powertrain.hpp"

namespace revforge {

/**
 * Les roues d'un hôte : la caisse est à lui (un jeu, son moteur physique), Revforge prend tout ce qui tourne et touche la route.
 * Voir « Les roues d'un hôte » dans docs/modele.md : le contrat, ce qui est tenu pendant les sous-pas, et la validation.
 *
 * Quatre roues, toujours dans cet ordre : avant gauche, avant droite, arrière gauche, arrière droite. Une vitesse est positive
 * en marche avant ; un couple de réaction ou de frein est positif quand il retient la marche avant.
 */
inline constexpr int kWheels = 4;
inline constexpr int kFrontLeft = 0;
inline constexpr int kFrontRight = 1;
inline constexpr int kRearLeft = 2;
inline constexpr int kRearRight = 3;

/**
 * Un différentiel réglé. Deux sorties, la « première » étant la gauche d'un essieu, ou l'avant pour le central. Les satellites
 * partagent le couple d'entrée T selon `firstShare` ; le couplage fait passer en plus Δ d'une sortie à l'autre, vers la plus lente.
 * `diffSpecOf` donne les valeurs types de chaque genre, et leurs sources.
 */
struct DiffSpec {
    Differential kind = Differential::Open;
    /** Part de T vers la première sortie, satellites seuls : 0,5 pour un essieu, la répartition d'un central. */
    double firstShare = 0.5;
    /** À disques : couple de décollement (Nm), une sortie tenue et l'autre tournée, sans couple d'entrée. */
    double preloadNm = 0.0;
    /** À disques : blocage S = (T_haut − T_bas)/(T_haut + T_bas) que donnent les rampes, en traction et en frein moteur. */
    double driveLock = 0.0;
    double coastLock = 0.0;
    /** Torsen : le rapport des couples par sortie que tiennent les vis, rapporté à la répartition `firstShare`. 1 : libre. */
    double biasRatio = 1.0;
    /** Visqueux : couple passé par écart de vitesse des deux sorties (N·m·s/rad), l'effet « bosse » laissé de côté. */
    double viscousNmsPerRad = 0.0;
};

/** Les valeurs types de ce genre (voir docs/modele.md, « Les différentiels »). */
DiffSpec diffSpecOf(Differential kind);
/**
 * Le transfert Δ que peut porter le couplage à friction (disques, Torsen) sous ce couple d'entrée, vers la première sortie
 * (`towardFirst`) ou vers la seconde : jamais négatif. 0 pour un différentiel libre ou visqueux, sans borne pour un bloqué.
 */
double diffTransferLimit(const DiffSpec& spec, double inputNm, bool towardFirst);

/** Les roues et ce qui les relie. `drivelineSpecOf` le tire de la voiture ; chaque valeur peut être retouchée. */
struct DrivelineSpec {
    Drive drive = Drive::Front;
    DiffSpec front, rear, center;
    double radiusM = 0.3;
    /** Inertie de chaque roue (kg·m²) : jante, pneu, moyeu, disque, et sa part du pont et des arbres pour une roue motrice. */
    std::array<double, kWheels> inertia{};
    /** Couple de frein de chaque roue, pédale au fond (Nm). */
    std::array<double, kWheels> brakeMaxNm{};
    /** Frein à main, par roue arrière, levier tiré à fond (Nm). */
    double handbrakeMaxNm = 0.0;
};

DrivelineSpec drivelineSpecOf(const Powertrain& p);
/** La roue est-elle motrice sur cette transmission ? */
bool drivenWheel(Drive drive, int wheel);

// ── Le contrat avec l'hôte ──

/** Comment l'hôte relie ses roues à Revforge : par le contact (le pneu de Revforge), ou par le couple (ses propres pneus). */
enum class WheelLink { Tyre, Torque };

/** Ce que l'hôte donne de chaque roue, à chacun de ses pas. Tenu tel quel pendant les sous-pas de 1 ms (voir docs/modele.md). */
struct WheelInput {
    /** La charge normale sur le pneu (N). */
    double loadN = 0.0;
    /** La vitesse du point de contact le long de l'axe longitudinal de la roue (m/s, positive en avant). Lue aussi en `Torque`. */
    double contactMs = 0.0;
    /** L'adhérence du revêtement, en part du sec : 1 sur route sèche (`kTyreGrip` au sommet). */
    double surfaceGrip = 1.0;
    /** Réservé à l'étape 3 (dérive, pneu combiné) : la vitesse latérale du point de contact (m/s). Lue nulle part aujourd'hui. */
    double lateralMs = 0.0;
    /** `Torque` seulement : le couple que le sol oppose à la roue (Nm, positif : il retient la marche avant). */
    double reactionNm = 0.0;
    /** `Torque` seulement, facultatif : sa dérivée par rapport à la vitesse de la roue (N·m·s/rad, ≥ 0). 0 : tenu constant. */
    double reactionNmPerRad = 0.0;
    /**
     * `Torque` seulement, facultatif : ce que le pneu peut donner au plus (Nm, μ·N·r). La réaction linéarisée s'y arrête pendant le
     * pas, sans quoi la pente, prise au début du pas, la ferait croître au-delà du sommet du pneu. 0 : sans borne.
     */
    double reactionMaxNm = 0.0;
};

/** Ce que Revforge rend de chaque roue, à la fin du pas de l'hôte. */
struct WheelOutput {
    /** La force longitudinale du pneu sur la caisse (N, positive en avant), moyennée sur le pas : l'impulsion divisée par le pas. */
    double forceN = 0.0;
    /** La vitesse de rotation de la roue (rad/s, positive en marche avant), au dernier sous-pas. */
    double omega = 0.0;
    /** Le glissement κ du dernier sous-pas (SAE J670, tyre.hpp). */
    double slipRatio = 0.0;
    /** Couple de la transmission sur la roue (Nm), et couple des freins (Nm, positif : il retient la marche avant), moyennés. */
    double driveNm = 0.0;
    double brakeNm = 0.0;
};

/**
 * La caisse de l'hôte au début de son pas. Revforge en tient une copie pendant ses sous-pas de 1 ms, recalée à chaque pas sur
 * cet état, pour que ses pneus voient la caisse bouger : sans elle, une force de pneu raide face à une caisse figée tout le pas
 * fait battre la vitesse à basse allure. Étape 2 : en long seulement ; à l'étape 3, la copie deviendra un solide à six degrés de
 * liberté (position, orientation, vitesses linéaire et angulaire).
 */
struct HostBody {
    /** La masse de la caisse de l'hôte (kg), que la copie oppose aux pneus. 0 : pas de copie, la vitesse des contacts est tenue. */
    double massKg = 0.0;
    /** Sa vitesse le long de l'axe de la voiture (m/s, positive en avant). */
    double speedMs = 0.0;
    /** La gravité le long de cet axe (m/s², −g·sin θ en montée) : la copie en a besoin ; l'hôte l'applique seul à sa caisse. */
    double gravityMs2 = 0.0;
};

/** Ce que Revforge rend pour la caisse, à appliquer dans ce même pas de l'hôte. */
struct BodyOutput {
    /** La force longitudinale moyenne des pneus sur la caisse (N), gravité exclue : l'impulsion appliquée à la copie, divisée par le pas. */
    double forceN = 0.0;
    /** La vitesse de la copie en fin de pas (m/s) : l'hôte y voit s'il s'en est écarté. */
    double speedMs = 0.0;
};

/**
 * Étape 3 : un sous-pas de 1 ms dont le sol est calculé ailleurs, par la brique véhicule (vehicle.hpp), qui intègre pneus,
 * suspension et caisse et appelle `DrivingModel::substepWheels` à chacun de ses sous-pas. Pour chaque roue : la vitesse de son
 * contact, le couple que son pneu lui oppose à la vitesse de roue actuelle, sa pente et sa borne (le pneu de TMeasy, sa carcasse
 * comprise, linéarisé exactement : tmeasy.hpp), et ce que peuvent donner ses freins et son roulement. La roue s'intègre
 * implicitement face à cette pente, comme avec le pneu de Pacejka (`WheelLink::Tyre`) ou ceux de l'hôte (`WheelLink::Torque`).
 */
struct WheelSubstep {
    /** La vitesse du contact le long de la roue (m/s, positive en avant) : ce que lisent l'antipatinage, le son et la logique. */
    std::array<double, kWheels> contactMs{};
    /** Le couple du sol sur la roue (N·m, positif : il retient la marche avant), sa pente dR/dω (N·m·s/rad, ≥ 0), sa borne (N·m, > 0). */
    std::array<double, kWheels> reactionNm{};
    std::array<double, kWheels> reactionNmPerRad{};
    std::array<double, kWheels> reactionMaxNm{};
    /** Ce que peuvent donner les freins de chaque roue (N·m, ≥ 0), aides et résistance au roulement comprises : des frottements. */
    std::array<double, kWheels> brakeNm{};
    /** L'accélération de la caisse le long de la voiture (m/s²), pour la logique de passage. */
    double accelerationMs2 = 0.0;
};

/** Les commandes du conducteur, à chaque pas de l'hôte. */
struct WheelControls {
    double pedal = 0.0;      // accélérateur, 0 à 1
    double brake = 0.0;      // frein, 0 à 1 : pied au fond, les roues se bloquent (pas d'ABS)
    double handbrake = 0.0;  // frein à main, 0 à 1, sur les roues arrière
    bool ignitionOff = false;
};

/** Le levier d'une boîte automatique ou d'une électrique. Une manuelle passe ses rapports par `DrivingModel::requestShift`. */
enum class Selector { Drive, Neutral, Reverse };

/**
 * Les quatre roues, leurs freins et leurs différentiels, intégrés ensemble sur un pas : chaque roue implicitement face à la pente
 * de son contact, comme la roue unique du modèle interne, et les couplages (bloqué, disques collés, visqueux) implicitement
 * eux aussi. Le régime de chaque frottement (frein qui tient la roue, disques qui collent) se cherche par essais : on le suppose,
 * on résout, on vérifie, au plus `kMaxPasses` fois. Rien n'alloue.
 */
class Driveline {
public:
    static constexpr int kMaxPasses = 12;

    void configure(const DrivelineSpec& spec);
    const DrivelineSpec& spec() const { return spec_; }

    double omega(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].omega; }
    void setOmega(int wheel, double omega) { wheels_[static_cast<std::size_t>(wheel)].omega = omega; }
    /** Le porte-satellites de tête, à l'échelle des roues (rad/s) : celui de l'essieu moteur, ou le central. */
    double rootOmega() const;
    /** Somme des inerties des roues motrices (kg·m²). */
    double drivenInertia() const;

    /**
     * Le sol et les freins à ce pas : couple de réaction de chaque roue (Nm, positif : il retient la marche avant), sa pente
     * dR/dω (N·m·s/rad, jamais négative), la borne de la réaction linéarisée (Nm, > 0 ; très grande pour n'en avoir aucune),
     * couple que peuvent donner ses freins (Nm, ≥ 0).
     */
    void prepare(const std::array<double, kWheels>& reactionNm, const std::array<double, kWheels>& stiffness, const std::array<double, kWheels>& limitNm,
                 const std::array<double, kWheels>& brakeNm, double dt);
    /**
     * Le pas, le couple sur la tête valant T = E − K·ω, ω sa vitesse en fin de pas : K = 0 pour un arbre qui pousse d'un couple
     * connu, K > 0 pour un moteur relié sans glissement. Renvoie ω ; rien n'est gardé avant `commit`.
     */
    double solve(double E, double K);
    /** Le même pas, la tête tenue à cette vitesse : un moteur qui ne peut pas tourner à l'envers. */
    double solveHeld(double omega);
    /** Le couple sur la tête du dernier `solve`. */
    double rootTorque() const { return rootTorque_; }
    /** La réponse de la tête à ce pas, ω = a + b·T, dans les régimes de frottement trouvés : b·dt est l'inverse de son inertie vue. */
    double rootGain() const { return rootGain_; }
    void commit();
    /** Ajoute la même vitesse à chaque roue motrice : un pontage de convertisseur qui se referme d'un coup. */
    void shiftDriven(double delta);

    /** Ce que le dernier pas gardé a fait à cette roue : couple de transmission, couple de frein, réaction du sol linéarisée (Nm). */
    double driveNm(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].torque; }
    double brakeNm(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].braking; }
    double reactionUsedNm(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].used; }
    /** La réaction de cette roue est restée à sa borne au dernier pas : le pneu glisse à sa limite. */
    bool reactionSaturated(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].saturated != 0; }
    /** Le transfert Δ du couplage de ce différentiel au dernier pas (Nm, vers la première sortie). 0 avant, 1 arrière, 2 central. */
    double transferNm(int node) const { return nodes_[static_cast<std::size_t>(node)].transfer; }
    /** Les passes qu'il a fallu au dernier pas pour que tous les frottements soient cohérents. */
    int passes() const { return passes_; }

private:
    struct Wheel {
        double omega = 0.0;
        double inertia = 1.0;
        // Le pas en cours.
        double reaction = 0.0;
        double stiffness = 0.0;
        double limit = 1e300;  // la réaction linéarisée ne dépasse pas cette borne
        double brake = 0.0;
        double gain = 0.0;     // dt / (I + dt·dR/dω), dans le régime de la réaction
        int sense = 1;         // le frein : +1 roule en avant, −1 en arrière, 0 tenue
        int saturated = 0;     // la réaction : 0 linéarisée, +1 ou −1 tenue à sa borne
        double torque = 0.0;   // de la transmission
        double next = 0.0;
        double braking = 0.0;  // couple de frein appliqué
        double used = 0.0;     // réaction du sol linéarisée
        // La réponse ω = a + b·τ dans son régime.
        double a = 0.0;
        double b = 0.0;
    };
    struct Node {
        DiffSpec spec;
        int first = 0;         // les deux sorties : roues (0 à 3) ou nœuds (10 + indice)
        int second = 0;
        int mode = 0;          // couplage à friction : 0 collé, +1 ou −1 il glisse, le transfert allant vers la première si +1
        int torqueSign = 1;    // la rampe en prise : +1 traction, −1 frein moteur
        double d0 = 0.0;       // le transfert Δ = d0 + d1·T
        double d1 = 0.0;
        double a = 0.0;        // la réponse ω = a + b·T du porte-satellites
        double b = 0.0;
        double torque = 0.0;
        double transfer = 0.0;
        double next = 0.0;
        bool used = false;
    };

    void guess();
    static double reactionOf(const Wheel& w);
    void respondWheel(Wheel& w) const;
    void respondNode(Node& n);
    void childResponse(int child, double& a, double& b) const;
    void distribute(int child, double torque);
    double childNext(int child) const;
    bool checkWheel(Wheel& w);
    bool checkNode(Node& n);
    double run(double E, double K, bool held, double heldOmega);

    DrivelineSpec spec_;
    std::array<Wheel, kWheels> wheels_{};
    std::array<Node, 3> nodes_{};
    int root_ = 0;
    double dt_ = 0.001;
    double rootTorque_ = 0.0;
    double rootGain_ = 0.0;
    double rootNext_ = 0.0;
    int passes_ = 0;
};

}  // namespace revforge
