#pragma once

#include <array>

#include "revforge/gearbox.hpp"

namespace revforge {

struct Powertrain;
class ConsumptionModel;

/**
 * La boîte à variation continue : une courroie d'acier poussante entre deux poulies. Voir « La CVT » dans docs/modele.md.
 *
 * Le rapport du variateur, i, est la vitesse de la poulie primaire (côté moteur) sur celle de la secondaire (côté roues) : 2,65 au plus court,
 * 0,38 au plus long. Tout est calé sur des mesures publiées d'une boîte de série (EPA, 2019, 294 points en charge à 85 °C) : pressions, pompe,
 * brassage, courroie. Une autre taille se ramène à celle-là par `CvtSpec::scale`.
 */

/** Les rayons où la courroie court sur chaque poulie (m), à ce rapport : sa longueur est fixe, l'un descend quand l'autre monte. */
struct CvtRadii {
    double primary = 0.0;
    double secondary = 0.0;
};

/** Dimensionne le variateur : `limitNm`, le couple admissible à l'entrée, au rapport le plus court. */
CvtSpec designCvt(double low, double high, int steps, double limitNm);
CvtRadii cvtRadii(const CvtSpec& spec, double ratio);
/** Le rapport simulé `step`, de 1 à `steps` : en progression géométrique du plus court au plus long. */
double cvtStepRatio(const CvtSpec& spec, int step);

/** La pression qui serre la poulie secondaire (bar) pour passer ce couple primaire : assez pour que la courroie ne glisse pas. */
double cvtClampBar(const CvtSpec& spec, double ratio, double torqueNm);
/** Ce que la boîte prend au primaire (Nm), hors de la part proportionnelle au couple (`GearboxSpec::meshEfficiency`) : pompe, brassage, courroie. */
double cvtLossNm(const CvtSpec& spec, double ratio, double torqueNm, double primaryOmega);
/** Le couple primaire au-delà duquel la courroie glisse, pression au maximum : la poulie primaire est la plus petite au rapport le plus court. */
double cvtCapacityNm(const CvtSpec& spec, double limitNm, double ratio);
/** Le plus vite que le rapport peut changer, en part de lui-même par seconde : ce que la pompe débite dans la poulie qui se ferme. */
double cvtShiftRate(const CvtSpec& spec, double ratio, bool shorter, double engineOmega, double primaryOmega);

/**
 * À chaque puissance, le régime où ce moteur brûle le moins, et la puissance qu'il peut donner sans dépasser un régime. Calculé une fois par moteur,
 * par le même bilan que le compteur de consommation : aucune table de régimes par voiture.
 */
struct CvtLine {
    static constexpr int kPoints = 33;
    double floorRpm = 1150.0;                  // sous ce régime, la boîte ne descend pas
    double topRpm = 6000.0;                    // le régime de la puissance maximale
    double peakW = 1.0;
    std::array<double, kPoints> rpm{};         // de 0 à `peakW`, à pas égaux
    std::array<double, kPoints> availableW{};  // de `floorRpm` à `topRpm`, à pas égaux : le mieux que donne le moteur jusqu'à ce régime

    double rpmFor(double watts) const;
    /** La plus grande puissance (W) sans dépasser ce régime. */
    double availableAt(double rpmLimit) const;
};

/** `limiterRpm` : le régime que le moteur ne passe pas. */
CvtLine cvtLineOf(const Powertrain& powertrain, const ConsumptionModel& consumption, double limiterRpm);

}  // namespace revforge
