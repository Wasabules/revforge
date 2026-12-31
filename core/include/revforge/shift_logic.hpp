#pragma once

#include <array>

#include "revforge/powertrain.hpp"

namespace revforge {

/**
 * Comment l'automatique choisit ses rapports. L'ordre compte : la position est la valeur envoyée par le site
 * (`SHIFT_MODES` dans web/src/lib/config.ts). Normal, le premier, reste la logique d'origine, à une règle près : on ne monte pas pendant
 * que les roues motrices patinent.
 */
enum class ShiftMode {
    Normal,
    Eco,      // monte tôt, reste bas, rétrograde tard, ponte tôt
    Sport,    // tient les rapports, rétrograde au freinage, ne monte pas en virage
    Track,    // jusqu'au rupteur, passages les plus courts, rapport tenu au lever de pied
    Paddles,  // le conducteur décide (+/-) ; l'automatique ne fait que protéger le moteur
};

inline constexpr int kShiftModes = 5;

/** Ce qui distingue un mode, hors des points de passage. Aucune valeur n'est propre à une voiture. */
struct ShiftTraits {
    double gapSec;          // délai minimal entre deux passages choisis par la logique : le logiciel, pas la mécanique
    double demandDecaySec;  // la demande retient le pied le plus lourd, et l'oublie en ce temps : 0, aucune mémoire
    double pedalRateSec;    // une pédale qui s'enfonce vite compte d'avance : poids de sa vitesse (s)
    double kickdownPedal;   // pédale à partir de laquelle on rétrograde pour accélérer
    double reserve;         // le rapport suivant doit tirer autant de fois la résistance de la route : assez pour ne pas retomber sous kickdownPedal
    double pace;            // durée des passages, rapportée à celle de la boîte (voir docs/modele.md)
    int lockGear;           // pontage du convertisseur : à partir de ce rapport,
    double lockSlip;        // dès ce rapport de vitesses turbine/pompe,
    double lockThrottle;    // et sous cette ouverture du papillon
    double brakeDemand;     // au frein, la demande remonte au moins à ce niveau : le rapport reste pour la sortie
};

const ShiftTraits& shiftTraits(ShiftMode mode);

/**
 * Ce que la logique sait de la voiture : courbe de couple, rapports. Calculé une fois à chaque changement de moteur
 * ou de voiture, sans allocation. Tous les points de passage en découlent : aucune table de régimes par voiture.
 */
struct ShiftMap {
    static constexpr int kPoints = 48;

    double idle = 850.0;
    double redline = 6200.0;
    double peakTorqueRpm = 3500.0;
    double peakPowerRpm = 5500.0;
    double radius = 0.28;
    double efficiency = 0.9;
    double peakSlip = 0.1;  // `tyrePeakSlip`, cherché une fois : la décision se prend à chaque milliseconde
    int gears = 5;
    std::array<double, kMaxGears> overall{};
    // À pleine charge, le régime où le rapport suivant tire autant aux roues : monter plus tard fait perdre du temps.
    std::array<double, kMaxGears> crossing{};
    std::array<double, kPoints> torque{};  // couple à pleine charge, turbo stabilisé, du ralenti au régime maximal

    /** Couple à pleine charge à ce régime, lu sur la courbe (Nm). */
    double torqueAt(double rpm) const;
    /** L'écart entre ce rapport et le suivant : plus de 1. */
    double stepAt(int gear) const;
};

ShiftMap buildShiftMap(const Powertrain& powertrain, const Gearing& gearing);

/** Régime de passage au rapport supérieur, à cette demande (0 à 1). Eco < Normal < Sport <= Track, à toute demande. */
double upshiftPoint(const ShiftMap& map, ShiftMode mode, int gear, double demand);
/** Sous ce régime, on rétrograde quoi qu'il arrive : le moteur ne tire plus assez. */
double downshiftFloor(const ShiftMap& map, ShiftMode mode);
/**
 * Les roues d'un hôte (`ShiftView::hostWheels`) : ce que le rapport suivant doit tenir. Les points ci-dessus ne regardent qu'un rapport
 * à la fois : sur un écart plus large que celui du point de montée au plancher (1,65 en normal, pour 1,7 à 2,3 de première en seconde),
 * la montée retombe sous le plancher, qui redescend aussitôt. `shiftHysteresis` est l'écart que l'aller et le retour gardent entre
 * eux, un tiers de celui des rapports ; `heldFloor`, le régime sous lequel on quitte ce rapport : le plancher du mode, abaissé, s'il
 * le faut, là où le rapport inférieur ne remonterait pas sous le même pied, jamais sous le plancher d'`Eco` ; `heldUpshift`, le
 * point de montée, relevé si le rapport suivant ne retombait pas au-dessus de ce plancher, hystérésis comprise.
 */
double shiftHysteresis(const ShiftMap& map, int gear);
double heldFloor(const ShiftMap& map, ShiftMode mode, int gear, double demand);
double heldUpshift(const ShiftMap& map, ShiftMode mode, int gear, double demand);
/**
 * Mode normal, pied au plancher et moteur au bout de sa plage : on monte sans attendre `gapSec`, qui n'est là que pour ne pas hésiter. Une
 * voiture qui avale un rapport en moins de 2,5 s tenait sinon le rupteur le reste du temps.
 */
bool upshiftDue(const ShiftMap& map, double rpm, double throttle, double sinceShift);
/** Au freinage, on rétrograde dès que le rapport inférieur laisse le moteur sous ce régime : 0, jamais. */
double brakingCeiling(const ShiftMap& map, ShiftMode mode, bool descending);

/** L'état de la voiture, tel que la logique le voit à cet instant. */
struct ShiftView {
    int gear = 1;
    double rpm = 0.0;          // le moteur
    double roadRpm = 0.0;      // ce que les roues imposent dans ce rapport : le convertisseur peut glisser entre les deux
    double throttle = 0.0;
    double demand = 0.0;       // le pied, sa vitesse et sa mémoire : voir ShiftTraits
    double speedKmh = 0.0;
    double sinceShift = 0.0;
    double slipRatio = 0.0;    // glissement des pneus moteurs, κ (tyre.hpp)
    double accelMs2 = 0.0;
    double tractionN = 1e9;    // ce que les pneus moteurs peuvent transmettre
    double resistanceN = 0.0;  // route, pente, remorque
    bool coupled = false;      // embrayage collé, ou convertisseur
    bool braking = false;
    bool cornering = false;    // le scénario dit qu'on est en virage
    bool descending = false;
    // Les roues d'un hôte (driving_wheels.cpp) : on ne fait rien qu'on déferait aussitôt (`heldFloor`, `heldUpshift`). `roadRpm` y est
    // le régime des roues, ou de la voiture si elles se bloquent.
    bool hostWheels = false;
    double carRpm = 0.0;          // roues d'un hôte : le régime de la voiture, celui qu'on retrouve au rapport suivant si elles patinent
    bool afterDownshift = false;  // roues d'un hôte : le dernier passage descendait
    bool pressing = false;        // roues d'un hôte : le pied s'enfonce, on ne sait pas encore ce qu'il veut
    bool eager = false;           // roues d'un hôte : le pilote d'une moto veut toute la poussée, pour cabrer. Le mode normal descend alors tant que le moteur le permet
    bool kicked = false;          // roues d'un hôte : un kick-down vient de descendre ce rapport, et le pied peut revenir au plancher
    double feltN = 0.0;           // roues d'un hôte : ce que la route oppose à la voiture, lu sur ses roues (pente, virage), pour monter
    double leastSlipRatio = 0.0;  // roues d'un hôte : le glissement de la roue motrice qui patine le moins (`slipRatio` : le plus)
};

/** La décision : +1, -1 ou 0. Fonction pure : la mécanique du passage reste dans `DrivingModel`. */
int decideShift(const ShiftMap& map, ShiftMode mode, const ShiftView& view);

}  // namespace revforge
