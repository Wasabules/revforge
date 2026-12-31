#pragma once

#include "revforge/vec3.hpp"

namespace revforge {

/**
 * Ce qu'un deux-roues a de plus qu'une voiture, sous la même brique véhicule (vehicle.hpp) : une fourche inclinée qui pivote, des pneus
 * ronds dont le contact se déplace quand la moto penche, et un pilote, sans lequel elle tombe. Voir « La moto qui roule » dans
 * docs/modele.md.
 *
 * Rien ne tient la moto debout : ni rappel, ni ressort de roulis. Elle penche parce que ses pneus la poussent de côté, elle se redresse
 * de même, et c'est au guidon que le pilote y arrive : pour partir à gauche, il pousse à gauche, donc braque un instant à droite.
 *
 * Les valeurs sont celles d'une sportive d'un litre, de mémoire (Cossalter, « Motorcycle Dynamics » ; Sharp, Evangelou et Limebeer, 2004)
 * faute d'avoir pu relire ces sources ; ce qui est choisi le dit.
 */
struct MotorcycleSpec {
    /** Faux : une voiture, et rien de ce qui suit ne sert. */
    bool fitted = false;

    /** L'angle de chasse de la fourche (rad), et le déport de l'axe de la roue devant le pivot (m) : ensemble, une chasse au sol de 10 cm. */
    double rake = 0.4189;
    double forkOffsetM = 0.030;
    /** Le rayon de la bande de roulement, en coupe (m) : un pneu de 120, un pneu de 190. */
    double crownFrontM = 0.060;
    double crownRearM = 0.092;
    /** L'équipage qui tourne avec le guidon, autour du pivot (kg·m²) ; l'amortisseur de direction (N·m·s/rad) ; la butée (rad). */
    double steerInertia = 0.55;
    double steerDamping = 7.0;
    double maxSteer = 0.489;
    /** L'inertie d'une roue autour de son axe (kg·m²) : avant, arrière (chaîne, disque et couronne compris). */
    double wheelInertiaFront = 0.48;
    double wheelInertiaRear = 0.66;
    /** L'inclinaison à laquelle un repose-pied touche (rad). */
    double clearance = 0.977;

    // ── Le pilote ──
    /** Ce qu'il déplace de lui-même (kg : le buste, la tête, les bras, une part du bassin), et où, moto droite (m, depuis le centre de gravité suspendu). */
    double upperKg = 45.0;
    Vec3 upper{-0.05, 0.0, 0.38};
    /** Jusqu'où il se décale : en travers dans un virage, en long (m) ; et son allure pour le faire (rad/s). */
    double hangM = 0.17;
    double slideM = 0.14;
    double bodyRate = 6.5;
    /** L'allure à laquelle il couche la moto (rad/s, puis rad/s et rad/s² au plus) : 85°/s, d'un bord à l'autre en un peu plus d'une seconde. Plus vite,
     *  la moto qui se redresse monte plus vite que la pesanteur ne la retient, et ses roues quittent la route. */
    double leanRate = 5.2;
    double maxRollRate = 1.5;
    double maxRollAccel = 7.0;
    /** Le couple qu'il met au plus au guidon (N·m) : −80 à +60 mesurés sur simulateur, pilote professionnel (BMD 2016) ; la vivacité de ses bras. */
    double barMaxNm = 95.0;
    double armRate = 30.0;
    double armDamping = 35.0;
    double armFeelS = 0.030;
    double armSettleS = 0.080;
    /** Le pied à terre : son écart (m), et ce que la jambe porte (N). */
    double footM = 0.36;
    double footMaxN = 1000.0;
    /** Ce que la traînée gagne quand il se redresse, freins serrés ou en virage. */
    double uprightDrag = 0.25;
    /** Les levers que l'aide en tangage laisse faire (rad) : la roue avant à l'accélération, la roue arrière au freinage ; et le cabré voulu. */
    double wheelieAngle = 0.21;
    double stoppieAngle = 0.12;
    double wheelieHeld = 0.62;
};

/** Ce que fait le pilote, et comment se tient la moto : pour dessiner, pour la caméra, pour les essais. */
struct RiderState {
    /** L'inclinaison de la moto et celle qu'il cherche (rad, positives à gauche, depuis la verticale) ; son assiette depuis la route (rad, positive le nez en l'air). */
    double lean = 0.0;
    double leanTarget = 0.0;
    double pitch = 0.0;
    /** L'angle du guidon (rad, positif à gauche), et le couple qu'il y met (N·m). */
    double steer = 0.0;
    double barNm = 0.0;
    /** Où est son buste : en travers (m, positif à gauche), en long (m, positif vers l'avant), et couché sur le réservoir (0 à 1). */
    double lateralM = 0.0;
    double forwardM = 0.0;
    double tuck = 0.0;
    /** Le pied à terre : 0, les deux sur les repose-pieds ; +1 le gauche, −1 le droit. */
    double foot = 0.0;
    /** Il est tombé : il ne tient plus rien, jusqu'à ce qu'on repose la moto (`Vehicle::place`). */
    bool fallen = false;
    /** L'aide en tangage retient la roue avant, ou l'arrière. */
    bool wheelieHeld = false;
    bool stoppieHeld = false;
};

}  // namespace revforge
