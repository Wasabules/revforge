#pragma once

#include <array>

#include "revforge/engine_config.hpp"

namespace revforge {

struct Powertrain;
class ConsumptionModel;

/**
 * Le mélange pauvre, la préchambre et le débit de carburant limité. Voir « Le mélange pauvre et la préchambre » dans docs/modele.md.
 *
 * Un mélange pauvre brûle moins chaud : il cède moins à la dissociation et se détend mieux, d'où plus de travail par gramme d'essence, mais
 * moins par gramme d'air. Il lui faut donc plus d'air pour le même couple, et une flamme qui prenne encore : c'est ce que permet la préchambre.
 * Rien de ce fichier ne s'exécute sur un moteur qui n'a ni mélange pauvre, ni préchambre, ni débit limité.
 */

/** Le λ au-delà duquel les cycles deviennent trop irréguliers : 1,4 à la bougie, 1,5 avec une préchambre passive, 2,3 avec une préchambre alimentée. */
double leanLimitLambda(Prechamber prechamber);

/**
 * Le travail tiré de chaque gramme de carburant à ce λ, en part de celui de λ = 1 : un cycle air-carburant à volume constant, à l'équilibre
 * chimique, d'isooctane (tools/lean_fits.py). 1 à λ ≤ 1 : la richesse au-delà passe par `lambdaTorqueShare`.
 */
double leanEfficiencyShare(double compressionRatio, double lambda);

/** La durée de la combustion à ce λ (degrés de cycle). Des ordres de grandeur, supposés : aucune mesure publiée n'en donne la carte. */
double leanBurnDeg(Prechamber prechamber, double lambda);
/** Ce qu'une combustion de cette durée laisse du travail, en part de celle de référence (`kReferenceBurnDeg`) : un ajustement d'`endGasCycle`. */
double burnWorkShare(double burnDeg);

/** La carte de richesse d'un moteur : ce qu'il demande selon sa charge, et ce que chaque gramme d'air y donne. */
struct MixtureMap {
    /** Faux : la carte d'origine, et rien de ce qui suit ne sert. */
    bool active = false;
    /** Le mélange est pauvre quelque part : la pédale demande alors un couple, et le calculateur ouvre le papillon de ce qu'il faut. */
    bool lean = false;
    Prechamber prechamber = Prechamber::None;
    double partLambda = 1.0;
    double fullLambda = 0.88;
    double stockLambda = 0.88;
    double compressionRatio = 10.5;
    /** La part de la pleine charge jusqu'où l'air suffit au mélange pauvre : au-delà, il se resserre. */
    double leanLoad = 0.0;

    /** La richesse (1/λ) demandée à cette part du couple de pleine charge. */
    double richness(double load) const;
    /** Le couple indiqué par gramme d'air à ce λ, en part de celui d'une bougie à λ = 1. */
    double torqueShare(double lambda) const;
    /** Le même, à cette charge, en part de ce que la carte d'origine donne à cette charge. */
    double torqueAtLoad(double load) const;
    /** L'air qu'il faut à cette charge, face à ce qu'en prendrait le mélange de la pleine charge pour le même couple. 1 sans mélange pauvre. */
    double airAtLoad(double load) const;
    /** L'échauffement des gaz brûlés à charge partielle, en part de celui de λ = 1. */
    double partHeatRatio() const;
};

/** La carte de ce moteur. Inactive sur un diesel, un carburateur, un deux-temps : leur richesse n'est pas celle d'un calculateur à étincelle. */
MixtureMap mixtureMapOf(const EngineConfig& engine);

/** Le débit de carburant permis à ce régime (g/s) : plat au-dessus de `fuelFlowRpm`, puis presque proportionnel au régime. 0 : pas de limite. */
double fuelFlowLimitGps(const EngineConfig& engine, double rpm);

/** Le travail brut que le débit permis laisse aux pistons, régime par régime. */
class FuelFlowCap {
public:
    void configure(const Powertrain& powertrain, const ConsumptionModel& consumption);
    bool active() const { return active_; }
    /** Ce que les pistons peuvent recevoir à ce régime (Nm). À ne demander que si `active()`. */
    double grossNm(double rpm) const;

private:
    static constexpr int kPoints = 49;
    bool active_ = false;
    double redline_ = 6000.0;
    std::array<double, kPoints> gross_{};
};

/** Le plafond de ce moteur au régime `rpm` (Nm), dans le mémo de la voiture ; infini sans limite de débit. */
double fuelFlowGrossNm(const Powertrain& powertrain, double rpm);

}  // namespace revforge
