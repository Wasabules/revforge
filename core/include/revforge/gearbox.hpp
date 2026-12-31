#pragma once

#include <array>
#include <cstdint>

namespace revforge {

inline constexpr int kMaxGears = 8;

/** Comment les rapports s'engagent. L'ordre compte : la position est la valeur envoyée par le site. */
enum class GearboxKind {
    Synchro,     // manuelle à synchros : le cône met les arbres à la même vitesse avant d'engager
    Dog,         // à crabots, grille en H : pas de cône, les crabots tombent quand l'écart le permet
    Sequential,  // à crabots et barillet : un rapport à la fois, coupure d'allumage à la montée
    DualClutch,  // deux embrayages : le rapport suivant est déjà engagé, le couple passe de l'un à l'autre
    Converter,   // automatique : convertisseur de couple et embrayages sous charge
    Cvt,         // à variation continue : un convertisseur, puis une courroie poussante entre deux poulies qui s'ouvrent et se ferment (cvt.hpp)
    Rollers,     // variateur à galets d'un scooter : une courroie de caoutchouc, des galets, et un embrayage centrifuge (roller_variator.hpp)
    Reducer,     // voiture électrique : un seul rapport, deux étages. En dernier : le site ne le choisit pas
};

enum class ToothForm { Helical, Spur };

/** Familles de rapports : leur écart, et de combien le dernier rapport tire long ou court. */
enum class GearFamily { Matched, Short, Close, Long, Custom };

enum class Flywheel { Single, DualMass };

/**
 * La boîte comme pièce : ce qu'on choisit et qu'on règle. Une valeur nulle laisse le choix au constructeur :
 * le pont et le couple admissible s'adaptent alors à la voiture et au moteur. Tout renseigner rend la boîte
 * indépendante du moteur : elle peut être mal adaptée, et les conséquences sont réelles.
 */
struct GearboxConfig {
    GearboxKind kind = GearboxKind::Synchro;
    int gears = 0;                           // 0 : selon la carrosserie
    GearFamily family = GearFamily::Matched;
    std::array<float, kMaxGears> ratios{};   // famille Custom : rapport de chaque vitesse
    float finalDrive = 0.0f;                 // 0 : choisi pour atteindre la vitesse de pointe
    ToothForm form = ToothForm::Helical;
    float helixDeg = 0.0f;                   // 0 : 28° en denture hélicoïdale
    float moduleMm = 0.0f;                   // 0 : selon la taille de la boîte
    float limitNm = 0.0f;                    // 0 : dimensionnée pour le moteur
    Flywheel flywheel = Flywheel::Single;
    // Le variateur à galets seulement. 0 : d'origine, choisi pour le moteur.
    float rollerG = 0.0f;                    // masse d'un des six galets (g) : plus légers, le moteur tourne plus haut
    float clutchInRpm = 0.0f;                // le régime du moteur où l'embrayage centrifuge commence à prendre
    float contraSpring = 0.0f;               // ressort de la poulie menée, en pour cent de celui d'origine

    bool operator==(const GearboxConfig&) const = default;
};

/** Une paire de pignons : des nombres de dents entiers, dont découlent le rapport et les fréquences. */
struct GearPair {
    int driver = 0;
    int driven = 0;
    float profile = 1.5f;  // rapport de conduite de profil, εα
    float overlap = 0.0f;  // rapport de recouvrement, εβ : zéro en denture droite

    double ratio() const { return driver > 0 ? static_cast<double>(driven) / driver : 0.0; }

    bool operator==(const GearPair&) const = default;
};

/** Une roue folle : elle tourne librement dans son jeu, et c'est elle qui claque. */
struct LooseGear {
    float inertia = 0.0f;      // kg·m²
    float speedRatio = 0.0f;   // vitesse de la roue rapportée à l'arbre primaire
    float gap = 0.0f;          // demi-jeu angulaire à la roue (rad)
    float drag = 0.0f;         // couple de traînée de l'huile et du roulement (Nm)

    bool operator==(const LooseGear&) const = default;
};

inline constexpr int kLooseGears = 4;

/**
 * Le variateur d'une CVT : deux poulies à flasques coniques, une courroie d'acier de longueur fixe. Rien n'y est propre à une voiture : la boîte
 * mesurée par l'agence américaine de l'environnement (docs/modele.md, « La CVT »), agrandie ou réduite selon le couple à passer.
 */
struct CvtSpec {
    bool fitted = false;
    int steps = 0;             // rapports simulés, en modes sport, piste, palettes et en manuelle
    double low = 0.0;          // rapport du variateur le plus court (vitesse primaire / secondaire)
    double high = 0.0;         // le plus long
    double scale = 1.0;        // ce que cette boîte passe, face à celle qui a été mesurée
    double centerMm = 0.0;     // entraxe des poulies
    double beltMm = 0.0;       // longueur de la courroie
    double elementMm = 0.0;    // épaisseur d'un élément
    int elements = 0;          // combien elle en a
    double secondaryInertia = 0.0;  // poulie secondaire et ce qu'elle entraîne, à sa vitesse (kg·m²)

    bool operator==(const CvtSpec&) const = default;
};

/** Le variateur à galets : ses pièces, une fois dimensionnées (roller_variator.hpp). */
struct RollerSpec {
    static constexpr int kRampPoints = 17;
    bool fitted = false;
    double low = 0.0;               // rapport le plus court (vitesse de la poulie menante sur celle de la menée)
    double high = 0.0;              // le plus long
    double size = 1.0;              // face à la courroie d'un 50 cm³
    double centerMm = 0.0;          // entraxe des poulies
    double beltMm = 0.0;            // longueur de la courroie
    double beltWidthMm = 0.0;
    double beltKgPerM = 0.0;
    double cogMm = 0.0;             // pas des crans
    int cogs = 0;
    int rollers = 0;
    double rollerG = 0.0;           // un galet (g), et celui d'origine
    double stockRollerG = 0.0;
    double travelM = 0.0;           // course des flasques menants
    std::array<double, kRampPoints> rampM{};  // R·dR/dx de la rampe, le long de cette course
    double springN = 0.0;           // ressort de la poulie menée, au rapport le plus court
    double springNPerM = 0.0;       // ce qu'il gagne sur la course
    double camNPerNm = 0.0;         // came de couple : poussée par Nm à la poulie menée
    double clutchInRpm = 0.0;       // régime du moteur où l'embrayage prend, et celui d'origine
    double stockClutchInRpm = 0.0;
    double clutchInOmega = 0.0;     // le même, à la poulie menée (rad/s)
    double clutchNmPerRad2 = 0.0;
    double secondaryInertia = 0.0;  // poulie menée et masselottes (kg·m²)
    double drumInertia = 0.0;       // cloche : du côté des roues

    bool operator==(const RollerSpec&) const = default;
};

/** La boîte telle qu'elle a été construite : tout ce qui découle des réglages. */
struct GearboxSpec {
    GearboxKind kind = GearboxKind::Synchro;
    ToothForm form = ToothForm::Helical;
    Flywheel flywheel = Flywheel::Single;
    bool threeShafts = false;  // boîte longitudinale : une paire en prise constante, et un rapport en prise directe
    bool hypoid = false;       // pont à couple conique
    int gears = 0;
    std::array<GearPair, kMaxGears> pairs{};
    GearPair inputPair;                      // prise constante, en boîte à trois arbres
    GearPair reverseIn, reverseOut;          // marche arrière : par un pignon intermédiaire, en denture droite
    GearPair finalPair;
    int directGear = 0;                      // rapport en prise directe : aucune denture chargée dans la boîte (0 : aucun)
    std::array<double, kMaxGears> boxRatio{};
    double reverseRatio = 0.0;
    double finalDrive = 0.0;
    double limitNm = 0.0;                    // couple admissible à l'entrée
    double centerMm = 0.0;                   // entraxe
    double faceMm = 0.0;                     // largeur de denture
    double moduleMm = 0.0;
    double helixDeg = 0.0;
    double inputInertia = 0.0;               // arbre primaire, disque d'embrayage et ce qu'ils entraînent (kg·m²)
    double coneTorqueNm = 0.0;               // couple du cône à simple effet
    double coneRadiusM = 0.0;
    double dragNm = 0.0;                     // traînée à l'arrêt, à l'arbre primaire
    double dragPerRad = 0.0;                 // traînée selon la vitesse (Nm par rad/s)
    double meshEfficiency = 1.0;             // rendement sous charge, jusqu'aux roues
    int dogTeeth = 0;                        // dents de la couronne d'engagement
    std::array<LooseGear, kLooseGears> loose{};
    CvtSpec cvt;                             // `Cvt` seulement
    RollerSpec roller;                       // `Rollers` seulement

    bool operator==(const GearboxSpec&) const = default;

    /** Double cône sur les premiers rapports, où l'écart de vitesses et l'inertie sont les plus grands. */
    double coneTorqueFor(int gear) const;
    /** Fréquence d'engrènement du rapport engagé, pour un arbre primaire à ce régime (Hz). */
    double meshHz(int gear, double inputRpm) const;
};

/**
 * L'état mécanique de la boîte à cet instant, tel que son bruit en a besoin. Le son ne regarde jamais le régime du
 * moteur pour faire siffler les dents : seulement les vitesses des arbres et le couple qui les traverse.
 */
struct GearboxDrive {
    float inputOmega = 0.0f;     // arbre primaire (rad/s)
    float outputOmega = 0.0f;    // arbre de sortie, avant le pont (rad/s)
    float torqueNm = 0.0f;       // couple à l'entrée : positif si le moteur tire, négatif en frein moteur
    float acyclism = 0.0f;       // accélération angulaire de l'arbre primaire à chaque explosion (rad/s²)
    int firings = 4;             // explosions par cycle de 720°
    int gear = 0;                // rapport en prise : 0 aucun, -1 marche arrière
    bool running = false;        // le moteur a pris
    float coneSlip = 0.0f;       // écart de vitesses sur le cône pendant la synchronisation (rad/s)
    float coneTorque = 0.0f;     // couple que porte le cône (Nm)
    float grind = 0.0f;          // écart de vitesses quand le baladeur force sur les crabots (rad/s) : ça gratte
    float clutchSlip = 0.0f;     // puissance dissipée dans l'embrayage (kW)
    float pedal = 0.0f;          // butée d'embrayage appuyée, 0 à 1
    double impacts = 0.0;        // énergie cumulée des chocs : engagement, crabots, reprise du jeu (J)
    double selectorClicks = 0.0; // nombre cumulé de mouvements du baladeur, pour l'étouffer selon la force
    float variatorRatio = 0.0f;  // CVT, variateur à galets : le rapport du variateur à cet instant (0 : pas de variateur)
    float beltMs = 0.0f;         // les mêmes : vitesse de la courroie (m/s)
    float beltSlipMs = 0.0f;     // les mêmes : ce qu'elle glisse sur les poulies (m/s)
    float clampBar = 0.0f;       // CVT : pression qui serre la courroie (bar)
    float beltPullN = 0.0f;      // variateur à galets : ce que tirent ensemble les deux brins (N)
};

/** Ce que le moteur et la voiture imposent à une boîte : rien de tout cela n'est fixé par elle. */
struct GearboxContext {
    int defaultGears = 5;
    double engineTorqueNm = 200.0;
    double topTorqueNm = 180.0;  // couple et régime de la puissance maximale, et ralenti : ce que règle un variateur à galets
    double topRpm = 6000.0;
    double idleRpm = 800.0;
    double topOverall = 0.0;     // démultiplication totale qui atteint la puissance maximale à la vitesse de pointe
    bool rearOrAll = false;      // propulsion ou intégrale : boîte longitudinale, pont conique
    bool allWheels = false;
    bool electric = false;
};

/** Construit la boîte : rapports, dents, inerties, couple admissible. Déterministe, sans bibliothèque mathématique. */
GearboxSpec designGearbox(const GearboxConfig& config, const GearboxContext& context);

/** Le rendement de la chaîne seul, avant d'avoir construit la boîte. */
double drivelineEfficiency(GearboxKind kind, ToothForm form, bool rearOrAll, bool allWheels);

}  // namespace revforge
