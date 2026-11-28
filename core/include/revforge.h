/*
 * Revforge : une voiture et le son de son moteur, pour un jeu. Interface C publique, stable d'une version à l'autre de l'ABI.
 *
 * Trois briques, utilisables séparément :
 *  - le son (`revforge_sound`) : pour un jeu qui a déjà sa physique de voiture. Régime, charge, papillon, rapport, turbo,
 *    coupure : de l'audio. Créé depuis un préréglage ou un fichier JSON, nourri par `revforge_sound_set_input` ;
 *  - le groupe motopropulseur couplé à des roues extérieures : étape 2, réservée plus bas ;
 *  - le véhicule (pneus, suspension, direction, freins) : étape 3, réservée plus bas.
 * En attendant, `revforge_car` est la voiture entière du site : moteur, turbo, embrayage, boîte, pneus et route, et son son.
 *
 * Les fils : la physique tourne dans le fil du jeu, le son seul dans le fil audio.
 *  - Un seul fil : `revforge_car_process` avance la physique du temps du bloc et le rend (le site, au bit près).
 *  - Deux fils (« découplé ») : une voiture sans son (`sample_rate` 0) avance dans le fil du jeu (`revforge_car_step`) ; un
 *    `revforge_sound` rend dans le fil audio. Le fil du jeu lui passe l'état de la voiture par `revforge_sound_push_car`, ou en
 *    octets (`revforge_car_sound_frame`, `revforge_sound_push_frame`) quand les deux ne partagent pas la mémoire (deux modules
 *    WebAssembly, deux processus). Le passage se fait par des boîtes aux lettres sans verrou ni allocation ; le son rejoint
 *    chaque état en ligne droite, sur la durée de physique qui le sépare du précédent.
 *
 * Aucun état global : chaque poignée est indépendante, et deux voitures aux mêmes entrées sonnent pareil au bit près, que
 * d'autres existent ou non. Une poignée ne s'utilise que depuis les fils que sa documentation nomme.
 *
 * Unités : SI, sauf le régime (tr/min) et la vitesse affichée (km/h quand le nom le dit). Repère de la voiture : en mètres, au
 * sol et en son centre ; x vers l'avant, y vers la gauche, z vers le haut.
 */
#ifndef REVFORGE_H
#define REVFORGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(REVFORGE_SHARED)
#if defined(REVFORGE_BUILDING)
#define REVFORGE_API __declspec(dllexport)
#else
#define REVFORGE_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) && defined(REVFORGE_SHARED)
#define REVFORGE_API __attribute__((visibility("default")))
#else
#define REVFORGE_API
#endif

/* ── Versions ──────────────────────────────────────────────────────────────────────────────────────────────────────────── */

#define REVFORGE_VERSION_MAJOR 0
#define REVFORGE_VERSION_MINOR 1
#define REVFORGE_VERSION_PATCH 0
#define REVFORGE_VERSION ((REVFORGE_VERSION_MAJOR << 16) | (REVFORGE_VERSION_MINOR << 8) | REVFORGE_VERSION_PATCH)
/**
 * L'ABI : change quand une signature, une structure publique ou le format des octets échangés (`revforge_car_sound_frame`,
 * `revforge_car_sound_setup`) change d'une façon qu'un programme compilé avant ne supporte pas. Une structure qui commence par
 * `size` grandit sans changer l'ABI : la bibliothèque n'écrit et ne lit que ce que l'appelant déclare.
 */
#define REVFORGE_ABI_VERSION 2

/** `REVFORGE_VERSION` de la bibliothèque chargée : (majeur << 16) | (mineur << 8) | correctif. */
REVFORGE_API uint32_t revforge_version(void);
/** `REVFORGE_ABI_VERSION` de la bibliothèque chargée : à comparer à celle de l'en-tête. */
REVFORGE_API uint32_t revforge_abi_version(void);
/** "0.1.0". */
REVFORGE_API const char* revforge_version_string(void);

/* ── Erreurs ───────────────────────────────────────────────────────────────────────────────────────────────────────────── */

typedef enum revforge_status {
    REVFORGE_OK = 0,
    REVFORGE_ERROR_ARGUMENT = 1,   /* pointeur nul, valeur hors bornes */
    REVFORGE_ERROR_NOT_FOUND = 2,  /* préréglage inconnu */
    REVFORGE_ERROR_VERSION = 3,    /* octets d'une autre version, ou d'une autre sorte, ou tronqués */
    REVFORGE_ERROR_STATE = 4,      /* pas maintenant : un son qui appartient à sa voiture, une voiture sans son… */
    REVFORGE_ERROR_MEMORY = 5,
    /* Le fichier JSON d'une voiture (docs/integration.md, « Le format des voitures ») : */
    REVFORGE_ERROR_JSON_SYNTAX = 11,         /* mal formé, tronqué, ou du texte après la valeur */
    REVFORGE_ERROR_JSON_NOT_AN_OBJECT = 12,  /* ni un objet, ni un tableau d'un seul objet */
    REVFORGE_ERROR_JSON_MISSING_FIELD = 13,  /* id, name, description, ou la voiture (body, massKg…) */
    REVFORGE_ERROR_JSON_WRONG_TYPE = 14,
    REVFORGE_ERROR_JSON_UNKNOWN_VALUE = 15,  /* une valeur d'énumération qui n'existe pas */
    REVFORGE_ERROR_JSON_NOT_AN_INTEGER = 16,
    REVFORGE_ERROR_JSON_OUT_OF_RANGE = 17,   /* cylindres, rapports, imbrication… */
    REVFORGE_ERROR_JSON_EMPTY = 18
} revforge_status;

/** Ce qui s'est mal passé : le code, la position dans un JSON (1 = première ligne ; 0 sinon), un message en anglais. */
typedef struct revforge_error {
    int32_t code; /* revforge_status */
    int32_t line;
    int32_t column;
    char message[256];
} revforge_error;

/** "ok", "argument", "json_syntax"… */
REVFORGE_API const char* revforge_status_name(int32_t status);

/* ── Préréglages compilés (presets/presets.json) ───────────────────────────────────────────────────────────────────────── */

REVFORGE_API int32_t revforge_preset_count(void);
/** NULL hors bornes. */
REVFORGE_API const char* revforge_preset_id(int32_t index);
REVFORGE_API const char* revforge_preset_name(int32_t index);
REVFORGE_API const char* revforge_preset_description(int32_t index);

/* ── Constantes ────────────────────────────────────────────────────────────────────────────────────────────────────────── */

/** Qui conduit (`revforge_car_set_driver`). */
#define REVFORGE_DRIVER_OFF 0       /* contact coupé : le moteur finit de tourner sur son élan */
#define REVFORGE_DRIVER_NEUTRAL 1   /* coups de gaz au point mort, jusqu'au rupteur */
#define REVFORGE_DRIVER_PEDALS 2    /* accélérateur, frein, embrayage et rapports : le jeu conduit */
#define REVFORGE_DRIVER_AUTOPILOT 3 /* le pilote automatique suit un trajet (`revforge_car_set_scenario`) */
/* 4 : réservé (régime imposé, le site). 8 : réservé à l'étape 2 (roues extérieures). */

#define REVFORGE_TRANSMISSION_AUTOMATIC 0
#define REVFORGE_TRANSMISSION_MANUAL 1

/** Comment l'automatique choisit ses rapports. */
#define REVFORGE_SHIFT_NORMAL 0
#define REVFORGE_SHIFT_ECO 1
#define REVFORGE_SHIFT_SPORT 2
#define REVFORGE_SHIFT_TRACK 3
#define REVFORGE_SHIFT_PADDLES 4

/** Les trajets du pilote automatique. */
#define REVFORGE_SCENARIO_CITY 0
#define REVFORGE_SCENARIO_STOP_AND_GO 1
#define REVFORGE_SCENARIO_COUNTRY 2
#define REVFORGE_SCENARIO_MOTORWAY 3
#define REVFORGE_SCENARIO_MOUNTAIN 4
#define REVFORGE_SCENARIO_DRAG 5
#define REVFORGE_SCENARIO_TRACK 6
#define REVFORGE_SCENARIO_HILL_START 7
#define REVFORGE_SCENARIO_TOWING 8

/** L'état du moteur au départ (`revforge_car_set_conditions`). */
#define REVFORGE_START_WARM 0      /* il vient de rouler */
#define REVFORGE_START_COLD 1      /* une nuit dehors : tout à l'air ambiant */
#define REVFORGE_START_HALF_HOUR 2
#define REVFORGE_START_TWO_HOURS 3

/** Les positions d'écoute toutes prêtes, à la mesure de la voiture. */
#define REVFORGE_LISTENER_OUTSIDE 0 /* derrière, à 5 m */
#define REVFORGE_LISTENER_CABIN 1
#define REVFORGE_LISTENER_BAY 2     /* sous le capot */
#define REVFORGE_LISTENER_FRONT 3
#define REVFORGE_LISTENER_SIDE 4
#define REVFORGE_LISTENER_FAR 5
#define REVFORGE_LISTENER_PIPE 6    /* l'oreille à 8 cm de la sortie */

/** Les sources de la voiture : les pistes sèches de `revforge_sound_render_sources`, dans cet ordre. */
#define REVFORGE_SOURCE_EXHAUST_A 0  /* sortie d'échappement (la seule, ou la gauche) */
#define REVFORGE_SOURCE_EXHAUST_B 1  /* seconde sortie (lignes doubles), sinon muette */
#define REVFORGE_SOURCE_INTAKE 2     /* l'admission, à sa prise d'air */
#define REVFORGE_SOURCE_BAY 3        /* le bloc, la distribution, l'injection, le turbo, à travers le capot */
#define REVFORGE_SOURCE_UNDERFLOOR 4 /* la ligne sous le plancher, la boîte */
#define REVFORGE_SOURCE_ROAD 5       /* les pneus, le vent */
/* Chaque roue : crissement, vibreur, gravier, herbe, talonnement. Muettes tant qu'aucun modèle de véhicule ne donne ses roues. */
#define REVFORGE_SOURCE_WHEEL_FRONT_LEFT 6
#define REVFORGE_SOURCE_WHEEL_FRONT_RIGHT 7
#define REVFORGE_SOURCE_WHEEL_REAR_LEFT 8
#define REVFORGE_SOURCE_WHEEL_REAR_RIGHT 9
#define REVFORGE_SOURCES 10

/* ── La voiture entière ────────────────────────────────────────────────────────────────────────────────────────────────── */

typedef struct revforge_car revforge_car;
typedef struct revforge_sound revforge_sound;

/**
 * Une voiture d'un préréglage compilé (`revforge_preset_id`), à l'arrêt, contact coupé, moteur chaud. `preset_id` NULL : la
 * voiture par défaut du site. `sample_rate` : celle du son (44100, 48000…) ; 0 : sans son, la physique seule (mode découplé).
 * NULL en cas d'erreur, décrite dans `error` s'il n'est pas NULL. Fils : tous les appels d'une voiture depuis un même fil, ou
 * synchronisés par le jeu.
 */
REVFORGE_API revforge_car* revforge_car_create(const char* preset_id, int32_t sample_rate, revforge_error* error);
/** Une voiture d'un fichier JSON, au format de presets/presets.json (un objet). `length` : en octets, sans le zéro final. */
REVFORGE_API revforge_car* revforge_car_create_json(const char* json, size_t length, int32_t sample_rate, revforge_error* error);
REVFORGE_API void revforge_car_destroy(revforge_car* car);

/** Une autre voiture sous la même poignée, qui garde son état (vitesse, températures) : comme un réglage changé sur le site. */
REVFORGE_API int32_t revforge_car_configure(revforge_car* car, const char* preset_id, revforge_error* error);
REVFORGE_API int32_t revforge_car_configure_json(revforge_car* car, const char* json, size_t length, revforge_error* error);
/**
 * L'air du jour et l'état du moteur au départ : température (°C), altitude (m), `REVFORGE_START_*`. Comme un réglage : le
 * moteur garde son état, l'état au départ compte au prochain démarrage.
 */
REVFORGE_API int32_t revforge_car_set_conditions(revforge_car* car, float ambient_c, int32_t altitude_m, int32_t start);
/** Change à chaque configuration : de quoi savoir qu'il faut renvoyer `revforge_car_sound_setup` au son de l'autre fil. */
REVFORGE_API uint32_t revforge_car_generation(const revforge_car* car);

/* Les commandes. */
/** `REVFORGE_DRIVER_*`. Changer de conducteur repart d'une voiture à l'arrêt, sauf entre point mort et pédales. */
REVFORGE_API void revforge_car_set_driver(revforge_car* car, int32_t driver);
/** Accélérateur, frein, embrayage : 0 relâché à 1 enfoncé. L'embrayage n'agit qu'en boîte manuelle sans assistance. */
REVFORGE_API void revforge_car_set_controls(revforge_car* car, float throttle, float brake, float clutch);
/** `REVFORGE_TRANSMISSION_*`. Le pilote automatique ne conduit qu'une automatique. */
REVFORGE_API void revforge_car_set_transmission(revforge_car* car, int32_t transmission);
/** Boîte manuelle : +1 monte, -1 descend ; sous le point mort, la marche arrière. Refusé s'il ferait sur-régimer le moteur. */
REVFORGE_API void revforge_car_shift(revforge_car* car, int32_t direction);
/** `REVFORGE_SHIFT_*`. */
REVFORGE_API void revforge_car_set_shift_mode(revforge_car* car, int32_t mode);
/** `REVFORGE_SCENARIO_*`, pour `REVFORGE_DRIVER_AUTOPILOT`. */
REVFORGE_API void revforge_car_set_scenario(revforge_car* car, int32_t scenario);
/** Assisté (par défaut) : passer un rapport actionne aussi l'embrayage. */
REVFORGE_API void revforge_car_set_clutch_assist(revforge_car* car, int32_t assisted);
/**
 * Tourne la clé et la tient : le démarreur lance le moteur, qui prend aussitôt s'il est chaud, après quelques tours s'il est
 * froid. `revforge_car_release_key` la relâche : sans moteur qui a pris, le calculateur tient encore le démarreur 10 s au plus.
 * Il faut un conducteur autre que `REVFORGE_DRIVER_OFF`.
 */
REVFORGE_API void revforge_car_crank(revforge_car* car);
REVFORGE_API void revforge_car_release_key(revforge_car* car);
/** La boîte a cédé (surcharge) : la remplacer. */
REVFORGE_API void revforge_car_repair_gearbox(revforge_car* car);

/** La physique avance de `dt` secondes, par pas fixes internes de 1 ms : le résultat ne dépend pas de `dt`. */
REVFORGE_API void revforge_car_step(revforge_car* car, double dt);

/** Ce qui est vrai à l'instant (`revforge_car_state.flags`). */
#define REVFORGE_STATE_RUNNING 0x1u      /* le moteur tourne de lui-même */
#define REVFORGE_STATE_CRANKING 0x2u     /* le démarreur le lance */
#define REVFORGE_STATE_STALLED 0x4u      /* calé : il faut relancer le démarreur */
#define REVFORGE_STATE_CUT 0x8u          /* combustion coupée : rupteur, lever de pied, contact */
#define REVFORGE_STATE_SHIFTING 0x10u    /* un passage de rapport est en cours */
#define REVFORGE_STATE_ELECTRIC 0x20u
#define REVFORGE_STATE_BOX_BROKEN 0x40u
#define REVFORGE_STATE_START_FAILED 0x80u /* la clé relâchée sans que le moteur prenne */
#define REVFORGE_STATE_LUGGING 0x100u    /* trop bas en prise : le moteur broute */

#define REVFORGE_CAR_STATE_VERSION 1
/**
 * L'état lu d'un coup, plutôt que deux cents accesseurs. L'appelant met `size` à `sizeof(revforge_car_state)` ; la bibliothèque
 * remplit ce qu'elle connaît dans cette taille et met `version` à la sienne. Les champs s'ajoutent à la fin.
 */
typedef struct revforge_car_state {
    uint32_t size;
    uint32_t version;
    double time_s;          /* temps de physique depuis la création */
    float rpm;              /* régime du moteur */
    float idle_rpm;
    float redline_rpm;
    float speed_ms;         /* vitesse de la voiture */
    int32_t gear;           /* 0 point mort, -1 marche arrière */
    int32_t gears;          /* rapports de marche avant */
    float throttle;         /* papillon réel, 0 à 1 */
    float load;             /* remplissage, 0 à 1 */
    float boost_bar;        /* pression avant le papillon, au-dessus de l'atmosphère (bar) */
    float torque_nm;        /* au vilebrequin, négatif en frein moteur */
    float power_kw;
    float clutch;           /* part du couple transmise : 0 ouvert, 1 fermé */
    float clutch_slip_kw;   /* ce que l'embrayage dissipe */
    float wheel_rpm;        /* roues motrices */
    float wheel_slip_ms;    /* glissement des pneus moteurs */
    float turbo_rpm;        /* arbre du turbo (0 sans turbo) */
    float coolant_c;
    float oil_c;
    float battery_v;
    float starter_a;
    float fuel_lph;         /* consommation instantanée (l/h ; électrique : 0) */
    float level_dba;        /* niveau estimé à l'écoute, pondéré A (0 sans son) */
    uint32_t flags;         /* REVFORGE_STATE_* */
} revforge_car_state;

/** `REVFORGE_ERROR_ARGUMENT` si `state` est nul ou `state->size` trop petit pour `size` et `version`. */
REVFORGE_API int32_t revforge_car_get_state(const revforge_car* car, revforge_car_state* state);

/* Le son de la voiture, dans le même fil qu'elle. `right` NULL : un seul canal, un micro au centre de la tête. */
/** La physique avance de `frames` échantillons, puis le son les rend : le site, au bit près. */
REVFORGE_API void revforge_car_process(revforge_car* car, float* left, float* right, int32_t frames);
/** Le son seul, sans avancer la physique : les états de `revforge_car_step` rejoints en ligne droite. */
REVFORGE_API void revforge_car_render(revforge_car* car, float* left, float* right, int32_t frames);
/**
 * Le son de la voiture, pour l'écoute, le volume et les pistes (`revforge_sound_*`) ; NULL sans son. Il vit et meurt avec
 * elle, et s'appelle depuis son fil ; `revforge_sound_push_*` et `revforge_sound_set_input` y sont refusés.
 */
REVFORGE_API revforge_sound* revforge_car_sound(revforge_car* car);

/* Le mode découplé, en octets : pour un son dans un autre module, un autre processus, ou par un canal du jeu. */
/** La taille des octets d'un état du son, et de la configuration du son. */
REVFORGE_API size_t revforge_sound_frame_bytes(void);
REVFORGE_API size_t revforge_sound_setup_bytes(void);
/** L'état du son à l'instant, en octets : 0 si `capacity` est trop petite. */
REVFORGE_API size_t revforge_car_sound_frame(const revforge_car* car, void* out, size_t capacity);
/** La configuration du son (moteur, voiture, boîte), en octets : à renvoyer quand `revforge_car_generation` change. */
REVFORGE_API size_t revforge_car_sound_setup(const revforge_car* car, void* out, size_t capacity);

/* ── Le son seul ───────────────────────────────────────────────────────────────────────────────────────────────────────── */

/**
 * Un son, sans voiture. Fils : `revforge_sound_render*` depuis le fil audio ; tout le reste depuis un seul autre fil (celui du
 * jeu), à tout moment, même pendant un rendu : les états, la configuration et l'écoute passent par des boîtes aux lettres sans
 * verrou, et prennent effet au rendu suivant. `revforge_sound_level_dba` se lit de partout.
 *
 * `preset_id` : la configuration d'un préréglage compilé, pour `revforge_sound_set_input` ; NULL : vide, en attente de
 * `revforge_sound_push_setup` ou `revforge_sound_push_car`.
 */
REVFORGE_API revforge_sound* revforge_sound_create(const char* preset_id, int32_t sample_rate, revforge_error* error);
REVFORGE_API revforge_sound* revforge_sound_create_json(const char* json, size_t length, int32_t sample_rate, revforge_error* error);
REVFORGE_API void revforge_sound_destroy(revforge_sound* sound);

/** Depuis le fil de la voiture : son état à l'instant, et sa configuration si elle a changé depuis le dernier envoi. */
REVFORGE_API int32_t revforge_sound_push_car(revforge_sound* sound, const revforge_car* car);
/** Les octets de `revforge_car_sound_frame` et `revforge_car_sound_setup`. `REVFORGE_ERROR_VERSION` s'ils ne sont pas d'ici. */
REVFORGE_API int32_t revforge_sound_push_frame(revforge_sound* sound, const void* frame, size_t size);
REVFORGE_API int32_t revforge_sound_push_setup(revforge_sound* sound, const void* setup, size_t size);

/** L'état d'un moteur venu d'ailleurs (`revforge_sound_set_input`). */
#define REVFORGE_INPUT_CUT 0x1u      /* combustion coupée : rupteur, lever de pied, contact coupé */
#define REVFORGE_INPUT_CRANKING 0x2u /* le démarreur lance le moteur */

/**
 * Pour un jeu qui a sa propre physique : ce que fait le moteur. L'appelant met `size` à `sizeof(revforge_sound_input)`.
 * Ce qui n'est pas donné, le son le déduit du régime : la pression du turbo fait son sifflement et sa décharge.
 */
typedef struct revforge_sound_input {
    uint32_t size;
    uint32_t flags;       /* REVFORGE_INPUT_* */
    double time_s;        /* temps du jeu de cet état, croissant : le son rejoint chaque état sur l'écart au précédent */
    float rpm;            /* régime du moteur */
    float throttle;       /* accélérateur 0 à 1 ; négatif : inconnu */
    float load;           /* remplissage 0 à 1 : la part du couple maximal à ce régime */
    float boost;          /* pression du turbo, 0 à 1 de la pression de la configuration */
    int32_t gear;         /* 0 point mort, -1 marche arrière, 1 à n : la boîte siffle ; hors bornes, elle se tait */
    float clutch;         /* 1 embrayé, 0 débrayé */
    float speed_ms;       /* vitesse de la voiture : vent, roulement */
    float wheel_slip_ms;  /* glissement des pneus : crissement */
} revforge_sound_input;

REVFORGE_API int32_t revforge_sound_set_input(revforge_sound* sound, const revforge_sound_input* input);

/** 0 à 1 (0,7 par défaut) ; agit tout de suite, de n'importe quel fil. */
REVFORGE_API void revforge_sound_set_volume(revforge_sound* sound, float volume);
/** `REVFORGE_LISTENER_*` : une position toute prête, rejointe en glissant. */
REVFORGE_API void revforge_sound_set_listener(revforge_sound* sound, int32_t listener);

/**
 * L'écoute d'un jeu, dans le repère de la voiture : une caméra du monde s'y ramène par l'inverse de la pose de la voiture.
 * L'appelant met `size` à `sizeof(revforge_listener_pose)`.
 */
typedef struct revforge_listener_pose {
    uint32_t size;
    float position[3]; /* m */
    float forward[3];  /* le regard ; nul : la tête regarde la voiture */
    float up[3];       /* le haut de la tête ; nul : z */
    /**
     * Le temps pour y aller, en ligne droite à vitesse constante : à chaque image, sa durée, et la vitesse relative est la vraie,
     * Doppler compris (une caméra de bord de piste au passage d'une voiture à 200 km/h). 0 : un saut de caméra, fondu enchaîné de
     * 30 ms entre l'ancien point d'écoute et le nouveau, sans clic.
     */
    float seconds;
} revforge_listener_pose;

REVFORGE_API void revforge_sound_set_listener_pose(revforge_sound* sound, const revforge_listener_pose* pose);

/** Fil audio : `frames` échantillons dans les tampons de l'appelant. `right` NULL : un seul canal. N'alloue rien. */
REVFORGE_API void revforge_sound_render(revforge_sound* sound, float* left, float* right, int32_t frames);
/**
 * Fil audio, pour un jeu qui spatialise lui-même (FMOD, Wwise, Unity…) : les sources (`REVFORGE_SOURCE_*`), chacune en
 * pascals à 1 m d'elle, avant tout trajet jusqu'à l'oreille. `sources` : `REVFORGE_SOURCES` tampons de `frames` échantillons
 * (NULL saute une source). 1,0 vaut 1 Pa (94 dB SPL) ; voir docs/integration.md pour le gain conseillé et la place de chaque
 * source sur la voiture (`revforge_sound_source_position`).
 */
REVFORGE_API void revforge_sound_render_sources(revforge_sound* sound, float* const* sources, int32_t frames);
/** Où est la source `REVFORGE_SOURCE_*` sur cette voiture (m, repère de la voiture). `REVFORGE_ERROR_STATE` sans configuration. */
REVFORGE_API int32_t revforge_sound_source_position(const revforge_sound* sound, int32_t source, float out_xyz[3]);
/** Niveau estimé à l'écoute, pondéré A, constante « fast » : avant le volume. Une estimation, pas une mesure. */
REVFORGE_API float revforge_sound_level_dba(const revforge_sound* sound);
/**
 * Le gain qui mène des pascals à la sortie numérique pour un niveau entendu de `heard_dba`, à volume 1 : celui que le son
 * applique lui-même à sa sortie. Pour les pistes sèches, à appliquer après la spatialisation du jeu.
 */
REVFORGE_API float revforge_tone_gain(float heard_dba);

/* ── Étape 2, réservée : le groupe motopropulseur couplé à des roues extérieures ─────────────────────────────────────────
 *
 * Le moteur physique du jeu garde la caisse (un solide) ; Revforge prend tout ce qui tourne et touche la route : moteur, turbo,
 * embrayage, boîte, différentiel. Le contrat prévu, à chaque pas du jeu, dans son fil :
 *   - le jeu donne la vitesse angulaire de chaque roue motrice (rad/s) et la charge verticale de chacune (N) ;
 *   - Revforge avance son pas fixe interne et rend le couple moteur à chaque moyeu (N·m), que le jeu applique à ses roues.
 * Noms réservés : revforge_car_set_wheels, revforge_car_wheel_torques, REVFORGE_DRIVER_EXTERNAL_WHEELS (8), et les champs
 * qui s'ajouteront à la fin de revforge_car_state.
 *
 * ── Étape 3, réservée : le véhicule ─────────────────────────────────────────────────────────────────────────────────────
 *
 * Pneus à efforts combinés, suspension, direction, freins, autour du groupe de l'étape 2. Préfixe réservé : revforge_vehicle_.
 */

#ifdef __cplusplus
}
#endif

#endif /* REVFORGE_H */
