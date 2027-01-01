#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include "revforge/cam.hpp"
#include "revforge/boost_control.hpp"
#include "revforge/carburetor.hpp"
#include "revforge/cold_start.hpp"
#include "revforge/combustion.hpp"
#include "revforge/consumption.hpp"
#include "revforge/cvt.hpp"
#include "revforge/roller_variator.hpp"
#include "revforge/driveline.hpp"
#include "revforge/driver_scenarios.hpp"
#include "revforge/ecu.hpp"
#include "revforge/injection.hpp"
#include "revforge/memo.hpp"
#include "revforge/particulate_filter.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/shift_logic.hpp"
#include "revforge/sound_drive.hpp"
#include "revforge/thermal.hpp"
#include "revforge/twin_turbo.hpp"
#include "revforge/tyre.hpp"

namespace revforge {

/**
 * La voiture et son conducteur, à partir du moteur réglé : couple, inertie, embrayage,
 * boîte, motricité des pneus. Régime et vitesse découlent de ces forces, ils ne sont
 * jamais imposés.
 *
 * Quatre façons de la conduire :
 *  - `step` : le pilote automatique suit un trajet (`setDriveScenario`) ;
 *  - `stepPedal` : on tient l'accélérateur et le frein, boîte automatique ou manuelle ;
 *  - `stepNeutral` : au point mort, pour les coups de gaz, jusqu'au rupteur ;
 *  - `stepOff` : contact coupé, le moteur finit de tourner sur son élan.
 *
 * Le calcul avance par pas fixes : le résultat ne dépend pas de la durée demandée.
 */
class DrivingModel {
public:
    static constexpr double kLoopSec = 120.0;

    DrivingModel();
    /**
     * `memo` : où garder les calculs coûteux de ce moteur (memo.hpp), prêté par qui possède la voiture et lui survit ; nul, le
     * modèle a le sien. Jamais partagé avec une autre voiture.
     */
    explicit DrivingModel(const Powertrain& powertrain, Memo* memo = nullptr);
    /** Une copie partage le mémo de l'original (memo.hpp) : à garder dans le même fil que lui. */
    DrivingModel(const DrivingModel&) = default;
    DrivingModel& operator=(const DrivingModel&) = default;

    /** Change de moteur ou de voiture sans repartir de zéro. */
    void setPowertrain(const Powertrain& powertrain);

    void step(double dt);
    void stepPedal(double dt, double pedal, double brakePedal);
    void stepNeutral(double dt, double pedal);
    void stepOff(double dt);

    /**
     * Tourne la clé et la tient : le démarreur lance le moteur, le calculateur se synchronise, puis le moteur prend, aussitôt
     * s'il est chaud, après des ratés et des explosions isolées s'il est froid. Sans `releaseKey`, le conducteur la tient
     * jusqu'à ce qu'il prenne ; relâchée plus tôt, le calculateur tient encore le démarreur `kAutoCrankS` au plus, comme un
     * démarrage par bouton. Un diesel froid préchauffe d'abord.
     */
    void crank();
    /** Relâche la clé : sans moteur qui a pris, le démarreur s'arrête et le démarrage est raté. */
    void releaseKey() { keyHeld_ = false; }
    /** Moteur à l'arrêt, sans passer par son élan. */
    void halt();

    /** Comment l'automatique choisit ses rapports. Sans effet sur une boîte manuelle ni sur une voiture électrique. */
    void setShiftMode(ShiftMode mode) { shiftMode_ = mode; }
    ShiftMode shiftMode() const { return shiftMode_; }
    /** Le trajet du pilote automatique. Il change en roulant : la voiture garde sa vitesse, et prend le trajet en route. */
    void setDriveScenario(DriveScenario scenario);
    DriveScenario driveScenario() const { return scenario_; }
    /** L'étape en cours du trajet, et la vitesse qu'elle vise. */
    int legIndex() const { return legIndex_; }
    LegKind legKind() const { return scenarioOf(scenario_).legs[legIndex_].kind; }
    double legTarget() const { return legTarget_; }
    /** Le pied est au plancher, et la voiture n'atteint pas la consigne : elle n'en a pas la force. */
    bool underpowered() const { return underpowered_; }
    /** La pente de la route, en % : positive en montée. Le trajet la remplace tant que le pilote conduit. */
    void setRoadGrade(double percent);
    double roadGradePct() const { return grade_ * 100.0; }
    /** Une remorque : autant de masse à tirer et à freiner, plus son air et ses pneus. */
    void setTrailer(double kg) { trailerKg_ = kg; }
    /** Le conducteur dit qu'il est en virage : les modes sportifs tiennent leur rapport. 0 : tout droit. */
    void setCornerRadius(double metres) { cornerRadius_ = metres; }

    void setManual(bool manual);
    bool manual() const { return manual_; }
    /** 0 : relâchée, 1 : enfoncée à fond. */
    void setClutchPedal(double pedal) { clutchPedal_ = pedal < 0.0 ? 0.0 : (pedal > 1.0 ? 1.0 : pedal); }
    /** Boîte manuelle : +1 ou -1. Refusé s'il ferait sur-régimer le moteur. Sous le point mort : la marche arrière. */
    void requestShift(int direction);
    /**
     * Le levier d'une grille en H : droit au rapport demandé (−1 la marche arrière, 0 le point mort), sans passer par ceux d'entre. Les mêmes refus que
     * `requestShift`. Pendant un passage, la dernière demande attend son tour. Sur une CVT, les rapports simulés.
     */
    void requestGear(int gear);
    /**
     * Assisté (par défaut) : passer un rapport actionne aussi l'embrayage. Sinon, seule la pédale l'ouvre : passer
     * sans débrayer gratte, sauf si le régime est déjà au bon niveau.
     */
    void setClutchAssist(bool assisted) { clutchAssist_ = assisted; }
    /**
     * L'embrayage tout au pied, en manuelle : rien ne le dose à la place du conducteur, pas même le départ. Lâché trop vite, le moteur cale ; sans
     * l'enfoncer, un rapport gratte. Une séquentielle n'en a besoin que pour partir : en roulant, son calculateur coupe l'allumage. Sans effet sur une boîte
     * qui n'a pas de pédale (double embrayage, convertisseur, variateur).
     */
    void setClutchFoot(bool foot) { clutchFoot_ = foot; }
    /** La boîte a cédé : la remplacer. */
    void repairGearbox();

    double speedKmh() const { return speedMs_ * 3.6; }
    double rpm() const;
    /** 0 = point mort, -1 = marche arrière. Le levier a déjà rejoint le nouveau rapport pendant la synchronisation. */
    /** Le rapport en prise. Une CVT : son rapport simulé s'il y en a un, sinon 1 (D). */
    int gear() const { return gear_ > 0 && cvtStep_ > 0 ? cvtStep_ : gear_; }
    int gears() const { return gearing_.gears; }
    const GearboxSpec& box() const { return gearing_.box; }
    // ── La CVT, et le variateur à galets ──
    /** Le rapport du variateur à cet instant (0 : la boîte n'en a pas). */
    double variatorRatio() const { return cvtBox_ || rollerBox_ ? cvtRatio_ : 0.0; }
    /** Le rapport simulé en cours, 0 quand le rapport varie sans marche. */
    int simulatedGear() const { return cvtStep_; }
    /** Ce que la courroie glisse sur les poulies (m/s). */
    double beltSlipMs() const { return beltSlipMs_; }
    /** Le variateur à galets : la course de ses flasques (m), et la vitesse de la poulie menée (tr/min). */
    double rollerTravelM() const { return rollerBox_ ? rollerTravelM_ : 0.0; }
    double secondaryRpm() const;
    const Gearing& gearing() const { return gearing_; }
    /** Le rapport est vraiment en prise : les crabots sont entrés. */
    bool meshed() const { return meshed_; }
    /** Arbre primaire, et arbre de sortie avant le pont (tr/min). */
    double inputRpm() const;
    double outputRpm() const;
    /** L'état de la boîte pour son bruit : à donner à `EngineSound::setGearbox`. */
    GearboxDrive gearboxDrive() const;
    /**
     * Tout ce que le son doit savoir à cet instant, à donner à `EngineSound::apply` avec `box()` : le régime réel, la charge,
     * les turbos, le compresseur, le calculateur, le démarreur, la route, la boîte, le cliquetis et la came.
     */
    SoundDrive soundDrive() const;
    /** Couple à l'entrée de la boîte, rapporté à ce qu'elle admet : au-delà de 1, elle s'use vite. */
    double overload() const { return overload_; }
    /** Part de la vie de la boîte déjà consommée en surcharge, 0 à 1. */
    double wear() const { return wear_; }
    bool broken() const { return broken_; }
    /** Le baladeur force sur les crabots : écart de vitesses (rad/s). */
    double grinding() const { return grinding_; }
    /** Étape du passage en cours : 0 aucune, 1 débrayage, 2 sortie, 3 course, 4 synchronisation, 5 engagement, 6 rembrayage, 7 relais. */
    int shiftStep() const { return static_cast<int>(step_); }
    /** Le rapport visé par le passage en cours : 0 aucun ou point mort, -1 marche arrière. Pour l'affichage. */
    int pendingGear() const { return step_ == ShiftStep::None ? 0 : pendingGear_; }
    /** Écart de vitesses sur le cône pendant la synchronisation (rad/s). Pour l'affichage. */
    double coneSlip() const { return coneSlip_; }
    double throttle() const { return throttle_; }
    double cycleSec() const { return cycleSec_; }

    /** Remplissage du moteur : 0 pied levé, 1 plein gaz. C'est lui qui fait le son. */
    double load() const {
        if (portFilmActive_) return std::min(manifold_ * portFilm_.torqueShare(), 1.0);
        return carbEngine_ ? std::min(manifold_ * carb_.torqueShare(), 1.0) : manifold_;
    }
    /** Le carburateur, s'il y en a un : film, mélange dans les cylindres. */
    const Carburetor& carburetor() const { return carb_; }
    bool carbureted() const { return carbEngine_; }
    /** Calé : plus rien ne brûle, il faut relancer le démarreur. */
    bool stalled() const { return stalled_; }
    /** Trop bas en prise : le moteur broute. */
    bool lugging() const { return lugging_; }
    /** Le démarreur est alimenté, et son pignon est engagé dans la couronne. */
    bool starterPowered() const { return (crankingNow() && preheatLeft_ <= 0.0) || overrunLeft_ > 0.0; }
    bool starterMeshed() const { return (crankingNow() && preheatLeft_ <= 0.0 && pullInLeft_ <= 0.0) || meshHoldLeft_ > 0.0; }
    /** Couple transmis par les dents, rapporté au couple de calage du démarreur. */
    double starterLoad() const { return starterLoad_; }
    /** Pression avant le papillon, en part de `boostBar` : c'est celle du vrai turbo, au retard près. */
    double boost() const { return boost_; }
    /** L'arbre, les pressions, les soupapes : tout est dans `TurboState`. Rien de neuf sur un moteur sans turbo. */
    const TurboCharger& turbo() const { return turbo_; }
    TurboDrive turboDrive() const { return twinEngine_ ? twin_.drive(0) : turbo_.drive(); }
    /**
     * Deux turbos, un twincharger ou des aubes : `TwinTurbo` tient les arbres, et `turbo()` ne tourne pas. `turboState()` est
     * l'arbre qui siffle d'abord (le primaire), `turboStateB()` le second, avec les grandeurs communes recopiées.
     */
    bool twinTurbo() const { return twinEngine_; }
    const TwinTurbo& twin() const { return twin_; }
    const TurboState& turboState() const { return twinEngine_ ? twin_.state().unit[0] : turbo_.state(); }
    const TurboState& turboStateB() const { return twin_.state().unit[1]; }
    TurboDrive turboDriveB() const { return twin_.drive(1); }
    /** L'anti-lag travaille en ce moment : pied levé, moteur lancé, sur un turbo à essence. */
    bool antiLagActive() const { return antiLag_.active; }
    /** Le couple que le retard et les cylindres coupés retirent à ce que donnerait cette charge d'air (Nm). */
    double antiLagLostNm() const { return antiLagLostNm_; }
    /** Le compresseur mécanique : mêmes pressions, en unités physiques. Rien de neuf sur un moteur sans compresseur. */
    bool supercharged() const { return superchargerEngine_; }
    const Supercharger& supercharger() const { return supercharger_; }
    SuperchargerDrive superchargerDrive() const { return twinEngine_ && twin_.hasCharger() ? twin_.chargerDrive() : supercharger_.drive(); }
    /** Couple au vilebrequin, négatif en frein moteur (Nm). */
    double torqueNm() const { return torque_; }
    double powerKw() const;
    /** Part du couple que l'embrayage transmet : 0 ouvert, 1 fermé. */
    double clutch() const { return clutch_; }
    /** Puissance que l'embrayage dissipe en patinant (kW). */
    double clutchSlipKw() const { return clutchSlipKw_; }
    /** Couple que l'embrayage fait passer (Nm) : sa capacité s'il patine ; s'il colle, ce que demande l'arbre primaire. */
    double clutchTorqueNm() const {
        if (locked_) return gear_ == 0 ? torque_ * gearing_.box.inputInertia / (inertia_ + gearing_.box.inputInertia) : torque_;
        const double capacity = clutchCapacity_ * clutch_;
        return omega_ >= inputOmega_ ? capacity : -capacity;
    }
    /** Tours par minute des roues motrices. */
    double wheelRpm() const;
    /** Glissement des pneus moteurs (m/s). Roues d'un hôte : celui de la roue motrice qui patine le plus, dans le sens de la marche. */
    double wheelSlip() const { return wheels_ ? drivenSlipMs_ : wheelSpeedMs() - speedMs_; }
    /** Le même, en glissement longitudinal κ (tyre.hpp) : ce que le pneu en fait, et ce que vise l'antipatinage. */
    double wheelSlipRatio() const { return wheels_ ? drivenSlipRatio_ : tyreSlipRatio(wheelSpeedMs(), speedMs_); }
    /** La force des roues motrices au sol au dernier pas (N). */
    double tyreForceN() const { return tyreUsed_; }
    /**
     * Ce que tout le couple maximal du moteur ferait au glissement des roues sur le rapport engagé (m/s²) : r·T·g·η sur l'inertie
     * vue de la roue. Le gain de la boucle que ferment l'antipatinage, et l'essayeur de la fiche (`measurePerformance`).
     */
    double slipPlantGain() const;
    /** Combustion coupée : rupteur, ou contact coupé. */
    bool cut() const { return cut_; }
    bool shifting() const { return step_ != ShiftStep::None; }
    bool cranking() const { return crankingNow() && preheatLeft_ <= 0.0; }
    bool stopped() const { return omega_ <= 0.0; }
    double idleRpm() const { return idle_; }
    int powertrainCylinders() const { return powertrain_.engine.cylinders; }
    double redlineRpm() const { return redline_; }

    /**
     * L'eau du moteur (°C), que lit le film de carburant : 90 °C par défaut, le moteur chaud de toute la calibration. À brancher
     * sur le modèle thermique. À 90 °C, le calculateur compense exactement le film d'une injection indirecte : rien ne change.
     */
    void setCoolantC(double celsius) { coolantC_ = celsius; }
    double coolantC() const { return coolantC_; }
    /** Le film d'une injection indirecte : il ne compte que si l'eau n'est pas à 90 °C. */
    const PortFuelFilm& portFilm() const { return portFilm_; }
    bool portFilmActive() const { return portFilmActive_; }
    /** Le filtre à particules, s'il y en a un : suie, contre-pression, régénération. */
    const ParticulateFilter& particulateFilter() const { return dpf_; }
    bool filtered() const { return dpfEngine_; }
    /** Pour les essais : poser la suie du filtre. */
    void setFilterSootG(double grams) { dpf_.setSootG(grams); }
    /** La recirculation en ce moment : part des gaz recirculés dans la charge. */
    double egrShare() const { return egrShare_; }
    /**
     * La régulation de pression (boost_control.hpp) : la pression absolue demandée (Pa), l'air ambiant sur un moteur sans
     * turbo ; et le rapport cyclique de l'électrovanne, −1 sur une wastegate à ressort, qui n'en a pas.
     */
    double boostTargetPa() const;
    double boostDuty() const { return boostControlled_ ? boostController_.duty() : -1.0; }
    const BoostControlSpec& boostControl() const { return boostSpec_; }
    const BoostController& boostController() const { return boostController_; }

    /** Essence, huile ou énergie : une lecture de ce que fait le moteur. Rien n'en revient vers la physique. */
    const ConsumptionMeter& consumption() const { return consumption_; }
    void resetTrip() { consumption_.resetTrip(); }

    /**
     * Les températures du moteur : le réseau tourne toujours, et agit toujours, parti chaud ou froid, par l'écart de l'eau et de
     * l'huile à la référence chaude (90 et 100 °C) : frottements, enrichissement, film de carburant, air piégé, cliquetis. Rien
     * sur l'électrique.
     */
    const ThermalNetwork& thermal() const { return thermal_; }
    bool thermalCoupled() const { return coldCoupled_; }
    /** Pour les essais : tenir le moteur à la référence chaude, comme avant que le réseau n'agisse moteur chaud. */
    void holdThermalReference(bool held);
    /**
     * Le moteur tel qu'on l'a choisi au départ (`EngineConfig::startTemp`, à l'air du jour), quoi qu'il ait fait depuis : ce que
     * montrent les jauges avant le premier démarrage. Le même réseau, remis à cet état ; rien ne change dans le modèle.
     */
    ThermalNetwork startThermal() const;
    /**
     * Le temps passé moteur arrêté sans que le modèle avance (le son suspendu, sur le site) : le réseau refroidit d'autant,
     * comme il l'aurait fait pas à pas moteur coupé (`ThermalNetwork::soak`). Sans effet sur un électrique.
     */
    void soakThermal(double seconds);
    /** Un modèle reconstruit pour la même voiture (changer de mode sur le site) reprend les températures de l'ancien. */
    void carryThermal(const ThermalNetwork& from);
    /** Et sa batterie : la charge qu'un démarrage raté a tirée, l'acide pas encore revenu. Sa température est dans le réseau. */
    void carryBattery(const BatteryState& from);
    /**
     * Ce que l'écart à la référence change en ce moment : frottements en plus (Nm, négatifs quand l'huile dépasse 100 °C), ralenti
     * visé en plus (tr/min), carburant en plus (part).
     */
    double coldFrictionNm() const { return coldCoupled_ ? coldFrictionNm_ : 0.0; }
    double coldIdleRpm() const { return coldCoupled_ ? idle_ * coldIdleRise_ : 0.0; }
    double coldEnrichment() const { return coldCoupled_ ? coldEnrichment_ : 0.0; }
    /**
     * Le cliquetis, quand la combustion n'est plus celle d'origine : l'avance que le capteur retire (degrés), la part des cycles qui
     * cliquettent, et ce que le son en reçoit. Tout à zéro sur un moteur d'origine, un diesel ou un électrique.
     */
    double knockRetardDeg() const { return knockRetard_; }
    double knockShare() const { return knockDrive_.share; }
    /** L'avance appliquée, et la limite de cliquetis à cet instant (degrés avant le point mort haut). 0 sans modèle de cliquetis. */
    double sparkAdvanceDeg() const { return knockAdvance_; }
    double knockLimitDeg() const { return knockLimit_; }
    KnockDrive knockDrive() const { return knockDrive_; }
    /** Le calculateur : ce qu'il fait à ce pas, au-delà de sa carte (ecu.hpp). Tout au neutre sans réglage. */
    const EcuAction& ecuAction() const { return ecu_; }
    /** Ce que le son doit savoir du calculateur : à donner à `EngineSound::setEcu`. Inactif au défaut. */
    EcuDrive ecuDrive() const;
    /** L'avance, en écart à la carte d'origine (°, positif : plus tôt) : son décalage, moins ce que le pas retarde. */
    double ecuAdvanceDeg() const;
    /** Le λ demandé à ce remplissage. 0 sans objet : diesel, voiture électrique. */
    double ecuLambda() const;
    /** Part des explosions qui ont lieu : 0 pendant une coupure, 1 sans rien de coupé. */
    double ecuFiredShare() const { return cut_ ? 0.0 : ecu_.firedShare; }
    /** Le rupteur agit, quel qu'il soit. Le launch control, lui, se lit à part. */
    bool limiterActive() const { return !launchHold_ && (limiterCut_ || ecu_.limiter); }
    bool launchHolding() const { return launchHold_; }
    /** Le passage à fond coupe l'allumage en ce moment. */
    bool flatShifting() const { return ecu_.flat; }
    /** La distribution variable : le profil en prise, le calage du déphaseur. À donner à `EngineSound::setCam`. */
    CamDrive camDrive() const { return camDrive_; }
    /** Le régime où la came à deux profils bascule (0 : sans). */
    double camSwitchRpm() const { return camSwitchRpm_; }
    /** L'air de charge : échangeur, eau, protoxyde. Rien ne s'y exécute au défaut (`chargeAirActive`). */
    bool chargeAirEngine() const { return chargeAirEngine_; }
    const ChargeAir& chargeAir() const { return chargeAir_; }
    /** La charge au collecteur à ce pas : ce que lira le cliquetis. Au défaut, celle de l'échangeur d'origine, sans eau ni protoxyde. */
    ManifoldCharge manifoldCharge() const;
    /** Ce que la charge ajoute à la pression d'ouverture de l'échappement, pour le son : 0 au défaut. */
    double chargeFill() const { return chargeFill_; }
    /**
     * L'air-air ε-NTU (finitions) : la densité de la charge réelle face à celle que suppose le couple de base, l'échangeur au banc ;
     * le couple indiqué en est multiplié. 1 sans suralimentation, ou avec un autre échangeur (l'air de charge en tient compte).
     */
    double airCoolerShare() const;
    /** Remplir la bouteille de protoxyde. */
    void refillNitrous() { chargeAir_.refill(); }

    /**
     * Le démarrage (cold_start.hpp) : la batterie et son courant, le préchauffage d'un diesel, ce que le son reçoit du
     * lancement. Le démarrage raté : la clé relâchée, ou le temps du calculateur passé, sans que le moteur ait pris.
     */
    const StartModel& start() const { return start_; }
    StartDrive startDrive() const { return start_.drive(coldCrank_); }
    /** L'écart du courant du démarreur à celui de la batterie de référence, en part du courant de calage : 0 moteur chaud. */
    double starterSupply() const { return start_.supplyShare(); }
    double batteryVolts() const { return start_.batteryVolts(); }
    double starterAmps() const { return start_.starterAmps(); }
    bool startFailed() const { return startFailed_; }
    bool keyHeld() const { return keyHeld_; }
    /** Le préchauffage en cours (s restantes). */
    double preheatLeft() const { return preheatLeft_; }
    /** Pour les essais et la ligne de commande : l'état de charge de la batterie, 0 à 1. */
    void setBatteryCharge(double charge) { start_.setBatteryCharge(charge); }
    /** Le temps que le calculateur tient le démarreur après qu'on a lâché la clé (s) : un démarrage par bouton. */
    static constexpr double kAutoCrankS = 10.0;

    // ── Les roues d'un hôte (driveline.hpp ; « Les roues d'un hôte » dans docs/modele.md) ──

    /** La marche arrière, ou la marche avant d'une voiture qui recule, ne s'engagent que sous cette vitesse (m/s). */
    static constexpr double kReverseEngageMs = 0.7;
    /**
     * Branche les roues d'un hôte : il tient la caisse, Revforge ses quatre roues, leurs freins et leurs différentiels. Ensuite,
     * seul `stepWheels` fait avancer le modèle ; `step`, `stepPedal`, `stepNeutral` et `stepOff` ne font plus rien. Les roues
     * partent à la vitesse que le modèle avait. `speedKmh`, `rpmInGear` et la logique de passage lisent alors la vitesse dans le
     * sens du rapport engagé, jamais négative : la vitesse signée est `carSpeedMs`.
     */
    void attachWheels(WheelLink link = WheelLink::Tyre);
    /** Rend la voiture au modèle interne, à la vitesse de l'hôte dans le sens du rapport, jamais négative. */
    void detachWheels();
    bool wheelsAttached() const { return wheels_; }
    WheelLink wheelLink() const { return link_; }
    /** Retouche les différentiels, les inerties ou les freins, et le garde ; sinon, `drivelineSpecOf` de la voiture. */
    void setDriveline(const DrivelineSpec& spec);
    const DrivelineSpec& driveline() const { return driveline_.spec(); }
    const Driveline& drivelineState() const { return driveline_; }
    /** Le levier d'une automatique ou d'une électrique : il ne passe de la marche avant à la marche arrière que presque arrêté. */
    void setSelector(Selector selector) { selector_ = selector; }
    Selector selector() const { return selector_; }
    /**
     * Jusqu'à quelle vitesse (m/s) le levier accepte un rapport qui va contre la marche : la marche arrière en avançant, la marche avant en reculant.
     * `kReverseEngageMs` par défaut, presque arrêté. Au-delà, l'embrayage tire les roues motrices à contresens, comme sur une vraie voiture qu'on
     * force : un demi-tour en marche arrière, un arrêt en travers. Les roues d'un hôte et la brique véhicule seulement.
     */
    void setCounterEngage(double metresPerSecond) { counterEngageMs_ = metresPerSecond > kReverseEngageMs ? metresPerSecond : kReverseEngageMs; }
    /** Le pilote d'une moto se tire en arrière pour la cabrer : pied au plancher, la boîte descend jusqu'au rapport qui pousse le plus. */
    void setEager(bool eager) { eager_ = eager; }
    double counterEngageMs() const { return counterEngageMs_; }
    /**
     * Un pas de l'hôte (de 1/60 à 1/240 s en pratique), découpé en sous-pas fixes de 1 ms, appelé avant son propre pas physique : il
     * applique les forces rendues dans ce même pas. `body` : sa caisse, dont Revforge suit une copie pendant les sous-pas ;
     * `wheels` : le sol et le revêtement sous chaque roue. Voir le contrat dans docs/modele.md.
     */
    void stepWheels(double dt, const WheelControls& controls, const HostBody& body, const std::array<WheelInput, kWheels>& wheels);
    /**
     * Étape 3 : un seul sous-pas de 1 ms, le sol calculé par la brique véhicule (`WheelSubstep`, driveline.hpp ; vehicle.hpp) au lieu
     * de l'hôte. Le moteur, la boîte et leur logique avancent comme avec `stepWheels` ; les roues reçoivent le couple de leur pneu et
     * de leurs freins. Les roues doivent être branchées (`attachWheels`) ; la copie de la caisse est celle de la brique.
     */
    void substepWheels(const WheelControls& controls, const WheelSubstep& ground);
    /**
     * Roues branchées : pose leur vitesse de rotation (rad/s, signée), pour une voiture qui apparaît, ou qu'on remet en place.
     * Ce qui leur est lié sans glisser (le rotor d'une électrique, un moteur embrayé) prend leur vitesse ; à un régime qu'il ne tient pas,
     * l'embrayage s'ouvre. Le reste du moteur reste tel quel.
     */
    void setWheelOmegas(const std::array<double, kWheels>& omega);
    const std::array<WheelOutput, kWheels>& wheelOutputs() const { return wheelOut_; }
    const BodyOutput& bodyOutput() const { return bodyOut_; }
    /** La vitesse de la caisse que lit Revforge : la moyenne des vitesses de contact au dernier sous-pas (m/s, signée). */
    double carSpeedMs() const { return carMs_; }
    /** La voiture roule en marche arrière : rapport de marche arrière, ou électrique en marche arrière. */
    bool reversing() const { return travelSign() < 0; }
    /**
     * Un deux-roues sur les roues de la brique véhicule : la force (N) que son pilote ne veut pas dépasser à la roue arrière, à chaque sous-pas. Il
     * dose la poignée et l'embrayage pour la tenir ; infinie, il ne dose rien. Sans appel, celle qui lèverait la roue avant d'une moto à plat.
     */
    void setRiderForceN(double newtons) { riderForceN_ = newtons; }
    /** Un deux-roues : la part de l'embrayage qui lâche quand le frein moteur ferait glisser la roue arrière (0 à 1), comme un embrayage à glissement. */
    void setSlipperClutch(double open) { slipperClutch_ = open; }
    /** L'inertie de ce qui tourne avec le vilebrequin (kg·m²). */
    double engineInertiaKgM2() const { return inertia_; }
    /** Pour le son (`EngineSound::setRoad`) : la vitesse de la caisse, et le plus fort glissement des quatre roues (m/s, signé). */
    double roadSpeedMs() const { return wheels_ ? std::fabs(carMs_) : speedMs_; }
    double roadSlipMs() const { return wheels_ ? roadSlipMs_ : wheelSlip(); }

private:
    enum class Driver { Pilot, Pedal, Neutral, Off };

    // Le mémo : le sien, ou celui qu'on lui prête (sans le posséder). `powertrain_` y est relié.
    std::shared_ptr<Memo> memo_;
    enum class ShiftStep { None, Declutch, PullOut, Flight, Sync, Engage, Reclutch, Handover };

    void advance(double dt, Driver driver, double pedal, double brakePedal);
    void substep(Driver driver, double pedal, double brakePedal);
    void pilot(double& pedal, double& brakePedal);
    void selectGear(bool wantsToMove);
    void autoGear(bool wantsToMove);
    void chooseGear();
    void updateDemand();
    double roadExtraN() const;
    double slopeShare() const;
    /** Une manuelle n'a pas de mode, et le pilote automatique ne se sert pas des palettes. */
    ShiftMode activeMode() const { return manual_ || (shiftMode_ == ShiftMode::Paddles && piloted_) ? ShiftMode::Normal : shiftMode_; }
    void beginShift(int next);
    void advanceShift();
    void enterStep(ShiftStep next);
    void leaveOldGear();
    void engageGear();
    void abandonShift();
    void trackOverload(double torque);
    /** Un deux-roues : le couple au vilebrequin qui le ferait cabrer sur ce rapport (Nm), et la poignée que son pilote ouvre pour rester dessous. */
    double wheelieCrankNm() const;
    /** La force à la roue arrière où il s'arrête (N) : celle qui lèverait la roue avant, ou ce que lui dit la brique véhicule. */
    double riderForceN() const;
    double riderThrottle(double throttle, double rpmNow) const;
    void updateClutch(bool wantsToMove);
    void updateEngine(double pedal, bool off);
    double stepEcu(double throttle, double rpmNow, bool off);
    void finishEcu(double rpmNow, double indicated, bool off);
    /** Le robot fait partir la voiture : première, embrayage qui patine encore (la branche du démarrage de `updateClutch`). */
    bool robotLaunching() const;
    /** Les gains de l'antipatinage sur le rapport engagé. */
    void tractionGains(double& kp, double& ki) const;
    void integrate(double brakePedal);
    /** Le couple des arbres de roue, rapport `g` engagé : leur torsion et leur amortissement (vus à la roue). */
    double shaftTorque(double g) const;
    /** L'embrayage entre le moteur et le primaire, qui reçoit `load` des roues : renvoie le couple transmis. */
    double clutchStep(double load, double drag, double inputFloor);
    /** Sans rapport en prise : le moteur, l'embrayage, le primaire et les cônes. Renvoie le couple que les cônes rendent aux roues. */
    double freeShafts();
    void guardStall();
    void drivenStep(const TyreContact& tyre, double wheelInertia);
    void freeStep(const TyreContact& tyre, double wheelInertia);
    void converterStep(const TyreContact& tyre, double wheelInertia);
    void converterTorque(double& pump, double& turbine) const;
    // ── La CVT (driving_cvt.cpp) ──
    /** Rapports simulés : modes sport, piste, palettes, et en manuelle. Sinon, le rapport varie sans marche. */
    bool cvtStepped() const;
    double cvtStepOverall(int step) const;
    int cvtNearestStep() const;
    /** Le rapport que lit la régulation de pression : le plus proche, sur une CVT. */
    int boostGear() const { return cvtBox_ && gear_ > 0 ? cvtNearestStep() : gear_; }
    void setCvtStep(int step);
    /** La vitesse de la poulie secondaire que donne la voiture. */
    double cvtRoadOmega() const;
    double cvtTargetRatio() const;
    /** Le mieux que le moteur donnerait à cette vitesse, au rapport qu'il faudrait (W). */
    double cvtAvailableW() const;
    /** Ce que le calculateur ouvre de plus que la pédale, le moteur tournant plus bas que là où il donnerait le plus. 0 : la pédale tient le papillon. */
    double cvtBoost(double rpmNow) const;
    double cvtThrottle(double throttle, double rpmNow) const;
    void stepVariator();
    void settleVariator();
    void updateCvtBridge();
    double cvtDrag() const;
    void trackBelt(double passed, double needed, double capacity);
    template <class Solve, class Commit>
    void cvtShafts(const Solve& solve, const Commit& commit);
    void cvtStep(const TyreContact& tyre, double wheelInertia);
    void cvtWheels();
    // ── Le variateur à galets (driving_rollers.cpp) ──
    void settleRollers();
    /** Ce que la courroie prend au moteur même à l'arrêt (Nm) : le ralenti se règle courroie en place. */
    double rollerDragNm() const;
    void stepRollers();
    template <class Solve, class Commit>
    void rollerShafts(const Solve& solve, const Commit& commit);
    void rollerStep(const TyreContact& tyre, double wheelInertia);
    void rollerWheels();
    bool coupled() const;
    bool settled() const;
    bool byFoot() const { return manual_ && clutchFoot_ && !powerShift() && !rollerBox_ && !powertrain_.electric; }
    bool assisted() const { return !manual_ || (clutchAssist_ && !(byFoot() && gearing_.box.kind != GearboxKind::Sequential)); }
    /** Ce rapport peut-il s'engager à cette vitesse ? */
    bool admits(int next) const;
    bool dogBox() const { return gearing_.box.kind == GearboxKind::Dog || gearing_.box.kind == GearboxKind::Sequential; }
    /** Un convertisseur de couple entre le moteur et la boîte : une automatique, une CVT. */
    bool converterBox() const { return gearing_.box.kind == GearboxKind::Converter || cvtBox_; }
    bool powerShift() const { return gearing_.box.kind == GearboxKind::DualClutch || converterBox(); }
    bool shiftLiftsPedal() const;
    double stepSeconds(ShiftStep step) const;
    double inputDrag() const;
    double upshiftRpm() const;
    double rpmInGear(int gear) const;
    /** Un deux-roues : le pilote, poids en arrière et gaz en grand, moteur bas, donne un coup d'embrayage. */
    bool clutchKick();
    double ratio(int gear) const;
    double compressionLoadNm() const;
    /** Le lancement : le démarreur tourne, synchronisation comprise, ou le moteur froid n'a pas encore pris. */
    bool crankingNow() const { return crankLeft_ > 0.0 || coldCrank_; }
    /** Ce que les explosions du lancement ajoutent au vilebrequin (Nm), cylindre par cylindre, pendant leur détente. */
    double firingTorqueNm() const;
    double startRise(double heatJ) const;
    /** Le décalage du point mort haut de chaque explosion, sur un cycle (rad) ; le nombre d'explosions par cycle. */
    int startEvents() const;
    double startEventPhase(int event, double angle) const;
    double startCyclesPerS(double rpmNow) const;
    StartConditions startConditions() const;
    void failStart();
    double rotaryCompressionLoadNm(double angle) const;
    double twoStrokeCompressionLoadNm(double angle) const;
    double compressionLoadAt(double angle) const;
    /** Le régime d'entraînement moteur chaud, sur la batterie de référence (tr/min) : la mesure en tours de la synchronisation. */
    double referenceCrankRpm() const;
    void stepTurbo(double rpmNow, bool burning);
    void updateAntiLag(double throttle, double rpmNow, bool off);
    void stepSupercharger(double rpmNow);
    void stepTwin(double rpmNow, bool burning);
    double stepChargeAir(double rpmNow, double throttle, double indicated);
    double bmepPumping(double rpm) const;
    double wheelSpeedMs() const { return wheelOmega_ * radius_; }
    void meterConsumption();
    void stepThermal();
    void updateColdEffects();
    // Le radiateur se dimensionne sur `sized` (le montage dans l'air de référence) ; le départ suit l'air du jour de `powertrain`.
    void configureThermal(const Powertrain& powertrain, const Powertrain& sized, double peakPowerRpm, double peakPowerKw);
    /** Le capteur de cliquetis à ce pas : renvoie la part du couple indiqué que laisse l'avance appliquée. */
    double stepKnock(double rpmNow);

    Powertrain powertrain_;
    Gearing gearing_;
    double radius_ = 0.28;
    double tyreGrip_ = 1.0;        // μ au sommet de ses pneus, sur le sec
    double launchKmh_ = 25.0;      // jusqu'où l'embrayage patine au départ, en première
    double slipperClutch_ = 0.0;  // ce que lâche l'embrayage à glissement d'une moto (0 à 1)
    double riderForceN_ = -1.0;    // sa limite à la roue arrière (N) ; négative : celle du cabrage à plat
    bool eager_ = false;           // une moto : son pilote se tire en arrière pour la cabrer, et veut le rapport qui pousse le plus
    bool kicked_ = false;          // un deux-roues : ce coup d'embrayage est donné
    bool twoWheels_ = false;       // une moto : son pilote dose pour ne pas cabrer
    double idle_ = 850.0;
    double redline_ = 6200.0;
    double inertia_ = 0.15;
    double clutchCapacity_ = 300.0;
    double efficiency_ = 0.9;
    double shiftPace_ = 0.3;
    bool cvtBox_ = false;
    CvtLine cvtLine_;
    bool rollerBox_ = false;
    double wheelInertia_ = 1.6;  // les roues motrices et ce qui tourne avec elles (kg·m²)
    double converterStallRpm_ = 0.0;
    double converterK_ = 10.0;
    double rippleNm_ = 0.0;
    double rippleIdleNm_ = 0.0;
    double manifoldTau_ = 0.1;
    double peakTorqueRpm_ = 3500.0;
    ShiftMap shiftMap_;
    ShiftMode shiftMode_ = ShiftMode::Normal;
    DriveScenario scenario_ = DriveScenario::City;
    double scenarioStart_ = 0.0;
    int legIndex_ = 0;
    double legTarget_ = 0.0;
    double strain_ = 0.0;
    bool underpowered_ = false;
    bool piloted_ = false;
    double demand_ = 0.0;
    double lastThrottle_ = 0.0;
    // La route : tan de la pente, sa consigne, le virage, la remorque.
    double grade_ = 0.0;
    double gradeTarget_ = 0.0;
    double cornerRadius_ = 0.0;
    double trailerKg_ = 0.0;

    double pending_ = 0.0;
    double clock_ = 0.0;
    double cycleSec_ = 0.0;

    // Moteur
    double omega_ = 0.0;
    double throttle_ = 0.0;
    double manifold_ = 0.0;
    double boost_ = 0.0;
    TurboCharger turbo_;
    bool turboEngine_ = false;
    bool antiLagEngine_ = false;
    /** La limite de pression de l'anti-lag : suspendu tant que la pression n'est pas retombée au bas de la bande de la soupape. */
    bool antiLagLimited_ = false;
    double antiLagNeutralS_ = 0.0;
    AntiLagCommand antiLag_;
    double antiLagLostNm_ = 0.0;
    Supercharger supercharger_;
    bool superchargerEngine_ = false;
    BoostControlSpec boostSpec_;
    BoostController boostController_;
    bool boostControlled_ = false;
    TwinTurbo twin_;
    bool twinEngine_ = false;
    Carburetor carb_;
    bool carbEngine_ = false;
    // L'injection : le film d'une injection indirecte (seulement hors des 90 °C de la calibration), la pompe haute pression d'une
    // injection directe, la recirculation, le filtre à particules. Rien de tout cela ne tourne au défaut.
    PortFuelFilm portFilm_;
    bool portEngine_ = false;
    bool portFilmActive_ = false;
    double coolantC_ = kWarmCoolantC;
    bool directEngine_ = false;
    bool egrEngine_ = false;
    double egrShare_ = 0.0;
    ParticulateFilter dpf_;
    bool dpfEngine_ = false;
    ChargeAir chargeAir_;
    bool chargeAirEngine_ = false;
    bool airCoolerEngine_ = false;
    double chargeFill_ = 0.0;
    /** Un deux-temps : à charge partielle, son balayage et ses ratés changent le couple (`twoStrokePartLoad`). */
    bool twoStrokeEngine_ = false;
    double torque_ = 0.0;
    bool cut_ = false;
    bool limiterCut_ = false;
    double limiterDrop_ = 0.04;
    unsigned limiterSeed_ = 0x2F6E2B1u;
    double cutHeld_ = 0.0;
    double crankLeft_ = 0.0;
    bool catching_ = false;
    StarterSpec starter_;
    double pullInLeft_ = 0.0;
    double meshHoldLeft_ = 0.0;
    double starterLoad_ = 0.0;
    double overrunLeft_ = 0.0;
    double crankAngle_ = 0.0;
    // Le démarrage : la clé, le préchauffage, le lancement d'un moteur froid, ce que chaque cylindre a fait à son point mort haut.
    StartModel start_;
    bool keyHeld_ = false;
    double autoCrankLeft_ = 0.0;
    double preheatLeft_ = 0.0;
    double sinceKey_ = 0.0;
    bool coldCrank_ = false;
    bool coldKey_ = false;
    double omegaRefCrank_ = 0.0;
    bool coldStart_ = false;
    bool startFailed_ = false;
    double crankExcess_ = 0.0;
    double startShare_ = 1.0;
    int startRefresh_ = 0;
    std::array<bool, kMaxCylinders> eventFired_{};
    std::array<double, kMaxCylinders> eventRise_{};
    bool stalled_ = false;
    bool lugging_ = false;
    double fastIdle_ = 0.0;

    // Transmission
    int gear_ = 0;
    int pendingGear_ = 0;
    int queuedShift_ = 0;
    static constexpr int kNoGear = -99;
    int queuedGear_ = kNoGear;  // ce que demande le levier d'une grille en H, pendant un passage
    ShiftStep step_ = ShiftStep::None;
    double stepLeft_ = 0.0;
    double stepHeld_ = 0.0;
    double shiftEffort_ = 1.0;
    bool meshed_ = false;
    bool fromNeutral_ = false;
    bool ignitionCut_ = false;
    double torqueScale_ = 1.0;
    double inputOmega_ = 0.0;
    double twist_ = 0.0;
    double gearTorque_ = 0.0;
    bool drivingFlank_ = true;
    double coneSlip_ = 0.0;
    double coneTorque_ = 0.0;
    double grinding_ = 0.0;
    double clutchSlipKw_ = 0.0;
    // La CVT : le rapport du variateur, le rapport simulé (0 : aucun), et une courroie qui glisse.
    double cvtRatio_ = 1.0;
    int cvtStep_ = 0;
    bool beltSliding_ = false;
    double beltSign_ = 1.0;
    double beltSlipMs_ = 0.0;
    // Le variateur à galets : la course de ses flasques, la poulie menée, et ce que tire sa courroie.
    double rollerTravelM_ = 0.0;
    double secondaryOmega_ = 0.0;
    double beltTorque_ = 0.0;
    RollerBelt belt_;
    double cvtBlipNm_ = 0.0;  // ce que le calculateur donne pour monter le moteur au rapport simulé du dessous
    double impacts_ = 0.0;
    double selectorClicks_ = 0.0;
    double overload_ = 0.0;
    double wear_ = 0.0;
    bool broken_ = false;
    bool clutchAssist_ = true;
    bool clutchFoot_ = false;
    double sinceShift_ = 100.0;
    double clutch_ = 0.0;
    double clutchPedal_ = 0.0;
    bool locked_ = false;
    bool manual_ = false;
    bool downshifting_ = false;

    // Consommation : ce que la combustion a demandé à ce pas, et le compteur qui l'intègre.
    ConsumptionMeter consumption_;
    ConsumptionInput burnt_;

    // Thermique : le réseau, ce qu'il reçoit entre deux de ses pas, et ce que le moteur froid change (départ à froid seulement).
    ThermalNetwork thermal_;
    bool thermalEngine_ = false;
    bool thermalReady_ = false;
    // Le réseau agit sur le moteur : toujours, sauf sur l'électrique et pendant un essai qui le tient à la référence.
    bool coldCoupled_ = false;
    bool thermalHeld_ = false;
    StartTemp startTemp_ = StartTemp::Warm;
    float ambientC_ = 20.0f;
    double hydroNmPerRpm_ = 0.0;
    double heatFuelW_ = 0.0;
    double heatFrictionW_ = 0.0;
    double frictionHeatNm_ = 0.0;
    int heatSteps_ = 0;
    double viscosityExcess_ = 0.0;
    double coldFrictionNm_ = 0.0;
    double coldIdleRise_ = 0.0;
    double coldEnrichment_ = 0.0;
    // Le cliquetis : la carte de ce moteur, gardée tant qu'il ne change pas, et ce que le capteur a retiré.
    KnockMap knockMap_;
    bool knockEngine_ = false;
    double knockRetard_ = 0.0;
    double knockAdvance_ = 0.0;
    double knockLimit_ = 0.0;
    double knockPerCylinder_ = 1.0;
    KnockDrive knockDrive_;
    // Le calculateur (ecu.hpp) : la carte s'écarte de l'origine, ou il agit à chaque pas. Rien de cela ne s'exécute au défaut.
    bool ecuMap_ = false;
    bool ecuEngine_ = false;
    double limiterRpm_ = 6200.0;
    bool sparkEngine_ = false;
    double mapRetard_ = 0.0;
    double lambdaRatio_ = 1.0;
    // La richesse ne s'écarte qu'à pleine charge : le couple suit la même rampe. Un mélange pauvre, lui, donne le couple que demande la pédale (lean_burn.hpp).
    bool lambdaRamp_ = false;
    bool leanEngine_ = false;
    FuelFlowCap flowCap_;
    double flowShare_ = 1.0;  // la part de la pleine charge que le débit de carburant permet
    EcuAction ecu_;
    double ecuShare_ = 1.0;
    bool fuelOnCut_ = false;
    RevLimiter limiterKind_ = RevLimiter::Stock;
    double launchRpm_ = 0.0;
    bool launchHold_ = false;
    bool flatShift_ = false;
    bool flatUpshift_ = false;
    bool flatCut_ = false;
    double tractionTarget_ = 0.0;
    double tractionIntegral_ = 0.0;
    double tractionTorqueNm_ = 300.0;
    double portK_ = 293.0;
    double ignition_ = 0.0;
    double unburntJoules_ = 0.0;
    double exhaustShare_ = 0.0;

    // Voiture
    double speedMs_ = 0.0;
    double wheelOmega_ = 0.0;
    double brake_ = 0.0;
    double acceleration_ = 0.0;
    // Le pneu : la force au sol de ce pas, celle que reçoivent la roue et la caisse (tyre.hpp).
    double tyreUsed_ = 0.0;

    // Les roues d'un hôte (driving_wheels.cpp). Le sens du rapport engagé, `travelSign`, ramène tout ce que lit le modèle interne
    // (`speedMs_`, `wheelOmega_`) à la marche avant ; les roues et la caisse, elles, gardent leur signe.
    void reconfigureWheels();
    int travelSign() const;
    void syncWheelFrame();
    void wheelSubstep(const WheelControls& controls, const std::array<WheelInput, kWheels>& wheels, const WheelSubstep* external = nullptr);
    void integrateWheels(double handbrake, const std::array<WheelInput, kWheels>& wheels, const WheelSubstep* external = nullptr);
    void drivenWheels();
    void freeWheels();
    void converterWheels();
    void electricWheels();
    double wheelsInputDrag() const;
    // La boîte sur les roues d'un hôte (« La boîte sur les roues d'un hôte » dans docs/modele.md) : le moteur accordé aux roues avant
    // que l'embrayage morde, et un embrayage qui ne passe pas plus que ce que demande le pied.
    /** Le régime (rad/s) que les roues imposeront au moteur dans le rapport qu'on engage, à la vitesse de la voiture. */
    double matchOmega() const;
    /** Un rétrogradage, ou un rapport engagé en roulant : le calculateur tient le papillon et accorde le moteur. */
    bool revMatching() const;
    /** La pédale qu'il donne pour cela. */
    double revMatchPedal() const;
    /** Le moteur est accordé, ou il ne le sera pas (`kMatchGiveUpS`) : l'embrayage peut mordre. */
    bool mayBite() const;
    /** Le couple que demande le pied au moteur (Nm), sans attendre qu'il le donne. */
    double footTorqueNm() const;
    /** Ce que l'embrayage qui glisse peut passer au plus, en part de sa capacité : 1 sans borne. */
    double biteShare() const;
    /** La vitesse à laquelle il serre, de celle d'un pied léger à celle de la boîte, pied au plancher. */
    double biteRate(double boxPerS) const;
    /** Ce que la route oppose à la voiture, lu sur les roues motrices et l'accélération de la caisse (N). */
    void feelRoad(double drivenForceN, double handbrake);
    /** La vitesse de l'air autour de la voiture, pour les échangeurs et le compteur : la caisse de l'hôte, quel que soit son sens. */
    double airMs() const { return wheels_ ? std::fabs(carMs_) : speedMs_; }
    bool wheels_ = false;
    WheelLink link_ = WheelLink::Tyre;
    Driveline driveline_;
    bool drivelineSet_ = false;
    Selector selector_ = Selector::Drive;
    double counterEngageMs_ = kReverseEngageMs;
    bool electricReverse_ = false;
    double carMs_ = 0.0;
    std::array<double, kWheels> contact_{};
    std::array<double, kWheels> hostOmega_{};
    bool bodyKnown_ = false;
    double lastBodyMs_ = 0.0;
    double lastHostDt_ = 0.0;
    // La copie de la caisse : sa masse, la gravité le long de la voiture, et la vitesse qu'elle a gagnée depuis le début du pas.
    double bodyMassKg_ = 0.0;
    double bodyGravity_ = 0.0;
    double bodyShift_ = 0.0;
    BodyOutput bodyOut_;
    std::array<double, kWheels> impulse_{};
    std::array<double, kWheels> driveImpulse_{};
    std::array<double, kWheels> brakeImpulse_{};
    std::array<double, kWheels> lastForce_{};
    std::array<double, kWheels> lastDrive_{};
    std::array<double, kWheels> lastBrake_{};
    std::array<WheelOutput, kWheels> wheelOut_{};
    double drivenSlipMs_ = 0.0;
    double drivenSlipRatio_ = 0.0;
    double drivenLeastSlipRatio_ = 0.0;
    double tractionError_ = 0.0;
    // Le pied du conducteur, que les passages ne lèvent pas ; l'accord du moteur en cours ; la route, lue sur les roues ; et ce que
    // les pneus moteurs peuvent transmettre à ce sous-pas (N).
    double foot_ = 0.0;
    double footMark_ = 0.0;
    double footMarkS_ = 0.0;
    double pressingS_ = 0.0;
    double kickHoldS_ = 0.0;
    bool matching_ = false;
    // Les freins, ou un choc, tiennent les roues motrices sous ce qui ferait caler le moteur : l'embrayage piloté reste ouvert.
    bool wheelsHeld_ = false;
    // La pente du régime (rad/s²), filtrée, et le régime vu au sous-pas d'avant : un choc qui tire le moteur vers le calage.
    double engineRate_ = 0.0;
    double omegaSeen_ = 0.0;
    double feltResistanceN_ = 0.0;
    double drivenGripN_ = 0.0;
    double roadSlipMs_ = 0.0;

    // La came : deux profils, un déphaseur. Voir cam.hpp.
    void stepCam(double rpmNow);
    bool camVariable_ = false;
    bool camTwoStep_ = false;
    bool camPhased_ = false;
    double camSwitchRpm_ = 0.0;
    CamDrive camDrive_;
};

}  // namespace revforge
