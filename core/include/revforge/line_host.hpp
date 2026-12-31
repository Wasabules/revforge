#pragma once

#include <array>

#include "revforge/driveline.hpp"
#include "revforge/powertrain.hpp"

namespace revforge {

/**
 * Un hôte de démonstration, qui fait le travail d'un jeu : une caisse à une dimension, en ligne droite, sur le plat ou en pente. Elle a sa
 * masse, la résistance à l'avancement du modèle interne (`roadLoadN`), et le report de charge que le modèle interne déduit de
 * l'accélération (hauteur du centre de gravité, empattement). Elle donne à chacun de ses pas le contact des quatre roues, et
 * reçoit leurs forces. C'est elle que les tests comparent au modèle interne, et que fait rouler `--scenario host`.
 *
 * Avec `WheelLink::Torque`, elle a ses propres pneus : la même loi (tyre.hpp), calculée à sa façon, au début de son pas, sur la
 * vitesse des roues que Revforge lui a rendue ; elle donne leur couple de réaction, sa pente et sa borne si `derivative`. Elle
 * pousse sa caisse de la force que Revforge lui rend, la réaction de ses pneus telle que la roue l'a reçue.
 */
class LineHost {
public:
    explicit LineHost(const Powertrain& p);

    /** Le revêtement sous une roue, en part du sec (`WheelInput::surfaceGrip`). */
    void setGrip(int wheel, double grip) { grip_[static_cast<std::size_t>(wheel)] = grip; }
    void setSpeed(double speedMs) { speedMs_ = speedMs; }
    /** Une pente, en % (positive en montée) : sa gravité tire la caisse, et la copie de Revforge la connaît. Sans report de charge. */
    void setGrade(double percent);
    /** Ses propres pneus (`WheelLink::Torque`) ; `derivative` : elle donne aussi la pente de leur réaction. */
    void useOwnTyres(bool derivative) {
        ownTyres_ = true;
        derivative_ = derivative;
    }

    /** Le contact des quatre roues au début de son pas. `wheels` : ce que Revforge a rendu au pas précédent. */
    std::array<WheelInput, kWheels> contacts(const std::array<WheelOutput, kWheels>& wheels);
    /** Sa caisse au début de son pas, dont Revforge suit la copie : sa masse et sa vitesse, sur le plat. */
    HostBody body() const;
    /** La caisse avance d'un pas sous la force moyenne des pneus que rend Revforge, dans ce même pas, et sa résistance à l'avancement. */
    void advance(double dt, const BodyOutput& body);

    double speedMs() const { return speedMs_; }
    double accelerationMs2() const { return accelerationMs2_; }
    double distanceM() const { return distanceM_; }
    double massKg() const { return massKg_; }

private:
    Powertrain powertrain_;
    double massKg_ = 1000.0;
    double frontShare_ = 0.6;
    double transferPerMs2_ = 0.0;
    double radiusM_ = 0.3;
    double tyreGrip_ = 1.0;
    std::array<double, kWheels> grip_{1.0, 1.0, 1.0, 1.0};
    bool ownTyres_ = false;
    bool derivative_ = true;
    double speedMs_ = 0.0;
    double accelerationMs2_ = 0.0;
    double distanceM_ = 0.0;
    double gravityMs2_ = 0.0;
};

}  // namespace revforge
