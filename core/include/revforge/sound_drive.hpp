#pragma once

#include <type_traits>

#include "revforge/cam.hpp"
#include "revforge/chassis_drive.hpp"
#include "revforge/cold_start.hpp"
#include "revforge/combustion.hpp"
#include "revforge/ecu.hpp"
#include "revforge/gearbox.hpp"
#include "revforge/supercharger.hpp"
#include "revforge/turbo.hpp"

namespace revforge {

/**
 * Tout ce que le modèle de conduite donne au son à un instant, en une seule valeur : `DrivingModel::soundDrive` la remplit,
 * `EngineSound::apply` la pose, dans l'ordre des appels qu'elle remplace (`setDrive`, `setTurbo`, `setTurboB`,
 * `setSupercharger`, `setEcu`, `setCharge`, `setStarter`, `setStart`, `setRoad`, `setGearbox`, `setKnock`, `setCam`,
 * `setChassis`, `setTargetRpm`). Copiable octet par octet, sans allocation : elle passe du fil de la physique au fil du son par
 * une `Mailbox` (mailbox.hpp), ou d'un module WebAssembly à l'autre.
 *
 * Les drapeaux `has…` disent ce que l'appelant sait : faux, l'appel correspondant n'a pas lieu, et le son déduit ce qui
 * manque du régime (voir `EngineSound`). Le modèle de conduite les met tous à vrai, sauf `hasChassis` : seul un modèle de
 * véhicule à quatre roues sait ce que fait chacune.
 */
struct SoundDrive {
    /** Le régime (tr/min) : `setTargetRpm`. */
    float rpm = 0.0f;

    /** `setDrive`, `setEcu`, `setCharge`, `setStarter`, `setStart`, `setRoad`, `setKnock`, `setCam`. */
    bool hasDrive = false;
    /** `setTurbo`, et `setTurboB` si `twinTurbo`. */
    bool hasTurbo = false;
    /** `setSupercharger`. */
    bool hasSupercharger = false;
    /** `setGearbox`, avec la boîte donnée à `EngineSound::apply`. */
    bool hasGearbox = false;

    // setDrive
    float load = 0.0f;
    float boost = 0.0f;
    bool cut = false;
    bool cranking = false;
    float throttle = -1.0f;

    TurboDrive turbo;
    bool twinTurbo = false;
    TurboDrive turboB;
    SuperchargerDrive supercharger;
    EcuDrive ecu;
    float chargeFill = 0.0f;

    // setStarter
    bool starterPowered = false;
    bool starterMeshed = false;
    float starterLoad = 0.5f;
    float starterSupply = 0.0f;

    StartDrive start;

    // setRoad
    float roadSpeedMs = 0.0f;
    float roadSlipMs = 0.0f;

    GearboxDrive gearbox;
    KnockDrive knock;
    CamDrive cam;

    /** `setChassis` (chassis_drive.hpp), après tout le reste : les roues d'un modèle de véhicule. Faux : rien ne tourne. */
    bool hasChassis = false;
    ChassisDrive chassis;
};

static_assert(std::is_trivially_copyable_v<SoundDrive>, "SoundDrive passe d'un fil à l'autre par copie d'octets");

/**
 * Entre deux états de la physique, le son à la part `share` (0 : `from`, 1 : `to`). Ce qui varie continûment (régime,
 * charge, vitesses, pressions) suit une droite ; ce qui bascule (coupure, rapport, démarreur, drapeaux) et ce qui se cumule
 * (chocs et mouvements du baladeur de la boîte, qui se déclenchent sur leur accroissement) prend la valeur de `to`. Un
 * bloc qui s'allume ou s'éteint entre les deux (cliquetis, calculateur, lancement à froid) passe entier à `to`.
 */
SoundDrive blendSoundDrive(const SoundDrive& from, const SoundDrive& to, float share);

/**
 * Le son suit la physique, qui avance à sa propre cadence (60 Hz, 1 kHz…) : chaque état reçu est rejoint en ligne droite,
 * depuis là où le son en était, sur la durée physique qui le sépare du précédent. Le son a donc un état de retard au plus,
 * et ne saute jamais. Sans allocation, sans verrou : à appeler depuis le fil du son.
 */
class SoundDriveFollower {
public:
    /** Un nouvel état, daté en secondes du temps de la physique. Le premier est pris tel quel. */
    void push(const SoundDrive& drive, double time);
    /** Le son avance de `seconds` : l'état à poser maintenant. */
    SoundDrive advance(double seconds);
    /** Rien reçu encore. */
    bool empty() const { return !started_; }
    /** L'état visé, le dernier reçu. */
    const SoundDrive& latest() const { return to_; }
    void reset() { started_ = false; }

private:
    SoundDrive from_{};
    SoundDrive to_{};
    double lastTime_ = 0.0;
    double span_ = 0.0;
    double elapsed_ = 0.0;
    bool started_ = false;
};

}  // namespace revforge
