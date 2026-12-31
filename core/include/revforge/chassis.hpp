#pragma once

#include "revforge/motorcycle.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/tmeasy.hpp"
#include "revforge/vec3.hpp"

namespace revforge {

/**
 * Ce qui tient et guide les roues d'une voiture : suspension, direction, freins, aérodynamique, pneus, masses. `chassisSpecOf` le
 * tire de la voiture (carrosserie, masse, jante, place du moteur), avec les valeurs de l'étude docs/vehicule.md (§ 3 à § 6 et sa
 * synthèse) ; chaque valeur peut être retouchée. Voir « La dynamique du véhicule » dans docs/modele.md.
 *
 * Le repère de la caisse est celui de l'ISO 8855 : x vers l'avant, y vers la gauche, z vers le haut, l'origine au centre de gravité
 * de la caisse suspendue. Les grandeurs « à la roue » sont rapportées au déplacement vertical du centre de la roue (rapport 1).
 */

/** Un essieu : ses deux coins, leur suspension, leurs pneus, leurs freins. */
struct AxleSpec {
    /** Position de l'essieu depuis le centre de gravité suspendu (m, positive vers l'avant) ; demi-voie (m). */
    double xM = 0.0;
    double halfTrackM = 0.7;
    /** Masse non suspendue d'un coin (kg) : roue, pneu, moyeu, frein, une part des bras. */
    double unsprungKg = 40.0;
    /** Charge statique d'une roue (N) et part suspendue (N) : le ressort la porte à son point d'équilibre. */
    double staticLoadN = 3000.0;
    double springPreloadN = 2600.0;
    /** Ressort à la roue (N/m), et ce qui fixe sa raideur : fréquence de caisse sans le pneu (Hz). */
    double springNPerM = 15000.0;
    double rideHz = 1.2;
    /** Amortisseur bilinéaire, à la roue (N·s/m) : compression et détente sous le coude, puis au-delà. */
    double bumpDamping = 700.0;
    double reboundDamping = 1500.0;
    double bumpDampingHigh = 350.0;
    double reboundDampingHigh = 780.0;
    double dampingKneeMs = 0.13;
    /** Barre antiroulis de l'essieu (N·m/rad, au roulis de l'essieu). */
    double antiRollNmPerRad = 0.0;
    /** Centre de roulis au-dessus du sol (m). */
    double rollCenterM = 0.1;
    /**
     * Le frottement sec de la suspension (tige et joints de l'amortisseur, rotules, silentblocs), à la roue : sa borne (N), et le
     * déplacement sur lequel il s'établit (m), celui de ses élastomères et de ses joints. Dahl : dF/dz = (F_c/z_c)·(1 − F/F_c·signe(ż)).
     */
    double frictionN = 100.0;
    double frictionSlideM = 0.0005;
    /**
     * La géométrie du train vue de côté : la tangente de l'angle du chemin du contact, roue bloquée sur le porte-moyeu (freinage, freins
     * au moyeu), et de celui du centre de la roue (traction, différentiel porté par la caisse). À l'avant, l'anti-plongée au freinage et
     * l'anti-cabrage en traction ; à l'arrière, l'anti-soulèvement au freinage et l'anti-affaissement en traction (`ChassisChoice`, en parts).
     */
    double brakeTan = 0.0;
    double driveTan = 0.0;
    /** Débattements depuis l'équilibre (m), et l'engagement de la butée avant la fin de la compression (m). */
    double bumpTravelM = 0.09;
    double reboundTravelM = 0.10;
    double bumpStopEngageM = 0.025;
    /** Le pneu. */
    TmeasySpec tyre;
    /** Couple de frein d'une roue, pression au maximum (N·m). */
    double brakeMaxNm = 1000.0;
    /** Portance de l'essieu, C_z·S (m², positive en portance). */
    double liftArea = 0.0;
    /**
     * Cinématique et élasticités (« K&C »). Carrossage et pince statiques (rad ; carrossage négatif : le haut de la roue vers
     * l'intérieur ; pince positive : l'avant de la roue vers l'intérieur). Les autres sont rapportés à ce qui les cause : le roulis de
     * l'essieu (sa suspension, (c_g − c_d)/voie), la force latérale de la roue, le moment autour de son pivot. Un braquage positif
     * fait sous-virer : il ouvre les roues avant vers l'extérieur du virage, ferme les roues arrière vers l'intérieur.
     */
    double staticCamber = 0.0;
    double staticToe = 0.0;
    /** La part du roulis de la caisse que la roue garde par rapport au sol : 1, elle suit la caisse (un coulisseau) ; 0, essieu rigide. */
    double rollCamber = 1.0;
    /** Braquage par radian de roulis de l'essieu. */
    double rollSteer = 0.0;
    /** Braquage par newton de force latérale de la roue (rad/N). */
    double lateralSteer = 0.0;
    /** Carrossage par newton de force latérale (rad/N) : la roue penche à l'opposé de la force. */
    double lateralCamber = 0.0;
    /**
     * Braquage par N·m de moment autour du pivot (moment d'autoalignement, et force latérale sur la chasse mécanique) : l'élasticité
     * de la direction volant tenu à l'avant, celle des bras à l'arrière. Il suit le sens du moment, qui ramène la roue dans l'axe.
     */
    double alignSteer = 0.0;
    /** Chasse mécanique au sol (m) : la force latérale agit derrière le pivot. 0 à l'arrière. */
    double casterTrailM = 0.0;
};

/** La direction (docs/vehicule.md, § 4). */
struct SteeringSpec {
    /** Démultiplication volant/roue, et braquage maximal de la roue (rad). */
    double ratio = 14.0;
    double maxRoadAngle = 0.628;
    /** Part de l'épure d'Ackermann (0 : direction parallèle, 1 : Ackermann complet). */
    double ackermann = 0.6;
    /**
     * L'assistance électrique : l'effort à la jante que laisse une carte de fournisseur (Volvo, Ljungberg, KTH), selon la force de la
     * crémaillère et la vitesse (`driverTorqueNm`). La force se lit au volant par le rayon du pignon. Fausse : une direction manuelle.
     */
    bool assist = true;
    double pinionRadiusM = 0.008;
    /** Le frottement de la direction à la jante, moteur compensé (N·m), et l'angle de volant sur lequel il s'établit (rad). */
    double frictionNm = 0.7;
    double frictionSlideRad = 0.026;
};

/** Les freins (docs/vehicule.md, § 5). */
struct BrakeSpec {
    /** Frein à main : couple total des deux roues arrière, levier tiré à fond (N·m). */
    double handbrakeNm = 900.0;
    /**
     * La pression suit la pédale en ce temps, de zéro au maximum (s). Plus de 550 bar/s à l'avant au freinage d'urgence, 60 à 100 bar
     * pendant la régulation de l'ABS sur le sec (TRL PPR 227, 2008) : la pression qui bloque les roues, 80 bar, est ici 1/1,3 du
     * maximum, qui vaut donc 104 bar, atteint en 0,17 s à 600 bar/s (calculé). L'étude supposait 0,1 à 0,2 s.
     */
    double riseSeconds = 0.17;
    /** L'ABS est monté. */
    bool abs = true;
};

struct ChassisSpec {
    Body body = Body::City;
    /** Masse totale, masse suspendue (kg). */
    double massKg = 1125.0;
    double sprungKg = 983.0;
    /** Inerties de la caisse suspendue autour de son centre de gravité (kg·m²) : roulis, tangage, lacet. */
    Vec3 inertia{302.0, 1461.0, 1442.0};
    double wheelbaseM = 2.45;
    /** Hauteur du centre de gravité de la voiture complète, puis de la caisse suspendue (m, depuis le sol à l'équilibre). */
    double cgHeightM = 0.55;
    double sprungCgHeightM = 0.588;
    /** Part du poids sur l'avant, voiture complète. */
    double frontShare = 0.58;
    /** Rayon de roulement (m) : celui de la transmission (`wheelRadiusM`). */
    double wheelRadiusM = 0.28;
    AxleSpec front;
    AxleSpec rear;
    SteeringSpec steering;
    BrakeSpec brakes;
    /** Traînée C_x·S (m²), et le centre de poussée au-dessus du sol (m) : à mi-hauteur de la caisse (supposé). */
    double dragArea = 0.68;
    double pressureHeightM = 0.75;
    /** Masse volumique de l'air (kg/m³) : celle du jour (`roadLoadN`). */
    double airDensity = 1.2;
    /** Inertie d'une roue autour de son axe (kg·m²) : celle de la transmission (`drivelineSpecOf`). */
    double wheelInertia[4] = {0.8, 0.8, 0.774, 0.774};
    /**
     * Un deux-roues (`moto.fitted`). Ses deux roues sont chacune une paire confondue, au même endroit : `front` et `rear` y décrivent la roue
     * entière (charge, masse, ressort, frein), la demi-voie est nulle, et seule la roue de gauche de chaque paire touche le sol et sonne.
     */
    MotorcycleSpec moto;

    const AxleSpec& axle(int wheel) const { return wheel < 2 ? front : rear; }
    AxleSpec& axle(int wheel) { return wheel < 2 ? front : rear; }
};

/** L'architecture d'un train : elle fixe ses valeurs de K&C par défaut. */
enum class Suspension { MacPherson, DoubleWishbone, TwistBeam, MultiLink, RigidAxle };

/** Pose sur un essieu les valeurs de K&C publiées pour cette architecture (voir chassis.cpp, et docs/modele.md). */
void axleKinematics(AxleSpec& axle, Suspension kind, bool front);

/** Les entrées de l'étude par carrosserie (§ 3 et synthèse) : ce qui est choisi, le reste en est calculé. */
struct ChassisChoice {
    double trackM = 1.43;
    double rideHzFront = 1.15;
    double rideHzRear = 1.30;
    /**
     * L'amortisseur, rapporté au critique de la caisse sur son ressort, 2·√(K·m) : ζ moyen (détente et compression) sous le coude, et la
     * part de cette pente qui reste au-delà.
     */
    double damping = 0.45;
    double dampingHighShare = 0.30;
    double rollShareFront = 0.65;
    double rollGradientDegPerG = 6.0;
    double rollCenterFrontM = 0.08;
    double rollCenterRearM = 0.15;
    double bumpTravelM = 0.09;
    double reboundTravelM = 0.10;
    double bumpStopEngageM = 0.025;
    double unsprungFrontKg = 38.0;
    double unsprungRearKg = 33.0;
    double tyreVerticalFront = 200000.0;
    double tyreVerticalRear = 200000.0;
    /** Rapports k_x, k_y, k_z de la NHTSA : I = k·m·(T/2)² en roulis, k·m·(L/2)² en tangage et en lacet. */
    Vec3 inertiaShares{0.668, 0.998, 1.024};
    /** Charge de référence F_N des pneus avant et arrière (N) : 4 kN × charge maximale de l'indice / 615 kg. */
    double tyreLoadFront = 4000.0;
    double tyreLoadRear = 4000.0;
    /** L'adhérence des pneus arrière face à ceux de l'avant : plus larges, sur une monoplace. */
    double tyreRearGrip = 1.0;
    TyreGrade grade = TyreGrade::Touring;
    TyreShape tyreShape = TyreShape::HighProfile;
    double steeringRatio = 14.0;
    double maxRoadAngleDeg = 36.0;
    double ackermann = 0.6;
    double brakeFrontShare = 0.77;
    double brakeGrip = 1.0;
    double handbrakeNmAtReference = 900.0;
    double referenceMassKg = 1125.0;
    bool abs = true;
    double liftFront = 0.05;
    double liftRear = 0.10;
    /**
     * La part du report de charge du freinage que les trains portent eux-mêmes : anti-plongée à l'avant, anti-soulèvement à l'arrière (la
     * définition usuelle, à la répartition de freinage de la voiture) ; et celle de la traction : anti-cabrage à l'avant, anti-affaissement
     * à l'arrière, si l'essieu est moteur.
     */
    double antiDive = 0.22;
    double antiLift = 0.59;
    double antiLiftDrive = 0.09;
    double antiSquat = 0.25;
    /** Le frottement sec de chaque coin, à la roue (N). */
    double frictionFrontN = 130.0;
    double frictionRearN = 75.0;
    /** Carrossage et pince statiques, par roue (°) : négatif, le haut vers l'intérieur ; positive, l'avant vers l'intérieur. */
    double camberFrontDeg = -0.6;
    double camberRearDeg = -1.4;
    double toeFrontDeg = 0.08;
    double toeRearDeg = 0.04;
    /** L'architecture des trains, d'où viennent leurs K&C (`axleKinematics`). */
    Suspension frontSuspension = Suspension::MacPherson;
    Suspension rearSuspension = Suspension::TwistBeam;
};

/** Les choix de l'étude pour cette carrosserie. */
ChassisChoice chassisChoiceOf(Body body);
/** Le châssis de cette voiture : les choix de sa carrosserie, et le reste calculé pour sa masse, sa jante et la place de son moteur. */
ChassisSpec chassisSpecOf(const Powertrain& p);
/** Le même, avec d'autres pneus (λ_μ, § 2). */
ChassisSpec chassisSpecOf(const Powertrain& p, TyreGrade grade);
/** Le même, depuis des choix retouchés. */
ChassisSpec chassisSpecOf(const Powertrain& p, const ChassisChoice& choice);

/**
 * Le gradient de roulis de la caisse par rapport au sol (°/g) : ressorts et barres en série avec les pneus, et le moment de la
 * pesanteur sur le centre de gravité que le roulis déplace. C'est ce que mesure un essai, et ce que vise `chassisSpecOf`.
 */
double rollGradientDegPerG(const ChassisSpec& spec);
/** Le diamètre de braquage entre trottoirs que donnent la démultiplication, le braquage maximal et l'Ackermann (m). */
double turningCircleM(const ChassisSpec& spec);

}  // namespace revforge
