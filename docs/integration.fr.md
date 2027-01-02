# Revforge dans un jeu

*[English version](integration.md)*

Revforge simule une voiture et le son de son moteur. Cette page s'adresse à qui veut la mettre dans un jeu : les briques, les
fils, le groupe sur les roues d'un jeu, la brique véhicule sous la caisse d'un jeu, l'écoute, les pistes sèches pour un
spatialiseur à soi, le format des voitures, la piste d'essai, la parité du natif et du WebAssembly, ce que cela coûte, et ses
limites.

L'interface est en C (`core/include/revforge.h`), stable d'une version de l'ABI à la suivante ; elle existe aussi en module
WebAssembly et en paquet npm (`packages/revforge`). Les classes C++ qu'elle enveloppe (`revforge/car.hpp`, `engine_sound.hpp`,
`driving_model.hpp`) sont installées aussi, sans promesse de stabilité.

## Les briques

Le principe : dans un jeu, le moteur physique du jeu garde la caisse (un solide), et Revforge prend tout ce qui tourne et
touche la route. La physique tourne dans le fil du jeu, le son seul dans le fil audio. Trois briques, utilisables séparément :

| Brique | Ce qu'elle fait | Interface |
| --- | --- | --- |
| **Son** | Pour un jeu qui a déjà sa physique de voiture : régime, charge, papillon, rapport, turbo, coupure → audio. | `revforge_sound` + `revforge_sound_set_input` |
| **Groupe motopropulseur** | Moteur, turbo, embrayage, boîte, différentiels, les quatre roues et leurs freins, sous une caisse tenue par le jeu. | `revforge_car_set_wheels`, `revforge_car_step_wheels`, `revforge_car_wheel_torques` |
| **Véhicule** | Tout ce qui est sous la caisse suspendue : le groupe, des pneus à glissement combiné (TMeasy), la suspension, la direction, les freins, l'ABS, l'antipatinage, l'ESP, l'air. Et un châssis de référence qui roule seul. | `revforge_vehicle_*`, `revforge_terrain_*` |

`revforge_car` est aussi la voiture entière du site : moteur, turbo, embrayage, boîte, pneus, une route droite, et son son. Un
jeu peut la conduire aux pédales et lire son état ; sa vitesse est alors celle de sa propre route droite.

Les trois tournent en natif et en WebAssembly au même résultat, au bit près, son et états (voir « La parité » plus bas).

## Construire et lier

**En natif, avec CMake.** Construire et installer, puis trouver le paquet :

```bash
cmake -S . -B build -G Ninja && cmake --build build
cmake --install build --prefix /opt/revforge
cmake -S examples/cpp -B build-example -DCMAKE_PREFIX_PATH=/opt/revforge && cmake --build build-example
./build-example/minimal voiture.wav hot_hatch_na
```

```cmake
find_package(revforge 0.2 REQUIRED)
target_link_libraries(mon_jeu PRIVATE revforge::revforge)
```

La bibliothèque est statique, en C++20, sans exception dans son interface et sans dépendance. Elle est compilée avec
`-ffp-contract=off -fno-fast-math` (transmis à qui l'utilise) : le même son au bit près sur toutes les plateformes.

**En WebAssembly, avec npm.** `packages/revforge/build.sh` (Emscripten) construit `revforge.wasm` et `revforge-simd.wasm` dans le
paquet ; `npm test` lance ses essais sous node. Le paquet est préparé, marqué `private`, et pas publié.

```js
import { loadRevforge, createRevforgeNode } from 'revforge';
const revforge = await loadRevforge();                 // revforge-simd.wasm ou revforge.wasm, à côté de index.js
const car = revforge.createCar({ preset: 'hot_hatch_turbo', sampleRate: 48000 });
```

Les deux modules rendent le même son, au bit près. `revforge-simd.wasm` emploie les instructions vectorielles du WebAssembly
(Chrome 91, Firefox 89, Safari 16.4) : une voix y coûte environ un tiers de moins. Sans argument, `loadRevforge`, `wasmBytes` et
`createRevforgeNode` prennent celui que le navigateur sait lire ; avec vos propres adresses, `supportsSimd()` vous le dit.

Des exemples : `examples/cpp/minimal.cpp` (une voiture qui démarre, monte en régime et roule, dans un WAV) et `examples/web`
(`index.html` : une voiture conduite au clavier, tout dans l'AudioWorklet comme le site ; `decoupled.html` : la physique dans la
page, le son dans le worklet, et une caméra de bord de piste ; `track.html` : la piste d'essai de la brique véhicule, plus bas). Les
ouvrir par un serveur local depuis la racine du dépôt, par exemple `python3 -m http.server` puis
`http://localhost:8000/examples/web/`, après `packages/revforge/build.sh` (et `npm ci` dans `web/` pour le three.js de la piste).
Une fois poussé, le flux `Site` les publie sous `example/`. Leurs spécifications Playwright, muettes, se lancent depuis `web/` :
`REVFORGE_PW_PORT=4175 npx playwright test -c ../examples/web/playwright.config.mjs`.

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
`revforge_car_sound_frame` → `revforge_sound_push_frame` à chaque pas (712 octets, les quatre roues des sons du châssis
comprises), et `revforge_car_sound_setup` → `revforge_sound_push_setup` chaque fois que `revforge_car_generation` change (2168
octets). Un véhicule fait de même par `revforge_vehicle_sound_frame` et `revforge_vehicle_sound_setup`. Dans le navigateur, le paquet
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
(celui du jeu), à tout moment, même pendant un rendu : cela prend effet au suivant. `revforge_sound_level_dba`, `revforge_sound_pops` et
`revforge_sound_set_volume` marchent de partout. `revforge_sound_render` n'alloue rien et ne prend aucun verrou (vérifié par un
essai). Le son d'une voiture (`revforge_car_sound`) vit dans le fil de sa voiture et refuse les `push`.

**Les flammes.** Les détonations au lever de pied naissent dans le son, pas dans la physique : `revforge_sound_pops` en rend le nombre
depuis le début et la force de la dernière, à lire après un rendu (`pops` d'une voix, `onpop` d'un `RevforgeNode`). Sans rendu, il n'y en a
pas ; les sorties d'échappement sont les sources `REVFORGE_SOURCE_EXHAUST_A` et `_B` (`revforge_sound_source_position`).

## Le groupe motopropulseur sur les roues d'un hôte

Le jeu garde la caisse et ses collisions ; Revforge prend le moteur, l'embrayage, la boîte, les différentiels, les quatre roues et
leurs freins (« Les roues d'un hôte » dans docs/modele.md : le contrat, ce qui est tenu pendant les sous-pas, la validation). Une
fois :

```c
revforge_car* car = revforge_car_create("hot_hatch_turbo", 48000, NULL);   /* 0 : sans son, pour le mode découplé */
revforge_car_set_wheels(car, REVFORGE_WHEEL_LINK_TYRE);   /* le pneu de Revforge ; ..._TORQUE : ceux du jeu */
revforge_car_crank(car);
```

Puis, à chaque pas du jeu, **avant** son propre pas physique, pour que la force arrive dans ce même pas :

```c
revforge_wheels_step in = {.size = sizeof in, .dt = dt, .body_mass_kg = masse, .body_speed_ms = vitesse_en_long,
                           .body_gravity_ms2 = -9.81 * sin_tangage, .throttle = a, .brake = f};
for (int i = 0; i < REVFORGE_WHEELS; i++) {       /* avant gauche, avant droite, arrière gauche, arrière droite */
    in.wheels[i].load_n = charge[i];             /* report de charge compris : le jeu le connaît */
    in.wheels[i].contact_ms = vitesse_contact[i];/* le long de la roue, positive en avant */
    in.wheels[i].surface_grip = 1.0;             /* part de l'enrobé sec */
}
revforge_car_step_wheels(car, &in);
revforge_wheel_torques out = {.size = sizeof out};
revforge_car_wheel_torques(car, &out);
appliquer_force_en_long(out.body_force_n);        /* gravité exclue : le jeu l'applique */
```

| Entrée (`revforge_wheels_step`) | Unité | Note |
| --- | --- | --- |
| `dt` | s | le pas du jeu, de 1/60 à 1/240 s en pratique ; Revforge avance par sous-pas de 1 ms et garde le reste |
| `body_mass_kg`, `body_speed_ms`, `body_gravity_ms2` | kg, m/s, m/s² | la caisse, dont Revforge intègre une copie en long pendant ses sous-pas (sans elle, un pneu raide face à une caisse figée bat à basse vitesse) |
| `throttle`, `brake`, `handbrake`, `flags` | 0 à 1 | `REVFORGE_CONTROL_IGNITION_OFF` ; le levier par `revforge_car_set_selector`, les rapports d'une manuelle par `revforge_car_shift`, son embrayage par `revforge_car_set_controls` |
| par roue `load_n`, `contact_ms`, `surface_grip` | N, m/s, — | |
| `TORQUE` : `reaction_nm`, `reaction_nm_per_rad`, `reaction_max_nm` | N·m, N·m·s/rad, N·m | le couple que le sol oppose à la roue à la vitesse de roue rendue au pas précédent, sa pente, sa borne μ·N·r |

| Sortie (`revforge_wheel_torques`) | Unité | Note |
| --- | --- | --- |
| `body_force_n` | N | la force longitudinale moyenne des quatre pneus sur la caisse pendant le pas : à appliquer |
| `body_speed_ms` | m/s | la vitesse de la copie en fin de pas : le jeu y voit s'il s'en est écarté |
| par roue `force_n`, `omega`, `slip_ratio`, `drive_nm`, `brake_nm` | N, rad/s, —, N·m | pour un jeu qui dessine ou applique roue par roue |

`revforge_car_get_state` donne le reste (régime, rapport, pression…), `car_speed_ms` signée (négative en marche arrière), et les
drapeaux `REVFORGE_STATE_WHEELS` et `REVFORGE_STATE_REVERSING`. Le son suit comme d'habitude : `revforge_car_render` dans le même
fil, ou `revforge_sound_push_car` pour un autre. Un autre conducteur (`revforge_car_set_driver`) rend la voiture à sa route droite,
à la vitesse de l'hôte.

## La brique véhicule

Le jeu garde la **caisse suspendue**, un solide à six degrés de liberté ; Revforge prend tout ce qui est dessous : le groupe
ci-dessus, et quatre roues avec leur débattement, des pneus TMeasy à glissement combiné et leur carcasse, ressorts, amortisseurs,
barres antiroulis, butées, une direction avec Ackermann, cinématique et élasticités, des freins avec ABS, l'antipatinage, l'ESP,
la traînée et la portance. « La dynamique du véhicule » dans docs/modele.md dit ce qui est modélisé, d'après quelles sources, et
comment c'est validé.

Repères : le monde est celui du jeu, **z vers le haut** (il convertit ses axes à la frontière) ; la caisse, l'ISO 8855 (x vers
l'avant, y vers la gauche, z vers le haut), l'origine au centre de gravité de la caisse suspendue ; mètres, secondes, newtons,
radians. Les roues : avant gauche, avant droite, arrière gauche, arrière droite.

**Au montage.** La créer d'un préréglage ou d'un fichier JSON, avec une autre carrosserie et d'autres pneus si l'on veut
(`REVFORGE_BODY_CAR` et `REVFORGE_TYRE_BODY` gardent ceux de la voiture), lire ce dont le solide du jeu a besoin, et la poser :

```c
revforge_vehicle* v = revforge_vehicle_create("hot_hatch_turbo", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, NULL);
revforge_vehicle_mount m = {.size = sizeof m};
revforge_vehicle_get_mount(v, &m);
caisse = creer_solide(m.sprung_mass_kg, m.inertia);       /* inertie diagonale, repère de la caisse : roulis, tangage, lacet */
revforge_body_state depart = {.position = {0, 0, m.ride_height_m}, .orientation = {1, 0, 0, 0}};
revforge_vehicle_place(v, &depart);                        /* ressorts à l'équilibre, roues roulant à sa vitesse */
```

`m.attachment[i]` (repère de la caisse) et `m.suspension_axis` (vers le bas) disent d'où part le rayon de chaque roue et où il va,
`m.ray_length_m` jusqu'où. Le montage donne aussi les essieux, les voies, les rayons des pneus, les débattements, la direction, les
dimensions de la carrosserie (pour la dessiner), la tête du conducteur (`seat`) et `acoustic_offset` (plus bas, pour l'écoute).

**À chaque pas du jeu**, avant son pas physique :

```c
revforge_vehicle_input in = {.size = sizeof in, .dt = dt};
in.body = etat_de(caisse);                                 /* position, quaternion w x y z (caisse vers monde), vitesses (monde) */
for (int i = 0; i < REVFORGE_WHEELS; i++) {                /* un rayon (mieux, le balayage d'une sphère) le long de l'axe */
    in.ground[i] = rayon(monde(caisse, m.attachment[i]), direction(caisse, m.suspension_axis), m.ray_length_m);
}
in.controls.steering_wheel_rad = revforge_vehicle_assist_steering(v, stick_x, dt);  /* stick ; touches : _assist_keys ; un volant : l'angle */
in.controls.throttle = gachette_droite;
in.controls.brake = gachette_gauche;
revforge_vehicle_step(v, &in);
revforge_vehicle_output out = {.size = sizeof out};
revforge_vehicle_get_output(v, &out);
ajouter_force_au_centre_de_gravite(caisse, out.force);    /* moyenne du pas, repère du monde, gravité exclue */
ajouter_couple(caisse, out.torque);
/* puis le jeu fait son pas physique, avec sa propre gravité */
```

| Entrée (`revforge_vehicle_input`) | Note |
| --- | --- |
| `dt` | le pas du jeu ; Revforge avance par sous-pas de 1 ms (16 ou 17 à 60 Hz), garde le reste et y prolonge la dernière force : la somme des impulsions rendues est celle des sous-pas |
| `body` | la caisse du jeu au début de son pas. Revforge en intègre une copie à 1 ms, recalée à chaque pas : ses pneus voient la caisse bouger. Si un mur touche la caisse, la copie se trompe pendant un pas, puis se recale |
| `gravity` | la copie l'applique ; nulle, elle vaut (0, 0, −9,81). Le jeu l'applique seul à sa caisse |
| `ground[i]` | `hit`, le plan sous la roue pendant le pas (`point`, `normal`), sa vitesse (`velocity`, une plateforme), son revêtement (`surface`, `REVFORGE_GROUND_*` : son adhérence, sa résistance au roulement et son relief, que la roue suit sur un vibreur), un facteur d'adhérence du jeu ; `distance_m` est informatif |
| `controls` | angle du volant (positif à gauche), accélérateur, frein, frein à main, contact. Le levier et les rapports par `revforge_vehicle_set_selector`, `revforge_vehicle_shift` (ou `revforge_vehicle_select_gear`, le levier d'une grille en H : droit à ce rapport), l'embrayage par `revforge_vehicle_set_clutch` (`revforge_vehicle_set_clutch_foot` : plus rien ne le dose à la place du conducteur, le moteur peut caler). Une boîte refuse un rapport contre la marche au-dessus de 2,5 km/h ; `revforge_vehicle_set_counter_engage` lève cette limite, pour enclencher la marche arrière en avançant |
| `wind` | facultatif, repère du monde |

| Sortie (`revforge_vehicle_output`) | Note |
| --- | --- |
| `force`, `torque` | à appliquer au centre de gravité suspendu : pneus, ressorts, amortisseurs, barres, butées, air, réaction du moteur et des roues |
| `body` | la copie en fin de pas : le jeu y voit s'il a divergé. Pour le châssis de référence, la voiture elle-même |
| `acceleration` | de la caisse au dernier sous-pas (monde) |
| `wheels[i]` | la force du coin sur la caisse et son point ; le centre de la roue (repère de la caisse, débattement compris), son angle et sa vitesse de rotation, braquage, carrossage ; κ, α et les vitesses de glissement ; charge, forces du pneu, les **sommets** qu'il peut donner à cette charge sur ce sol (son ellipse d'adhérence), moment d'autoalignement, part de l'adhérence utilisée ; débattement, force des butées, relief sous elle ; couples de transmission et de frein, pression de frein, ABS |
| `steering_torque_nm` | ce que la route renvoie au volant, assistance déduite, frottement de la direction compris : le retour de force |
| `aids_active`, `yaw_target`, `sideslip` | ce que font l'ABS (`REVFORGE_AID_ABS`), l'antipatinage et l'ESP, le lacet de consigne et la dérive |
| `steering_wheel_rad`, `time_s` | l'angle qu'a reçu le pas, le temps de la physique |
| `rider` | le pilote d'une moto (`revforge_rider_state`) ; des zéros sur une voiture |

`revforge_vehicle_get_car_state` lit le moteur et la boîte comme pour une voiture. `revforge_vehicle_set_aids` met en marche ou coupe
l'ABS, l'antipatinage (par les freins ; celui du moteur est un réglage du calculateur, `tractionControl`) et l'ESP ;
`revforge_vehicle_set_steering_assist(v, 0)` coupe les aides de direction pour un volant. En marche, elles changent une commande en
virage : `revforge_vehicle_assist_steering` pour un stick (0,3 à 0,4 g à moitié, la limite à fond), `revforge_vehicle_assist_keys` pour
des touches (une pression brève corrige de 0,1 à 0,2 g ; tenue, elle tourne de plus en plus, jusqu'à la limite en 1,5 à 2 s), le braquage
borné par la dérive des roues avant et l'arrière rattrapé (docs/modele.md, « Les aides de direction »). Rien n'alloue pendant un pas, et un pas rend chaque fois le même
résultat. `revforge_vehicle_configure` met une autre voiture sous la même poignée, à l'arrêt là où était la caisse.

**Une moto, une Formule 1.** `REVFORGE_BODY_MOTORCYCLE` et `REVFORGE_BODY_FORMULA` (ou les préréglages `bike_*` et `formula_*`) passent
par les mêmes appels. `REVFORGE_BODY_SCOOTER` (préréglage `scooter_50`) aussi : pour l'hôte, c'est une moto en tout ce qui suit. La Formule 1 est une voiture. La moto a un pilote, sans lequel elle tomberait (docs/modele.md, « La moto qui
roule »), et cinq choses changent pour l'hôte :

- `steering_wheel_rad` y est une **inclinaison** (rad, positive à gauche), pas un angle de volant. Les deux fonctions d'aide la rendent
  déjà ; sans elles, le jeu donne l'inclinaison qu'il veut, et le pilote la borne à ce que l'adhérence permet (`rider.lean_limit`) ;
- ses deux roues sont les contacts 0 (avant gauche) et 2 (arrière gauche), dans le plan de la caisse. Les contacts 1 et 3 les suivent,
  sans charge : ni les dessiner, ni en tirer un son ;
- la caisse penche pour de bon : son solide doit pouvoir rouler de 60° sans que sa forme de collision touche le sol, et rien dans
  le jeu ne doit la redresser ;
- `rider` dit où est le pilote (buste, pied à terre, couché sur le réservoir), l'inclinaison, l'assiette et l'angle du guidon : de quoi
  le dessiner. `revforge_vehicle_set_rider_shift` déplace son poids, en arrière pour cabrer, en avant pour lever la roue arrière ;
- `REVFORGE_RIDER_FALLEN` dans `rider.flags` : il est tombé, et plus rien ne la tient. Le jeu la laisse glisser, puis la repose par
  `revforge_vehicle_place`. Couper `REVFORGE_AID_STABILITY` rend le cabré et le passage par-dessus le guidon possibles en ouvrant ou en
  freinant à fond.

**Une intégration à un moteur physique.** Le contrat demande trois choses au moteur : un solide dont il accepte la masse et
l'inertie telles qu'on les donne (pas d'inertie tirée de sa forme), une force et un couple appliqués à son centre de gravité
pendant le pas qui vient, et un rayon (ou une forme) lancé sur son monde. Dans Unity, par exemple : dans `FixedUpdate`, lancer les
quatre rayons par `Physics.Raycast`, appeler `revforge_vehicle_step` avec l'état du `Rigidbody` converti en z vers le haut, puis
`AddForce(force)` et `AddTorque(torque)` en `ForceMode.Force` ; régler `Rigidbody.inertiaTensor` et `centerOfMass` d'après le
montage et garder `useGravity`. Dans Godot, `_integrate_forces` d'un `RigidBody3D` avec `PhysicsDirectSpaceState3D.intersect_ray` ;
dans Rapier ou cannon-es, la même chose avant `world.step`. Appliquées un pas plus tard, les forces arriveraient avec un pas de
retard. `tools/library_trials.cpp` (`hosted`) est un hôte complet en une centaine de lignes : Euler semi-implicite, les rayons sur
un `revforge_terrain`, la caméra qui écoute le passage.

**Le châssis de référence.** Sans moteur physique, la copie roule seule : `revforge_vehicle_step_alone(v, dt, &commandes, sol)`, le
sol sondé à chaque milliseconde. Un sol est un plan (`revforge_terrain_create_flat`, avec une pente) ou une carte de hauteurs
fournie par l'appelant (`revforge_terrain_create_heights`, bilinéaire ; z = 0 hors d'elle), avec jusqu'à 32 bandes rectangulaires
d'autres revêtements par-dessus (`revforge_terrain_add_patch`, la dernière l'emporte). `revforge_terrain_probe` y lance un rayon,
dont un hôte peut se servir pour les siens. Les essais de validation et la piste d'essai font rouler ce châssis.

**Le son d'un véhicule.** Un véhicule n'a pas de son à lui : après chaque pas, `revforge_sound_push_vehicle(son, v)` depuis le même
fil passe l'état du moteur, de la boîte et des quatre roues (roulement, frottement et cri des pneus, vibreurs, gravier, herbe,
talonnement), et la configuration
quand elle a changé ou vient d'un autre véhicule ; ou les octets, `revforge_vehicle_sound_frame` et `revforge_vehicle_sound_setup`
(quand `revforge_vehicle_generation` change), pour un son dans un autre module. La pose d'écoute est dans le repère acoustique de la
voiture (au sol, au milieu de sa longueur) : depuis le repère de la caisse, ajouter `m.acoustic_offset`. Une caméra du monde :

```c
/* rel = R(q)⁻¹ · (caméra − position de la caisse) + acoustic_offset ; la même rotation pour son regard et son haut */
```

En JavaScript, `RevforgeVehicle` et `Terrain` enveloppent tout cela (`revforge.createVehicle`, `createFlatTerrain`,
`createHeightTerrain`), et `RevforgeNode.follow(vehicule)` envoie ses états à l'AudioWorklet, châssis compris :

```js
const vehicle = revforge.createVehicle({ preset: 'hot_hatch_turbo', body: 'coupe', tyre: 'sport' });
const terrain = revforge.createFlatTerrain({ surface: 'asphalt' });
terrain.addPatch(50, 80, -3, 3, 'kerb');
const sound = await createRevforgeNode(context, { mode: 'sound' });
let out;
// à chaque pas fixe de la physique :
// Au clavier : vehicle.assistKeys(touche, 1 / 120), touche valant −1, 0 ou 1.
vehicle.stepAlone(1 / 120, { throttle, brake, steeringWheelRad: vehicle.assistSteering(stick, 1 / 120) }, terrain);
sound.follow(vehicle);
out = vehicle.output(out);        // le même objet, rempli à nouveau
```

## L'écoute

La position d'écoute est dans le repère de la voiture : en mètres, au sol et en son centre ; x vers l'avant, y vers la gauche,
z vers le haut. Une caméra du monde s'y ramène par l'inverse de la pose de la voiture.

- **Les positions toutes prêtes** (`revforge_sound_set_listener`) : dehors derrière, habitacle, sous le capot, devant, de côté,
  loin, à la sortie d'échappement, au micro du contrôle de bruit (à 50 cm d'elle, à 45°). La tête y glisse, comme sur le site.
- **La caméra d'un jeu** (`revforge_sound_set_listener_pose`) : la position, le regard (`forward`), le haut de la tête (`up`), et
  `seconds`. Donnée à chaque image avec sa durée, la tête y va en ligne droite à vitesse constante : la vitesse relative est la
  vraie, Doppler compris, sans plafond (`setListenerPosition` glisse à 15 m/s au plus). Une caméra de bord de piste entend un
  passage à 200 km/h avec son Doppler. Un `forward` nul : la tête regarde la voiture, comme aux positions toutes prêtes.
  L'orientation place les oreilles dans l'espace : tourner la tête les échange.
- **Les volumes d'un joueur** (`revforge_sound_set_mix`, `setMix` du paquet npm) : un gain de 0 à 4 par famille de sons (échappement,
  admission, turbo, moteur, transmission, pneus et roues, vent), en fondu de 50 ms. À 1, le défaut, le son est celui du modèle, au
  bit près ; toute autre valeur est un goût, et le niveau en dB(A) la suit.
- **Des images irrégulières** : une page ou un jeu n'envoie pas ses poses à intervalle parfait, et le fil du son se réveille par à-coups
  (32 ms ne sont pas rares dans un navigateur) : sans date, la vitesse de l'oreille saute, et la note du Doppler tremble. Donner à `time`
  la date de chaque pose, l'instant de ce que montre l'image (en secondes, au-dessus de zéro, sur une horloge qui avance à la vitesse du
  temps). Le son garde les poses et parcourt leur trajet à sa propre horloge, avec le retard que demandent leurs arrivées (d'ordinaire de
  40 à 70 ms), et une vitesse continue d'une pose à l'autre. Mesuré dans un vrai jeu, à 145 km/h : la note s'écartait de 45 centièmes
  de demi-ton seize fois par seconde, et suit maintenant la note exacte à 5 centièmes près. `seconds` ne dit plus que s'il y a un saut
  (0). Après une interruption de plus d'un quart de seconde, la pose suivante est un saut. Sans `time`, la pose dure `seconds`.
- **La perspective** (`revforge_sound_set_perspective`, `setPerspective`), de 0 à 1. La sortie resserre l'écart entre un ralenti et
  un plein gaz, qu'un haut-parleur ne rend pas. À 0, le défaut, elle resserre ce que la tête entend : une caméra qui passe de 6 à
  17 m derrière la voiture perd 7 dB(A) en vrai, et 2 à la sortie. À 1, elle resserre ce que fait la voiture, à 1 m d'elle : la
  distance, le côté et la caisse s'entendent en entier, plusieurs voitures gardent leurs niveaux entre elles, et baisser une famille
  ne remonte pas les autres. Un jeu prend 0,7 à 1.
- **Le détail du calcul** (`revforge_sound_set_detail`, `setDetail`), pour un appareil qui peine ou une voiture lointaine : `full`, le défaut,
  le son du modèle au bit près ; `reduced`, les mêmes causes calculées à la moitié de la fréquence, sans rien au-dessus de 11 kHz environ,
  pour à peu près la moitié du coût ; `distant`, en plus un seul pneu pour quatre, pour une voiture qui n'est pas celle qu'on conduit. On en
  change en roulant, de n'importe quel fil : la ligne et l'habitacle du second calcul se préparent par morceaux, il rattrape le premier, moteur en
  phase, puis un fondu de 60 ms les échange. Environ 0,7 s en tout, pendant laquelle les deux tournent ensemble : passer au réduit
  coûte d'abord un peu plus. Demandé avant le premier rendu, il vaut tout de suite. Sous 32 kHz, sans effet.
- **Un saut de caméra** (`seconds` à 0) : un fondu enchaîné de 30 ms entre l'ancien point d'écoute et le nouveau, sans clic ;
  entrer dans l'habitacle prend les mêmes 30 ms. Un saut ne se perd jamais, même si une autre pose le suit avant le rendu.

Le niveau reste physique de bout en bout : rien ne compense une position, une caisse ou un échappement ; seule la correspondance
après le sonomètre (`revforge_tone_gain`) ramène le niveau réel vers la sortie. Le dB(A) lu est une estimation. Sans ces appels,
rien ne change : l'écoute par défaut est celle du site, et les empreintes sont inchangées. Limite : la mémoire du son en vol. Une voix
(`revforge_sound_create`) entend le Doppler en entier jusqu'à 150 m, puis il s'efface peu à peu, jusqu'à 225 m environ ; le son d'une
voiture (`revforge_car_sound`) le perd d'un coup à 110 m.

## Un tunnel

`revforge_sound_render` donne ce que la tête entend : devant la voiture, la caisse lui cache l'échappement. Les parois d'un tunnel, elles, le reçoivent, et
le renvoient. Une réverbération nourrie du son déjà entendu perdrait donc une détonation dès que la caméra passe devant. `revforge_sound_render_around` rend
les deux mêmes oreilles, au bit près, et un troisième canal : ce que la voiture envoie tout autour d'elle, toutes ses sources à 1 m, au gain de la sortie,
sans l'ombre de la caisse ni la distance, mais au Doppler de ce point d'écoute. Il se donne à la réverbération du jeu, dont le niveau ne dépend alors que du
tunnel. Dans un navigateur : `createRevforgeNode(context, { mode: 'sound', around: true })`, puis `node.node.connect(echo, 1)`. Une caméra dans l'habitacle
l'entend à travers la caisse : au jeu de l'assourdir.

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
| `ROAD` | les pneus et le vent ; avec un véhicule, le vent seul : ses pneus roulent à leurs roues |
| `WHEEL_FRONT_LEFT`, `WHEEL_FRONT_RIGHT`, `WHEEL_REAR_LEFT`, `WHEEL_REAR_RIGHT` | chaque roue : roulement, frottement et cri du pneu, vibreurs, gravier, herbe, talonnement. Muettes tant qu'un modèle de véhicule ne donne pas ses roues, sauf le cri des roues motrices qui patinent (`wheel_slip_ms`, positif quand elles tournent plus vite que la route) : la brique véhicule (`revforge_sound_push_vehicle`, ou ses octets), ou `EngineSound::setChassis` en C++ (transporté par `SoundDrive::hasChassis` ; voir « Les sons du châssis » dans docs/modele.md) |

Niveaux mesurés à 1 m (efficaces sur une seconde, au point mort, les deux sorties ensemble) : au ralenti, de 0,02 à 0,4 Pa (58 à
85 dB) ; à pleine charge au rupteur, de 0,3 à 6 Pa (84 à 109 dB) sur les lignes d'origine et sportives, de 9 à 30 Pa (113 à 124 dB)
clapets ouverts ou en ligne directe, avec des crêtes de détonation de plusieurs centaines de pascals. Gain conseillé : un gain fixe de 0,02 (1 Pa → −34 dBFS)
avant l'atténuation par la distance du spatialiseur, avec un limiteur sur le bus ; ou, pour retrouver la correspondance de
Revforge, multiplier le résultat spatialisé par `revforge_tone_gain(niveau à l'écoute en dB(A))` (0,22 à 80 dB, 0,04 à 100 dB).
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
- `tyre` (`touring`, `summer`, `sport`, `semislick`, `drag`) : l'adhérence des pneus. Absent, ceux de tourisme pour la voiture seule,
  ceux de la carrosserie pour la brique véhicule.
- `dragArea` et `downforceArea` (m²) : ce que l'air retient et ce qu'il appuie. Absents ou à 0, ceux de la carrosserie.
- Pour la brique véhicule seulement (`revforge_vehicle_create_json`) : `abs`, `tcs` (l'antipatinage par les freins), `esp` (des
  booléens ; absents, en marche). Ni les préréglages compilés, ni la voiture et son son n'en dépendent.
- Les clés inconnues sont ignorées. Un champ entier refuse un nombre à virgule ; les nombres se lisent sans locale et s'arrondissent
  une seule fois en float.
- Bornes : de 1 à 16 cylindres, de 0 à 8 rapports, dimensions et masse strictement positives.
- Les erreurs remontent en code (`REVFORGE_ERROR_JSON_*`), ligne, colonne et message en anglais, par exemple
  `line 4, column 17: unknown value "steam" for "aspiration" (expected natural, turbo, supercharger)`.

## La piste d'essai

`examples/web/track.html` est la brique véhicule dans un navigateur, sans moteur de jeu : son châssis de référence dans le
WebAssembly de la bibliothèque, sur la carte de hauteurs de la piste, à pas fixe de 1/120 s découplé de l'affichage par un
accumulateur (l'image interpole la caisse entre deux pas), et son son dans un AudioWorklet qui suit chaque état (mode découplé),
l'écoute à la caméra. La scène est en three.js, servi depuis `web/node_modules` en local et copié à côté de la page sur GitHub
Pages (licence MIT, jointe) : aucun CDN à l'exécution.

**L'ouvrir en local.** Après `packages/revforge/build.sh` et `npm ci` dans `web/` (pour three.js), depuis la racine du dépôt :
`python3 -m http.server 8000`, puis `http://localhost:8000/examples/web/track.html`. Le son part au premier clic ou à la première
touche.

**La piste** (`examples/web/track/layout.js`, la seule définition pour la physique et le dessin) : un plateau d'enrobé dans
l'herbe ; un skidpad de 45,72 m de rayon (300 pieds de diamètre) balisé de plots ; un slalom de dix plots tous les 18 m ; une zone
de freinage avec sa ligne et des repères tous les 10 m ; une voie des revêtements avec un vibreur, du gravier, de l'herbe, des
bandes rugueuses, une bosse de 9 cm sur la carte de hauteurs (pour le talonnement) et un bac à graviers au bout. Chaque revêtement
est un `Ground` de Revforge : la physique en tire l'adhérence, la résistance au roulement et le relief, le son le bruit de ses
pneus, ses chocs, ses cailloux et son herbe. Le sol lisse d'un parking (`REVFORGE_GROUND_SMOOTH_FLOOR`) adhère comme l'enrobé et y crie à
bien plus petite vitesse.

**La voiture** : une caisse simple aux dimensions de sa carrosserie (`BodySpec`, par le montage) ; quatre roues placées par les
sorties de la brique (centre avec le débattement, braquage, rotation à la vraie vitesse ; un disque flou prend le relais des rayons
au-delà de quelques tours par image) ; la caisse prend la vraie pose, roulis, plongée et cabrage. Quelques préréglages, les
carrosseries et les pneus se choisissent ; *Remettre en place* et *Aller à* la posent au début de chaque zone.

**Les commandes.** Clavier : ↑/W accélérateur, ↓/S frein, ←→/AD volant (ils se dosent, comme des pédales), Espace frein à main,
X marche avant ou arrière (automatique), Q/E rapport en dessous et au-dessus (manuelle), C caméra, P physique, R remise en place.
Manette (API Gamepad, disposition standard) : gâchettes pour l'accélérateur et le frein (progressives), stick gauche pour le
volant, LB/RB pour les rapports, A frein à main, B avant ou arrière, Y caméra, X physique, Start remise en place. Chaque aide se
coupe : ABS, antipatinage, ESP, et l'aide à la direction de la manette et du clavier (coupée : la commande va droit au bout de
course, comme pour un volant). Boîte automatique ou manuelle.

**Les caméras** : poursuite ; habitacle (la tête du conducteur, liée à la caisse : elle écoute par l'habitacle) ; bord de piste,
fixe, le poteau le plus proche de la voiture (pour entendre un passage, Doppler compris) ; orbite libre (glisser, molette). Un saut
de caméra est un fondu de 30 ms pour les oreilles.

**« Voir la physique »**, dessinée par-dessus la scène à partir de ce que calcule la simulation, rien d'inventé : le cercle
d'adhérence de chaque pneu avec sa force actuelle (les forces du pneu divisées par les sommets qu'il peut donner à sa charge, sur
son sol), sa part d'adhérence, α et κ ; la charge et le débattement de chaque roue (butée en ambre) ; le diagramme g-g de la caisse
avec trois secondes de traîne ; la dérive, le lacet face à la consigne de l'ESP ; ce que font l'ABS, l'antipatinage et l'ESP ; dix
secondes du volant, de l'accélérateur, du frein et du rapport ; la vitesse et le régime. Le panneau donne aussi ce que coûte une
image : la physique par image de 60 Hz, le rendu, et la part du temps réel que prend le son dans le worklet.

Ses textes sont en anglais par défaut, en français au choix (`revforge.lang` dans le stockage local, comme le site), d'un petit
dictionnaire à lui (`track/i18n.js`). `examples/web/tests` tient ses spécifications Playwright, muettes.

## La parité

Le véhicule et les roues d'un hôte rendent le même son et les mêmes états, au bit près, en natif et en WebAssembly :
`tools/check_library.mjs` rejoue les cinq scénarios de `tools/library_trials.cpp` (`revforge-trials`, que tient un test) par
l'interface C depuis JavaScript (le châssis de référence sur une carte de hauteurs avec vibreur, gravier, herbe, bandes rugueuses et
une bosse, écouté de l'habitacle et de derrière ; sous un hôte à 60 Hz avec une écoute au bord de la piste ; les roues d'un hôte
avec les pneus de Revforge et avec ceux de l'hôte), et fait l'empreinte du son et des structures de sortie pas après pas. Il lance
aussi la ligne de commande compilée en WebAssembly (`revforge-render.wasm`, sous le WASI de node) sur les empreintes
`golden_vehicle_*` et `golden_host_*` : la même empreinte que `ctest`, et les mêmes mesures (distance de freinage, accélération
tenue, 0 à 100) qu'en natif.

## Ce que cela coûte

Mesuré sur la machine de développement (12 cœurs, partagés avec d'autres travaux au même moment : le meilleur de cinq essais),
30 s de pilote automatique (`revforge-render --scenario lap` en natif, `tools/bench_library.mjs` pour le WebAssembly sous node),
blocs de 128 échantillons à 44,1 kHz, physique comprise, sur un cœur ; entre parenthèses, la part d'un cœur que prend le temps
réel. Le WebAssembly coûte de 10 à 30 % de plus que le natif :

| Voiture | Natif mono | Natif stéréo | WebAssembly (node) mono | WebAssembly stéréo |
| --- | --- | --- | --- | --- |
| `city_14` | 1,13 s | 1,53 s | 1,46 s (4,9 %) | 1,65 s (5,5 %) |
| `v8_cross_plane` | 1,91 s | 2,10 s | 2,21 s (7,4 %) | 2,42 s (8,1 %) |

La brique véhicule, mesurée de même (`tools/bench_library.mjs`) : son châssis de référence à 120 Hz coûte 0,20 ms de
WebAssembly par image de 60 Hz (`hot_hatch_turbo`, `v8_cross_plane`), et 91 µs en natif par pas de 1/60 s sous l'hôte de test
(« La dynamique du véhicule » dans docs/modele.md) ; son son découplé, les quatre sources des roues et les sons du châssis compris,
prend de 10,6 à 12,7 % d'un cœur à 48 kHz en stéréo (le son de la voiture seul, de 5,5 à 8 %). La piste d'essai se mesure elle-même
dans le navigateur (Playwright, sans écran, rendu logiciel) : la physique de 0,3 à 0,5 ms par image de 60 Hz, le rendu de 2 à 5 ms
par image, et le son du worklet de 10 % (Firefox) à 26 % (Chromium) du temps réel, gonflé par le rendu logiciel qui partage les
cœurs. Un véhicule prend environ 54 ko du module, son son les 2,4 Mo de toute voix.

Mémoire par voiture : environ 1,6 Mo avec son son (les lignes à retard des dix sources, de l'écho et du rayonnement tout autour prennent 768 ko à 48 kHz, les convolutions
de l'habitacle et de l'échappement l'essentiel du reste), 2,4 Mo pour une voix (`revforge_sound_create`), dont les lignes sont deux fois plus longues, 1 à 1,4 Mo de plus dès qu'on en a demandé un calcul réduit, environ 30 ko sans son (la physique seule), plus son mémo quand le moteur
a des tables coûteuses (de quelques ko à quelques dizaines). Le module WebAssembly de la bibliothèque a une mémoire fixe de 24 Mo,
sans croissance : neuf voix ou une douzaine de voitures avec son, ou des centaines sans (`REVFORGE_LIBRARY_MEMORY_MB` à la configuration pour
la changer). Configurer une voiture (la créer, changer son moteur) coûte de moins d'une milliseconde à quelques dizaines (une
régulation de pression étalonnée) : à faire hors du fil audio quand on le peut.

## Les limites

- Le pneu de la brique véhicule n'a ni pression, ni température, ni usure ; ni mouillé, ni neige, ni glace ; il n'enveloppe pas un
  obstacle court ; le sol sous une roue est tenu plan pendant le pas du jeu. Son tableau de validation (docs/modele.md) dit où il
  reste loin des mesures : les essais limités par l'adhérence de 5 à 18 % en deçà.
- Une moto tombe si on la pousse assez : une bordure prise penché, un freinage à fond sur la glace. Son pilote a des gains cherchés, pas
  relevés sur quelqu'un.
- Un véhicule ne change de voiture qu'en repartant à l'arrêt (`revforge_vehicle_configure`) ; les roues d'un hôte n'ont pas d'ABS.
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
- Les retards de l'écoute saturent : peu à peu au-delà de 150 m pour une voix, à 110 m pour le son d'une voiture.
- Le son se juge à l'oreille : les mesures et les essais ne disent pas s'il sonne juste.
