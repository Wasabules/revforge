# Revforge dans un jeu

*[English version](integration.md)*

Revforge simule une voiture et le son de son moteur. Cette page s'adresse à qui veut la mettre dans un jeu : les briques, les
fils, l'écoute, les pistes sèches pour un spatialiseur à soi, le format des voitures, ce que cela coûte, et ses limites.

L'interface est en C (`core/include/revforge.h`), stable d'une version de l'ABI à la suivante ; elle existe aussi en module
WebAssembly et en paquet npm (`packages/revforge`). Les classes C++ qu'elle enveloppe (`revforge/car.hpp`, `engine_sound.hpp`,
`driving_model.hpp`) sont installées aussi, sans promesse de stabilité.

## Les briques

Le principe : dans un jeu, le moteur physique du jeu garde la caisse (un solide), et Revforge prend tout ce qui tourne et
touche la route. La physique tourne dans le fil du jeu, le son seul dans le fil audio. Trois briques, utilisables séparément :

| Brique | Ce qu'elle fait | Où en est-elle |
| --- | --- | --- |
| **Son** | Pour un jeu qui a déjà sa physique de voiture : régime, charge, papillon, rapport, turbo, coupure → audio. | `revforge_sound` + `revforge_sound_set_input` |
| **Groupe motopropulseur** | Moteur, turbo, embrayage, boîte, différentiel, couplés à des roues tenues par le jeu. | Étape 2 : noms réservés dans `revforge.h` |
| **Véhicule** | Pneus à efforts combinés, suspension, direction, freins. | Étape 3 : préfixe `revforge_vehicle_` réservé |

Jusqu'à l'étape 2, `revforge_car` est la voiture entière du site : moteur, turbo, embrayage, boîte, pneus, une route droite, et
son son. Un jeu peut la conduire aux pédales et lire son état ; sa vitesse est celle de sa propre route droite.

### Le contrat de couplage prévu (étape 2)

À chaque pas du jeu, dans son fil : le jeu donne la vitesse angulaire de chaque roue motrice (rad/s) et sa charge verticale (N) ;
Revforge avance son pas fixe interne (1 ms) et rend le couple moteur à chaque moyeu (N·m), que le jeu applique à ses roues.
Réservés : `revforge_car_set_wheels`, `revforge_car_wheel_torques`, `REVFORGE_DRIVER_EXTERNAL_WHEELS` (8), et les champs qui
s'ajouteront à la fin de `revforge_car_state`.

## Construire et lier

**En natif, avec CMake.** Construire et installer, puis trouver le paquet :

```bash
cmake -S . -B build -G Ninja && cmake --build build
cmake --install build --prefix /opt/revforge
cmake -S examples/cpp -B build-example -DCMAKE_PREFIX_PATH=/opt/revforge && cmake --build build-example
./build-example/minimal voiture.wav hot_hatch_na
```

```cmake
find_package(revforge 0.1 REQUIRED)
target_link_libraries(mon_jeu PRIVATE revforge::revforge)
```

La bibliothèque est statique, en C++20, sans exception dans son interface et sans dépendance. Elle est compilée avec
`-ffp-contract=off -fno-fast-math` (transmis à qui l'utilise) : le même son au bit près sur toutes les plateformes.

**En WebAssembly, avec npm.** `packages/revforge/build.sh` (Emscripten) construit `revforge.wasm` dans le paquet ; `npm test`
lance ses essais sous node. Le paquet est préparé, marqué `private`, et pas publié.

```js
import { loadRevforge, createRevforgeNode } from 'revforge';
const revforge = await loadRevforge();                 // revforge.wasm à côté de index.js
const car = revforge.createCar({ preset: 'hot_hatch_turbo', sampleRate: 48000 });
```

Deux exemples : `examples/cpp/minimal.cpp` (une voiture qui démarre, monte en régime et roule, dans un WAV) et `examples/web`
(`index.html` : une voiture conduite au clavier, tout dans l'AudioWorklet comme le site ; `decoupled.html` : la physique dans la
page, le son dans le worklet, et une caméra de bord de piste). Les ouvrir par un serveur local depuis la racine du dépôt, par
exemple `python3 -m http.server` puis `http://localhost:8000/examples/web/`, après `packages/revforge/build.sh`. Une fois
poussé, le flux `Site` les publie sous `example/`.

## Les versions

`REVFORGE_VERSION` et `REVFORGE_ABI_VERSION` sont dans l'en-tête ; `revforge_version()` et `revforge_abi_version()` disent
celles de la bibliothèque chargée. L'ABI change quand une signature, une structure publique ou le format des octets change d'une
façon qu'un programme compilé avant ne supporte pas. Une structure qui commence par `size` grandit sans changer l'ABI :
l'appelant met `size` à son propre `sizeof`, et la bibliothèque ne lit et n'écrit que cela. Les octets du mode découplé portent
un nombre magique et l'ABI : ceux d'une autre version sont refusés (`REVFORGE_ERROR_VERSION`).

## Les fils

Rien n'est global : chaque poignée est indépendante, deux voitures aux mêmes entrées sonnent pareil au bit près, que d'autres
existent ou non et quel que soit l'ordre des rendus (`tests/library_test.cpp`). Les calculs coûteux d'une voiture (tables de la
came, carte du cliquetis, dimensionnement du compresseur, cycle du deux-temps) se gardent dans son propre mémo, jamais partagé.

**Un seul fil.** `revforge_car_process(car, left, right, frames)` avance la physique de la durée du bloc, puis le rend. C'est ce
que fait le site, au bit près ; la physique avance alors par blocs du rappel audio (128 échantillons dans un AudioWorklet). Tous
les appels d'une voiture depuis le même fil, ou synchronisés par le jeu.

**Deux fils (découplé).** Le fil du jeu possède une voiture sans son (`sample_rate` 0) et l'avance à sa propre cadence
(`revforge_car_step(car, dt)`, pas fixe interne de 1 ms : le résultat ne dépend pas de `dt`). Le fil audio possède un
`revforge_sound` et rend (`revforge_sound_render`). Après chaque pas de physique, le fil du jeu passe l'état :

```c
revforge_car_step(car, dt);
revforge_sound_push_car(sound, car);       /* fil du jeu : l'état, et la configuration si elle a changé */
...
revforge_sound_render(sound, left, right, frames);   /* fil audio */
```

Le passage se fait par des boîtes aux lettres sans verrou ni allocation (`revforge/mailbox.hpp`, un triple tampon : l'écrivain
n'attend jamais, le lecteur prend le dernier état complet ; ceux qu'il n'a pas lus à temps sont perdus). Le son rejoint chaque
état en ligne droite, sur la durée de physique qui le sépare du précédent (`SoundDriveFollower`) : il a un état de retard au
plus, et ne saute jamais. Ce qui bascule (coupure, rapport, démarreur) prend effet à l'état qui le porte ; ce qui se cumule (chocs
et mouvements du baladeur de la boîte) est compté, et rien ne se perd quand des états le sont. Quand la physique avance par pas de
128 échantillons, le son découplé est celui de `revforge_car_process`, au bit près.

Quand les deux côtés ne partagent pas la mémoire (deux modules WebAssembly, deux processus), l'état passe en octets :
`revforge_car_sound_frame` → `revforge_sound_push_frame` à chaque pas (352 octets), et `revforge_car_sound_setup` →
`revforge_sound_push_setup` chaque fois que `revforge_car_generation` change (1,7 ko). Dans le navigateur, le paquet
npm le fait par de simples messages, sans `SharedArrayBuffer`, que GitHub Pages ne peut pas activer (pas d'en-têtes COOP/COEP) :

```js
const sound = await createRevforgeNode(context, { mode: 'sound' });   // le worklet : le son seul
sound.connect(context.destination);
const car = revforge.createCar({ preset: 'v10_open' });               // la page : la physique seule
setInterval(() => { car.step(1 / 120); sound.follow(car); }, 1000 / 120);
```

**Le son seul.** Pour un jeu qui a sa propre physique : `revforge_sound_create(préréglage, fréquence)` puis, à chaque pas du jeu,
`revforge_sound_set_input` avec le régime, l'accélérateur, la charge (part du couple maximal à ce régime), la pression du turbo
(part de celle de la configuration), le rapport, l'embrayage, la vitesse et le glissement des pneus, et les drapeaux de coupure et
de démarreur. Ce qui n'est pas donné, le son le déduit du régime : la pression fait le sifflement et la décharge du turbo. Le
sifflement de la boîte suit ses arbres, reconstitués du régime, du rapport et de la vitesse ; son couple, de la charge.

Règles : `revforge_sound_render*` depuis le fil audio seulement ; tout le reste d'un `revforge_sound` depuis un seul autre fil
(celui du jeu), à tout moment, même pendant un rendu : cela prend effet au suivant. `revforge_sound_level_dba` et
`revforge_sound_set_volume` marchent de partout. `revforge_sound_render` n'alloue rien et ne prend aucun verrou (vérifié par un
essai). Le son d'une voiture (`revforge_car_sound`) vit dans le fil de sa voiture et refuse les `push`.

## L'écoute

La position d'écoute est dans le repère de la voiture : en mètres, au sol et en son centre ; x vers l'avant, y vers la gauche,
z vers le haut. Une caméra du monde s'y ramène par l'inverse de la pose de la voiture.

- **Les positions toutes prêtes** (`revforge_sound_set_listener`) : dehors derrière, habitacle, sous le capot, devant, de côté,
  loin, à la sortie d'échappement. La tête y glisse, comme sur le site.
- **La caméra d'un jeu** (`revforge_sound_set_listener_pose`) : la position, le regard (`forward`), le haut de la tête (`up`), et
  `seconds`. Donnée à chaque image avec sa durée, la tête y va en ligne droite à vitesse constante : la vitesse relative est la
  vraie, Doppler compris, sans plafond (`setListenerPosition` glisse à 15 m/s au plus). Une caméra de bord de piste entend un
  passage à 200 km/h avec son Doppler. Un `forward` nul : la tête regarde la voiture, comme aux positions toutes prêtes.
  L'orientation place les oreilles dans l'espace : tourner la tête les échange.
- **Un saut de caméra** (`seconds` à 0) : un fondu enchaîné de 30 ms entre l'ancien point d'écoute et le nouveau, sans clic ;
  entrer dans l'habitacle prend les mêmes 30 ms. Un saut ne se perd jamais, même si une autre pose le suit avant le rendu.

Le niveau reste physique de bout en bout : rien ne compense une position, une caisse ou un échappement ; seule la correspondance
après le sonomètre (`revforge_tone_gain`) ramène le niveau réel vers la sortie. Le dB(A) lu est une estimation. Sans ces appels,
rien ne change : l'écoute par défaut est celle du site, et les empreintes sont inchangées. Limite : les retards cessent de croître
au-delà de 65 m environ (0,2 s).

## Les pistes sèches par source

Pour un jeu qui spatialise lui-même (FMOD, Wwise, Unity) : `revforge_sound_render_sources` rend les dix sources de la voiture,
chacune en pascals à 1 m d'elle, dans l'air du jour, telles que les reçoit le mélange, avant tout trajet jusqu'à l'oreille
(directivité, masquage par la caisse, air, retard, sol, tête, habitacle). 1,0 vaut 1 Pa, soit 94 dB SPL. Placer chacune là où le
dit `revforge_sound_source_position`, et laisser le spatialiseur appliquer la distance (distance de référence 1 m, inverse de la
distance), la directivité et l'occultation.

| Source | Où |
| --- | --- |
| `EXHAUST_A` | la sortie d'échappement (la seule, ou la gauche) |
| `EXHAUST_B` | la seconde sortie d'une ligne double, muette sinon |
| `INTAKE` | la prise d'air |
| `BAY` | le bloc, la distribution, l'injection, le turbo, à travers le capot |
| `UNDERFLOOR` | la ligne sous le plancher, la boîte |
| `ROAD` | les pneus et le vent |
| `WHEEL_FRONT_LEFT`, `WHEEL_FRONT_RIGHT`, `WHEEL_REAR_LEFT`, `WHEEL_REAR_RIGHT` | chaque roue : crissement, vibreurs, gravier, herbe, talonnement. Muettes tant qu'un modèle de véhicule ne donne pas ses roues (`EngineSound::setChassis`, transporté par `SoundDrive::hasChassis` ; voir « Les sons du châssis » dans docs/modele.md) |

Niveaux mesurés à 1 m (efficaces sur une seconde, au point mort) : au ralenti, de 0,02 à 0,5 Pa (60 à 87 dB) ; à pleine charge
au rupteur, de 0,8 à 4 Pa (92 à 107 dB) sur les lignes d'origine et sportives, jusqu'à 60 Pa (129 dB) sur un V10 en ligne
directe, avec des crêtes de détonation de plusieurs centaines de pascals. Gain conseillé : un gain fixe de 0,02 (1 Pa → −34 dBFS)
avant l'atténuation par la distance du spatialiseur, avec un limiteur sur le bus ; ou, pour retrouver la correspondance de
Revforge, multiplier le résultat spatialisé par `revforge_tone_gain(niveau à l'écoute en dB(A))` (0,38 à 80 dB, 0,09 à 100 dB).
Absents des pistes : le chemin solidien des supports moteur (qui ne mène qu'à l'habitacle), le vent du jet à la sortie,
l'habitacle lui-même. Le sonomètre n'avance pas dans ce mode.

## Le format des voitures

Une voiture est un objet JSON, au format de `presets/presets.json` (un tableau de tels objets) : `revforge_car_create_json`,
`revforge_sound_create_json`, `revforge_car_configure_json`. Mêmes champs, mêmes valeurs d'énumération, mêmes défauts que
`scripts/gen_presets.py`, qui en tire la table compilée ; un essai vérifie que chaque préréglage lu à l'exécution est exactement
celui de la table.

```json
{
  "id": "mon_turbo", "name": "Mon turbo", "description": "Une compacte préparée.",
  "cylinders": 4, "layout": "inline", "displacementCc": 1984, "boreMm": 83, "redlineRpm": 6800,
  "exhaust": "sport", "aspiration": "turbo", "boostBar": 1.5, "pops": "light",
  "body": "compact", "massKg": 1400, "rimInch": 18, "drive": "all", "placement": "front", "insulation": "standard"
}
```

- Obligatoires : `id`, `name`, `description`, et la voiture (`body`, `massKg`, `rimInch`, `drive`, `placement`, `insulation`).
- Facultatifs, avec leurs défauts : tous les champs du moteur (`cylinders` 4, `layout` inline, `displacementCc` 2000, `boreMm` 84,
  `redlineRpm` 6800, `exhaust` stock, `aspiration` natural, `boostBar` 1,0, `startTemp` warm…), `electric` (faux), et la boîte
  (`boxKind`, `boxGears`, `boxFamily`, `boxRatios` en `"3.3,1.94,1.31"`, `boxFinal`, `boxTeeth`…), dont les zéros laissent le
  choix au constructeur.
- Les clés inconnues sont ignorées. Un champ entier refuse un nombre à virgule ; les nombres se lisent sans locale et s'arrondissent
  une seule fois en float.
- Bornes : de 1 à 16 cylindres, de 0 à 8 rapports, dimensions et masse strictement positives.
- Les erreurs remontent en code (`REVFORGE_ERROR_JSON_*`), ligne, colonne et message en anglais, par exemple
  `line 4, column 17: unknown value "steam" for "aspiration" (expected natural, turbo, supercharger)`.

## Ce que cela coûte

Mesuré sur la machine de développement (12 cœurs, partagés avec d'autres travaux au même moment : le meilleur de trois essais),
30 s de pilote automatique (`revforge-render --scenario lap` en natif, `tools/bench_library.mjs` pour le WebAssembly sous node),
blocs de 128 échantillons à 44,1 kHz, physique comprise, sur un cœur ; entre parenthèses, la part d'un cœur que prend le temps
réel. Le WebAssembly coûte environ un quart de plus que le natif :

| Voiture | Natif mono | Natif stéréo | WebAssembly (node) mono | WebAssembly stéréo |
| --- | --- | --- | --- | --- |
| `city_14` | 0,99 s | 1,10 s | 1,22 s (4,1 %) | 1,35 s (4,5 %) |
| `v8_cross_plane` | 1,55 s | 1,72 s | 1,92 s (6,4 %) | 2,09 s (7,0 %) |

Mémoire par voiture : environ 1,3 Mo avec son son (les lignes à retard des dix sources prennent 640 ko à 48 kHz, les convolutions
de l'habitacle et de l'échappement l'essentiel du reste), environ 20 ko sans son (la physique seule), plus son mémo quand le moteur
a des tables coûteuses (de quelques ko à quelques dizaines). Le module WebAssembly de la bibliothèque a une mémoire fixe de 16 Mo,
sans croissance : une douzaine de voitures avec son, ou des centaines sans (`REVFORGE_LIBRARY_MEMORY_MB` à la configuration pour
la changer). Configurer une voiture (la créer, changer son moteur) coûte de moins d'une milliseconde à quelques dizaines (une
régulation de pression étalonnée) : à faire hors du fil audio quand on le peut.

## Les limites

- L'étape 2 (roues extérieures) et l'étape 3 (véhicule) ne sont pas écrites : d'ici là, la voiture roule sur sa propre route droite.
- Le son découplé a un état de physique de retard, voulu ; avec un pas de physique de 128 échantillons, il est exact.
- La brique son seul reconstitue les arbres de la boîte du régime, du rapport et de la vitesse : ni synchroniseurs, ni chocs
  d'engagement, seulement les mouvements du baladeur comptés aux changements de rapport.
- Un mémo appartient à une voiture et à un fil. Copier un `DrivingModel` (C++) partage le mémo de l'original : garder la copie
  dans le même fil. Une configuration sans mémo (appels directs des fonctions libres en C++) recalcule tout à chaque appel :
  juste, mais lent ; la relier à un `Memo` (`config.engine.memo.memo = &memo`).
- Créer et configurer allouent ; seuls `revforge_sound_render*` et `revforge_car_process`, une fois la voiture configurée, sont
  temps réel.
- L'interface n'utilise pas d'exceptions ; un manque de mémoire arrête tout en WebAssembly (pas d'exceptions), et rend NULL (ou
  `REVFORGE_ERROR_MEMORY`) en natif.
- Les retards de l'écoute saturent au-delà de 65 m environ.
- Le son se juge à l'oreille : les mesures et les essais ne disent pas s'il sonne juste.
