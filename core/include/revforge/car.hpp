#pragma once

#include <memory>

#include "revforge/driving_model.hpp"
#include "revforge/engine_sound.hpp"
#include "revforge/memo.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/sound_drive.hpp"

namespace revforge {

/**
 * Comment la voiture est conduite : contact coupé, coups de gaz au point mort, pédales (boîte automatique ou manuelle),
 * pilote automatique sur un trajet, régime imposé de l'extérieur, sans voiture, ou roues d'un hôte (driveline.hpp), qui garde la
 * caisse. Les valeurs sont celles des modes du site (`rf_set_mode`) et de `REVFORGE_DRIVER_*` (revforge.h) : la position compte.
 */
enum class Driver { Off = 0, Neutral = 1, Pedals = 2, Autopilot = 3, ExternalRpm = 4, ExternalWheels = 8 };

/**
 * Une voiture entière, autonome : sa configuration, son modèle de conduite et son son. Rien n'est partagé entre deux
 * voitures ; chacune garde ses propres calculs (voir `Memo`, memo.hpp). C'est la voiture du site (`wasm/exports.cpp`), de la
 * bibliothèque C (`revforge.h`) et de qui veut l'utiliser en C++.
 *
 * Deux façons de la faire vivre :
 *  - `process` : la physique avance du temps du bloc, puis le son le rend, avec l'état exact de la fin du pas (le site, la
 *    CLI : au bit près) ;
 *  - `step` puis `render` : la physique à sa cadence, le son à la sienne, chaque état rejoint en ligne droite
 *    (`SoundDriveFollower`). Toujours depuis le même fil ; pour deux fils, une voiture sans son (`sampleRate` 0) et un
 *    `EngineSound` de l'autre côté, nourri par `soundDrive` à travers une `Mailbox`.
 */
class Car {
public:
    /** La voiture par défaut (`Powertrain{}`), à l'arrêt, contact coupé. `sampleRate` 0 : sans son. */
    explicit Car(int sampleRate);
    Car(const Powertrain& powertrain, int sampleRate);
    ~Car();
    Car(const Car&) = delete;
    Car& operator=(const Car&) = delete;

    // ── La configuration ──

    /** À modifier sur place, puis `applyPowertrain` : comme le site, qui pose les réglages avant de les appliquer. */
    Powertrain& powertrain() { return powertrain_; }
    const Powertrain& powertrain() const { return powertrain_; }
    /** Le son et le modèle prennent la configuration : le moteur garde son état (températures, vitesse). */
    void applyPowertrain();
    void setPowertrain(const Powertrain& powertrain);
    /** Change à chaque `applyPowertrain` : de quoi savoir qu'il faut renvoyer la configuration du son de l'autre côté. */
    unsigned generation() const { return generation_; }
    /** Ce que le son sait de cette voiture, calculé au dernier `applyPowertrain` : à donner à un `EngineSound` d'un autre fil. */
    const EngineProfile& profile() const { return profile_; }

    // ── Le conducteur ──

    /** Changer de façon de conduire repart d'une voiture à l'arrêt, sauf entre point mort et pédales. */
    void setDriver(Driver driver);
    Driver driver() const { return driver_; }
    /** Accélérateur, frein, embrayage : 0 à 1. */
    void setControls(double pedal, double brake, double clutch);
    double pedal() const { return pedal_; }
    double brake() const { return brake_; }
    /** Boîte manuelle (sinon automatique). Le pilote automatique ne conduit qu'une automatique. */
    void setManual(bool manual);
    bool manual() const { return manualGearbox_; }
    void shift(int direction);
    /** Le levier d'une grille en H : −1 la marche arrière, 0 le point mort, puis les rapports. */
    void selectGear(int gear);
    void setShiftMode(ShiftMode mode);
    ShiftMode shiftMode() const { return shiftMode_; }
    void setScenario(DriveScenario scenario);
    DriveScenario scenario() const { return scenario_; }
    void setClutchAssist(bool assisted);
    /** L'embrayage tout au pied, départ compris (`DrivingModel::setClutchFoot`). */
    void setClutchFoot(bool foot);
    void repairGearbox();
    /** Tourne la clé et la tient ; `releaseKey` la relâche. */
    void crank();
    void releaseKey();
    /** Le régime de `Driver::ExternalRpm`. */
    void setExternalRpm(float rpm) { externalRpm_ = rpm; }
    /**
     * Les roues d'un hôte (`Driver::ExternalWheels`) : par le pneu de Revforge ou par le couple de ceux de l'hôte. Changer le lien
     * roues branchées le change aussitôt. Ensuite seul `stepWheels` fait avancer la physique (`step` et `process` n'avancent rien).
     */
    void setWheelLink(WheelLink link);
    WheelLink wheelLink() const { return wheelLink_; }
    /** Un pas de l'hôte (`DrivingModel::stepWheels`), avant son propre pas physique ; le son, s'il y en a un, recevra cet état. */
    void stepWheels(double dt, const WheelControls& controls, const HostBody& body, const std::array<WheelInput, kWheels>& wheels);
    /** Le levier d'une automatique ou d'une électrique, roues d'un hôte. */
    void setSelector(Selector selector) { model_->setSelector(selector); }

    // ── La physique ──

    /** La physique avance de `dt` secondes selon le conducteur ; le son, s'il y en a un, recevra cet état (`render`). */
    void step(double dt);
    /** Ce que le son doit savoir maintenant, régime imposé et voiture électrique coupée compris. */
    SoundDrive soundDrive() const;
    /** Le temps de la physique depuis la création (s). */
    double time() const { return time_; }

    DrivingModel& model() { return *model_; }
    const DrivingModel& model() const { return *model_; }

    // ── Le son ──

    bool hasSound() const { return sound_ != nullptr; }
    EngineSound& sound() { return *sound_; }
    const EngineSound& sound() const { return *sound_; }
    float sampleRate() const { return sampleRate_; }
    /** La physique avance de `frames` échantillons, puis le son les rend. `right` nul : un seul canal. */
    void process(float* left, float* right, int frames);
    /** Le son seul, sans avancer la physique : les états de `step` rejoints en ligne droite. `right` nul : un seul canal. `around` : voir `EngineSound::renderStereo`. */
    void render(float* left, float* right, int frames, float* around = nullptr);
    /** Les pistes sèches (`EngineSound::renderSources`), comme `render` : `out` a `kSources` pointeurs. */
    void renderSources(float* const* out, int frames);

private:
    void advance(double dt);
    void rebuildModel();
    /** Pour `render` : l'état rejoint au bout de `frames` échantillons, posé sur le son. */
    void follow(int frames);

    // Les calculs coûteux de cette voiture : les siens, prêtés à son modèle, qui les garde d'une reconstruction à l'autre.
    std::unique_ptr<Memo> memo_ = std::make_unique<Memo>();
    Powertrain powertrain_;
    EngineProfile profile_;
    std::unique_ptr<DrivingModel> model_;
    std::unique_ptr<EngineSound> sound_;
    SoundDriveFollower follower_;
    float sampleRate_ = 0.0f;
    Driver driver_ = Driver::Off;
    double pedal_ = 0.0;
    double brake_ = 0.0;
    float externalRpm_ = 0.0f;
    bool manualGearbox_ = false;
    bool clutchAssist_ = true;
    bool clutchFoot_ = false;
    ShiftMode shiftMode_ = ShiftMode::Normal;
    DriveScenario scenario_ = DriveScenario::City;
    WheelLink wheelLink_ = WheelLink::Tyre;
    double time_ = 0.0;
    double renderedTime_ = 0.0;
    unsigned generation_ = 0;
};

}  // namespace revforge
