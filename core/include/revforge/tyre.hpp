#pragma once

namespace revforge {

/**
 * Le pneu en glissement longitudinal pur : la « formule magique » de Pacejka,
 *
 *     F = D · sin(C · atan(φ)),   φ = B·κ − E·(B·κ − atan(B·κ)),   D = μ · N,   B · C · D = K,
 *
 * avec κ = (ωr − v) / max(v, v_bas) le glissement de la norme SAE J670, pris entre −1 et 1. La force monte avec le glissement
 * jusqu'à un sommet à 12,2 %, puis retombe : 71 % du sommet roue bloquée ou patinant franchement (|κ| ≥ 1).
 *
 * Les quatre coefficients sont ceux d'un seul pneu, d'un seul ajustement : l'exemple MF 6.1 de TNO, un 205/60R15 à sa charge
 * nominale de 4 kN (fichier `sample.tir` d'ExternData). C'est aussi la forme du pneu de la brique véhicule (tmeasy.hpp, à la même
 * charge) : `tyre_test.cpp` tient les deux ensemble. Voir « La loi du pneu » dans docs/modele.md, et ce qui y est supposé.
 */

/** μ au sommet, sur route sèche : D / N (PDX1). */
inline constexpr double kTyreGrip = 1.0422;
/** K / N, la raideur de glissement rapportée à la charge (PKX1). */
inline constexpr double kTyreSlipStiffness = 21.687;
/** C, la forme (PCX1) : avec E, ce qui reste en glissement franc. */
inline constexpr double kTyreShape = 1.579;
/** E, la courbure (PEX1) : avec B et C, où est le sommet. PEX4 (0,0017 entre traction et freinage) est négligé : la loi est impaire. */
inline constexpr double kTyreCurvature = 0.11113;
/**
 * Le domaine de l'ajustement, en |κ| (KPUMIN, KPUMAX). Au-delà, le pneu garde la force du bord, comme le font MFeval et Chrono, et
 * comme TMeasy garde son glissement franc : la formule y redescendrait jusqu'à 61 % sans qu'une mesure le dise.
 */
inline constexpr double kTyreSlipRange = 1.0;
/** Sous cette vitesse, le glissement se rapporte à elle : à l'arrêt, ωr − v n'a plus de vitesse à diviser (VXLOW, 1 m/s). */
inline constexpr double kTyreLowSpeedMs = 1.0;

/**
 * Le niveau d'adhérence selon le pneu (`CarConfig::tyre`, et la brique véhicule) : λ_μ, qui multiplie le sommet, et la force à chaque
 * glissement avec lui. `Touring`, exactement 1, est le pneu ci-dessus.
 */
enum class TyreGrade { Touring, Summer, Sport, SemiSlick, Drag, Slick };
double tyreGradeGrip(TyreGrade grade);

/** B, tiré des précédents : K / (C · μ). */
double tyreStiffnessFactor();
/** La part du sommet que donne ce glissement, de −1 à 1 (impaire ; constante au-delà de `kTyreSlipRange`). */
double tyreGripShare(double slipRatio);
/** Sa pente, d(part)/dκ : négative au-delà du sommet, nulle au-delà de `kTyreSlipRange`. */
double tyreGripSlope(double slipRatio);
/** Le glissement du sommet, κ*. */
double tyrePeakSlip();
/** Le glissement, sur la montée de la courbe, où le pneu donne cette part de son sommet (0 à 1). */
double tyreSlipForShare(double share);
/** Le glissement longitudinal : (roue − voiture) / max(voiture, `kTyreLowSpeedMs`), vitesses en m/s. */
double tyreSlipRatio(double wheelMs, double carMs);

/** Le contact des roues motrices à ce pas. */
struct TyreContact {
    double forceN = 0.0;      // la force au sol, positive quand la roue tire
    double perWheelMs = 0.0;  // dF/d(ωr) (N·s/m), jamais négative : de quoi intégrer la roue sans osciller
    double slipRatio = 0.0;   // κ
};

/** La force des roues motrices, dont `peakN` est le sommet (μ · N), à ces vitesses de roue et de voiture (m/s). */
TyreContact tyreContact(double peakN, double wheelMs, double carMs);

}  // namespace revforge
