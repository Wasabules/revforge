#pragma once

#include <array>
#include <vector>

#include "revforge/vehicle.hpp"

namespace revforge {

/**
 * Le châssis de référence et ce qui le fait rouler (docs/vehicule.md, § 9) : des sols, un hôte de test qui joue le rôle d'un jeu, et
 * un pilote à point visé. Les essais de validation, la ligne de commande et, plus tard, la piste d'essai s'en servent.
 */

/** Un sol plan, incliné le long de x du monde (pente en %), d'un revêtement, avec des bandes d'un autre (vibreur, herbe…). */
class FlatGround : public Ground {
public:
    static constexpr int kMaxPatches = 16;

    explicit FlatGround(double gradePercent = 0.0, Surface surface = Surface::Asphalt);
    /** Une bande d'un autre revêtement, de x0 à x1 et de y0 à y1 (m, monde). */
    void addPatch(double x0, double x1, double y0, double y1, Surface surface);
    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override;
    /** La hauteur du sol à la verticale de ce point (m). */
    double heightAt(double x) const { return slope_ * x; }

private:
    struct Patch {
        double x0, x1, y0, y1;
        Surface surface;
    };
    double slope_ = 0.0;
    Vec3 normal_{0.0, 0.0, 1.0};
    Surface surface_ = Surface::Asphalt;
    std::array<Patch, kMaxPatches> patches_{};
    int patchCount_ = 0;
};

/** Une carte de hauteurs (m), au pas `cellM`, interpolée bilinéairement ; sa normale tirée du gradient. Hors de la carte : z = 0. */
class HeightGround : public Ground {
public:
    HeightGround(int nx, int ny, double cellM, double originX, double originY, Surface surface = Surface::Asphalt);
    void setHeight(int ix, int iy, double z) { heights_[static_cast<std::size_t>(iy * nx_ + ix)] = z; }
    double heightAt(double x, double y) const;
    Vec3 normalAt(double x, double y) const;
    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override;

private:
    double cellAt(int ix, int iy) const;
    int nx_, ny_;
    double cell_, ox_, oy_;
    Surface surface_;
    std::vector<double> heights_;
};

/**
 * L'hôte de test : un solide, la caisse suspendue, intégré à sa cadence (60 Hz par défaut) par Euler semi-implicite comme le ferait
 * un moteur de jeu. À chacun de ses pas : il lance un rayon sous chaque roue, appelle `Vehicle::step`, puis applique la force et le
 * couple rendus avec sa gravité. Il vérifie le contrat.
 */
class RigidHost {
public:
    RigidHost(Vehicle& vehicle, const Ground& ground, double hz);
    /**
     * Euler semi-implicite (par défaut, comme un moteur de jeu) : la position avance de la vitesse de fin de pas, d'où un écart de
     * (h/2)·Δv à la trajectoire exacte qui ne vient pas de Revforge. Vrai : de la vitesse moyenne du pas (position et orientation),
     * pour mesurer ce que la brique, elle, doit au pas de l'hôte.
     */
    void setMidpoint(bool midpoint) { midpoint_ = midpoint; }
    /** Pose la caisse et la voiture (`Vehicle::place`). */
    void place(const RigidState& state);
    void step(const VehicleControls& controls);
    const RigidState& state() const { return state_; }
    double time() const { return time_; }
    double dt() const { return dt_; }

private:
    Vehicle& vehicle_;
    const Ground& ground_;
    double dt_;
    double time_ = 0.0;
    bool midpoint_ = false;
    RigidState state_;
};

/** Un chemin : une ligne brisée dans le plan du sol (m, monde), parcourue dans l'ordre ; fermée, elle boucle. */
struct Path {
    std::vector<Vec3> points;
    bool closed = false;

    static Path straight(double lengthM, double y = 0.0);
    /** Un cercle de ce rayon, centré en (0, R), parcouru à gauche depuis l'origine (vers +x), ou à droite (centre en (0, −R)). */
    static Path circle(double radiusM, bool left = true);
    /** Un slalom : des plots tous les `pitchM` à partir de x0, contournés de part et d'autre à `offsetM` de l'axe. */
    static Path slalom(double x0, double pitchM, int cones, double offsetM);
};

/**
 * Le pilote : un suiveur à point visé (pure pursuit ; Coulter, CMU-RI-TR-92-01, 1992, de mémoire), plus un terme intégral sur
 * l'écart latéral pour tenir un rayon malgré le sous-virage, et une régulation de vitesse. Les essais qui en dépendent (rayon
 * constant, slalom, évitement) le disent.
 */
class PathDriver {
public:
    explicit PathDriver(const Path& path) : path_(&path) {}
    /** La vitesse visée (m/s), et le temps de visée (s) : le point visé est à max(4 m, v·t) devant. */
    void setSpeed(double ms) { speed_ = ms; }
    void setLookahead(double seconds) { lookahead_ = seconds; }
    /** Le gain intégral sur l'écart latéral (rad de braquage aux roues par m·s). */
    void setIntegral(double gain) { integralGain_ = gain; }
    /** Pied levé : la vitesse n'est plus régulée. */
    void setCoast(bool coast) { coast_ = coast; }
    /**
     * Le suiveur de l'essieu avant (Hoffmann, Tomlin, Montemerlo et Thrun, « Autonomous Automobile Trajectory Tracking for Off-Road
     * Driving », 2007, de mémoire) : δ = écart de cap + atan(k·e/v), plus la courbure du chemin, au lieu du point visé, qui coupe les
     * virages serrés. Pour les essais où le chemin passe au ras des plots (slalom, évitement).
     */
    void setFrontTracking(bool front, double gain = 2.5) {
        front_ = front;
        frontGain_ = gain;
    }
    /** Les commandes de ce pas. */
    VehicleControls drive(const Vehicle& vehicle, const RigidState& state, double dt);
    /** L'écart latéral au chemin (m, positif à gauche du chemin), et la distance parcourue le long de lui (m). */
    double lateralError() const { return error_; }
    double progressM() const { return progress_; }

private:
    const Path* path_;
    double speed_ = 0.0;
    double lookahead_ = 0.9;
    double integralGain_ = 0.0;
    bool coast_ = false;
    bool front_ = false;
    double frontGain_ = 2.5;
    std::size_t index_ = 0;
    double error_ = 0.0;
    double integral_ = 0.0;
    double progress_ = 0.0;
    double speedIntegral_ = 0.0;
};

}  // namespace revforge
