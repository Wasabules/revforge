#pragma once

#include "revforge/vehicle.hpp"

namespace revforge {

/**
 * Les aides du clavier et de la manette (docs/vehicule.md, § 4) : elles transforment une commande en angle de volant, avant la brique
 * véhicule, comme l'antipatinage agit avant le moteur. Ce ne sont pas de la physique : elles se coupent pour un volant (`enabled`), et
 * la commande devient alors l'angle de volant à fond de course, sans rien d'autre.
 *
 * Une touche ou un stick n'est pas un volant : il a quelques centimètres de course, et ni couple ni poids. La commande demande donc un
 * virage, en accélération latérale, et l'aide cherche le braquage qui le donne à cette vitesse (le virage, plus la dérive des deux
 * essieux que demande cette accélération) ; un conducteur fait de même, par habitude. Elle le borne ensuite par la dérive réelle des
 * roues avant, pour que l'avant ne dépasse pas son sommet, et contre-braque quand l'arrière part, comme le fait un volant lâché, que
 * la chasse aligne sur la route. Voir « Les aides de direction » dans docs/modele.md.
 */
struct SteeringAssistSpec {
    bool enabled = true;
    /** Zone morte et gamma du stick : 12 % et 140 % (AC Advanced Gamepad Assist, adam10603 sur GitHub). */
    double deadzone = 0.12;
    double gamma = 1.4;
    /** Le temps que met la commande du stick pour aller de rien à la limite (s). */
    double stickRiseS = 0.35;
    /**
     * Le virage ordinaire, celui d'une touche tenue : l'accélération latérale (m/s²) qu'un conducteur ordinaire ne dépasse guère, à
     * basse vitesse, et la vitesse (m/s) où elle tombe de moitié.
     */
    double ordinaryMs2 = 4.0;
    double ordinaryHalfSpeedMs = 60.0;
    /** La part de l'adhérence latérale de l'essieu avant que demande le stick à fond, ou une touche tenue longtemps. */
    double limitShare = 0.95;
    /**
     * Le clavier : le temps pour atteindre le virage ordinaire (s), le temps où une touche tenue s'y tient (s), puis celui pour aller de
     * là à la limite (s) ; et le temps pour revenir tout droit une fois la touche lâchée (s).
     */
    double keyRiseS = 0.7;
    double keyHoldS = 1.0;
    double keyPushS = 2.0;
    double keyReturnS = 0.4;
    /** Vitesse de braquage maximale du volant (°/s) à l'arrêt, et la vitesse (m/s) où elle est divisée par deux. */
    double wheelRateDegPerS = 720.0;
    double rateHalfSpeedMs = 25.0;
    /** Le braquage borné par la dérive des roues avant : leur sommet, fois cette part. Faux : la commande seule décide. */
    bool limitToPeak = true;
    double peakShare = 0.95;
    /** La part du dérapage de l'arrière que l'aide contre-braque, au-delà de sa dérive d'un virage à la limite. 0 : pas d'aide. */
    double counterSteer = 0.8;
};

class SteeringAssist {
public:
    explicit SteeringAssist(const SteeringAssistSpec& spec = {}) : spec_(spec) {}
    void setSpec(const SteeringAssistSpec& spec) { spec_ = spec; }
    const SteeringAssistSpec& spec() const { return spec_; }
    /** L'angle de volant (rad) pour cette position de stick (−1 à 1, positive à gauche), ce pas de `dt` secondes, la voiture dans cet état. */
    double apply(double input, double dt, const Vehicle& vehicle);
    /** Le même pour des touches : −1 (droite), 0 ou 1 (gauche). Le temps de la pression remplace la course d'un stick. */
    double applyKeys(double key, double dt, const Vehicle& vehicle);
    /** L'angle rendu au dernier pas (rad), et l'accélération latérale demandée (m/s²). */
    double angle() const { return angle_; }
    double demandMs2() const { return demand_; }
    void reset() {
        angle_ = 0.0;
        demand_ = 0.0;
        held_ = 0.0;
        grip_ = 1.0;
    }

private:
    /** Ce que la voiture fait en ce moment, et ce que ses pneus avant tiennent. */
    struct Road {
        double v = 0.0;        // vitesse signée (m/s)
        double speed = 0.0;    // sa valeur absolue, plancher compris
        double yaw = 0.0;      // lacet (rad/s)
        double frontTravel = 0.0;  // l'angle du chemin de l'essieu avant, depuis l'axe de la caisse (rad)
        double rearSlip = 0.0;     // dérive de l'arrière (rad, positive en virage à gauche)
        double frontPeak = 0.0;    // dérive au sommet des pneus avant, arrière (rad)
        double rearPeak = 0.0;
        double limitMs2 = 0.0;     // ce que tient l'essieu avant
        double ordinaryMs2 = 0.0;  // le virage ordinaire à cette vitesse
    };
    Road read(const Vehicle& vehicle, double dt);
    /** Le braquage moyen des roues avant (rad) qui donne cette accélération latérale en régime établi. */
    double roadAngle(const Vehicle& vehicle, const Road& road, double demandMs2) const;
    double steer(const Vehicle& vehicle, const Road& road, double dt);

    SteeringAssistSpec spec_;
    double angle_ = 0.0;
    double demand_ = 0.0;
    double held_ = 0.0;
    double grip_ = 1.0;
};

}  // namespace revforge
