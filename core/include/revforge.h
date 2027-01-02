/*
 * Revforge : une voiture et le son de son moteur, pour un jeu. Interface C publique, stable d'une version à l'autre de l'ABI.
 *
 * Trois briques, utilisables séparément :
 *  - le son (`revforge_sound`) : pour un jeu qui a déjà sa physique de voiture. Régime, charge, papillon, rapport, turbo,
 *    coupure : de l'audio. Créé depuis un préréglage ou un fichier JSON, nourri par `revforge_sound_set_input` ;
 *  - le groupe motopropulseur sur les roues d'un hôte (`revforge_car_set_wheels`) : le jeu garde la caisse et ses pneus ou ceux
 *    de Revforge ; Revforge prend le moteur, l'embrayage, la boîte, les différentiels et les quatre roues ;
 *  - le véhicule (`revforge_vehicle`) : le jeu garde la caisse suspendue (un solide), Revforge tout ce qui tourne et touche la
 *    route : groupe, roues, pneus, suspension, direction, freins et aides. Il a aussi son châssis de référence, qui roule seul
 *    sur un sol plat ou une carte de hauteurs (`revforge_terrain`), sans moteur physique.
 * `revforge_car` est aussi la voiture entière du site : moteur, turbo, embrayage, boîte, pneus et route droite, et son son.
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
#define REVFORGE_VERSION_MINOR 2
#define REVFORGE_VERSION_PATCH 0
#define REVFORGE_VERSION ((REVFORGE_VERSION_MAJOR << 16) | (REVFORGE_VERSION_MINOR << 8) | REVFORGE_VERSION_PATCH)
/**
 * L'ABI : change quand une signature, une structure publique ou le format des octets échangés (`revforge_car_sound_frame`,
 * `revforge_car_sound_setup`) change d'une façon qu'un programme compilé avant ne supporte pas. Une structure qui commence par
 * `size` grandit sans changer l'ABI : la bibliothèque n'écrit et ne lit que ce que l'appelant déclare.
 */
#define REVFORGE_ABI_VERSION 5

/** `REVFORGE_VERSION` de la bibliothèque chargée : (majeur << 16) | (mineur << 8) | correctif. */
REVFORGE_API uint32_t revforge_version(void);
/** `REVFORGE_ABI_VERSION` de la bibliothèque chargée : à comparer à celle de l'en-tête. */
REVFORGE_API uint32_t revforge_abi_version(void);
/** "0.2.0". */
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
/* 4 : réservé (régime imposé, le site). */
#define REVFORGE_DRIVER_EXTERNAL_WHEELS 8 /* les roues d'un hôte (`revforge_car_set_wheels`) : seul `revforge_car_step_wheels` avance */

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
#define REVFORGE_LISTENER_MIC 7     /* le micro du contrôle de bruit : à 50 cm de la sortie, à 45° (ISO 5130) */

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

/** Les roues, dans cet ordre partout : avant gauche, avant droite, arrière gauche, arrière droite. */
#define REVFORGE_WHEEL_FRONT_LEFT 0
#define REVFORGE_WHEEL_FRONT_RIGHT 1
#define REVFORGE_WHEEL_REAR_LEFT 2
#define REVFORGE_WHEEL_REAR_RIGHT 3
#define REVFORGE_WHEELS 4

/** Le levier d'une automatique ou d'une électrique, roues d'un hôte ou véhicule : la marche arrière ne s'engage que presque arrêté. */
#define REVFORGE_SELECTOR_DRIVE 0
#define REVFORGE_SELECTOR_NEUTRAL 1
#define REVFORGE_SELECTOR_REVERSE 2

/**
 * Les sols, pour la physique du véhicule et pour les sons du châssis : une seule définition. Le relief d'un vibreur ou de bandes
 * rugueuses en fait partie (la roue le suit), l'adhérence et la résistance au roulement aussi (docs/integration.md).
 */
#define REVFORGE_GROUND_ASPHALT 0
#define REVFORGE_GROUND_RUMBLE_STRIP 1 /* bandes rugueuses fraisées */
#define REVFORGE_GROUND_KERB 2         /* vibreur de circuit */
#define REVFORGE_GROUND_GRASS 3
#define REVFORGE_GROUND_GRAVEL 4       /* route en gravier */
#define REVFORGE_GROUND_GRAVEL_TRAP 5  /* bac à graviers */
#define REVFORGE_GROUND_SMOOTH_FLOOR 6 /* sol lisse : béton peint ou lissé d'un parking */
#define REVFORGE_GROUNDS 7

/** Les commandes : contact coupé. */
#define REVFORGE_CONTROL_IGNITION_OFF 0x1u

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
/** Le levier d'une grille en H : droit à ce rapport ; 0 le point mort, -1 la marche arrière. Les mêmes refus ; pendant un passage, il attend son tour. */
REVFORGE_API void revforge_car_select_gear(revforge_car* car, int32_t gear);
/** `REVFORGE_SHIFT_*`. */
REVFORGE_API void revforge_car_set_shift_mode(revforge_car* car, int32_t mode);
/** `REVFORGE_SCENARIO_*`, pour `REVFORGE_DRIVER_AUTOPILOT`. */
REVFORGE_API void revforge_car_set_scenario(revforge_car* car, int32_t scenario);
/** Assisté (par défaut) : passer un rapport actionne aussi l'embrayage. */
REVFORGE_API void revforge_car_set_clutch_assist(revforge_car* car, int32_t assisted);
/**
 * L'embrayage tout au pied, en manuelle : rien ne le dose à la place du conducteur, pas même le départ. Lâché trop vite, le moteur cale ; sans l'enfoncer,
 * un rapport gratte. Une séquentielle n'en a besoin que pour partir. Sans effet sur une boîte sans pédale. 0 par défaut.
 */
REVFORGE_API void revforge_car_set_clutch_foot(revforge_car* car, int32_t foot);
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
#define REVFORGE_STATE_WHEELS 0x200u     /* les roues sont celles d'un hôte ou de la brique véhicule */
#define REVFORGE_STATE_REVERSING 0x400u  /* la voiture roule en marche arrière (rapport ou électrique) */

/** 1 : jusqu'à `flags` ; 2 : `car_speed_ms` et `selector` en plus. */
#define REVFORGE_CAR_STATE_VERSION 2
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
    /* Version 2. */
    float car_speed_ms;     /* la vitesse signée de la caisse, négative en marche arrière ; `speed_ms` la compte dans le sens du rapport */
    int32_t selector;       /* REVFORGE_SELECTOR_* : le levier, roues d'un hôte ou véhicule */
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
    float wheel_slip_ms;  /* glissement des pneus moteurs, positif quand ils tournent plus vite que la route : leur cri */
} revforge_sound_input;

REVFORGE_API int32_t revforge_sound_set_input(revforge_sound* sound, const revforge_sound_input* input);

/** 0 à 1 (0,7 par défaut) ; agit tout de suite, de n'importe quel fil. */
REVFORGE_API void revforge_sound_set_volume(revforge_sound* sound, float volume);
/* Les familles de sons qu'un joueur règle à son goût (`revforge_sound_set_mix`), par cause et non par place. */
#define REVFORGE_MIX_EXHAUST 0      /* l'échappement et ses détonations */
#define REVFORGE_MIX_INTAKE 1       /* l'air aspiré, le carburateur */
#define REVFORGE_MIX_TURBO 2        /* turbo, décharge, compresseur mécanique */
#define REVFORGE_MIX_ENGINE 3       /* le bloc, la distribution, l'injection, le démarreur ; un moteur électrique */
#define REVFORGE_MIX_TRANSMISSION 4 /* la boîte */
#define REVFORGE_MIX_TYRES 5        /* les roues et le sol : roulement, cri, vibreurs, gravier, suspension */
#define REVFORGE_MIX_WIND 6         /* le vent */
#define REVFORGE_MIX_PARTS 7
/**
 * Le gain d'une famille (`REVFORGE_MIX_*`), de 0 à 4, en fondu de 50 ms ; agit de n'importe quel fil. 1, le défaut : le son du modèle, au bit
 * près. Toute autre valeur est un goût : le niveau n'est alors plus physique. Il vaut aussi pour les pistes sèches (`revforge_sound_render_sources`).
 */
REVFORGE_API void revforge_sound_set_mix(revforge_sound* sound, int32_t part, float gain);
/**
 * La perspective, de 0 à 1 ; agit de n'importe quel fil. La sortie resserre l'écart entre un ralenti et un plein gaz, qu'un haut-parleur ne rend
 * pas. À 0, le défaut, elle resserre ce que la tête entend : une caméra qui s'éloigne ne s'entend presque pas. À 1, ce que fait la voiture : la
 * distance, le côté et la caisse s'entendent en entier, et baisser une famille (`revforge_sound_set_mix`) ne remonte pas les autres. Un jeu, où
 * la caméra bouge et où plusieurs voitures se mêlent, prend 0,7 à 1.
 */
REVFORGE_API void revforge_sound_set_perspective(revforge_sound* sound, float share);
/* Ce que le calcul d'un son détaille (`revforge_sound_set_detail`), du plus cher au moins cher. */
#define REVFORGE_DETAIL_FULL 0    /* tout, à la fréquence demandée : le son du modèle, au bit près */
#define REVFORGE_DETAIL_REDUCED 1 /* les mêmes causes, calculées à la moitié de la fréquence : rien au-dessus de 11 kHz environ, moitié moins de calcul */
#define REVFORGE_DETAIL_DISTANT 2 /* pour une voiture qui n'est pas celle qu'on conduit : en plus, ses sources regroupées et un seul pneu pour quatre */
#define REVFORGE_DETAILS 3
/**
 * Le détail du calcul (`REVFORGE_DETAIL_*`), pour un appareil qui peine ou une voiture lointaine ; agit de n'importe quel fil. Le passage se fait en fondu,
 * moteur en phase : les deux calculs tournent ensemble une demi-seconde. Le premier passage sous `REVFORGE_DETAIL_FULL` alloue, dans le fil appelant ;
 * le rendu, jamais. Hors de portée, sans effet.
 */
REVFORGE_API void revforge_sound_set_detail(revforge_sound* sound, int32_t detail);
/** `REVFORGE_LISTENER_*` : une position toute prête, rejointe en glissant. */
REVFORGE_API void revforge_sound_set_listener(revforge_sound* sound, int32_t listener);

/**
 * L'écoute d'un jeu, dans le repère de la voiture : une caméra du monde s'y ramène par l'inverse de la pose de la voiture.
 * L'appelant met `size` à `sizeof(revforge_listener_pose)`. Une voix (`revforge_sound_create`) entend le Doppler jusqu'à 225 m, le son d'une
 * voiture (`revforge_car_sound`) jusqu'à 110.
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
    /**
     * La date de cette place (s, au-dessus de zéro) : l'instant de ce que montre l'image, sur une horloge du jeu qui avance à la vitesse du temps.
     * Les images et le fil du son ne sont jamais réguliers : sans date, la note du Doppler tremble. Avec elle, le son garde les places reçues et suit
     * leur trajet à sa propre horloge, quelques dizaines de millisecondes derrière ; `seconds` ne dit plus que s'il y a un saut (0). Une date déjà
     * donnée est ignorée. 0, ou un `size` d'avant ce champ : sans date.
     */
    double time;
} revforge_listener_pose;

REVFORGE_API void revforge_sound_set_listener_pose(revforge_sound* sound, const revforge_listener_pose* pose);

/** Fil audio : `frames` échantillons dans les tampons de l'appelant. `right` NULL : un seul canal. N'alloue rien. */
REVFORGE_API void revforge_sound_render(revforge_sound* sound, float* left, float* right, int32_t frames);
/**
 * Le même rendu, au bit près, et en plus ce que la voiture envoie tout autour d'elle : un canal, toutes ses sources à 1 m, au gain de la sortie, sans
 * l'ombre de la caisse ni la distance, mais au Doppler de ce point d'écoute. C'est ce que reçoivent les parois d'un tunnel, à donner à la réverbération du
 * jeu : nourrie du son déjà entendu, elle perdrait ce que la caisse cache, une détonation à l'arrière quand la caméra est devant. Les trois tampons sont
 * obligatoires.
 */
REVFORGE_API void revforge_sound_render_around(revforge_sound* sound, float* left, float* right, float* around, int32_t frames);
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
 * Le nombre de détonations à l'échappement depuis le début, et la force de la dernière (0 à 1 ; `force` NULL : pas lue) : de
 * quoi faire jaillir une flamme quand le son, lui, détone. Se lit de partout ; mis à jour par chaque
 * rendu (sans rendu, pas de détonation).
 */
REVFORGE_API uint32_t revforge_sound_pops(const revforge_sound* sound, float* force);
/**
 * Le gain qui mène des pascals à la sortie numérique pour un niveau entendu de `heard_dba`, à volume 1 : celui que le son
 * applique lui-même à sa sortie. Pour les pistes sèches, à appliquer après la spatialisation du jeu.
 */
REVFORGE_API float revforge_tone_gain(float heard_dba);

/* ── Le groupe motopropulseur sur les roues d'un hôte (étape 2) ─────────────────────────────────────────────────────────────
 *
 * Le moteur physique du jeu garde la caisse (un solide, avec ses collisions) ; Revforge prend tout ce qui tourne et touche la route :
 * moteur, turbo, embrayage, boîte, différentiels, les quatre roues et leurs freins. Voir « Les roues d'un hôte » dans docs/modele.md.
 *
 * Une fois : `revforge_car_set_wheels(car, REVFORGE_WHEEL_LINK_TYRE)` (les pneus de Revforge, roue par roue) ou `…_TORQUE` (les pneus
 * de l'hôte, qui donne la réaction du sol). Puis, à chaque pas de l'hôte, avant son propre pas physique : `revforge_car_step_wheels`
 * avec sa caisse et le sol sous chaque roue ; il applique dans ce même pas la force lue par `revforge_car_wheel_torques`. Revforge
 * avance par sous-pas fixes de 1 ms, avec une copie de la caisse en long : le pas de l'hôte peut aller de 1/60 à 1/240 s.
 * Les vitesses sont positives en marche avant ; un couple de réaction ou de frein, positif quand il retient la marche avant.
 */

#define REVFORGE_WHEEL_LINK_TYRE 0   /* le pneu de Revforge : l'hôte donne la charge et la vitesse de chaque contact */
#define REVFORGE_WHEEL_LINK_TORQUE 1 /* les pneus de l'hôte : il donne aussi le couple que le sol oppose à chaque roue */

/** Ce que l'hôte donne d'une roue, à chacun de ses pas (tenu pendant les sous-pas). */
typedef struct revforge_host_wheel {
    double load_n;              /* la charge normale sur le pneu, report de charge compris (N) */
    double contact_ms;          /* la vitesse du point de contact le long de la roue (m/s, positive en avant) */
    double surface_grip;        /* l'adhérence du revêtement, en part du sec : 1 sur route sèche */
    double lateral_ms;          /* réservé : la vitesse latérale du contact, lue nulle part (le véhicule a son pneu combiné) */
    double reaction_nm;         /* TORQUE : le couple que le sol oppose à la roue (N·m, positif : il retient la marche avant) */
    double reaction_nm_per_rad; /* TORQUE, facultatif : sa pente selon la vitesse de la roue (N·m·s/rad, ≥ 0) ; 0 : tenu constant */
    double reaction_max_nm;     /* TORQUE, facultatif : ce que le pneu peut donner au plus, μ·N·r (N·m) ; 0 : sans borne */
} revforge_host_wheel;

/** Un pas de l'hôte. L'appelant met `size` à `sizeof(revforge_wheels_step)`. */
typedef struct revforge_wheels_step {
    uint32_t size;
    uint32_t flags;             /* REVFORGE_CONTROL_* */
    double dt;                  /* le pas de l'hôte (s) */
    double body_mass_kg;        /* la masse de sa caisse, que la copie oppose aux pneus ; 0 : pas de copie */
    double body_speed_ms;       /* sa vitesse le long de la voiture (m/s, positive en avant) */
    double body_gravity_ms2;    /* la gravité le long de la voiture (−g·sin θ en montée) : la copie en a besoin, l'hôte l'applique seul */
    float throttle;             /* accélérateur, 0 à 1 */
    float brake;                /* frein, 0 à 1 : pied au fond, les roues se bloquent (pas d'ABS à cette étape) */
    float handbrake;            /* frein à main, 0 à 1, sur l'arrière */
    float reserved;
    revforge_host_wheel wheels[REVFORGE_WHEELS];
} revforge_wheels_step;

/** Ce que Revforge rend d'une roue, à la fin du pas de l'hôte. */
typedef struct revforge_wheel_torque {
    double force_n;    /* la force longitudinale du pneu sur la caisse (N, positive en avant), moyennée sur le pas */
    double omega;      /* la vitesse de rotation de la roue (rad/s, positive en marche avant), au dernier sous-pas */
    double slip_ratio; /* κ (SAE J670) du dernier sous-pas */
    double drive_nm;   /* couple de la transmission sur la roue (N·m), moyenné */
    double brake_nm;   /* couple des freins (N·m, positif : il retient la marche avant), moyenné */
} revforge_wheel_torque;

/** L'appelant met `size` à `sizeof(revforge_wheel_torques)`. */
typedef struct revforge_wheel_torques {
    uint32_t size;
    uint32_t reserved;
    double body_force_n;  /* la force longitudinale moyenne des quatre pneus sur la caisse (N), gravité exclue : à appliquer */
    double body_speed_ms; /* la vitesse de la copie en fin de pas (m/s) : l'hôte y voit s'il s'en est écarté */
    revforge_wheel_torque wheels[REVFORGE_WHEELS];
} revforge_wheel_torques;

/**
 * Branche les roues d'un hôte (`REVFORGE_WHEEL_LINK_*`) : le conducteur devient `REVFORGE_DRIVER_EXTERNAL_WHEELS`, les roues partent à
 * la vitesse que la voiture avait, et seul `revforge_car_step_wheels` fait avancer la physique. Un autre conducteur les débranche.
 */
REVFORGE_API int32_t revforge_car_set_wheels(revforge_car* car, int32_t link);
/** Un pas de l'hôte, avant son propre pas physique. `REVFORGE_ERROR_STATE` sans roues branchées. */
REVFORGE_API int32_t revforge_car_step_wheels(revforge_car* car, const revforge_wheels_step* step);
/** Ce que le dernier pas rend : la force à appliquer à la caisse, et chaque roue. */
REVFORGE_API int32_t revforge_car_wheel_torques(const revforge_car* car, revforge_wheel_torques* out);
/** `REVFORGE_SELECTOR_*` : le levier d'une automatique ou d'une électrique. Une manuelle passe par `revforge_car_shift`. */
REVFORGE_API void revforge_car_set_selector(revforge_car* car, int32_t selector);

/* ── Le véhicule (étape 3) ───────────────────────────────────────────────────────────────────────────────────────────────
 *
 * Le jeu garde la caisse suspendue, un solide à six degrés de liberté ; Revforge tout le reste : le groupe de l'étape 2, et les quatre
 * roues avec leur débattement, leurs pneus (TMeasy, en glissement combiné), leur suspension, leurs freins, la direction, l'ABS,
 * l'antipatinage, l'ESP et l'air. Voir « La dynamique du véhicule » dans docs/modele.md, et docs/integration.md pour un exemple.
 *
 * Repères : le monde est celui de l'hôte, z vers le haut (il convertit ses axes) ; la caisse, l'ISO 8855 (x vers l'avant, y vers la
 * gauche, z vers le haut), l'origine au centre de gravité de la caisse suspendue. Le son, lui, place tout dans le repère de la voiture
 * (au sol, au milieu de sa longueur) : `revforge_vehicle_mount.acoustic_offset` passe de l'un à l'autre.
 *
 * Au montage : `revforge_vehicle_get_mount` (masse et inerties de la caisse suspendue, attaches et rayons), puis `revforge_vehicle_place`.
 * À chaque pas de l'hôte, avant son pas physique : `revforge_vehicle_step` (sa caisse, le sol sous chaque roue, les commandes), puis il
 * applique `force` et `torque` de `revforge_vehicle_get_output`, avec sa propre gravité. Sans moteur physique, le châssis de référence
 * (`revforge_vehicle_step_alone`) roule seul sur un `revforge_terrain`. Le son : `revforge_sound_push_vehicle`, ou les octets
 * (`revforge_vehicle_sound_frame`, `revforge_vehicle_sound_setup`) pour un son dans un autre module. Tous les appels d'un véhicule
 * depuis un même fil ; rien n'alloue pendant un pas.
 */

typedef struct revforge_vehicle revforge_vehicle;
typedef struct revforge_terrain revforge_terrain;

/** Les carrosseries (le châssis en dépend : voies, suspensions, pneus, freins) ; `REVFORGE_BODY_CAR` : celle de la voiture. */
#define REVFORGE_BODY_CAR (-1)
#define REVFORGE_BODY_CITY 0
#define REVFORGE_BODY_COMPACT 1
#define REVFORGE_BODY_COUPE 2
#define REVFORGE_BODY_SUPERCAR 3
#define REVFORGE_BODY_VAN 4
#define REVFORGE_BODY_RETRO 5
/* Une moto, que son pilote tient en équilibre, et une monoplace. La moto ne va que sous un moteur de moto (un préréglage dont c'est la carrosserie), et
   un tel moteur ne va que sous une moto. */
#define REVFORGE_BODY_MOTORCYCLE 6
#define REVFORGE_BODY_FORMULA 7
#define REVFORGE_BODY_SCOOTER 8
#define REVFORGE_BODY_SEDAN 9

/** Les pneus (λ_μ : 1 ; 1,12 ; 1,18 ; 1,30 ; 1,70 en long seulement) ; `REVFORGE_TYRE_BODY` : ceux du fichier JSON (`tyre`), sinon de la carrosserie. */
#define REVFORGE_TYRE_BODY (-1)
#define REVFORGE_TYRE_TOURING 0
#define REVFORGE_TYRE_SUMMER 1
#define REVFORGE_TYRE_SPORT 2
#define REVFORGE_TYRE_SEMISLICK 3
#define REVFORGE_TYRE_DRAG 4
#define REVFORGE_TYRE_SLICK 5

/** Les aides, chacune désactivable (`revforge_vehicle_set_aids`), et ce qu'elles font (`revforge_vehicle_output.aids_active`). */
#define REVFORGE_AID_ABS 0x1u
#define REVFORGE_AID_TRACTION 0x2u   /* l'antipatinage par les freins (celui du moteur est un réglage du calculateur, `tractionControl`) */
#define REVFORGE_AID_STABILITY 0x4u  /* l'ESP */
#define REVFORGE_AIDS_ALL 0x7u

/** Un solide, à son centre de gravité : position (m), orientation (quaternion w, x, y, z, de la caisse vers le monde), vitesses (monde). */
typedef struct revforge_body_state {
    double position[3];
    double orientation[4];
    double velocity[3];          /* m/s */
    double angular_velocity[3];  /* rad/s */
} revforge_body_state;

/** Ce qu'il faut au montage. L'appelant met `size` à `sizeof(revforge_vehicle_mount)`. */
typedef struct revforge_vehicle_mount {
    uint32_t size;
    int32_t body;                /* REVFORGE_BODY_* */
    int32_t tyre;                /* REVFORGE_TYRE_* */
    int32_t gears;               /* rapports de marche avant */
    double sprung_mass_kg;       /* la masse du solide de l'hôte : la caisse suspendue */
    double inertia[3];           /* son tenseur d'inertie, diagonal, repère de la caisse : roulis, tangage, lacet (kg·m²) */
    double mass_kg;              /* la voiture entière */
    double attachment[REVFORGE_WHEELS][3]; /* le point d'attache de chaque roue, repère de la caisse : d'où partent les rayons */
    double suspension_axis[3];   /* l'axe des rayons, repère de la caisse (vers le bas) */
    double ray_length_m;         /* ce que les rayons doivent couvrir depuis l'attache */
    double ride_height_m;        /* sur sol plan, la hauteur d'équilibre du centre de gravité suspendu */
    double wheelbase_m;
    double axle_x_m[2];          /* avant, arrière : position de l'essieu depuis le centre de gravité suspendu (m, positive en avant) */
    double half_track_m[2];
    double tyre_radius_m[2];     /* rayon libre */
    double bump_travel_m[2];     /* débattements depuis l'équilibre : en compression… */
    double rebound_travel_m[2];  /* …et en détente */
    double max_steer_rad;        /* braquage maximal d'une roue */
    double steering_ratio;       /* démultiplication volant / roue */
    double acoustic_offset[3];   /* repère de la caisse → repère de la voiture du son : à ajouter */
    double body_length_m;        /* les dimensions de la carrosserie */
    double body_width_m;
    double body_height_m;
    double seat[3];              /* la tête du conducteur, repère de la voiture du son */
} revforge_vehicle_mount;

/** Le sol sous une roue, tel que l'hôte l'a trouvé (un rayon, ou mieux le balayage d'une sphère, le long de l'axe de suspension). */
typedef struct revforge_ground_contact {
    int32_t hit;          /* 0 : la roue est en l'air */
    int32_t surface;      /* REVFORGE_GROUND_* */
    double distance_m;    /* le long de l'axe, depuis l'attache : pour l'affichage, Revforge lit le plan */
    double point[3];      /* le plan du sol pendant ce pas : un point (monde)… */
    double normal[3];     /* …et sa normale, vers le haut */
    double velocity[3];   /* vitesse du sol au contact (une plateforme) ; zéro d'ordinaire */
    double grip;          /* un facteur d'adhérence que l'hôte ajoute au revêtement ; 0 ou 1 : rien */
} revforge_ground_contact;

/** Les commandes. Le levier et les rapports passent par `revforge_vehicle_set_selector` et `revforge_vehicle_shift`. */
typedef struct revforge_vehicle_controls {
    double steering_wheel_rad; /* l'angle du volant, positif à gauche (`revforge_vehicle_assist_steering` pour une manette) ; une moto : l'inclinaison demandée (rad) */
    double throttle;           /* 0 à 1 */
    double brake;              /* 0 à 1 */
    double handbrake;          /* 0 à 1 */
    uint32_t flags;            /* REVFORGE_CONTROL_* */
    uint32_t reserved;
} revforge_vehicle_controls;

/** Un pas de l'hôte. L'appelant met `size` à `sizeof(revforge_vehicle_input)`. */
typedef struct revforge_vehicle_input {
    uint32_t size;
    uint32_t reserved;
    double dt;                     /* le pas de l'hôte (s) */
    revforge_body_state body;      /* sa caisse au début de son pas */
    double gravity[3];             /* m/s², monde : la copie l'applique, l'hôte l'applique seul à sa caisse ; nulle : (0, 0, −9,81) */
    double wind[3];                /* m/s, monde ; facultatif */
    revforge_vehicle_controls controls;
    revforge_ground_contact ground[REVFORGE_WHEELS];
} revforge_vehicle_input;

/** Une roue : forces moyennées sur le pas ; le reste, au dernier sous-pas. */
typedef struct revforge_wheel_state {
    double force[3];          /* la force que ce coin applique à la caisse (N, monde)… */
    double point[3];          /* …et son point d'application, le contact (m, monde) */
    double center[3];         /* le centre de la roue, repère de la caisse (débattement compris) */
    double spin_angle;        /* angle de rotation (rad, de 0 à 2π) */
    double omega;             /* vitesse de rotation (rad/s) */
    double steer;             /* braquage (rad, positif à gauche), élasticités comprises */
    double camber;            /* carrossage (rad) */
    double slip_ratio;        /* κ (SAE J670) */
    double slip_angle;        /* α (rad, positif quand le contact glisse vers la droite de la roue) */
    double slip_speed_x;      /* vitesse de glissement dans l'aire de contact, en long (r·Ω − v_x)… */
    double slip_speed_y;      /* …et en travers (−v_y) (m/s) */
    double load_n;            /* charge normale (N) */
    double tyre_force_x;      /* forces du pneu dans son repère (N) */
    double tyre_force_y;
    double peak_force_x;      /* ce que le pneu peut donner au plus en long et en travers, à cette charge et sur ce sol (N) */
    double peak_force_y;
    double align_nm;          /* moment d'autoalignement (N·m) */
    double grip_used;         /* part de l'adhérence utilisée : 1 au sommet */
    double travel_m;          /* débattement depuis l'équilibre (m, positif en compression) */
    double travel_ms;         /* sa vitesse (m/s) */
    double bump_stop_n;       /* force des butées (N, positive en compression) */
    double relief_m;          /* la hauteur du relief du revêtement sous la roue (m) */
    double drive_nm;          /* couple de la transmission (N·m), moyenné */
    double brake_nm;          /* couple des freins (N·m), moyenné */
    double brake_pressure;    /* pression de frein, 0 à 1, après l'ABS et l'ESP */
    int32_t contact;          /* 0 : en l'air */
    int32_t surface;          /* REVFORGE_GROUND_* */
    int32_t abs_active;
    int32_t reserved;
} revforge_wheel_state;

/** Ce que dit `revforge_rider_state.flags`. */
#define REVFORGE_RIDER_ABOARD 0x1u    /* c'est une moto, et il la tient */
#define REVFORGE_RIDER_FALLEN 0x2u    /* il est tombé : plus rien ne la tient, jusqu'à `revforge_vehicle_place` */
#define REVFORGE_RIDER_WHEELIE 0x4u   /* l'aide `REVFORGE_AID_STABILITY` retient la roue avant… */
#define REVFORGE_RIDER_STOPPIE 0x8u   /* …ou l'arrière, au freinage */

/** Le pilote d'une moto, et comment elle se tient : pour la dessiner, pour la caméra. Angles et décalages positifs à gauche. */
typedef struct revforge_rider_state {
    double lean;            /* l'inclinaison de la moto, depuis la verticale (rad)… */
    double lean_target;     /* …celle qu'il cherche… */
    double lean_limit;      /* …et la plus grande qu'il se permet : l'adhérence du moment, le repose-pied */
    double pitch;           /* son assiette, depuis la route (rad, positive roue avant levée) */
    double bar_angle;       /* l'angle du guidon (rad) */
    double bar_nm;          /* le couple qu'il y met (N·m) : pour partir à gauche, il pousse d'abord à droite */
    double lateral_m;       /* où est son buste, en travers (m)… */
    double forward_m;       /* …et en long (m, positif vers l'avant) */
    double tuck;            /* couché sur le réservoir : 0 à 1 */
    double foot;            /* un pied à terre : +1 le gauche, −1 le droit, 0 les deux sur les repose-pieds */
    uint32_t flags;         /* REVFORGE_RIDER_* */
    uint32_t reserved;
} revforge_rider_state;

/** Ce que rend un pas. L'appelant met `size` à `sizeof(revforge_vehicle_output)`. */
typedef struct revforge_vehicle_output {
    uint32_t size;
    uint32_t aids_active;          /* REVFORGE_AID_* : ce que les aides font en ce moment */
    double time_s;                 /* le temps de la physique depuis la création */
    double force[3];               /* force moyenne sur le pas, au centre de gravité suspendu (N, monde), gravité exclue : à appliquer */
    double torque[3];              /* couple moyen autour de lui (N·m, monde) : à appliquer */
    revforge_body_state body;      /* la copie en fin de pas (le châssis de référence : la voiture elle-même) */
    double acceleration[3];        /* l'accélération de la caisse au dernier sous-pas (m/s², monde) */
    double steering_torque_nm;     /* le couple que la route renvoie au volant (N·m, positif à gauche), assistance déduite */
    double yaw_target;             /* le lacet de consigne de l'ESP (rad/s) */
    double sideslip;               /* l'angle de dérive au centre de gravité (rad) */
    double steering_wheel_rad;     /* l'angle du volant du dernier pas */
    revforge_wheel_state wheels[REVFORGE_WHEELS]; /* une moto : ses deux roues sont l'avant et l'arrière gauches ; les droites les suivent, sans charge */
    revforge_rider_state rider;    /* une moto : son pilote ; des zéros sur une voiture */
} revforge_vehicle_output;

/**
 * Un véhicule d'un préréglage compilé, ou d'un fichier JSON (qui peut aussi dire `tyre`, `abs`, `tcs`, `esp`) : posé à l'arrêt sur
 * sol plan, à l'origine, moteur au ralenti, ses aides en marche. `body` : `REVFORGE_BODY_*` (la carrosserie change aussi le son de la
 * voiture) ; `tyre` : `REVFORGE_TYRE_*`. Il n'a pas de son : voir `revforge_sound_push_vehicle`. NULL en cas d'erreur, décrite dans `error`.
 */
REVFORGE_API revforge_vehicle* revforge_vehicle_create(const char* preset_id, int32_t body, int32_t tyre, revforge_error* error);
REVFORGE_API revforge_vehicle* revforge_vehicle_create_json(const char* json, size_t length, int32_t body, int32_t tyre, revforge_error* error);
/** Une autre voiture sous la même poignée, posée à l'arrêt où était la caisse ; le temps continue, `revforge_vehicle_generation` change. */
REVFORGE_API int32_t revforge_vehicle_configure(revforge_vehicle* vehicle, const char* preset_id, int32_t body, int32_t tyre, revforge_error* error);
REVFORGE_API int32_t revforge_vehicle_configure_json(revforge_vehicle* vehicle, const char* json, size_t length, int32_t body, int32_t tyre, revforge_error* error);
REVFORGE_API void revforge_vehicle_destroy(revforge_vehicle* vehicle);
/** Change à chaque configuration : de quoi savoir qu'il faut renvoyer `revforge_vehicle_sound_setup` au son de l'autre fil. */
REVFORGE_API uint32_t revforge_vehicle_generation(const revforge_vehicle* vehicle);
REVFORGE_API int32_t revforge_vehicle_get_mount(const revforge_vehicle* vehicle, revforge_vehicle_mount* mount);

/** `REVFORGE_AID_*` : celles qui sont en marche. */
REVFORGE_API void revforge_vehicle_set_aids(revforge_vehicle* vehicle, uint32_t aids);
REVFORGE_API uint32_t revforge_vehicle_aids(const revforge_vehicle* vehicle);
/**
 * Les aides de la manette et du clavier, hors de la physique : la commande demande un virage (une accélération latérale), l'aide trouve
 * le braquage qui le donne à cette vitesse, borné par la dérive des roues avant, et contre-braque quand l'arrière part.
 * `revforge_vehicle_assist_steering` rend l'angle de volant (rad) pour une position de stick de −1 à 1 (positive à gauche) ;
 * `revforge_vehicle_assist_keys`, pour des touches (−1 droite, 0, 1 gauche) : une pression brève corrige, une touche tenue tourne de plus
 * en plus, jusqu'à la limite. L'une ou l'autre, une fois par pas de `dt` secondes ; coupées (`enabled` 0, pour un volant), la
 * commande va droit au bout de course.
 *
 * Sur une moto, les deux rendent une inclinaison (rad), à passer telle quelle dans `steering_wheel_rad` : le pilote fait le reste, au guidon.
 */
REVFORGE_API void revforge_vehicle_set_steering_assist(revforge_vehicle* vehicle, int32_t enabled);
REVFORGE_API double revforge_vehicle_assist_steering(revforge_vehicle* vehicle, double input, double dt);
REVFORGE_API double revforge_vehicle_assist_keys(revforge_vehicle* vehicle, double key, double dt);
/**
 * Le poids du pilote d'une moto, de −1 (jeté sur l'avant) à 1 (tiré en arrière), 0 au défaut : en arrière, gaz ouverts, l'aide laisse la roue avant se
 * lever, puis la tient en l'air ; en avant, elle la garde au sol, et laisse l'arrière se lever au freinage. Sans effet sur une voiture.
 */
REVFORGE_API void revforge_vehicle_set_rider_shift(revforge_vehicle* vehicle, double shift);

/** Pose la caisse à cet état, suspensions à l'équilibre, roues et moteur embrayé à sa vitesse, pneus détendus : elle peut apparaître en roulant, et se remettre en place. */
REVFORGE_API int32_t revforge_vehicle_place(revforge_vehicle* vehicle, const revforge_body_state* body);
/** Un pas de l'hôte, avant son propre pas physique : il applique ensuite `force` et `torque` dans ce même pas. */
REVFORGE_API int32_t revforge_vehicle_step(revforge_vehicle* vehicle, const revforge_vehicle_input* input);
/** Le châssis de référence : la caisse livrée à elle-même, sur ce sol, sondé à chaque milliseconde. `controls` NULL : rien. */
REVFORGE_API int32_t revforge_vehicle_step_alone(revforge_vehicle* vehicle, double dt, const revforge_vehicle_controls* controls, const revforge_terrain* terrain);
REVFORGE_API int32_t revforge_vehicle_get_output(const revforge_vehicle* vehicle, revforge_vehicle_output* output);
/** Le moteur, la boîte, la consommation : comme une voiture (`car_speed_ms` signée, `level_dba` 0). */
REVFORGE_API int32_t revforge_vehicle_get_car_state(const revforge_vehicle* vehicle, revforge_car_state* state);

/* Le moteur et la boîte, comme ceux d'une voiture. */
REVFORGE_API void revforge_vehicle_crank(revforge_vehicle* vehicle);
REVFORGE_API void revforge_vehicle_release_key(revforge_vehicle* vehicle);
/** `REVFORGE_TRANSMISSION_*`. */
REVFORGE_API void revforge_vehicle_set_transmission(revforge_vehicle* vehicle, int32_t transmission);
/** Manuelle : +1 monte, −1 descend ; sous le point mort, la marche arrière, presque arrêté. */
REVFORGE_API void revforge_vehicle_shift(revforge_vehicle* vehicle, int32_t direction);
/** Comme `revforge_car_select_gear` : le levier d'une grille en H. */
REVFORGE_API void revforge_vehicle_select_gear(revforge_vehicle* vehicle, int32_t gear);
/** `REVFORGE_SELECTOR_*`, pour une automatique ou une électrique. */
REVFORGE_API void revforge_vehicle_set_selector(revforge_vehicle* vehicle, int32_t selector);
/**
 * Jusqu'à quelle vitesse (m/s) la boîte accepte un rapport qui va contre la marche : la marche arrière en avançant, la marche avant en reculant. 0,7 par
 * défaut, presque arrêté. Au-delà, l'embrayage tire les roues motrices à contresens : de quoi faire un demi-tour en marche arrière.
 */
REVFORGE_API void revforge_vehicle_set_counter_engage(revforge_vehicle* vehicle, float metres_per_second);
/** La pédale d'embrayage, 0 relâchée à 1 enfoncée : manuelle sans assistance. */
REVFORGE_API void revforge_vehicle_set_clutch(revforge_vehicle* vehicle, float pedal);
REVFORGE_API void revforge_vehicle_set_clutch_assist(revforge_vehicle* vehicle, int32_t assisted);
/** Comme `revforge_car_set_clutch_foot` : l'embrayage tout au pied. */
REVFORGE_API void revforge_vehicle_set_clutch_foot(revforge_vehicle* vehicle, int32_t foot);
/** `REVFORGE_SHIFT_*`. */
REVFORGE_API void revforge_vehicle_set_shift_mode(revforge_vehicle* vehicle, int32_t mode);

/* Le son du véhicule : l'état du moteur, de la boîte et des quatre roues (sons du châssis), à passer au son après chaque pas. */
/** L'état du son à l'instant, en octets (`revforge_sound_push_frame`) : 0 si `capacity` est trop petite. */
REVFORGE_API size_t revforge_vehicle_sound_frame(const revforge_vehicle* vehicle, void* out, size_t capacity);
/** La configuration du son, en octets (`revforge_sound_push_setup`) : à renvoyer quand `revforge_vehicle_generation` change. */
REVFORGE_API size_t revforge_vehicle_sound_setup(const revforge_vehicle* vehicle, void* out, size_t capacity);
/** Depuis le fil du véhicule : son état, et sa configuration s'il a changé (ou si c'est un autre véhicule) depuis le dernier envoi. */
REVFORGE_API int32_t revforge_sound_push_vehicle(revforge_sound* sound, const revforge_vehicle* vehicle);

/* Les sols du châssis de référence (et de qui veut y lancer ses rayons) : un plan, ou une carte de hauteurs, avec des bandes. */
/** Un plan incliné le long de x (pente en %), d'un revêtement `REVFORGE_GROUND_*`. */
REVFORGE_API revforge_terrain* revforge_terrain_create_flat(double grade_percent, int32_t surface, revforge_error* error);
/**
 * Une carte de hauteurs de `nx` × `ny` points au pas `cell_m`, le premier en (`origin_x`, `origin_y`), interpolée bilinéairement ; toute
 * à zéro jusqu'à `revforge_terrain_set_heights`. Hors de la carte, le sol est à z = 0, du même revêtement.
 */
REVFORGE_API revforge_terrain* revforge_terrain_create_heights(int32_t nx, int32_t ny, double cell_m, double origin_x, double origin_y, int32_t surface, revforge_error* error);
/** Les hauteurs (m), ligne par ligne : `heights[iy * nx + ix]`, `count` = nx × ny. */
REVFORGE_API int32_t revforge_terrain_set_heights(revforge_terrain* terrain, const double* heights, int32_t count);
/** Une bande d'un autre revêtement, de x0 à x1 et de y0 à y1 (m) ; la dernière posée l'emporte. 32 au plus. */
REVFORGE_API int32_t revforge_terrain_add_patch(revforge_terrain* terrain, double x0, double x1, double y0, double y1, int32_t surface);
/** La hauteur du sol à la verticale de ce point (m). */
REVFORGE_API double revforge_terrain_height(const revforge_terrain* terrain, double x, double y);
/** Le revêtement sous ce point (`REVFORGE_GROUND_*`). */
REVFORGE_API int32_t revforge_terrain_surface(const revforge_terrain* terrain, double x, double y);
/** Un rayon depuis `origin`, le long de `direction` (unitaire), jusqu'à `reach` : ce que ferait le moteur physique d'un jeu. */
REVFORGE_API int32_t revforge_terrain_probe(const revforge_terrain* terrain, const double origin[3], const double direction[3], double reach, revforge_ground_contact* out);
REVFORGE_API void revforge_terrain_destroy(revforge_terrain* terrain);


#ifdef __cplusplus
}
#endif

#endif /* REVFORGE_H */
