#pragma once

#include "revforge/tyre.hpp"

namespace revforge {

/**
 * Le pneu de la brique véhicule : TMeasy (Rill), en glissement combiné, avec la dynamique du premier ordre de sa carcasse. Voir
 * « La dynamique du véhicule » dans docs/modele.md, et l'étude docs/vehicule.md, § 2, d'où viennent toutes les valeurs.
 *
 * Il ne sert qu'à la brique véhicule (vehicle.hpp). Le pneu de Pacejka (tyre.hpp), celui du modèle interne et des roues d'un
 * hôte, ne change pas.
 *
 * Les glissements sont ceux de Rill, rapportés à la vitesse de roulement : s_x = (r·Ω − v_x)/(r·|Ω| + v_N), s_y = −v_y/(r·|Ω| +
 * v_N). Une roue qui patine sur place donne s_x → 1 ; une roue bloquée, s_x → −∞. Le s_x de TMeasy vaut κ/(1 + κ) avec le κ de la
 * SAE J670 (tyre.hpp) : même pente à l'origine, mais un sommet symétrique en s_x n'est pas symétrique en κ.
 *
 * Les forces sont celles du sol sur la roue, dans le repère de la roue posé sur le sol : x vers l'avant de la roue, y vers sa
 * gauche. Rien n'y passe par la bibliothèque mathématique hors `sqrt`.
 */

/** Une direction du pneu à une charge : les cinq points de TMeasy, rapportés à cette charge (forces et pentes par newton). */
struct TmeasyCurve {
    double slope = 0.0;      // dF0/F_z : pente à l'origine (par unité de glissement)
    double peakSlip = 0.0;   // s_M
    double peak = 0.0;       // F_M/F_z
    double slideSlip = 0.0;  // s_S : début du glissement franc
    double slide = 0.0;      // F_S/F_z
};

/**
 * Un pneu. Les valeurs par défaut sont le jeu recommandé par l'étude (§ 2, « Le jeu recommandé ») : la forme de l'exemple TNO MF 6.1
 * 205/60R15 (calculée), ce que TNO ne donne pas venant de Chrono et de Rill.
 */
struct TmeasySpec {
    /** F_N : la charge de référence (N). 4 kN pour le 205/60R15 de TNO ; une autre taille suit son indice de charge (supposé). */
    double nominalLoadN = 4000.0;
    /** En long et en travers, à F_N et à 2·F_N. */
    TmeasyCurve x[2] = {{21.7, 0.12, 1.04, 0.50, 0.74}, {23.5, 0.12, 0.96, 0.50, 0.71}};
    TmeasyCurve y[2] = {{13.3, 0.16, 0.88, 0.97, 0.83 * 0.88}, {7.6, 0.23, 0.81, 1.07, 0.85 * 0.81}};
    /** Le moment d'autoalignement (Rill) : chasse relative (n/L)₀, glissement où elle s'annule, glissement où elle s'éteint. */
    double trailRatio[2] = {0.178, 0.19};
    double trailZeroSlip[2] = {0.16, 0.20};
    double trailEndSlip[2] = {0.97, 1.07};
    /** La carcasse (Rill, fig. 4.3 et 3.45) : raideurs (N/m) et amortissements (N·s/m) en long et en travers. */
    double carcassX = 160000.0;
    double dampingX = 500.0;
    double carcassY = 180000.0;
    double dampingY = 250.0;
    /** v_N (m/s) : Rill, « v_N = 0,01 m/s was chosen here ». */
    double referenceSpeedMs = 0.01;
    /**
     * La variante d'arrêt de Rill : v_N retirée du terme de transport, le pneu à l'arrêt garde sa force. Faux : le modèle de base, où la
     * carcasse se détend à l'arrêt et la voiture rampe en pente (pour la contre-épreuve des essais).
     */
    bool standstill = true;
    /**
     * La dynamique de la carcasse. Faux : la force du régime établi, au glissement de chaque sous-pas, sans déformation ni relaxation,
     * comme un pneu « à glissement » de moteur de jeu (pour la contre-épreuve des essais).
     */
    bool carcass = true;
    /** Raideur de carrossage rapportée à la charge (par radian) : ≈ 0,9 (TNO, calculé ; 0,85 chez Bakker). */
    double camberPerLoad = 0.9;
    /** Résistance au roulement f_R = f0 + f1·(V/100) + f4·(V/100)⁴, V en km/h (Pauwelussen ; f0 retrouve 0,0095 à 80 km/h). */
    double rolling0 = 0.0082;
    double rolling1 = 0.0015;
    double rolling4 = 0.0003;
    /** λ_μ du pneu : il multiplie s_M, F_M, s_S et F_S (Rill, éq. 3.111). 1 tourisme, 1,12 été, 1,18 sport, 1,30 semi-slick. */
    double grip = 1.0;
    /** Raideur verticale (N/m), amortissement vertical en roulant (N·s/m) et rayon libre (m). */
    double verticalNPerM = 200000.0;
    double verticalNsPerM = 100.0;
    double radiusM = 0.3;
};

/**
 * La forme d'un pneu : ses raideurs, ses sommets et leur dépendance à la charge, au même niveau d'adhérence en long (μ_x = 1,04 à F_N, celui
 * des pneus toutes saisons sur route ; λ_μ le multiplie ensuite). Les jeux publics, réduits à leur propre F_N (la règle de l'indice) :
 *  - `Tno`, le 205/60R15 de l'étude, le plus ancien ;
 *  - `HighProfile`, la moyenne de trois jeux de 60 à 80 de rapport d'aspect : TNO 205/60R15, MSC PAC2002 235/60R16, Chrono « 70 » ;
 *  - `LowProfile`, 50 et moins : le Continental UC6 225/50R18 (MF 6.2, 2020), seul pneu récent dont les coefficients soient publics ;
 *  - `Racing`, un slick de monoplace : les sommets et leur baisse avec la charge publiés par la TU München pour une Formule 1 (laptime-simulation,
 *    `F1_Shanghai.ini`), qui tient plus en travers qu'en long ; la forme de la courbe reste celle de `LowProfile`, faute de mesure publiée.
 * Voir « Le pneu : TMeasy » dans docs/modele.md.
 */
enum class TyreShape { Tno, HighProfile, LowProfile, Racing };
void setTyreShape(TmeasySpec& spec, TyreShape shape);

/** Les points d'une direction à cette charge (N, absolus) et à cette adhérence λ (revêtement × pneu). */
struct TmeasyPoints {
    double slope = 0.0;
    double peakSlip = 0.0;
    double peak = 0.0;
    double slideSlip = 0.0;
    double slide = 0.0;
};
/**
 * À une charge F_z : les forces (pente, sommet, glissement franc) suivent la parabole de Rill par F_N et 2·F_N (éq. 3.109), les
 * glissements une droite (éq. 3.110). Au-delà de 2·F_N, tout reste à sa valeur par newton de 2·F_N (supposé : la parabole y
 * redescendrait jusqu'à s'annuler). λ multiplie les glissements et les forces du sommet et du glissement franc, pas la pente.
 */
TmeasyPoints tmeasyPoints(const TmeasySpec& spec, bool lateral, double loadN, double lambda);

/** La force généralisée de TMeasy à ce glissement généralisé : une fraction rationnelle jusqu'au sommet, puis une cubique. */
double tmeasyGeneralized(double s, double slope, double peakSlip, double peak, double slideSlip, double slide);

/** Les forces du régime établi, en glissement combiné. */
struct TmeasySteady {
    double fx = 0.0;
    double fy = 0.0;
    /** Les dérivées globales f_x = F_x/s_x et f_y = F_y/s_y (N par unité de glissement) : ce que voit la carcasse. */
    double perSlipX = 0.0;
    double perSlipY = 0.0;
    /** Le glissement généralisé s, et le sommet F_M dans sa direction (N). */
    double slip = 0.0;
    double peakN = 0.0;
    /** Au-delà du sommet : le pneu glisse franchement. */
    bool sliding = false;
    /** Les sommets en long et en travers à cette charge (N). */
    double peakX = 0.0;
    double peakY = 0.0;
};
TmeasySteady tmeasySteady(const TmeasySpec& spec, double loadN, double sx, double sy, double lambda);

/**
 * La chasse pneumatique n (m) à ce glissement latéral, sous cette charge et à cette adhérence (Rill) : longueur de contact 2·√(r₀·Δz),
 * les glissements où elle s'annule et s'éteint multipliés par λ (supposé, comme ceux du sommet).
 */
double tmeasyTrailM(const TmeasySpec& spec, double loadN, double sy, double lambda = 1.0);
/** La résistance au roulement f_R à cette vitesse (m/s). */
double tmeasyRolling(const TmeasySpec& spec, double speedMs);

/** La déformation de la carcasse (m) : le contact déplacé par rapport à la jante, en long et en travers. */
struct TyreCarcass {
    double x = 0.0;
    double y = 0.0;
};

/** Ce que voit le pneu à ce sous-pas. */
struct TyreContactInput {
    double loadN = 0.0;
    /** Vitesse du contact par rapport au sol, repère de la roue (m/s). */
    double vx = 0.0;
    double vy = 0.0;
    /** Vitesse de roulement r·Ω (m/s). */
    double rollingMs = 0.0;
    /** Carrossage (rad), positif quand le haut de la roue penche vers sa gauche. */
    double camber = 0.0;
    /** λ : revêtement × pneu × facteur de l'hôte. */
    double lambda = 1.0;
};

/**
 * Le pneu sur un sous-pas, linéarisé pour la roue (la dynamique du premier ordre de Rill, § 2 de l'étude) : la carcasse est un
 * ressort amorti c·x + d·ẋ dont la vitesse ẋ fait que sa force égale celle du régime établi au glissement qu'elle voit,
 *
 *     (v*·d + f)·ẋ = f·(r·Ω − v) − |r·Ω|·c·x,      v* = |r·Ω| + v_N,
 *
 * sans v_N dans le terme de transport : c'est la variante d'arrêt de Rill, où le pneu à l'arrêt garde sa force. La déformation
 * avance par Euler semi-implicite (x ← x + h·ẋ, puis F = c·x + d·ẋ) : en long, F est exactement linéaire en la vitesse de
 * roulement de fin de pas, de quoi l'intégrer implicitement avec la roue (driveline.hpp) ; en travers, explicite face à la caisse.
 *
 * La force est bornée, comme le veut la variante d'arrêt : tant que le pneu adhère (s ≤ s_M), par l'ellipse des sommets ; quand il
 * glisse, chaque composante par celle du régime établi, sans quoi une roue bloquée, sans transport, verrait sa carcasse s'enrouler.
 */
struct TyreSubstep {
    TmeasySteady steady;
    /** En long : F_x(w) = forceX + slopeX·(w − r·Ω), w la vitesse de roulement de fin de pas ; borne |F_x| ≤ limitX (N). */
    double forceX = 0.0;
    double slopeX = 0.0;
    double limitX = 0.0;
    /** ẋ(w) = rateX + rateXPerW·w, pour `commitTyre`. */
    double rateX = 0.0;
    double rateXPerW = 0.0;
    /** En travers : la force du sous-pas (N), et la déformation qui en résulte. */
    double forceY = 0.0;
    double nextY = 0.0;
    /** Le moment d'autoalignement (N·m, autour de la normale au sol) et la chasse pneumatique (m). */
    double alignNm = 0.0;
    double trailM = 0.0;
    /** Les glissements de Rill de ce sous-pas, et la part de l'adhérence utilisée (0 à 1 et plus). */
    double sx = 0.0;
    double sy = 0.0;
    double gripUsed = 0.0;
};
TyreSubstep tyreSubstep(const TmeasySpec& spec, const TyreCarcass& carcass, const TyreContactInput& in, double dt);
/**
 * Après la roue : sa vitesse de roulement de fin de pas `wNext`, et la force en long qu'elle a vraiment reçue (`appliedX`, à sa borne
 * si `saturatedX`). La déformation avance d'un pas.
 */
void commitTyre(const TmeasySpec& spec, TyreCarcass& carcass, const TyreSubstep& step, double wNext, double appliedX, bool saturatedX, double dt);

}  // namespace revforge
