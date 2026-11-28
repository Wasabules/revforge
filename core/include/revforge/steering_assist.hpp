#pragma once

#include "revforge/vehicle.hpp"

namespace revforge {

/**
 * Les aides du clavier et de la manette (docs/vehicule.md, § 4) : elles transforment une commande de −1 à 1 en angle de volant, avant
 * la brique véhicule, comme l'antipatinage agit avant le moteur. Ce ne sont pas de la physique : elles se coupent pour un volant
 * (`enabled`), et la commande devient alors l'angle de volant à fond de course, sans rien d'autre.
 *
 * Dans l'ordre que recommande l'étude : zone morte et gamma ; vitesse de braquage limitée, plus faible à haute vitesse ; braquage
 * maximal borné, selon la vitesse, par la dérive au sommet des pneus avant, relâché en contre-braquage.
 */
struct SteeringAssistSpec {
    bool enabled = true;
    /** Zone morte et gamma de la commande : 12 % et 140 % (AC Advanced Gamepad Assist, adam10603 sur GitHub). */
    double deadzone = 0.12;
    double gamma = 1.4;
    /** Vitesse de braquage maximale du volant (°/s) à l'arrêt, et la vitesse (m/s) où elle est divisée par deux (supposés). */
    double wheelRateDegPerS = 720.0;
    double rateHalfSpeedMs = 15.0;
    /** Le braquage borné à ce qui donne le sommet des pneus avant (VPP, « l'angle qui donne le plus d'adhérence latérale »). */
    bool limitToPeak = true;
};

class SteeringAssist {
public:
    explicit SteeringAssist(const SteeringAssistSpec& spec = {}) : spec_(spec) {}
    void setSpec(const SteeringAssistSpec& spec) { spec_ = spec; }
    const SteeringAssistSpec& spec() const { return spec_; }
    /** L'angle de volant (rad) pour cette commande (−1 à 1, positive à gauche), ce pas de `dt` secondes, la voiture dans cet état. */
    double apply(double input, double dt, const Vehicle& vehicle);
    /** L'angle rendu au dernier pas (rad). */
    double angle() const { return angle_; }
    void reset() { angle_ = 0.0; }

private:
    SteeringAssistSpec spec_;
    double angle_ = 0.0;
};

}  // namespace revforge
