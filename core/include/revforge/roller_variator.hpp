#pragma once

#include "revforge/cvt.hpp"
#include "revforge/gearbox.hpp"

namespace revforge {

/**
 * Le variateur à galets : une courroie de caoutchouc entre deux poulies, sans calculateur ni pompe. Voir « Le variateur à galets » dans
 * docs/modele.md.
 *
 * Sur la poulie menante, des galets que la rotation chasse vers l'extérieur montent une rampe et serrent les flasques : plus le moteur tourne, plus le
 * rapport s'allonge. Sur la poulie menée, un ressort et une came de couple poussent en sens contraire. Le régime où les deux s'équilibrent est celui que
 * tient le moteur, et rien d'autre ne le fixe. Un embrayage centrifuge, sur la poulie menée, relie la courroie aux roues au-dessus d'un régime.
 */

/** Ce que tire la courroie, et ce qu'il faut pousser sur la poulie menante pour la tenir à ce rapport. */
struct RollerBelt {
    double thrustN = 0.0;   // poussée à donner aux flasques menants
    double tightN = 0.0;    // brin tendu, hors de ce que la rotation y ajoute
    double slackN = 0.0;    // brin mou
    double arcShare = 0.0;  // la part de l'arc le plus chargé qui sert déjà à passer le couple : à 1, elle glisse
};

/**
 * Dimensionne le variateur. `torqueNm`, le couple qu'il est fait pour passer ; `topTorqueNm` et `topRpm`, le point de puissance maximale, où les galets
 * d'origine tiennent le moteur ; `idleRpm`, sous lequel l'embrayage ne doit pas prendre.
 */
RollerSpec designRollers(const GearboxConfig& config, double low, double high, double torqueNm, double topTorqueNm, double topRpm, double idleRpm);

CvtRadii rollerRadii(const RollerSpec& spec, double ratio);
/** La course des flasques menants (m) à ce rapport, zéro au plus court ; et le rapport à cette course. */
double rollerTravelAt(const RollerSpec& spec, double ratio);
double rollerRatioAt(const RollerSpec& spec, double travelM);

/** La courroie à ce rapport, pour un couple à la poulie menante (Nm), négatif en frein moteur. */
RollerBelt rollerBelt(const RollerSpec& spec, double ratio, double torqueNm);
/** Ce que poussent les galets (N) à cette course et à cette vitesse de la poulie menante (rad/s). */
double rollerThrustN(const RollerSpec& spec, double travelM, double omega);
/** Le régime (tr/min) où les galets tiennent la courroie à ce rapport, pour ce couple. */
double rollerBalanceRpm(const RollerSpec& spec, double ratio, double torqueNm);

/** Ce que la courroie prend à la poulie menante (Nm) : flexion et coincement entre les flasques. Son glissement se compte à part. */
double rollerLossNm(const RollerSpec& spec, double ratio, const RollerBelt& belt);
/** La vitesse que la courroie perd en passant ce couple, en part d'elle-même. */
double rollerCreep(const RollerBelt& belt);
/** Le couple (Nm, à la poulie menante) au-delà duquel la courroie patine. */
double rollerCapacityNm(const RollerSpec& spec, double limitNm, double ratio);
/** Le couple que passent les masselottes (Nm, à la poulie menée) à cette vitesse de la poulie menée (rad/s). */
double rollerClutchNm(const RollerSpec& spec, double secondaryOmega);

}  // namespace revforge
