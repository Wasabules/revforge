#pragma once

#include <array>

#include "revforge/driveline.hpp"
#include "revforge/engine_config.hpp"

namespace revforge {

/**
 * Les sons du châssis : ce que le son reçoit de chaque roue (`EngineSound::setChassis`). Voir « Les sons du châssis » dans
 * docs/modele.md, et l'étude, docs/vehicule.md, § 8.
 *
 * Tout arrive à la cadence de la physique (1 ms, ou le pas de l'hôte) et se lisse échantillon par échantillon : le bruit des pneus,
 * les chocs d'un vibreur ou d'un caillou se synthétisent à la fréquence audio, à partir de ces états. Tant que `setChassis` n'a
 * pas été appelé, rien ne tourne et rien ne s'entend.
 */

/**
 * Le sol sous une roue, tel que le son l'entend : son relief fin (`reliefOf`), ses cailloux, son herbe. L'ordre compte : la CLI
 * (`--ground`) et les futures interfaces envoient la position.
 */
enum class Ground { Asphalt, RumbleStrip, Kerb, Grass, Gravel, GravelTrap, SmoothFloor };
inline constexpr int kGrounds = 7;

/** La forme du motif d'un relief : rien, des rainures fraisées (créneaux), des vagues (sinusoïde). */
enum class ReliefShape { Flat, Grooves, Waves };

/**
 * Le relief fin d'un sol, qui se répète le long de la route : une seule définition, pour la physique qui fait bouger la roue
 * et pour le son. Un vibreur ou une bande rugueuse le portent ; une route l'a trop fin pour qu'il compte ici.
 */
struct Relief {
    ReliefShape shape = ReliefShape::Flat;
    float pitchM = 0.0f;   // pas du motif, le long de la route (m)
    float depthM = 0.0f;   // profondeur d'une rainure, ou creux à crête d'une vague (m)
    float grooveM = 0.0f;  // longueur d'une rainure le long de la route (m) ; sans objet pour des vagues
};

/** Le relief de ce sol. Les bandes fraisées sont celles de NCHRP 641 ; le vibreur de circuit est supposé (docs/vehicule.md, § 8). */
const Relief& reliefOf(Ground ground);

/** La hauteur du relief sous ce point (m, négative dans un creux), pour la physique : `positionM` le long du motif. */
float reliefHeightM(const Relief& relief, double positionM);

/** Une roue, à chaque pas de la physique. Les vitesses sont celles du contact, dans le repère de la roue. */
struct ChassisWheel {
    /** Le centre de l'aire de contact, dans le repère de la voiture (`Point3` : au sol, au centre ; x vers l'avant, y vers la gauche). */
    Point3 at;
    /** La charge normale sur le pneu (N). 0 : la roue est en l'air. */
    float loadN = 0.0f;
    /** La vitesse de glissement dans l'aire de contact : longitudinale (ω·r − vₓ) et latérale (m/s, signes indifférents). */
    float slipLongMs = 0.0f;
    float slipLatMs = 0.0f;
    /** La vitesse périphérique de la roue, ω·r (m/s) : ce que parcourt la bande de roulement. Nulle pour une roue bloquée. */
    float rollMs = 0.0f;
    /** Le rayon sous charge (m) : la roue tourne à `rollMs / (2π·r)` tours par seconde. */
    float radiusM = 0.3f;
    Ground ground = Ground::Asphalt;
    /** Où est le contact sur le relief, le long de son motif (m) : il avance en roulant, dans un sens ou dans l'autre. */
    double reliefM = 0.0;
    /** La force de la butée de compression sur la caisse (N) : 0 tant qu'elle ne touche pas. */
    float bumpStopN = 0.0f;
    /**
     * La force de l'amortisseur et du frottement sec de la suspension sur la caisse (N, compression positive), en moyenne sur le pas :
     * ce qu'une bosse y fait entrer. Une force, pas une position : la loi de l'amortisseur est celle de l'hôte, et une voiture qu'on
     * remet en place ne fait pas une bosse.
     */
    float damperN = 0.0f;
    /** L'amortisseur, vu à la roue (N·s/m), à la vitesse où il travaille : pour la roue que le son fait suivre au relief. */
    float damperNsPerM = 1600.0f;
    /**
     * Le coin, pour la roue que le son fait suivre au relief à la fréquence audio : masse non suspendue (kg), raideur verticale
     * du pneu et du ressort à la roue (N/m). Défauts : la compacte de docs/vehicule.md, § 3.
     */
    float unsprungKg = 41.0f;
    float tyreNPerM = 230000.0f;
    float springNPerM = 22000.0f;
    /** L'épaisseur de gomme de la bande de roulement (mm) : elle fait la note du cri (Senda et al., 1984). */
    float treadMm = 8.0f;
    /**
     * Le glissement combiné, rapporté à celui du sommet d'adhérence (TMeasy : s / s_M) : 0 en roulement libre, 1 à la saturation, plus
     * au-delà. C'est, pour un pneu à brosse, la part de l'aire de contact qui glisse. Négatif : inconnu, le son l'estime des
     * glissements et du roulement.
     */
    float saturation = -1.0f;
};

/** Les quatre roues, dans l'ordre de driveline.hpp : avant gauche, avant droite, arrière gauche, arrière droite. */
struct ChassisDrive {
    /** La vitesse de la voiture (m/s, signe indifférent) : pour l'affichage, le son lit celle de chaque roue. */
    float speedMs = 0.0f;
    std::array<ChassisWheel, kWheels> wheels{};
};

/**
 * Les roues d'une voiture au repos sur l'enrobé, à leur place : ce que `carAcousticsOf` en tire (voie : largeur moins 0,25 m,
 * comme dans l'étude). Un point de départ pour un hôte, et pour le banc d'essai.
 */
ChassisDrive restingChassis(const CarAcoustics& car, float loadN = 3500.0f);

}  // namespace revforge
