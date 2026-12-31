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
    /** La part de l'accélération latérale que tient l'essieu avant que demandent le stick à fond et une touche tenue assez longtemps. */
    double limitShare = 0.98;
    /**
     * Le clavier : une touche tenue demande toujours plus, sans palier. La demande monte de `keyRateMs3` (m/s³), de plus en plus lentement
     * à mesure qu'elle approche de la limite (1 − `keyEase`·demande/limite), et met au moins `keyLimitS` (s) pour l'atteindre. Sous
     * `keyRateFullMs` (m/s), elle monte moins vite (jusqu'à `keyRateStill` à l'arrêt) : la voiture y répond presque sans retard, quand à
     * grande vitesse elle en a 0,3 s. Ce sont des choix (ordres de grandeur fixés, aucune valeur publiée) : une touche de 0,2 à 0,3 s corrige
     * de 0,1 à 0,2 g ; tenue, elle donne 0,3 à 0,4 g vers 0,7 s et la limite vers 1,5 à 2 s, à toute vitesse.
     */
    double keyRateMs3 = 7.5;
    double keyRateStill = 0.45;
    double keyRateFullMs = 16.7;
    double keyEase = 0.5;
    double keyLimitS = 1.2;
    /**
     * Touche lâchée, la demande revient à zéro en ce temps (s) depuis `keyReturnMs2` et au-dessous, en proportion au-dessus ; le sens inverse
     * est plus vif (Assetto Corsa, 2,5/1,8).
     */
    double keyReturnS = 0.5;
    double keyReturnMs2 = 3.5;
    double keyOpposite = 1.4;
    /** Au clavier, le volant ne tourne pas plus vite (°/s) : la butée en 1,3 s environ (BeamNG 0,6, CARLA 1,4 ; un choix). */
    double keyWheelRateDegPerS = 400.0;
    /**
     * Le stick : zone morte (Assetto Corsa Advanced Gamepad Assist, adam10603 : 12 %), puis la part de la limite qu'il demande, sa course
     * au-delà de la zone morte à cette puissance (0,3 à 0,4 g à moitié, un choix). Le temps pour aller de rien à la limite (s).
     */
    double deadzone = 0.12;
    double gamma = 1.15;
    double stickRiseS = 0.45;
    /**
     * Vitesse de braquage maximale du volant (°/s) à l'arrêt, et la vitesse (m/s) où elle est divisée par deux (Breuer et la NHTSA : un
     * conducteur pressé fait 500 à 1000 °/s) ; toute la vitesse quand l'arrière glisse (BeamNG).
     */
    double wheelRateDegPerS = 800.0;
    double rateHalfSpeedMs = 25.0;
    /** Le braquage borné par la dérive des roues avant : leur sommet, fois cette part (AGA : 0,95). Faux : la commande seule décide. */
    bool limitToPeak = true;
    double peakShare = 0.95;
    /**
     * La part du dérapage de l'arrière que l'aide contre-braque, au-delà de sa dérive d'un virage à la limite (Vehicle Physics Pro : 0,8 à
     * 0,9 au clavier, 0,4 à 0,6 en analogique). 0 : pas d'aide.
     */
    double counterSteerKeys = 0.85;
    double counterSteerStick = 0.5;
    /**
     * Un deux-roues n'a pas de volant : la commande est une inclinaison, et c'est le pilote qui trouve le guidon (`Vehicle::rider`). Le stick la
     * demande tout de suite, à cette puissance de sa course ; une touche tenue la couche jusqu'à la limite en `leanKeyS` (s), de moins en moins vite
     * (`keyEase`) ; lâchée, la moto se redresse en `leanReturnS`. Des choix : une touche brève corrige de quelques degrés.
     */
    double leanGamma = 1.25;
    double leanStickS = 0.25;
    double leanKeyS = 1.1;
    double leanReturnS = 0.55;
};

class SteeringAssist {
public:
    explicit SteeringAssist(const SteeringAssistSpec& spec = {}) : spec_(spec) {}
    void setSpec(const SteeringAssistSpec& spec) { spec_ = spec; }
    const SteeringAssistSpec& spec() const { return spec_; }
    /** L'angle de volant (rad) pour cette position de stick (−1 à 1, positive à gauche), ce pas de `dt` secondes, la voiture dans cet état ; sur un
     *  deux-roues, l'inclinaison que demande le pilote, que reçoit aussi `VehicleControls::steeringWheelRad`. */
    double apply(double input, double dt, const Vehicle& vehicle);
    /** Le même pour des touches : −1 (droite), 0 ou 1 (gauche). Le temps de la pression remplace la course d'un stick. */
    double applyKeys(double key, double dt, const Vehicle& vehicle);
    /** L'angle rendu au dernier pas (rad), et l'accélération latérale demandée (m/s², celle de la trajectoire, dévers compris). */
    double angle() const { return angle_; }
    double demandMs2() const { return demand_; }
    void reset() {
        angle_ = 0.0;
        demand_ = 0.0;
        grip_ = 1.0;
        load_ = 1.0;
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
        double limitMs2 = 0.0;     // ce que tient l'essieu avant, à la charge du moment
        double lateralMs2 = 0.0;   // ce que la pente de la route tire vers la gauche (m/s², Vehicle::lean)
        double load = 1.0;         // ce que portent les roues, face au poids sur une route plate
    };
    Road read(const Vehicle& vehicle, double dt);
    /** Le braquage moyen des roues avant (rad) qui donne cette accélération latérale en régime établi. */
    double roadAngle(const Vehicle& vehicle, const Road& road, double demandMs2) const;
    /** Le virage le plus serré de ce côté (m/s², sans signe) : `limitShare` de ce que tiennent les pneus, et la part de la route relevée. */
    double sideLimit(const Road& road, double side) const;
    double steer(const Vehicle& vehicle, const Road& road, double counterSteer, double wheelRateDegPerS, double dt);
    /** L'inclinaison demandée à un deux-roues (rad, positive à gauche), par un stick ou par des touches. */
    double leanStick(double input, double dt, const Vehicle& vehicle);
    double leanKeys(double key, double dt, const Vehicle& vehicle);

    SteeringAssistSpec spec_;
    double angle_ = 0.0;
    double demand_ = 0.0;
    double grip_ = 1.0;
    double load_ = 1.0;
};

}  // namespace revforge
