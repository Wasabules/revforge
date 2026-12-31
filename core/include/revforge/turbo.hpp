#pragma once

#include "revforge/anti_lag.hpp"
#include "revforge/ecu.hpp"
#include "revforge/charge_air.hpp"
#include "revforge/engine_config.hpp"
#include "revforge/turbo_pipe.hpp"

namespace revforge {

/** Ce que la wastegate laisse passer, grande ouverte, face à la turbine. */
inline constexpr double kWastegateOverTurbine = 2.0;

/**
 * Le turbocompresseur, tel que le moteur le dimensionne : roues, inertie de l'arbre, turbine, volumes.
 * Tout découle de la cylindrée, du régime maximal, de la pression demandée et de la taille choisie.
 */
struct TurboSpec {
    bool diesel = false;
    double displacementM3 = 0.002;
    double targetBar = 1.0;      // pression tenue par la soupape de décharge, au-dessus de l'atmosphère
    double redlineRpm = 6800.0;

    double wheelDiameterM = 0.056;  // sortie de la roue du compresseur
    double turbineRadiusM = 0.023;
    double inertia = 2.7e-5;        // arbre et deux roues (kg·m²)
    double turbineK = 2e-5;         // débit de la turbine, loi de l'ellipse (kg·√K/(s·Pa))
    double wastegateK = 2e-5;
    double ratedPassageK = 4e-5;    // ce qu'il faut à tout le gaz du point nominal, turbine et wastegate ensemble
    double frictionW = 800.0;       // paliers, à `referenceOmega`
    double referenceOmega = 14000.0;  // l'arbre au point nominal (rad/s) : c'est lui, le 1 de `TurboState::shaftShare`
    double ratedFlow = 0.2;         // débit d'air au point nominal (kg/s)
    double tipLimit = 520.0;        // vitesse de bout de pale que les roues supportent (m/s)

    double chargeVolumeM3 = 0.006;  // conduits et échangeur, entre le compresseur et le papillon
    double ductInertance = 500.0;   // L/S du conduit (1/m) : c'est lui qui donne son rythme au pompage
    double filterDrop = 1.0;        // perte du filtre, Pa par (kg/s)²
    double coolerDrop = 1.0;        // perte de l'échangeur, Pa·(kg/m³) par (kg/s)²
    double lineDrop = 1.0;          // contre-pression de la ligne, Pa par (kg/s)²
    double ratedBackPa = 0.0;       // ce que coûte un turbo bien apparié au point nominal : pression d'échappement moins pression de charge
    bool blowOffValve = true;       // sans soupape : l'air revient par le compresseur (pompage, flutter)
    double blowOffArea = 4.5e-4;    // m²
    AirFilter inletFilter = AirFilter::Stock;  // ce qui fixe la température à l'entrée du compresseur
    EnginePlacement inletPlacement = EnginePlacement::Front;
    bool inletOpenAir = false;  // une moto ou une monoplace : pas de compartiment moteur à respirer
    TurboPipeSpec pipe;             // le tube avant la turbine : inactif à la longueur de référence
    /**
     * L'air du jour, où le compresseur aspire, où la ligne débouche, et contre lequel la soupape à ressort tient sa pression
     * (`targetBar` reste relative). Le dimensionnement, lui, est fait dans l'air de référence : ces deux champs n'y entrent pas.
     */
    double ambientPa = 101325.0;
    double ambientK = 293.0;
    EcuExhaust ecu;                 // la carte du calculateur, si elle s'écarte de l'origine : avance et richesse
    double turbineEtaShare = 1.0;   // rendement de la turbine, en part du nominal : moins d'1 aubes d'une géométrie variable fermées (twin_turbo.cpp)
    double pulseGain = 0.0;         // ce que deux entrées ajoutent à la puissance de la turbine, tant que les bouffées y arrivent entières
    double electricW = 0.0;         // le moteur électrique sur l'arbre (W) : 0 sans (`EngineConfig::electricTurboKw`)
    ChargeCoolerSpec cooler;        // l'échangeur : air-air d'origine, sauf réglage (charge_air.cpp)
};

/** Ce qui change d'une milliseconde à l'autre, en unités physiques. */
struct TurboState {
    double shaftOmega = 0.0;      // rad/s
    double shaftShare = 0.0;      // rapportée à la vitesse nominale
    double chargePa = 101325.0;   // avant le papillon, après l'échangeur
    double plenumPa = 101325.0;   // après le papillon
    double outletPa = 101325.0;   // sortie du compresseur, avant l'échangeur
    double inletPa = 101325.0;    // entrée du compresseur, après le filtre
    double turbineInPa = 101325.0;
    double compressorFlow = 0.0;  // kg/s, négatif quand l'air revient (pompage)
    double blowOffFlow = 0.0;     // kg/s
    double engineFlow = 0.0;      // kg/s
    double wastegate = 0.0;       // 0 fermée, 1 ouverte
    double blowOff = 0.0;         // 0 fermée, 1 ouverte
    double compressorOutK = 293.0;
    double coolerOutK = 293.0;
    double turbineInK = 293.0;
    double turbinePowerW = 0.0;
    double compressorPowerW = 0.0;
    double electricPowerW = 0.0;  // ce que le moteur électrique de l'arbre fournit
};

/** Ce que le son doit savoir du turbo : la vitesse réelle de l'arbre et les débits. */
struct TurboDrive {
    float shaftHz = 0.0f;
    float shaftShare = 0.0f;
    float flowShare = 0.0f;       // débit du compresseur, rapporté au débit nominal
    float blowOffShare = 0.0f;    // force du jet par la soupape : 1 pour tout le débit nominal d'un 2,0 L à 1,3 bar (`releaseLoudness`)
    float backflowShare = 0.0f;   // de même, pour l'air qui revient par le compresseur
    float wastegate = 0.0f;
    float wastegateFlowShare = 0.0f;  // ce qui contourne la turbine, rapporté au débit nominal
    AntiLagDrive antiLag;
    float levelShare = 1.0f;      // niveau du sifflement d'un turbo parmi deux, plus petit : exactement 1 pour un turbo simple
    float passage = 1.0f;         // ce que la turbine et sa wastegate laissent passer, rapporté à `TurboSpec::ratedPassageK`
};

/** Ce qu'il faut savoir du moteur à chaque pas. */
struct TurboInput {
    double rpm = 0.0;
    double fill = 0.0;      // remplissage 0-1 : le papillon, ou le carburant d'un diesel
    double breathing = 1.0; // respiration du moteur à ce régime, 1 au pic de couple
    bool burning = false;
    AntiLagCommand antiLag;
    double carbRichness = 0.0;  // 1/λ imposé par un carburateur, qui ne dose pas sur commande. 0 : un calculateur qui dose.
    EcuExhaust ecu;             // ce que le calculateur retarde ou coupe à ce pas (la carte est dans `TurboSpec::ecu`)
    /**
     * L'ouverture que demande une régulation électronique à la membrane, 0 fermée à 1 ouverte (voir `boost_control.hpp`).
     * Négative : la wastegate à ressort, qui s'ouvre seule contre la pression de charge. La protection des roues garde le dernier mot.
     */
    double gateDemand = -1.0;
    double cooledK = 0.0;       // la sortie de l'échangeur, quand l'air de charge la calcule (air-eau, aucun). 0 : l'air-air.
    /** La vitesse de la voiture (m/s), dont l'air traverse le faisceau air-air. Par défaut, la soufflerie du banc de la fiche. */
    double coolingAirMs = kChargeReferenceSpeedMs;
    /**
     * Le banc d'étalonnage de la régulation (boost_control.cpp) : le faisceau air-air déjà stabilisé, à l'équilibre de ce qui le
     * traverse, comme le suppose `turboSteady`. Sa masse thermique (une constante de temps de 5 à 20 s) est une dérive lente que
     * l'intégrale rattrape, pas la réponse de l'arbre que l'échelon doit mesurer.
     */
    bool settledCooler = false;
};

/** Le point d'équilibre à pleine charge : ce que donnent les courbes de la fiche. */
struct TurboSteady {
    double boost = 0.0;       // part de la pression demandée, 0 à 1
    double chargePa = 101325.0;
    double turbineInPa = 101325.0;
    double shaftRpm = 0.0;
    double wastegate = 0.0;
    double flow = 0.0;
    double outK = 293.0;      // sortie du compresseur
    double coolK = 293.0;     // sortie de l'échangeur
};

/**
 * L'amplitude du jet d'une soupape ou d'un retour par la roue, face à celle d'un 2,0 L à 1,3 bar : la puissance d'un jet suit ṁ·Δp, son amplitude
 * la racine. Un turbo de 1 kg/s à 3,5 bar souffle 11 dB plus fort, celui d'un 1,2 L 2 à 3 dB moins.
 */
double releaseLoudness(double ratedFlowKgS, double targetBar);
/** Ce qu'il en reste au plus, avant cette échelle : au-delà, le jet est bloqué. */
inline constexpr double kReleaseMostShare = 1.5;
inline constexpr double kBackflowMostShare = 0.6;

/**
 * L'arbre, et l'air autour de lui.
 *
 *   J·ω·dω/dt = P_turbine − P_compresseur − P_paliers
 *
 * Turbine : loi de l'ellipse de Stodola pour la pression d'admission, rendement selon la vitesse réduite U/c.
 * Compresseur : caractéristique cubique de Moore et Greitzer, inertie de l'air dans le conduit, volume entre le
 * compresseur et le papillon. Le pompage et le flutter en sortent seuls : pas de minuterie, pas d'enveloppe.
 *
 * Avance par pas fixes : déterministe, et sans fonction de la bibliothèque mathématique autre que `sqrt`.
 */
class TurboCharger {
public:
    /** Garde l'état : changer un réglage en marche ne doit pas arrêter l'arbre. */
    void setSpec(const TurboSpec& spec);
    void step(double dt, const TurboInput& input);

    const TurboSpec& spec() const { return spec_; }
    const TurboState& state() const { return state_; }
    /** Pression avant le papillon, en part de la pression demandée. Négative : sous l'atmosphère. */
    double boost() const;
    /** Couple que coûte la contre-pression au moteur (Nm), positif quand elle freine. */
    double backPressureNm(double fill) const;
    TurboDrive drive() const;
    /** Ce que fait l'anti-lag à ce pas. Tout à zéro sans lui. */
    const AntiLagState& antiLag() const { return antiLag_; }

    /** Le gaz à la sortie des cylindres : celui de la turbine, sauf si un tube ajouté les sépare. C'est là que s'enflamme ce qui arrive imbrûlé. */
    double collectorK() const { return spec_.pipe.active && spec_.pipe.extraM > 0.0 ? pipe_.portK : state_.turbineInK; }
    /** Le faisceau de l'air-air : la température de ses tranches (finitions). */
    const AirCoolerCore& cooler() const { return core_; }

private:
    struct AntiLagExhaust {
        AntiLagCommand command;
        double dt = 0.001;
        double engineAir = 0.0;   // kg/s
        double fuelPerAir = 0.0;
        double heatValue = 0.0;   // J/kg de carburant
        double gasCp = 0.0;
        double heatRiseK = 0.0;   // échauffement du gaz si tout le carburant lui revenait
        double carbRichness = 0.0;  // voir `TurboInput`
    };
    /** Le gaz et sa température quand l'anti-lag s'en mêle : anti_lag.cpp. */
    void antiLagExhaust(const AntiLagExhaust& in, double& gas, double& hotTarget);

    TurboSpec spec_;
    TurboState state_;
    AntiLagState antiLag_;
    double lastGas_ = 0.0;
    bool antiLagOn_ = false;
    AntiLag antiLagKind_ = AntiLag::Off;
    double omegaSquared_ = 0.0;
    bool valveHeld_ = false;
    TurboPipeState pipe_;
    AirCoolerCore core_;
};

/** L'échangeur à l'équilibre au banc : l'air-air ε-NTU devant la soufflerie, ou celui du réglage (charge_air.cpp). */
double turboCoolerOutletK(const TurboSpec& spec, double hotK, double flow);
/**
 * Ce que l'air-air change au couple de base d'un turbo, calibré sur l'échangeur d'origine (`stockCoolerOutletK`) : la densité de la
 * charge, T_origine/T, à pression égale. 1 avec un autre échangeur, dont l'air de charge tient compte.
 */
double turboCoolerTorqueShare(const TurboSpec& spec, double hotK, double flow, double coolK);

/** Ce dont le calcul a besoin pour dimensionner le turbo. */
TurboSpec turboSpecFor(const EngineConfig& engine, double breathingAtRated);
/** L'équilibre à pleine charge, pour ce régime. */
TurboSteady turboSteady(const TurboSpec& spec, double rpm, double breathing);
/** Le couple perdu au point d'équilibre à cause de la contre-pression (Nm). */
double turboBackPressureNm(const TurboSpec& spec, double chargePa, double turbineInPa, double flow, double fill);
/** La densité de la charge, à pression égale, quand l'air arrive au compresseur plus chaud de `inletRiseK` (1 : rien ne change). */
double turboChargeDensityShare(double boostBar, double boost, double inletRiseK, double flowShare);
/**
 * L'air piégé dans cet air du jour, rapporté à celui de l'air de référence, à même part `boost` de la pression demandée
 * `boostBar` : la pression de charge (l'atmosphère plus la pression relative), et sa température après le compresseur,
 * l'échangeur et les parois. Exactement 1 dans l'air de référence.
 */
double turboAmbientChargeShare(double boostBar, double boost, double inletRiseK, double flowShare, double ambientPa, double ambientK);

/**
 * Le gaz à la sortie des cylindres, le modèle de `TurboCharger` : la part de l'énergie du carburant qu'il emporte, et
 * l'échauffement (K) si elle lui revenait toute, à ce remplissage. Pour qui n'a pas de turbo : le calculateur.
 */
double exhaustHeatShare(bool diesel, double redlineRpm, double rpm, double fill);
double exhaustHeatRiseK(bool diesel, double fill);

}  // namespace revforge
