#pragma once

#include <array>

#include "revforge/chassis_drive.hpp"

namespace revforge {

/**
 * Le banc d'essai des sons du châssis, en attendant un modèle de véhicule à quatre roues : des états de roue plausibles, pas à
 * pas de 1 ms, pour quelques situations. Ce n'est pas une simulation de la caisse : la vitesse, les glissements et les
 * transferts de charge suivent des lois écrites à la main ; seule la suspension (masse non suspendue, pneu, ressort, amortisseur,
 * butée) est intégrée, roue par roue, sur le relief et les bosses, pour que débattement et butée viennent d'une cause.
 * `--scenario chassis` (cli/render.cpp) et tests/chassis_sound_test.cpp s'en servent.
 */
enum class ChassisBenchKind {
    Turn,        // un virage à 55 km/h qui glisse peu à peu, l'avant d'abord, puis se redresse
    LockUp,      // un freinage roues bloquées depuis 90 km/h, jusqu'à l'arrêt
    Kerb,        // les roues gauches sur un vibreur pendant deux secondes (vitesse au choix, 60 km/h par défaut)
    RumbleStrip, // les roues gauches sur des bandes rugueuses fraisées (100 km/h par défaut)
    GravelTrap,  // une sortie de piste dans un bac à graviers à 80 km/h, roues avant d'abord, jusqu'à l'arrêt
    GravelRoad,  // une route en gravier à 50 km/h
    Grass,       // les roues droites dans l'herbe, à 60 km/h
    Bottoming,   // une bosse de 8 cm prise à 50 km/h : la suspension talonne, à l'avant puis à l'arrière
};
inline constexpr int kChassisBenchKinds = 8;

/** Le nom court de chaque essai (`--bench`), et l'essai d'un nom (faux s'il n'existe pas). */
const char* chassisBenchName(ChassisBenchKind kind);
bool chassisBenchOf(const char* name, ChassisBenchKind& kind);

class ChassisBench {
public:
    /** `car` : la place des roues (`carAcousticsOf`). `kmh` : la vitesse de l'essai, 0 pour celle par défaut. */
    ChassisBench(ChassisBenchKind kind, const CarAcoustics& car, double kmh = 0.0, double massKg = 1400.0);

    /** Avance d'une milliseconde. */
    void step();
    const ChassisDrive& drive() const { return drive_; }
    /** La vitesse de la voiture (m/s), et ce que le conducteur fait des pédales : de quoi faire suivre le moteur. */
    double speedMs() const { return speedMs_; }
    double brake() const { return brake_; }
    double time() const { return time_; }
    /** La durée conseillée de l'essai (s), et la vitesse au départ (m/s). */
    double duration() const;
    double startMs() const { return startMs_; }
    ChassisBenchKind kind() const { return kind_; }

private:
    static constexpr double kDt = 0.001;

    /** Une suspension : la caisse au-dessus (un quart de sa masse suspendue), la roue, le pneu sur le sol, la butée. */
    struct Corner {
        double body = 0.0, bodyV = 0.0;  // déplacement de la caisse (m, vers le haut)
        double hub = 0.0, hubV = 0.0;    // de la roue
        double bodyKg = 300.0;
        double staticN = 3500.0;         // la charge statique de ce coin
        double ground = 0.0;             // hauteur du sol sous le pneu (m)
        double reliefM = 0.0;
        double bumpN = 0.0;
        double tyreN = 0.0;
        double damperN = 0.0;            // force de l'amortisseur, compression positive
    };

    void corner(int k, double groundM, double extraLoadN);
    double groundUnder(int k, double distanceM) const;

    ChassisBenchKind kind_;
    ChassisDrive drive_;
    std::array<Corner, kWheels> corners_{};
    double kmh_ = 0.0;
    double massKg_ = 1400.0;
    double wheelbaseM_ = 2.6;
    double time_ = 0.0;
    double speedMs_ = 0.0;
    double startMs_ = 0.0;
    double travelledM_ = 0.0;
    double brake_ = 0.0;
    double rotation_ = 0.0;
};

}  // namespace revforge
