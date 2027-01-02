#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "revforge/chassis_drive.hpp"
#include "revforge/cold_start.hpp"
#include "revforge/combustion.hpp"
#include "revforge/ecu.hpp"
#include "revforge/cam.hpp"
#include "revforge/engine_config.hpp"
#include "revforge/gearbox.hpp"
#include "revforge/sound_drive.hpp"
#include "revforge/supercharger.hpp"
#include "revforge/turbo.hpp"

namespace revforge {

/**
 * Positions d'écoute toutes prêtes : chacune est un point autour de la voiture (voir `setListener`).
 * Outside : derrière elle, à 5 m. L'ordre compte : le site envoie la position dans cette liste.
 */
enum class Listener { Outside, Cabin, EngineBay, Front, Side, Far, Pipe, Microphone };

/**
 * Le gain qui mène des pascals à la sortie numérique pour un niveau entendu de `heardDb` dB(A), à volume 1 : celui que le son
 * applique à sa propre sortie, après le sonomètre. Le seul endroit où le niveau réel est ramené vers la sortie.
 */
float toneGainOf(float heardDb);

/**
 * Pour un jeu : où est la tête et où elle regarde, dans le repère de la voiture (en mètres, au sol et au centre de la voiture ;
 * x vers l'avant, y vers la gauche, z vers le haut). Une caméra du monde s'y ramène par l'inverse de la pose de la voiture.
 */
struct ListenerPose {
    Point3 at;
    /** Le regard. Nul : la tête regarde la voiture, comme aux positions toutes prêtes. */
    Point3 forward;
    /** Le haut de la tête. Nul : z. */
    Point3 up{0.0f, 0.0f, 1.0f};
    /**
     * Le temps pour y aller, en ligne droite et à vitesse constante : la vraie vitesse relative, donc le vrai Doppler (un passage
     * à 200 km/h devant une caméra de bord de piste). À donner à chaque image du jeu, avec sa durée. 0 : un saut de caméra, fondu
     * enchaîné de 30 ms entre l'ancien point d'écoute et le nouveau, sans clic.
     */
    float seconds = 0.0f;
    /**
     * La date de cette place sur l'horloge du jeu (s, au-dessus de zéro) : l'instant de ce que montre l'image. Le son suit alors le trajet à sa propre
     * horloge, et la note du Doppler ne tremble pas quand les images ou le fil du son sont irréguliers ; `seconds` ne dit plus que s'il y a un saut (0).
     * 0 : sans date, `seconds` comme ci-dessus.
     */
    double time = 0.0;
};

/**
 * Simulation acoustique d'un moteur.
 *
 * Un vrai moteur n'a rien de périodique : chaque explosion diffère de la précédente
 * et l'échappement est turbulent. On suit donc le trajet du gaz : chaque cylindre
 * garde sa propre pression, qui se vide à l'ouverture de la soupape (durée fixée
 * par l'alésage et la course), remonte son collecteur, rejoint le tube puis le
 * silencieux. S'y ajoutent l'admission et les bruits mécaniques.
 *
 * Tout évolue échantillon par échantillon : le résultat ne dépend pas de la taille
 * des blocs. `render` n'alloue jamais de mémoire et ne prend aucun verrou.
 *
 * `setProfile` et `render` s'appellent depuis le même thread ; régime et volume
 * peuvent être changés de n'importe où.
 */
class EngineSound {
public:
    explicit EngineSound(int sampleRate, std::int32_t seed = 0x2F6E2B1);
    ~EngineSound();
    EngineSound(const EngineSound&) = delete;
    EngineSound& operator=(const EngineSound&) = delete;

    /** Le passage d'un moteur à l'autre se fait après un bref fondu au silence. */
    void setProfile(const EngineProfile& profile);
    void setTargetRpm(float rpm) { targetRpm_.store(rpm, std::memory_order_relaxed); }
    void setVolume(float volume) { volume_.store(volume, std::memory_order_relaxed); }

    float targetRpm() const { return targetRpm_.load(std::memory_order_relaxed); }

    /**
     * État réel du moteur, quand on le connaît : remplissage (0-1), pression du turbo (0-1),
     * combustion coupée, démarreur. Sans cet appel, la charge se déduit de la montée du régime.
     * `throttle` : l'accélérateur (0-1), s'il est connu. Pied levé, l'injection se coupe ; un filet de gaz, lui, brûle
     * encore. Sans lui, seul le remplissage permet de deviner le lever de pied.
     */
    void setDrive(float load, float boost, bool cut, bool cranking, float throttle = -1.0f);
    /**
     * Le vrai turbo, quand il y en a un : la vitesse de l'arbre fait le sifflement, les débits font la décharge et le flutter.
     * Sans cet appel, le son déduit tout cela de la pression de `setDrive`.
     */
    void setTurbo(const TurboDrive& drive);
    /**
     * Le second arbre d'un biturbo : son propre sifflement, à sa propre vitesse, et son propre tirage. Sans cet appel, il
     * n'existe pas et ne coûte rien.
     */
    void setTurboB(const TurboDrive& drive);
    /** Le vrai compresseur, quand il y en a un : sa vitesse et l'écart de pression font son sifflement. */
    void setSupercharger(const SuperchargerDrive& drive);
    /**
     * Le calculateur, quand il agit : l'étincelle retardée ouvre les cylindres sur plus de pression, les cylindres coupés
     * n'explosent pas, et le mélange d'un cylindre dont seule l'étincelle est coupée peut détoner dans la ligne. Inactif, ou
     * sans cet appel, rien ne change au son.
     */
    void setEcu(const EcuDrive& drive);
    /** La distribution variable : le profil en prise et le déphaseur. Sans effet sur une came d'origine. */
    void setCam(const CamDrive& drive);
    /**
     * Ce que l'air de charge ajoute à la pression d'ouverture de l'échappement, en part d'un atmosphérique à pleine charge :
     * le protoxyde, ou une charge plus ou moins dense (`DrivingModel::chargeFill`). 0 : rien ne change.
     */
    void setCharge(float fill);
    /** Le démarreur : alimenté ; pignon engagé dans la couronne. Le contact des dents fait le son. */
    void setStarter(bool powered, bool meshed, float load = 0.5f, float supply = 0.0f);
    /**
     * Le lancement d'un moteur froid (cold_start.hpp) : chaque cylindre qui s'ouvre explose à la part que dit le modèle, tirée de
     * son propre générateur, à la charge de ses explosions. Inactif, ou sans cet appel, rien ne change au son.
     */
    void setStart(const StartDrive& drive);
    /**
     * Vitesse de la voiture et glissement des roues motrices (m/s, positif quand elles tournent plus vite que la route) : vent,
     * roulement, et, près du sommet d'adhérence, le frottement et le cri de leurs pneus, à leur place (tyre_sound.hpp).
     */
    void setRoad(float speedMs, float slipMs);
    /** Le choix de qui écoute : avec ou sans le vent, avec ou sans le roulement des pneus (leur cri, lui, reste). Au défaut, les deux s'entendent. */
    void setRoadNoise(bool wind, bool tyres);
    /**
     * Le mélange que préfère qui écoute : le gain d'une famille de sons (0 à 4), en fondu de 50 ms. À 1, le défaut, le son est celui du
     * modèle, au bit près : c'est le seul niveau physique, les autres sont un goût. Se règle de n'importe quel fil.
     */
    void setMix(MixPart part, float gain);
    /**
     * La part (0 à 1) de l'effet de la place d'écoute que garde la sortie. Un haut-parleur ne rend pas l'écart entre un ralenti et un plein gaz :
     * la sortie le resserre. À 0, le défaut, elle resserre ce que la tête entend, et une caméra qui s'éloigne ne s'entend presque pas. À 1, elle
     * resserre ce que fait la voiture, et le chemin jusqu'à la tête (distance, côté, caisse) reste entier : pour un jeu, où la caméra bouge, et
     * où plusieurs voitures se mêlent. Les gains de `setMix` n'y entrent pas : baisser une famille ne remonte pas les autres.
     */
    void setPerspective(float share);
    /**
     * Le détail du calcul (`Detail`) : sous `Full`, le même moteur se calcule à demi-cadence (rien au-dessus de 11 kHz), et `Distant` regroupe en plus ses
     * sources. Le passage est un fondu : les deux calculs tournent ensemble une demi-seconde, vilebrequins en phase. De n'importe quel fil, un à la
     * fois ; le premier passage sous `Full` alloue, dans le fil appelant, jamais le rendu. Sans effet sous 32 kHz, ni sur les pistes sèches.
     */
    void setDetail(Detail detail);
    /** La part du calcul réduit dans ce qui s'entend : 0, le calcul complet seul ; 1, le réduit seul. */
    float reducedShare() const;
    /** La boîte et son état : ses dents sifflent et ses roues folles claquent. Sans cet appel, elle reste muette et ne coûte rien. */
    void setGearbox(const GearboxSpec& spec, const GearboxDrive& drive);
    /** Le claquement, pour l'affichage : position d'une roue folle dans son jeu (-1 à 1), force du dernier choc. Ne change rien au son. */
    float gearboxLoose(int index) const;
    float gearboxStrike() const;
    /**
     * Le cliquetis, quand le modèle de conduite dit que le moteur peut cliqueter : la chambre résonne, et le bloc la rayonne. Sans cet
     * appel, ou tant que `drive.active` est faux, rien ne tourne et rien ne s'entend.
     */
    void setKnock(const KnockDrive& drive);
    /** Les combustions qui ont cliqueté depuis le début. */
    std::uint32_t knocks() const;
    /**
     * Les roues, à chaque pas de la physique (chassis_drive.hpp) : roulement, frottement et cri des pneus, vibreurs, gravier, herbe,
     * talonnement, chacun à sa roue (`Source::WheelFrontLeft`…), et ce que la caisse fait entendre dans l'habitacle. Le roulement et le
     * cri de `setRoad` se taisent alors : chaque roue roule et crie pour elle-même. Sans cet appel, rien ne tourne et rien ne s'entend.
     */
    void setChassis(const ChassisDrive& drive);
    /** Ce que le son a compris des roues, pour l'affichage et les essais : le cri dans le bruit du pneu (0 à 1) et sa note, cadence du relief, cailloux. */
    float chassisSquealShare(int wheel) const;
    float chassisSquealHz(int wheel) const;
    float chassisReliefHz(int wheel) const;
    std::uint32_t chassisStones() const;
    /**
     * Tout l'état du modèle de conduite d'un coup (sound_drive.hpp) : les appels ci-dessus, dans leur ordre, chacun seulement si
     * son drapeau `has…` le dit, puis le régime. `box` : la boîte de cette voiture (`DrivingModel::box`), pour `setGearbox`.
     */
    void apply(const SoundDrive& drive, const GearboxSpec* box);
    /** Une position toute prête, à la mesure de cette voiture. */
    void setListener(Listener listener);
    /**
     * Une position libre : en mètres, au sol et au centre de la voiture, x vers l'avant, y vers la gauche, z vers le
     * haut. La tête regarde la voiture et s'y rend en glissant, à `maxSpeed` m/s au plus : ni clic, ni saut.
     */
    void setListenerPosition(float x, float y, float z, float maxSpeed = 15.0f);
    /** Une position et une orientation données par un jeu, sans plafond de vitesse (`ListenerPose`). Sans elle, rien ne change. */
    void setListenerPose(const ListenerPose& pose);
    /** Pour la caméra d'un jeu : un Doppler jusqu'à 225 m au lieu de 110, pour 0,8 Mo de plus à 48 kHz. Alloue : avant le premier son. */
    void reachFar();
    /** Où est la tête en ce moment, dans le repère de la voiture. */
    float listenerX() const;
    float listenerY() const;
    float listenerZ() const;
    /** Niveau estimé à la position d'écoute, pondéré A, constante de temps « fast » : indépendant du volume. */
    float levelDbA() const;
    /** Ce que le limiteur retire en ce moment (1 : rien). Il ne doit plus travailler en continu. */
    float limiterGain() const;
    /** Nombre de détonations depuis le début : pour faire jaillir une flamme à l'écran. */
    std::uint32_t pops() const;
    /** La force de la dernière, telle que le son la joue (0 à 1 à peu près ; 0 avant la première). */
    float lastPopForce() const;
    /** Deux temps : la part des explosions manquées depuis le début (0 sur un quatre-temps), et leur nombre. */
    float misfireShare() const;
    std::uint32_t twoStrokeEvents() const;
    /** Vitesse de la turbine, 0 à 1 : elle garde son élan quand la pression retombe. */
    float turbine() const;
    /** Décharge du turbo en cours (0 : aucune). */
    float turboRelease() const;

    /** Vrai quand la sortie est muette et le restera : la piste peut être mise en pause. */
    bool isSilent() const;

    /** Un seul canal : un micro au centre de la tête. Sert aux tests et aux empreintes. */
    void render(float* out, int count);
    /**
     * Les deux oreilles : retards et ombre de la tête. `around`, s'il est donné, reçoit en plus ce que la voiture envoie tout autour d'elle, au gain de la
     * sortie : toutes ses sources à 1 m, sans l'ombre de la caisse, au Doppler de ce point d'écoute. Un jeu le donne aux parois d'un tunnel. Les oreilles
     * reçoivent le même son, au bit près, avec ou sans lui.
     */
    void renderStereo(float* left, float* right, int count, float* around = nullptr);
    /**
     * Les pistes sèches, pour un jeu qui spatialise lui-même (FMOD, Wwise, Unity…) : chaque `Source` en pascals à 1 m d'elle,
     * dans l'air du jour, comme les reçoit `stem` dans le mélange, avant tout trajet jusqu'à l'oreille (directivité, caisse,
     * air, retard, sol, tête, habitacle). `out[k]` reçoit la source k (`kSources` pointeurs) ; un pointeur nul saute sa
     * source. Ni volume ni limiteur : 1,0 vaut 1 Pa, soit 94 dB SPL. Le sonomètre (`levelDbA`) n'avance pas, et les supports
     * moteur, qui n'ont pas de trajet dans l'air, n'y sont pas.
     */
    void renderSources(float* const* out, int count);

    /** Pour l'affichage : charge estimée (0-1), pression du turbo (0-1). */
    float load() const;
    float boost() const;

private:
    struct State;
    struct Reduced;
    /** Le passage demandé d'un calcul à l'autre, à prendre en compte au début d'un rendu. */
    void engage(Reduced& reduced);
    /** Le calcul qui vient a son moteur : il reprend là où en est l'autre, et le passage commence. */
    void join(Reduced& reduced);
    /** Un bloc pendant que le calcul réduit tourne, seul ou avec le complet. `right` nul : en mono. */
    void renderBoth(Reduced& reduced, float* left, float* right, float* around, int count);
    /** Le calcul qui s'entend en ce moment. */
    const State& heard() const;
    /** Un réglage : au calcul complet, qui les garde toujours tous, et au réduit s'il tourne. */
    template <typename Setting>
    void each(Setting&& setting);

    std::unique_ptr<State> s_;
    std::unique_ptr<Reduced> held_;
    // Le calcul réduit, une fois construit : publié d'un fil à l'autre.
    std::atomic<Reduced*> reduced_{nullptr};
    std::atomic<int> detail_{0};
    bool started_ = false;
    bool far_ = false;
    std::atomic<float> targetRpm_{0.0f};
    std::atomic<float> volume_{0.7f};
};

}  // namespace revforge
