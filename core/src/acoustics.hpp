#pragma once

#include <array>
#include <vector>

#include "dsp.hpp"
#include "listener_path.hpp"
#include "simd.hpp"
#include "revforge/engine_config.hpp"

/**
 * De la voiture à l'oreille : ce que devient la pression quand elle quitte chaque source.
 *
 * Chaque source (Source, dans engine_config.hpp) arrive ici en pascals, à 1 m d'elle, et traverse dans l'ordre :
 * sa directivité, le masquage par la caisse, l'absorption de l'air, une ligne à retard, puis se répartit
 * entre le chemin direct et son image dans le sol, et enfin la tête. La sortie est la pression à chaque
 * oreille, en pascals. Rien n'est saisi par position : tout découle de la géométrie.
 *
 * Les formules sont exposées pour que les tests les confrontent aux valeurs publiées (tests/acoustics_test.cpp).
 */
namespace revforge::acoustics {

// L'air de référence, 20 °C au niveau de la mer. Celui du jour arrive par `CarAcoustics::air` (atmosphere.hpp).
inline constexpr float kSoundSpeed = 343.0f;
inline constexpr float kAirDensity = 1.204f;
inline constexpr float kHeadRadius = 0.0875f;
inline constexpr double kReferencePressure = 20e-6;
inline constexpr double kPi = 3.141592653589793;

// ── Formules ──

/** Absorption atmosphérique (dB/m), ISO 9613-1. */
double airAbsorptionDbPerM(double hz, double celsius = 20.0, double humidityPercent = 50.0, double kilopascal = 101.325);

/** Pondération A analogique (dB), IEC 61672-1. */
double aWeightingDb(double hz);

/**
 * Réflexion d'une onde plane sur un sol de résistivité `sigma` (Pa·s/m²), sous cet angle depuis la normale :
 * Delany et Bazley. Renvoie le module et la phase (radians) dans `magnitude` et `phase`.
 */
void groundReflection(double hz, double sigma, double cosIncidence, double& magnitude, double& phase);

/** Ce qu'un obstacle retire (dB) pour ce nombre de Fresnel N = 2·excès de chemin/λ : Maekawa, adouci en N = 0. */
double barrierLossDb(double fresnel);

/** Excès de chemin (m) du trajet le plus court autour de la caisse, par le toit ou par les côtés : 0 si le trajet est libre. */
float pathExcessM(const Point3& source, const Point3& listener, const CarAcoustics& car);

/** Trajet (m) d'une source à distance `r` du centre de la tête jusqu'à une oreille à l'angle `theta` : contourne la sphère. */
float earPathM(float r, float theta, float headRadius = kHeadRadius);

/** Filtre de tête de Brown et Duda : α(θ), de 2 face à la source à 0,1 vers 150°. */
float headShadowAlpha(float theta);

/** Gain (dB) de la bouche d'un tube non bafflé selon l'angle depuis l'axe, à ce ka : ce que réalise le filtre de directivité. */
double outletFilterDb(double ka, double theta);
/**
 * Ce qu'un jet chaud retient du son qui part près de son axe (dB, zéro ou négatif). `pull` : ce qui courbe le son hors du jet, sa part de température et sa
 * vitesse, (T_jet − T_air)/T_jet + M. Zéro sans jet.
 */
double jetShadowDb(double ka, double theta, double pull);

/** Perte par transmission (dB) d'une plaque en champ diffus : loi de masse, plateau de coïncidence, et fuites. */
double panelLossDb(double hz, double surfaceMass, double coincidenceHz, double dampingDb, double trimFromHz, double trimCapDb, double leak);

/** Pression dans l'habitacle pour 1 Pa à 1 m de cette source, à cette fréquence : bilan d'énergie sur toutes les parois. */
double cabinTransfer(double hz, const CarAcoustics& car, Source source);

/** Ce qui compte dans une carrosserie, par niveau d'insonorisation. */
struct CabinSpec {
    double steelKgM2;     // tôle
    double glassKgM2;     // vitres
    double glassCoincidenceHz;
    double firewallKgM2;  // cloison, plancher : tôle et barrière
    double trimFromHz;    // au-dessus, le garnissage (double paroi) ajoute à la loi de masse
    double trimCapDb;     // ce qu'il ajoute au plus
    double leak;          // part de la surface qui fuit
    double absorption;    // absorption moyenne de l'habitacle à 1 kHz
    float structureGain;  // ce que laissent passer les supports moteur et les attaches de ligne
};
const CabinSpec& cabinSpec(Insulation insulation);

/** Une moto, une monoplace : sans habitacle, la tête est à l'air libre et le moteur rayonne à nu, sans capot à soulever (voir `OpenBody`). */
inline bool openAir(const CarAcoustics& car) { return car.cabinBackM + car.cabinFrontM <= 0.0f; }

// ── Filtres ──

/** Filtre du premier ordre : une étagère de gain 1 aux basses fréquences, `gainHigh` au-dessus de `poleHz`. Passe tout droit si le pôle dépasse Nyquist. */
struct Shelf {
    float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f;
    float x1 = 0.0f, y1 = 0.0f;

    void set(float poleHz, float gainHigh, float rate);
    /** La même forme, donnée par son pôle et son zéro. Un zéro au-delà de Nyquist : un simple passe-bas. */
    void setPoleZero(float poleHz, float zeroHz, float rate);
    void bypass() { b0 = 1.0f; b1 = 0.0f; a1 = 0.0f; }
    float process(float x) {
        const float y = b0 * x + b1 * x1 + a1 * y1;
        x1 = x;
        y1 = y;
        return y;
    }
    /** Ce qui s'éteint s'éteint pour de bon : sous le plus petit nombre normal, chaque opération coûterait vingt fois son prix. */
    void settle() {
        if (km::abs(x1) < kNothing) x1 = 0.0f;
        if (km::abs(y1) < kNothing) y1 = 0.0f;
    }
    static constexpr float kNothing = 1e-20f;
};

/** Pondération A numérique : les pôles analogiques, le plus aigu corrigé de la déformation fréquentielle. */
class AWeighting {
public:
    void init(float rate);
    double process(double x);
    /** Réponse calculée (dB), pour le test face à la table de la norme. */
    double responseDb(double hz) const;

private:
    struct Section {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
    };
    float rate_ = 44100.0f;
    std::array<Section, 3> sections_{};
};

/** Le sonomètre : pression pondérée A, constante de temps « fast » (125 ms). */
class LevelMeter {
public:
    void init(float rate);
    void add(float left, float right);
    void addMono(float mono);
    /** Niveau pondéré A en dB. */
    float db() const;
    /** Part par source : le même calcul en niveau, à appeler après `add`. */
    double energy() const { return energy_; }

private:
    AWeighting left_, right_;
    double energy_ = 0.0;
    double coefficient_ = 0.0;
};

/** Le champ sonore autour de la voiture. Sans allocation après la construction. */
class SoundField {
public:
    explicit SoundField(float rate);

    /** Les dimensions de la voiture et la place de ses sources. Sans allocation. */
    void setCar(const CarAcoustics& car, bool hasExhaust);

    /**
     * Où est la tête, et vers où elle regarde (radians dans le plan de la voiture, 0 vers l'avant). `facing` NaN :
     * elle regarde la voiture. La tête se déplace en glissant, à `maxSpeed` m/s au plus : ni clic, ni saut.
     */
    void setTarget(const Point3& at, float facing, float maxSpeed);
    /**
     * Pour un jeu : la tête va de là où elle est jusqu'à `at` en ligne droite, en `seconds` exactement, à la vitesse que cela
     * fait : la vraie vitesse relative, donc le vrai Doppler, sans plafond. `leftEar` : l'axe des oreilles, vers la gauche
     * (unitaire, repère de la voiture) ; nul, la tête regarde la voiture comme avec `setTarget`. `seconds` nul : un saut de
     * caméra, fondu enchaîné de `kCutFadeS` entre l'ancien point d'écoute et le nouveau, sans clic. `time` : la date de cette place
     * (s, au-dessus de zéro) sur l'horloge du jeu ; la tête suit alors le trajet de ces places (`ListenerPath`), et `seconds` ne dit
     * plus que s'il y a un saut.
     */
    void setPose(const Point3& at, const Point3& leftEar, float seconds, double time = 0.0);
    /**
     * Pour la caméra d'un jeu : des lignes à retard deux fois plus longues, et un Doppler jusqu'à `kFarReachM`, qui s'efface à partir de `kFarKneeM` au
     * lieu de cesser d'un coup à 110 m. Alloue : avant le premier son.
     */
    void reachFar();
    static constexpr float kFarReachM = 225.0f, kFarKneeM = 150.0f;
    /** La durée du fondu d'un saut de caméra. */
    static constexpr float kCutFadeS = 0.03f;
    const Point3& position() const { return head_; }
    const Point3& target() const { return target_; }

    /**
     * Déplace une source dans la voiture (une roue que l'hôte place) : sa géométrie se refait au prochain `control`, en rampe,
     * sans clic. Sans allocation. Ne change rien si elle est déjà là.
     */
    void movePlace(Source source, const Point3& at);
    /** Où est cette source en ce moment. */
    const Point3& placeOf(Source source) const { return emitters_[static_cast<std::size_t>(source)].place.at; }

    /** À appeler tous les `controlSamples` échantillons. */
    void control(int controlSamples);
    /** Un échantillon : `in` en pascals à 1 m de chaque source. Sortie : pression aux oreilles, ou au centre de la tête en mono. */
    void process(const std::array<float, kSources>& in, float& left, float& right);
    void setStereo(bool stereo);
    /**
     * Ce que la voiture envoie tout autour d'elle, calculé en plus de ce qu'entend la tête : pour un jeu qui le donne aux parois d'un tunnel. Sans
     * allocation ; ne change rien aux oreilles.
     */
    void setAround(bool on);
    bool givesAround() const { return aroundOn_; }
    /** Le dernier échantillon de ce rayonnement (Pa à 1 m) : toutes les sources, sans l'ombre de la caisse ni la distance, mais à l'heure où la tête les
     *  entend, donc au même Doppler. */
    float around() const { return around_; }

    /** 0 dehors, 1 dans l'habitacle : le fondu entre les deux chemins. */
    float inside() const { return inside_; }
    /** La tête est-elle en train de glisser vers sa place ? */
    bool moving() const { return dirty_; }
    /** 0 capot fermé, 1 la tête tout près du bloc. */
    float bayOpen() const { return bayOpen_; }
    /** Ce que renvoie le lieu : pression réverbérée pour 1 Pa à 1 m. Les tests de propagation la coupent. */
    void setAmbient(float gain) { ambient_ = gain; }
    /**
     * Le jet des sorties : sa vitesse (m/s) et sa température, en part de celle de l'air. L'écoulement renforce le son vers l'aval et l'affaiblit vers
     * l'amont ; le jet chaud courbe les aigus hors de son axe (`jetShadowDb`).
     */
    void setJet(float metresPerSecond, float hot);
    /** Part de la pression dynamique du jet à cette oreille (0 : hors du jet). Voir `jetSignal`. */
    bool inJet() const { return jetExposed_; }
    /** La pression du vent et des bouffées dans le jet, pour chaque sortie (Pa) : à donner avant `process` si `inJet`. */
    void setJetSignal(int outlet, float pascals) { jetSignal_[static_cast<std::size_t>(outlet)] = pascals; }
    /**
     * De loin, des sources voisines n'en font qu'une : les roues et le plancher partent de la route, en fondu de `kGatherS`. Une source vidée de son bruit
     * ne coûte plus rien : quatre ou cinq trajets au lieu de dix. Les deux sorties d'un échappement restent à leur place : leurs explosions alternent,
     * et s'annuleraient en partie au même point.
     */
    void setGathered(bool on) { gathers_ = on; }
    static constexpr float kGatherS = 0.05f;
    /** Reprend l'écoute là où en est `o`, calculé à une autre cadence : la tête, son mouvement, son regard. Les trajets s'y rangent au prochain contrôle. */
    void follow(const SoundField& o);

private:
    struct Path {
        float delay = 1.0f;
        float delayStep = 0.0f;
        float gain = 0.0f;
        float gainStep = 0.0f;
    };
    /**
     * Les quatre trajets d'une source, calculés ensemble (`simd.hpp`) : vers l'oreille gauche et la droite, direct (cases 0 et 1) et par le sol (2 et 3).
     * L'amorti du sol et l'ombre de la tête n'ont que deux cases utiles.
     */
    struct Paths {
        simd::F4 delay = simd::all(1.0f), delayStep{}, gain{}, gainStep{};
        simd::F4 damp{};                                        // ce que le sol renvoie en ordre (0 et 1)
        simd::F4 b0{1.0f, 1.0f, 0.0f, 0.0f}, b1{}, a1{}, x1{}, y1{};  // l'ombre de la tête, un `Shelf` par oreille (0 et 1)
        static int lane(int side, bool mirror) { return side + (mirror ? 2 : 0); }
        void still() { delayStep = gainStep = simd::F4{}; }
    };
    struct Emitter {
        std::vector<float> ring;  // un tour, puis ses trois premières cases : quatre voisines se lisent d'un coup
        int at = 0;
        int idle = 0;
        Shelf directivity, maskLow, maskHigh;
        Shelf shadow;             // ce que le jet chaud retient dans son axe
        float shadowReach = 0.0f;  // l'inverse de la fréquence (Hz) où cette ombre commence, pour `jetPull_` = 1
        float excess = 0.0f;       // le détour autour de la caisse (m), en train de rejoindre celui de la géométrie
        float air = 0.0f;
        float airCoef = 1.0f;
        Paths paths, oldPaths;  // `oldPaths` : l'ancien point d'écoute, figé, le temps du fondu d'un saut
        SourcePlace place{};
        bool enabled = true;
        bool moved = false;
        float flowCos = 0.0f;  // cosinus de l'angle entre l'axe de sortie et la tête
        float mirrorCoherence = 1.0f;
    };

    /** Range `x` au bout de la ligne d'une source. */
    void push(Emitter& e, float x) const {
        e.at = (e.at + 1) & mask_;
        e.ring[static_cast<std::size_t>(e.at)] = x;
        if (e.at < 3) e.ring[static_cast<std::size_t>(e.at + mask_ + 1)] = x;
    }
    /** Ce qui arrive à chaque oreille (cases 0 et 1), et les trajets avancés d'un échantillon. */
    simd::F4 hear(const Emitter& e, Paths& p) const;
    void updateGeometry(int controlSamples, bool snap, bool cut = false);
    void updateEmitter(Emitter& emitter, int index, int controlSamples, bool snap);
    void updateShadow(Emitter& emitter);
    void updateEcho(int controlSamples, bool snap);
    /** Le retard d'un trajet, en échantillons. */
    float delayOf(float metres) const;
    void sizeRings(float seconds);
    /** Ce que le lieu renvoie de `sent` ; `fade` : la part du nouveau point d'écoute, pendant un saut. */
    float placeEcho(float sent, float fade);
    /** Ce que la voiture envoie tout autour (`around`) ; `fade` : la part du nouveau point d'écoute, pendant un saut. */
    float spread(const std::array<float, kSources>& in, float fade);
    /** `process` pendant le fondu d'un saut : l'ancien chemin et le nouveau, mêlés. */
    void processFading(const std::array<float, kSources>& in, float& left, float& right);
    /** Les sources une fois regroupées (`setGathered`), et leur fondu avancé d'un échantillon. */
    const std::array<float, kSources>& gathered(const std::array<float, kSources>& in);
    /** Le saut lui-même : les chemins d'avant figés, puis la tête à sa nouvelle place. */
    void cut(int controlSamples);

    float rate_;
    int mask_ = 0;
    bool stereo_ = false;
    bool dirty_ = true;
    bool snap_ = true;
    bool movedAny_ = false;
    bool far_ = false;
    float mirrorCoef_ = 1.0f;
    CarAcoustics car_;
    std::array<Emitter, kSources> emitters_;
    Point3 head_{}, target_{};
    float facing_ = 0.0f;
    float facingWanted_ = 0.0f;
    bool facesCar_ = true;
    float maxSpeed_ = 15.0f;
    float inside_ = 0.0f;
    float bayOpen_ = 0.0f;
    float airPerMetre8k_ = 0.0f;
    /** La vitesse du son de l'air du jour (`CarAcoustics::air`). */
    float soundSpeed_ = kSoundSpeed;
    std::array<dsp::AllPass, 3> ambientLeft_, ambientRight_;
    float ambient_ = 0.0f;
    /** L'écho du lieu pour la caméra d'un jeu : ce que la voiture envoie, son trajet, celui d'avant un saut, et sa part (0 : l'écho sans distance). */
    std::vector<float> echoRing_;
    int echoAt_ = 0;
    Path echo_, oldEcho_;
    float echoShare_ = 0.0f;
    /** Le rayonnement tout autour (`setAround`) : sa ligne à retard, la bouche des sorties et le compartiment moteur, tels qu'ils sont fermés. */
    bool aroundOn_ = false;
    float around_ = 0.0f;
    std::vector<float> aroundRing_;
    int aroundAt_ = 0;
    float mouth_ = 0.0f, mouthCoef_ = 1.0f, bayLevel_ = 1.0f;
    Shelf bayShut_, bayTop_;
    float outsideGain_ = 1.0f;
    float outsideStep_ = 0.0f;
    float jetSpeed_ = 0.0f;
    float jetPull_ = 0.0f;       // (T_jet − T_air)/T_jet + M
    float jetPullUsed_ = 0.0f;   // celui des filtres `shadow`
    bool jetExposed_ = false;
    std::array<float, 2> jetSignal_{};
    /** La part du jet que reçoit une oreille : en rampe comme les autres gains, sans quoi entrer dans le jet claque. */
    struct JetGain {
        float value = 0.0f;
        float step = 0.0f;
        float old = 0.0f;  // celle de l'ancien point d'écoute, le temps du fondu d'un saut
    };
    /** Le vent du jet à cette oreille, et sa rampe avancée d'un échantillon. `share` : la part du nouveau point d'écoute. */
    float jetWind(int side, float share);
    std::array<std::array<JetGain, 2>, 2> jetGain_{};  // par sortie, par oreille

    // Le mode jeu (`setPose`) : la trajectoire en cours, en échantillons, et l'axe des oreilles donné.
    bool tracking_ = false;
    Point3 trackFrom_{}, trackTo_{};
    float trackDone_ = 0.0f;
    float trackTotal_ = 0.0f;
    // Les places datées d'un jeu : vide, sans elles.
    ListenerPath path_;
    // La place vient d'une caméra (`setPose`), et non d'une position toute prête.
    bool posed_ = false;
    bool earGiven_ = false;
    Point3 ear_{}, earFrom_{}, earTo_{};
    // Le saut : demandé, puis le fondu en cours (échantillons restants, part du nouveau chemin).
    bool cutPending_ = false;
    int fadeLeft_ = 0;
    float fadeShare_ = 1.0f;
    float fadeStep_ = 0.0f;
    // Les sources regroupées : ce qu'on veut, et où en est le fondu.
    bool gathers_ = false;
    float gather_ = 0.0f;
    std::array<float, kSources> merged_{};
};

/**
 * L'habitacle : chaque groupe de sources traverse les parois (bilan d'énergie, filtre calculé à l'application
 * d'une voiture), puis la cabine ajoute ses modes et sa courte réverbération. Les supports moteur font entrer
 * directement les bas ordres, sans passer par l'air.
 */
class CabinPath {
public:
    explicit CabinPath(float rate);

    /** Calcule les filtres de cette voiture, ou ce qu'il en reste après `prepare` : long, à faire pendant un silence. */
    void setCar(const CarAcoustics& car);
    /** Les calcule d'avance, sans toucher à ceux qui servent : `begin`, puis `prepare` tant qu'il rend faux, `bins` fréquences à la fois. */
    void begin(const CarAcoustics& car);
    bool prepare(int bins);
    /**
     * `structure` : force dans les supports moteur, en unités de pression à la tête. `chassis` : ce que les suspensions font
     * entrer par la caisse (vibreur, bosse, talonnement), déjà en pascals à la tête (`ChassisSound`) : 0 sans sons du châssis.
     */
    void process(const std::array<float, kSources>& in, float structure, float& left, float& right, bool stereo, float chassis = 0.0f);
    void reset();

    static constexpr int kGroups = 3;
    /** La réponse de la caisse : 1024 points à 48 kHz, 21 ms. À plus haute fréquence d'échantillonnage, autant de millisecondes. */
    static constexpr int kFirLength = 1024;
    static int groupOf(Source source);
    /** Le nombre de points de la réponse à cette fréquence : une puissance de deux, la même durée qu'à 48 kHz, et `kFirLength` au moins hors de la demi-cadence. */
    static int firLengthFor(float rate);

private:
    float rate_;
    int firLength_ = kFirLength;
    dsp::MinimumPhase design_;
    std::array<std::vector<float>, kGroups> firs_;
    /** La voiture que l'on prépare, et le groupe où l'on en est : `kGroups`, c'est prêt ; négatif, rien n'est commencé. */
    CarAcoustics next_;
    int group_ = -1;
    std::array<dsp::Convolver, kGroups> filters_;
    std::array<dsp::AllPass, 3> roomLeft_, roomRight_;
    std::array<dsp::Svf, 3> modes_;
    std::array<float, 3> modeGain_{};
    dsp::Svf boomBody_, boomFloor_;
    float roomMix_ = 0.4f;
    float structureGain_ = 1.0f;
};

}  // namespace revforge::acoustics
