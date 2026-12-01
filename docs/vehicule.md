# La dynamique du véhicule : étude

Cette étude prépare l'étape 3 : rendre Revforge intégrable dans un jeu vidéo, où le moteur physique du jeu (Unity, Godot, Rapier…) garde la caisse, un solide, et où Revforge prend tout ce qui tourne et touche la route : moteur, embrayage, boîte, différentiels, roues, pneus, ressorts, amortisseurs. Elle ne contient pas de code. Elle dit ce qu'il faut coder, avec quelles valeurs, d'où elles viennent, et comment on saura que c'est juste.

**Conventions.** Comme dans `docs/modele.md` :

- **lu** : la source a été lue pendant l'étude, son adresse est dans « Références » ;
- **lu (copie)** : lu, mais dans une copie hébergée par un tiers ;
- **vu cité** : lu dans un texte qui cite la source, ou dans le seul extrait qu'affichait un moteur de recherche ;
- **de mémoire** : rien n'a été vérifié ;
- **calculé** : un calcul fait pour l'étude, à partir de valeurs lues, montré ou refaisable (scripts gardés hors du dépôt) ;
- **supposé** : un choix, sans source.

Plusieurs livres de référence **n'ont pas été lus** : Pacejka (*Tyre and Vehicle Dynamics*), Milliken et Milliken (*Race Car Vehicle Dynamics*), Gillespie (*Fundamentals of Vehicle Dynamics*), Dixon (*The Shock Absorber Handbook*), Hucho, Katz, Rajamani, le *Bosch Automotive Handbook*. Ce qu'ils disent n'est cité que de seconde main, et marqué comme tel. Les notes de cours de Rill (Hochschule Regensburg, 2009), la thèse de Kutluay (TU Darmstadt, 2012), la base d'inerties de la NHTSA, les rapports FMVSS 126 et les essais de l'ADAC, eux, ont été lus.

**Reprise (décembre 2026).** Le premier conducteur de la piste d'essai a trouvé la caisse rebondissante et les pneus glissants au moindre virage. Les passages marqués **repris** corrigent l'étude d'après une seconde recherche : l'amortissement et le frottement sec, la géométrie de côté, les formes de pneu, l'ABS, l'effort au volant, les aides de direction, le départ des distances de freinage, la géométrie de l'ISO 3888-2. Ce qui est codé, et ce que cela donne, est dans `docs/modele.md`.

---

## 1. Le contrat avec le moteur physique du jeu

Le principe est retenu : le jeu garde la caisse, avec ses collisions ; Revforge prend ce qui tourne et touche la route. Reste à dire qui intègre quoi, à quelle cadence, et ce qui passe d'un côté à l'autre à chaque pas.

### Ce que font les autres

| Hôte | La roue tourne… | Le pneu | La suspension | Basse vitesse | Pas |
|---|---|---|---|---|---|
| Unity `WheelCollider` | intégrée par le moteur physique : masse (20 kg par défaut, « typiquement 20 à 80 »), `wheelDampingRate` 0,25, `rpm` en lecture | une courbe à deux morceaux, en long et en travers séparément (sommet 0,4 et 1, asymptote 0,8 et 0,5, raideur 1). Calculée hors du moteur physique : les `PhysicsMaterial` sont ignorés, un revêtement se fait en changeant les courbes | ressort et amortisseur vers une position cible (35 000 N/m, 4500 N·s/m, 0,5 ; course 0,3 m) ; point d'application réglable, « idéalement un peu sous le centre de gravité » | sous-pas : `ConfigureVehicleSubsteps(seuil, sous-pas en dessous, au-dessus)`. Forces calculées à chaque sous-pas, sommées et intégrées, puis appliquées à la caisse | 50 Hz |
| PhysX 5, *Vehicles* | masse et moment d'inertie (½ m r² conseillé). Sous un seuil de vitesse, l'angle s'intègre d'un mélange des vitesses de roulement et réelle : la rotation « devient souvent oscillante et instable » | raideurs linéaires (`longStiff` ; `latStiffY` ≈ 100 000, saturée au-delà de `latStiffX` = 2 à 3 fois la charge de repos), un graphe frottement-glissement à trois points. La charge est filtrée, car elle « dépend fortement du pas de temps ». Un exemple de *Magic Formula* est livré à part, avec ce conseil : « une cadence élevée, comme 1 kHz » | raideur = ω² × masse suspendue ; ζ de 0,8 à 1,2 conseillé ; √(m/k)/pas > 5 ; une contrainte quand la course ne suffit pas | « pneu collant » : sous 0,2 m/s pendant 1 s, la force du pneu devient une contrainte de vitesse sur la caisse. Dénominateurs minimaux du glissement : 1 m/s en travers, 0,1 et 4 m/s en long. À couper si le pas est petit | sous-pas par groupe |
| Godot `VehicleBody3D` | sans inertie : l'angle se déduit de la vitesse de la caisse au contact (`m_deltaRotation = v·dt/r`), amorti de 1 % par pas en l'air | une impulsion latérale qui annule le glissement (contrainte bilatérale), bornée par un cercle : force de suspension × `wheel_friction_slip` | raideur et amortissement **multipliés par la masse de la caisse** (`m_wheelsSuspensionForce = force * chassisMass`) : malgré les « N/mm » de la documentation, ce sont des s⁻² et des s⁻¹ par roue. Amortissement « 0,3 pour une voiture normale, 0,5 pour une voiture de course » | stable à l'arrêt, par la contrainte. La documentation prévient : la classe « n'est pas conçue pour une physique réaliste » | 60 Hz |
| Rapier `DynamicRayCastVehicleController` | « porté et modifié depuis `btRaycastVehicle` de Bullet » : mêmes défauts que Godot (5,88 ; 0,83 ; 0,88 ; 10,5 ; 6000) | idem | idem | idem | 1/60 s |
| Vehicle Physics Pro (Unity) | son propre solveur, à 1000 Hz : 20 sous-pas au pas de 0,02 s d'Unity ; « plus de 20 n'est ni nécessaire ni conseillé » | son propre modèle. Vitesse de la caisse et appui lus au moteur d'Unity, à son pas ; forces de pneu appliquées à ce pas | son propre composant | une « impulsion de pneu » garde le pneu adhérent quand il ne glisse pas, à baisser si elle fait trembler | 50 Hz pour la caisse, 1 kHz dedans |
| rFactor 2 | — | TGM : « un modèle à brosse, avec un anneau rigide à 6 degrés de liberté pour les modes » ; une table calculée hors ligne par une analyse quasi statique, lue en temps réel | — | — | non publié |
| BeamNG | — | le pneu est fait de nœuds, de poutres et de triangles (`pressureWheel`) | la caisse est souple | — | 2000 Hz selon un forum (vu cité) |

Tout est **lu** : documentation d'Unity 6 ; documentation de PhysX 5 (*Vehicles*), `PxVehicleTireParams.h` et `snippetvehiclecustomtire/VehicleMFTire.h` ; documentation de Godot et `scene/3d/physics/vehicle_body_3d.cpp` ; `src/control/ray_cast_vehicle_controller.rs` de Rapier ; vehiclephysics.com ; le guide du TGM de Studio 397. Les pas par défaut : 0,02 s d'Unity (cité par VPP), 60 Hz de Godot (`main.cpp`), 1/60 s de Rapier (`IntegrationParameters`). Assetto Corsa ne publie ni son pas ni son modèle de pneu : rien n'en est retenu.

Deux familles se dessinent. Godot, Rapier et Bullet font du pneu une **contrainte** : une impulsion annule le glissement, bornée par l'adhérence. C'est stable à tout pas, mais il n'y a ni courbe de glissement, ni roue qui patine, ni inertie de roue. Unity, PhysX et VPP en font une **force**, fonction du glissement ; ils doivent alors soit sous-découper le pas, soit basculer en contrainte à basse vitesse (le pneu collant de PhysX, l'impulsion de VPP). Revforge est de la seconde famille, au pas de 1 ms, et sa roue est déjà intégrée implicitement (`docs/modele.md`, « Le pneu, l'antipatinage et le départ »).

### Ce qui décide : la raideur du pneu face au pas de l'hôte

En travers, à vitesse v, un essieu de raideur de dérive C_α freine la vitesse latérale v_y du contact comme un amortisseur : F = C_α·v_y/v. Vu du contact, la caisse a une masse apparente m* qui compte sa rotation : 1/m* = 1/m + a²/I_zz, a la distance de l'essieu au centre de gravité. Intégrée explicitement au pas h de l'hôte, la vitesse latérale est multipliée à chaque pas par 1 − h·C_α/(v·m*). Elle oscille au-dessous de v = h·C_α/m*, et diverge au-dessous de la moitié.

Sur la compacte du § 3 (caisse suspendue de 1286 kg, I_zz de 2166 kg·m², essieu avant à 1,15 m du centre de gravité : m* = 720 kg, calculé) et le pneu du § 2 (C_α = 53 kN/rad à 4 kN, soit 107 kN/rad pour l'essieu) : **à 50 Hz, la vitesse latérale oscille sous 3 m/s et diverge sous 1,5 m/s ; à 1 ms, sous 0,15 et 0,07 m/s.** En long, roue bloquée ou tenue par le moteur, c'est la même chose avec la raideur de glissement (21,5 fois la charge par unité de κ, `tyre.hpp`). Ce n'est pas un défaut des moteurs de jeu : une force de pneu calculée une fois par pas de 20 ms ne peut pas être stable à basse vitesse. D'où le pneu collant de PhysX et l'impulsion de VPP.

La suspension pose la même question en vertical. La roue bat vers 12 Hz sur son pneu (§ 3) : 4 pas par période à 50 Hz, et √(m/k)/h = 0,65, quand PhysX demande plus de 5 pour un simple ressort. Une butée, plus raide encore, n'y tient pas.

### Recommandation : une copie de la caisse, intégrée à 1 ms

Revforge garde son pas fixe de 1 ms pour tout ce qu'il prend : roues (rotation et débattement), pneus et leur déformation, suspension, transmission. Pour que ces forces raides voient bouger la caisse pendant le pas de l'hôte, il intègre **une copie de la caisse**, à six degrés de liberté, avec la masse et les inerties que l'hôte lui donne :

1. Au début du pas, l'hôte donne l'état de sa caisse (position, orientation, vitesses linéaire et angulaire) et, pour chaque roue, le sol sous elle. Revforge recale sa copie sur cet état.
2. Revforge fait h / 1 ms sous-pas. À chacun, il calcule pneus, suspension et aérodynamique, les applique à sa copie avec la gravité, et intègre roues et caisse. Le sol de chaque roue est le plan (point, normale) que l'hôte a trouvé ; la roue le suit en se déplaçant avec la copie.
3. Il rend **la force et le couple moyens** : l'impulsion totale appliquée à la copie, gravité exclue, divisée par h. L'hôte les applique une fois, et intègre sa caisse avec ses collisions.

Si rien d'autre n'a touché la caisse, l'hôte arrive à la vitesse de la copie ; leurs positions diffèrent de h²/2 fois l'accélération moyenne (2 mm à 1 g et 50 Hz), et le pas suivant recale tout. Si un mur l'a touchée, la copie s'est trompée pendant un pas, et se recale ensuite. C'est ce que fait PhysX dans ses sous-pas (les forces y sont « sommées et intégrées », dit Unity), mais du côté de Revforge, qui ne dépend plus de l'intégrateur de l'hôte. Le pneu collant et l'impulsion adhérente deviennent inutiles : au-dessous de 0,1 m/s, c'est la déformation du pneu (§ 2) qui tient la voiture, comme un ressort amorti.

**Un couple, et pas seulement des forces aux roues.** Une force qui varie pendant le pas, appliquée en un point qui bouge, ne donne pas le moment de sa moyenne appliquée au point moyen. La force et le couple moyens autour du centre de gravité sont exacts. Les forces par roue sont rendues aussi, pour l'affichage et pour un hôte qui ne sait appliquer qu'une force en un point : l'écart reste petit.

**Le pas de l'hôte.** À 50 Hz, 20 sous-pas tombent juste. À 60 Hz (16,67 ms), Revforge alterne 16 et 17 sous-pas en gardant le reste, et divise l'impulsion des sous-pas faits par h : rien ne se perd sur la durée, et la copie a au plus 1 ms d'avance ou de retard. Un sous-pas de longueur variable casserait le pas fixe, donc le déterminisme et les empreintes.

**L'ordre des appels.** Le calcul se fait avant le pas physique de l'hôte, et ses forces s'appliquent dans ce même pas : `FixedUpdate` d'Unity, `_integrate_forces` de Godot, avant `PhysicsPipeline::step` de Rapier. Appliquées au pas suivant, elles arriveraient avec un pas de retard, de quoi faire osciller la suspension.

**Le son** suit les états à 1 ms (glissement, charge, débattement), pas les forces moyennées : la cadence de l'hôte ne s'y entend pas. Ce qui dépasse 500 Hz (crissement, vibreur, gravier) se synthétise à la fréquence audio à partir de ces états (§ 8).

### Le contrat, roue par roue et pas par pas

Une fois, au montage :

| Donnée | De qui | Note |
|---|---|---|
| Masse, centre de gravité et tenseur d'inertie de la caisse **suspendue** | Revforge les calcule (§ 3), l'hôte les règle sur son solide | Une seule source. L'hôte peut imposer les siens : Revforge les lit alors. Un hôte qui recalcule l'inertie depuis ses collisions (Unity le fait par défaut) ne suit plus la copie |
| Repère et unités | l'hôte | mètres, secondes, newtons ; un changement d'axes à l'entrée et à la sortie |
| Points d'attache des roues, axe de suspension, rayon | Revforge (de `BodySpec`), l'hôte peut les imposer | les lancers de rayon partent de là |
| Gravité | l'hôte | la copie en a besoin ; l'hôte l'applique seul à sa caisse |

À chaque pas de l'hôte :

| Entrée | Unité | Note |
|---|---|---|
| h | s | le pas de l'hôte |
| Position et orientation (quaternion) de la caisse, au centre de gravité | m | |
| Vitesses linéaire et angulaire | m/s, rad/s | repère du monde |
| Par roue : touché ou non ; distance le long de l'axe de suspension depuis le point d'attache | m | un rayon, ou mieux le balayage d'une sphère, de longueur course + rayon + marge |
| Par roue : point et normale du contact | m | le sol est ce plan pendant le pas |
| Par roue : vitesse du sol au contact | m/s | plateforme mobile ; zéro d'ordinaire |
| Par roue : revêtement | — | un identifiant (bitume, vibreur, herbe, gravier…) qui porte μ, la résistance au roulement, le relief fin et ce que le son en fait (§ 2, § 8) ; l'hôte peut y ajouter un facteur d'adhérence |
| Commandes | — | volant, accélérateur, frein, frein à main, embrayage, rapports : l'interface actuelle de Revforge |
| Vent | m/s | facultatif |

| Sortie | Unité | Note |
|---|---|---|
| Force moyenne et couple moyen autour du centre de gravité | N, N·m | repère du monde ; pneus, ressorts, amortisseurs, barres, butées, aérodynamique, réaction du moteur ; gravité exclue |
| Par roue : force moyenne et son point d'application | N, m | affichage, ou hôte qui n'applique que des forces en un point |
| Par roue : centre de la roue dans le repère de la caisse, angle de rotation, braquage, carrossage | m, rad | pour dessiner la roue |
| Par roue : κ, α, charge, part de l'adhérence utilisée, revêtement | — | traces, fumée, particules |
| État de fin de la copie | m/s, rad/s | pour que l'hôte voie s'il a divergé |

**Le revêtement porte le relief fin.** À 200 km/h sur des bandes au pas de 0,3 m, les chocs arrivent à 185 Hz (§ 8). Un lancer de rayon à 50 Hz ne les voit pas : il tombe au hasard sur une bosse ou un creux, et la suspension sauterait d'autant. Le relief (pas, hauteur, forme) appartient au revêtement, et Revforge l'applique sous la roue à chaque milliseconde, à la place qu'elle a. Le rayon ne donne que le sol moyen.

**Le rayon ou le balayage.** Unity lance un rayon depuis le centre de la roue ; PhysX propose rayon ou balayage d'un cylindre. Un rayon voit une marche quand le centre la franchit, pas quand le pneu la touche. Sur sol plat et pour les essais du § 7, c'est sans effet ; pour un jeu, le balayage d'une sphère est un meilleur défaut. L'enveloppement d'un obstacle court par le pneu (Pacejka, chapitre 10, de mémoire) reste hors champ.

### Les masses non suspendues

Godot, Rapier et Bullet n'ont pas de roue : le ressort s'appuie sur le sol à travers un pneu infiniment raide. Revforge garde les masses non suspendues comme degrés de liberté, intégrés à 1 ms :

- la roue bat vers 12 Hz sur son pneu (§ 3) : sur une bosse ou un vibreur, la charge, donc l'adhérence, varie à cette cadence, et un essieu raide décolle ;
- le pneu filtre les chocs : sans lui, une butée atteinte transmettrait sa force d'un coup à la caisse ;
- le son du vibreur, du gravier et du talonnement (§ 8) naît de ces mouvements.

Une masse non suspendue nulle reste possible : le pneu et le ressort sont alors deux ressorts en série, k = k_s·k_p/(k_s + k_p), et l'amortisseur s'y résout sans inertie. C'est un mode dégradé, pas le défaut. La masse du solide de l'hôte est la masse **suspendue** : la voiture moins ses quatre coins, qui portent leur poids jusqu'au sol par les pneus.

### Où s'appliquent les forces

Une force de pneu appliquée à la caisse au point de contact fait passer tout le report de charge par les ressorts : une suspension sans centre de roulis ni anti-plongée. Appliquée au centre de gravité, comme le conseille Unity pour éviter les tonneaux, elle n'en fait passer aucun. La règle qui garde le report juste : la force latérale de chaque essieu s'applique à la hauteur de son centre de roulis, la longitudinale à la hauteur que donnent les pourcentages d'anti-plongée et d'anti-cabrage, et la part du report qui passe par les bras (géométrique) s'ajoute à la charge des pneus et à la force verticale sur la caisse. Les hauteurs sont au § 3. Centres de roulis au sol et sans anti-plongée, on retrouve le premier cas.

### Supposé, et ce qui manque

- La copie ignore ce que l'hôte ajoute pendant le pas (collisions, autres forces) : elle se trompe pendant un pas, puis se recale. Un choc contre un mur donne donc un pas de forces calculées sur une caisse qui ne s'est pas arrêtée.
- Le sol est un plan pendant le pas de l'hôte : un dos d'âne à 100 km/h est vu par morceaux de 55 cm.
- Une caisse souple (BeamNG), un pneu à anneau rigide (rFactor 2) : hors champ.

---

## 2. Le pneu en glissement combiné

### Les modèles comparés

| | MF 5.2 (PAC2002) | MF 6.1 | « Pacejka 94/96 » des jeux | TMeasy (Rill) | Brosse (Fiala, Dugoff) |
|---|---|---|---|---|---|
| Glissement combiné | oui, par des fonctions de pondération (RBX, RCX…) ; un fichier qui n'en a pas retombe sur une ellipse (Chrono, lu) | oui | **non** : glissement pur seulement, le combiné laissé au jeu | **oui, sans paramètre de plus** : un glissement généralisé normé (Rill, éq. 3.128 à 3.133, lu) | Fiala : Fx et Fy séparés, seul μ suit le glissement total (Chrono, lu) |
| Sensibilité à la charge | oui (PDX2, PKX2, PKY2…) | oui | oui (b1, a1…) | oui : deux charges, F_N et 2F_N, interpolées (éq. 3.109 et 3.110, lu) | non (raideurs constantes) |
| Carrossage | oui | oui, raideur à part | oui | oui, par un « glissement de carrossage » (éq. 3.117, lu) | non |
| Moment d'autoalignement | chasse pneumatique et couple résiduel | idem | coefficients c, souvent omis (Edy, lu) | chasse relative (n/L)₀, passage à zéro, fin (lu) | à partir de la largeur |
| Paramètres | 120 coefficients et 33 facteurs d'échelle (fichier `Generic` de Chrono, compté) | 135 et 33, pression de gonflage comprise (exemple TNO, compté) | 32 environ, plus Mz | **environ 30** : 5 valeurs × 2 directions × 2 charges, 6 pour Mz, les raideurs et amortissements de la carcasse, la résistance au roulement | 6 environ, plus 2 longueurs de relaxation |
| Jeux publiés | rares, souvent d'origine floue | un exemple TNO de 205/60R15, très diffusé | plages par défaut ; « les vraies données sont protégées par les manufacturiers » (Edy, lu) | le tableau de Rill ; une estimation depuis la taille et l'indice de charge (Chrono, `GuessPassCar70Par`, lu) | génériques |
| Basse vitesse | κ diverge ; MF-Tyre ajoute VXLOW et des amortissements « artificiels » (PTX4, PTY3, lu dans les commentaires) | PhysX mêle le dénominateur à 7 m/s sous ce seuil (lu) | laissée au jeu | glissement rapporté à r·\|Ω\| + v_N, plus **une dynamique du premier ordre par la déformation du pneu** : à l'arrêt, la force est tenue (lu) | il faut ajouter une relaxation |

Le modèle à brosse est la théorie de référence (chasse de L/6 à faible dérive, que Rill retrouve : « (n/L)₀ = 0,167 ≈ 1/6 », lu), mais il ne retombe pas après le sommet sans paramètre ajouté. Les formules « 94/96 » des jeux n'ont pas de glissement combiné. MF 6.1 est le plus fidèle, et le moins conforme à la règle de Revforge : 135 coefficients ajustés sans signification isolée, et presque aucun jeu public dont on connaisse l'origine.

### Recommandation : TMeasy, avec la dynamique du premier ordre de Rill

1. **Chaque paramètre est une grandeur mesurable** : pente à l'origine, glissement et force du sommet, glissement et force en glissement franc, à deux charges. C'était déjà la démarche de `tyre.hpp`, qui tirait alors B, C et E de trois caractéristiques publiées.
2. **Glissement combiné, sensibilité à la charge et carrossage** viennent sans paramètre de plus.
3. **Un revêtement** se fait en multipliant s_M, F_M, s_S et F_S par μ_revêtement/μ_référence, sans toucher la pente à l'origine (Rill, éq. 3.111 : « the initial inclination will remain unchanged », lu). Chrono fait exactement cela.
4. **La basse vitesse** sort de la physique. Le pneu a une raideur et un amortissement de carcasse, c_x, d_x, c_y, d_y : sa force s'établit sur une longueur de relaxation qui en découle (r_x = r·|Ω|·τ_x, τ_x = d_x/c_x + f/(v*·c_x)), et qui suit la charge et le glissement comme les mesures. Rill (§ 4.2, lu) : le couple roue-pneu devient un oscillateur de 13 à 18 Hz, sans raideur en 1/v ; la vitesse de référence v_N devient indifférente, « any value of v_N < 1 m/s will be possible ; v_N = 0,01 m/s was chosen here ». À 1 kHz, ω·h ≈ 0,1 : le mode est résolu. Pour l'arrêt complet, Rill retire v_N de la vitesse de transport et borne √(F_x² + F_y²) par F_M : « existing tire forces will be maintained now ». La voiture tient en pente, sans le pneu collant de PhysX ni le plancher de 1 m/s de `tyre.hpp`.
5. **Le coût** : quelques divisions et une hypoténuse par roue, quand le MF demande plusieurs arcs tangentes et sinus (PhysX remplace même l'arc tangente par une approximation, « plus de 10 % » de gain, lu).

Ses limites : un moment d'autoalignement plus simple, et un ajustement moins fin que le MF sur des données d'essai. Chrono le valide contre des fichiers PAC02 convertis et des essais (lu). Si un fichier `.tir` existe pour un pneu, on peut en tirer hors ligne les points caractéristiques.

**Le glissement de TMeasy n'est pas celui de `tyre.hpp`.** Rill rapporte le glissement longitudinal à la vitesse de la roue : s_x = −(v_x − r·Ω)/(r·|Ω|), soit s_x = κ/(1 + κ) avec le κ de la SAE J670 (calculé) ; en travers, s_y = −v_y/(r·|Ω|) ≈ tan α. Même pente à l'origine ; mais un sommet symétrique à s_x = ±0,12 tombe à κ = +0,136 en traction et −0,107 au freinage. Une roue qui patine sur place donne s_x → 1 ; une roue bloquée, s_x → −∞, et la force reste F_S.

### Les jeux de paramètres

**Le tableau de Rill** (notes de cours *Vehicle Dynamics*, Hochschule Regensburg, mars 2009, tableau 3.4 p. 48, lu ; mêmes valeurs dans son *Short Course* de 2007). Un pneu de tourisme « standard », sans dimension. Les charges sont **4,0 et 8,0 kN**, pas 3,5 et 7 kN comme on le cite parfois (les figures du même texte utilisent 3,5 kN et ses multiples).

| | F_z = 4 kN | F_z = 8 kN |
|---|---|---|
| dF_x0 | 120 kN (30 par unité de charge) | 200 kN (25) |
| s_xM ; F_xM | 0,110 ; 4,40 kN (μ_x = 1,10) | 0,100 ; 8,70 kN (1,09) |
| s_xS ; F_xS | 0,500 ; 4,25 kN | 0,800 ; 7,60 kN |
| dF_y0 | 55 kN/rad (13,75 par unité de charge) | 80 kN/rad (10,0) |
| s_yM ; F_yM | 0,200 (11,3°) ; 4,20 kN (μ_y = 1,05) | 0,220 (12,4°) ; 7,50 kN (0,94) |
| s_yS ; F_yS | 0,800 ; 4,15 kN | 1,000 ; 7,40 kN |
| (n/L)₀ ; s_0y ; s_Ey | 0,178 ; 0,200 ; 0,350 | 0,190 ; 0,225 ; 0,375 |
| Carcasse | c_x = 160 kN/m, d_x = 500 N·s/m ; c_y = 180 kN/m, d_y = 250 N·s/m ; v_N = 0,01 m/s (fig. 4.3 et 3.45) | |

**L'exemple TNO MF 6.1, 205/60R15** (`sample.tir` d'ExternData, licence BSD ; R₀ = 0,3135 m, F_z0 = 4000 N ; les mêmes coefficients sont dans l'exemple de PhysX). Coefficients lus ; grandeurs **calculées** par les formules MF standard, celles du code de Chrono et de PhysX :

| F_z | K/F_z | μ_x | κ au sommet | F(κ = ±1)/sommet | C_α | C_α/F_z (/rad) | μ_y | α au sommet | chasse à 0,5° | M_z max |
|---|---|---|---|---|---|---|---|---|---|---|
| 2 kN | 18,2 | 1,084 | 0,143 | 0,72 | 32,9 kN/rad | 16,5 | 0,911 | 8,3° | 14 mm | 13 N·m à 2,5° |
| 4 kN | 21,7 | 1,042 | 0,122 | 0,71 | 53,4 kN/rad | 13,3 | 0,878 | 9,0° | 28 mm | 47 N·m à 2,8° |
| 6 kN | 23,3 | 1,001 | 0,116 | 0,72 | 60,8 kN/rad | 10,1 | 0,846 | 10,6° | 41 mm | 88 N·m à 3,2° |
| 8 kN | 23,5 | 0,959 | 0,120 | 0,74 | 60,6 kN/rad | 7,6 | 0,814 | 12,8° | 53 mm | 130 N·m à 3,8° |

**Bakker, Nyborg et Pacejka**, SAE 870421 (1987), repris par Wong, *Theory of Ground Vehicles*, 4ᵉ éd., tableaux 1.6 à 1.8 (vu cité, calculé) : à 4 kN, μ_x = 1,06, K/F_z = 30,6, sommet à 10,5 %, 0,65 du sommet roue bloquée ; μ_y = 0,91, C_α/F_z = 14,9, sommet à 11,8°, chasse de 29 mm. Les deux jeux se recoupent, sauf la raideur de glissement.

**Chrono, `GuessPassCar70Par`** (lu) : des paramètres TMeasy normés, « gained from data set containing original data from Pacejka book », appliqués à une charge nominale tirée de l'indice de charge (la moitié de la charge maximale, corrigée de la pression). À p_n et 2p_n : dF_x0/F_z = 18,4 et 19,5 ; s_xM = 0,139 ; F_xM/F_z = 1,13 et 1,09 ; F_xS/F_xM = 0,71 ; dF_y0/F_z = 16,0 et 12,9 ; s_yM = 0,149 et 0,185 ; F_yM/F_z = 1,00 et 0,91 ; s_yS = 0,97 et 1,07 ; F_yS/F_yM = 0,83 et 0,85 ; s_0y = 0,16 et 0,20.

**Pneu sport et semi-slick : aucun jeu mesuré et sourcé.** Le fichier `Sedan_Pac02Tire.tir` de Chrono (« 245/40 R 18 ») est identique octet pour octet à celui de l'Audi : un fichier générique, sans mesure (lu ; μ_x = 1,17, μ_y = 1,05, C_α/F_z = 17,4 à 4 kN, calculé). Vehicle Physics Pro écrit que des slicks « peuvent atteindre 1,7 à 1,9 », sans mesure citée (lu). Les données Calspan du TTC sont réservées à leurs membres. Un résumé de la SAE (2026-26-0578, vu cité) prévient : sur banc intérieur, le μ de freinage est 10 à 16 % plus haut et la raideur de glissement 30 à 50 % plus haute que dehors.

### Le jeu recommandé

La **forme** vient de l'exemple TNO, le seul pneu mesuré dont les coefficients sont publics, et le plus proche du pneu actuel (même K/N). Ce que TNO ne donne pas en TMeasy vient de Chrono et de Rill. Valeurs rapportées à la charge :

| Grandeur | à F_N | à 2F_N | Source |
|---|---|---|---|
| dF_x0/F_z | 21,7 | 23,5 | TNO, calculé |
| s_xM | 0,12 | 0,12 | TNO, calculé : κ* de 0,122 et 0,120, soit s_x de 0,11 en traction à 0,14 au freinage |
| F_xM/F_z | 1,04 | 0,96 | TNO |
| s_xS | 0,50 | 0,50 | supposé : κ = 1 en traction ; Rill à 4 kN |
| F_xS/F_z | 0,74 | 0,71 | TNO, calculé : 0,71 à 0,74 du sommet à κ = ±1 |
| dF_y0/F_z | 13,3 /rad | 7,6 /rad | TNO, calculé |
| s_yM | 0,16 (9,0°) | 0,23 (12,8°) | TNO, calculé |
| F_yM/F_z | 0,88 | 0,81 | TNO, calculé |
| s_yS ; F_yS/F_yM | 0,97 ; 0,83 | 1,07 ; 0,85 | Chrono |
| (n/L)₀ ; s_0y ; s_Ey | 0,178 ; 0,16 ; 0,97 | 0,19 ; 0,20 ; 1,07 | Rill, Chrono |
| c_x ; d_x | 160 kN/m ; 500 N·s/m | | Rill |
| c_y ; d_y | 180 kN/m ; 250 N·s/m | | Rill |
| v_N | 0,01 m/s | | Rill |

F_N = 4 kN pour le 205/60R15 de TNO. Pour une autre taille, F_N suit la charge maximale de l'indice : 4 kN × (charge maximale / 615 kg), l'indice 91 du 205/60R15 (supposé : c'est la règle de Chrono, rapportée à TNO). C'est ainsi qu'un pneu arrière plus large raidit l'arrière d'une supercar (§ 7).

**Le niveau d'adhérence selon le pneu.** Aucune donnée de pneu publique n'existe au-delà du tourisme. Le niveau se prend donc aux essais de voitures, par un facteur λ_μ sur s_M, F_M, s_S, F_S, la forme restant celle de TNO (supposé) :

| Pneu | λ_μ | D'où |
|---|---|---|
| Tourisme, toutes saisons | 1,00 | TNO tel quel. Contrôle calculé : à 0,85 g, les quatre pneus de la compacte, chargés de 1,4 à 6,3 kN, donnent encore 0,87 g en moyenne, pour 0,82 à 0,87 g mesurés en pneus toutes saisons (Car and Driver, § 7) |
| Été | 1,12 | rapport des décélérations d'une même voiture selon ses pneus : BMW 330i, été 36,6 m contre 39,6 à 43,8 m en quatre saisons (*sport auto* 11/2020, lu), soit 1,08 à 1,20 ; Hyundai Kona, 36,1 contre 40,3 m (ADAC, lu), 1,12 |
| Sport (UHP) | 1,18 | **tiré du skidpad** des coupés et supercars en pneus de série (Car and Driver, 0,97 à 1,05 g), rapporté aux 0,86 g du tourisme (calculé) |
| Semi-slick | 1,30 | **tiré du skidpad** des supercars en Trofeo R (1,10 à 1,13 g) |
| Slick | — | aucune mesure publiée : pas de défaut |

Pour l'UHP et le semi-slick, le skidpad fixe donc le niveau, et ne peut plus le vérifier : c'est le freinage qui le fait (§ 7). Ce sont les deux seuls chiffres calés sur un essai de voiture ; ils le restent tant qu'aucune donnée de pneu ne les remplace.

### Sensibilité à la charge, relaxation, autoalignement, carrossage

| Grandeur | Valeur | Source |
|---|---|---|
| μ, de F_N à 2F_N | −8 % en long, −7 % en travers (TNO) ; −9 % et −8 % (Bakker) ; −1 % et −11 % (Rill) | calculé, lu |
| K/F_z | **croît** avec la charge en MF (21,7 → 23,5 ; 30,6 → 36,7) ; décroît chez Rill (30 → 25) | calculé, lu |
| C_α/F_z | chute : 13,3 → 7,6 (TNO), 14,9 → 7,3 (Bakker) ; C_α plafonne vers 6 kN | calculé |
| Relaxation latérale, α → 0 | ≈ 0,36 m à 2 kN, 0,56 m à 4 kN, 0,62 m à 6 kN ; ≈ 0,2 m à 3° et 0,07 m à 10° | mesures de van der Jagt (thèse, TU Eindhoven, 2000), lues sur la figure 3.43 de Rill |
| Relaxation, TNO | 0,29 / 0,48 / 0,56 m à 2 / 4 / 8 kN en travers ; 0,62 m en long | calculé |
| Ordre de grandeur | « à la charge nominale, la relaxation est de l'ordre du rayon de la roue » | Pacejka 2006, p. 22, vu cité |
| Chasse pneumatique à faible dérive | 14, 28, 41, 53 mm à 2, 4, 6, 8 kN (TNO) ; 14, 29, 42, 58 mm (Bakker) | calculé |
| Chute de M_z | maximum vers 2,5 à 4,6° ; la chasse s'annule avant le sommet de F_y (8,4° pour un sommet à 11,8°, Bakker, 4 kN) : le volant s'allège à la limite | calculé |
| Raideur de carrossage | ≈ 0,9·F_z par radian (TNO, 3,6 kN/rad à 4 kN, 6,7 % de C_α) ; 0,85·F_z (Bakker) | calculé |

Le modèle à relaxation de Rill donne la relaxation sans la saisir : ≈ dF_y0/c_y = 55/180 ≈ 0,31 m à faible dérive et à basse vitesse, plus d_y·v/c_y (calculé), du même ordre que les mesures.

### La résistance au roulement

| Source | Valeur |
|---|---|
| Revforge aujourd'hui (`powertrain.cpp`) | 0,0095, fixe |
| Règlement (UE) 2020/740, pneus C1, mesure ISO 28580 (80 km/h, 80 % de la charge maximale, tambour) | classes A ≤ 6,5 N/kN ; B 6,6 à 7,7 ; C 7,8 à 9,0 ; D 9,1 à 10,5 ; E ≥ 10,6 (lu) |
| Pauwelussen, cité par Kusaka et al. (*Honda R&D Technical Review*, 2019, lu) | f_R = f_R0 + f_R1·(V/100) + f_R4·(V/100)⁴, V en km/h ; f_R0 = 0,008 à 0,010, f_R1 = 0,0010 à 0,0025, f_R4 = 0,0002 à 0,0004 |
| Wong, éq. 1.1 (lu) | 0,0136 + 0,40·10⁻⁷·V², pneu radial ancien |

Recommandé : la forme de Pauwelussen avec f_R1 = 0,0015 et f_R4 = 0,0003 (milieu des plages, supposé), et f_R0 = 0,0082 pour retrouver les 0,0095 actuels à 80 km/h (calculé) : 0,0090 à 50 km/h, 0,0110 à 130 km/h. Elle s'applique comme un couple sur la roue, F_z·f_R·r, et non plus comme une force sur la caisse (`roadLoadN`).

### Les revêtements

| Revêtement | μ au sommet | μ bloqué | Résistance au roulement | λ_μ et f_R retenus | Source |
|---|---|---|---|---|---|
| Bitume ou béton sec | 0,8 à 0,9 | 0,75 | 0,013 (Bosch) | 1 ; f_R du pneu | Wong, tableaux 1.1 et 1.2, d'après Taborek 1957 et Bosch (lu) |
| Vibreur | aucune valeur trouvée | | | 1, et son relief (§ 8) | la surface reste une route (supposé). L'annexe O de la FIA ne demande que d'éviter l'accumulation de peinture (lu) |
| Herbe sèche | 0,45 (prairie, herbe courte) | 0,36 à 0,38 (ray-grass, voiture freinée, 35 à 45 km/h) | « champ » 0,1 à 0,35 | 0,45 ; 0,10 | Cenek, Jamieson et McLarin (Opus, NZ, lu) ; Limpert, via Marks (vu cité) ; Wong, tableau 1.1. Aucune source pour un gazon tondu : f_R supposé, au bas de la plage |
| Gravier de route (tassé) | 0,6 | 0,55 | 0,02 (roulé) à 0,05 (non revêtu) | 0,7 ; 0,03 | Wong, tableaux 1.1 et 1.2 (lu) |
| Bac à graviers (16 à 32 mm, 0,5 m) | | 0,40 à 0,70 (gravier meuble, Baker) | **≈ 0,3 g de décélération en roue libre**, jusqu'à 0,9 g en freinant | 0,6 ; 0,3 | Ambrož, Trajkovski et Kunc, *Sustainability* 12(5), 2020 (résumé lu). L'enfoncement se traduit en résistance au roulement (supposé) |
| Mouillé (hors champ) | 0,5 à 0,7 (bitume) | 0,45 à 0,6 | | — | Wong, tableau 1.2 (lu) ; herbe mouillée 0,15 à 0,25 |

λ_μ multiplie les points s_M, F_M, s_S, F_S du pneu (Rill, éq. 3.111). Ces μ sont des moyennes sur une voiture freinée ou glissant jusqu'à l'arrêt, ramenées au bitume sec de la même source.

### Ce que devient `tyre.hpp`

`tyre.hpp` reste le pneu du modèle interne et des roues d'un hôte (`WheelLink::Tyre`). Il a depuis pris les quatre coefficients F_x de l'exemple de TNO, celui de la brique ; les faits, vérifiés une seconde fois à la source, et ce que cela change sont dans « La loi du pneu » de `docs/modele.md`.

1. **K/N = 21,5 était confirmé** : 21,51 (Pacejka 2002, vu cité), 21,69 (TNO, lu), 22,3 (fichier générique de Chrono). D'autres sources donnent 30 (Rill, Bakker, Weber). C'est maintenant 21,687 (PKX1). Il lui manque sa dépendance à la charge.
2. **μ = 1,05 était un μ de tourisme**, cohérent avec TNO (1,04), Bakker (1,06), Rill (1,10). C'est maintenant 1,0422 (PDX1). Il lui manque sa sensibilité à la charge, qui compte dès que les roues d'un essieu sont séparées (étape 2).
3. **C = 1,5 tenait, mais pas sa source.** Le rapport bloqué/sommet de 0,76 était dans la fourchette publiée (0,65 Bakker, 0,66 Pacejka 2002, 0,71 TNO et Chrono, 0,80 Weber, 0,83 à 0,94 Wong, 0,97 Rill). Mais le tableau de Bosch qu'il citait est rangé par état de la route : 0,85 est le sec et 0,65 le mouillé (0,2 mm d'eau), tous deux des adhérences μ_HF, au sommet (vu cité, par deux extraits concordants : les colonnes chez Reif, Springer, 2014 ; les valeurs dans un autre volume de Bosch). C'est maintenant 1,579 (PCX1), et 0,71 en glissement franc.
4. **E = −0,45 n'avait pas d'appui avec cette raideur**, et cette étude allait trop loin en écrivant que tous les ajustements ont E > 0 : ceux qu'elle avait lus, oui (0,11 TNO, 0,34 Pacejka 2002, 0,43 à 0,78 Bakker), mais un Hankook 205/65R15 (−0,46, Cabrera et al., 2018), un 245/60R16 (−0,18, IIT Madras) et un Continental 225/50R18 (−2,0 à 4 kN) ont E < 0. Ce qui ne tient pas est l'assemblage : à K/N ≈ 21, les ajustements placent le sommet à 12-16 %, pas à 11 % ; un sommet à 8-11 % va avec K/N de 27 à 38. C'est maintenant 0,111 (PEX1), et un sommet à 12,2 %.
5. **Le plancher de 1 m/s** disparaît dans la brique, remplacé par v_N = 0,01 m/s et les deux déformations de carcasse par roue. Il reste dans `tyre.hpp`, où il est le VXLOW du fichier. L'intégration implicite de la roue (`TyreContact::perWheelMs`) reste aussi. Le domaine de l'ajustement (|κ| ≤ 1) y borne la force, comme le glissement franc de TMeasy.
6. **Les cibles** de la brique s'expriment en s_x ; celles du modèle interne restent en κ (κ* = 0,122 en sport, 0,066 en complet), et le passage de rapport « au-delà du sommet » aussi.

### Les formes de pneu (repris)

Un seul échantillon, celui de TNO, ne représente pas les pneus des voitures essayées. Les jeux Magic Formula publics, évalués à leur propre F_N (4 kN × charge maximale / 615 kg) et à 2·F_N (coefficients lus, grandeurs calculées ; μ_x au freinage) :

| Jeu | F_z | K/F_z | μ_x (κ) | bloqué/sommet | C_α/F_z | μ_y (α) |
|---|---|---|---|---|---|---|
| TNO 205/60R15 | 4,0 / 8,0 kN | 21,7 / 23,5 | 1,042 / 0,959 (0,12) | 0,71 / 0,74 | 13,3 / 7,6 | 0,878 / 0,814 (9,1 / 13,1°) |
| MSC PAC2002 235/60R16 | 5,2 / 10,4 | 22,7 / 29,2 | 1,162 / 0,986 (0,15) | 0,72 / 0,81 | 17,0 / 10,2 | 1,036 / 0,842 (10,9 / 14,9°) |
| Continental UC6 225/50R18 (MF 6.2, 2020, Tencent TAD_Sim) | 4,49 / 8,98 | 29,9 / 34,7 | 1,234 / 1,106 (0,104 / 0,070) ; traction 1,356 / 1,181 | 0,82 / 0,80 | 19,6 / 13,4 | 1,130 / 0,885 (6,4 / 6,1°) |
| PAC2002 185/80R14 (Chrono) | 4 / 6 | 19,9 / 21,3 | 1,086 / 1,044 | 0,76 | 11,5 / 7,9 | 0,931 / 0,838 |

Écartés, leurs en-têtes le disant : CarSim 225/60R18 (« does not relate to any existing tire »), KT 245/60R16, les pneus de Simscape (génériques), la 205/55R16 de Lagrange.

Sur la route : 225/45R17 été, μ_x 1,20 à 4 kN, K/F_z 37, sommet à 6-8 % (Svendenius, Lund 2007, lu) ; 195/65R15 été, μ_x 1,11 / 1,08 / 1,05 à 3,5 / 4,0 / 4,5 kN, μ_y 0,94 / 0,85 / 0,74 à 2 / 3,5 / 5 kN (Klempau, Darmstadt 2004, lu sur figure) ; treize toutes saisons 225/60R16 à 64 km/h, μ_x moyen 0,974 sur enrobé et 1,014 sur béton, UHP d'été 1,067 fois plus (DOT HS 811 154, lu) ; μ_x 1,063 / 1,026 / 0,997 à 20 / 40 / 64 km/h (DOT HS 809 747, lu). Le banc est 10 à 16 % au-dessus de la route en long (SAE 2026-26-0578, vu cité) ; aucun rapport publié en travers.

Le niveau en long de l'étude tient (1,04, toutes saisons), comme ses λ_μ : toutes saisons → été, 1,05 à 1,15 au freinage et 1,06 à 1,10 au skidpad sur une même voiture (Maverick 1,146 et 1,059, Civic Si 1,11 et 1,10, i20 N 1,054, Série 3 1,105) ; semi-slick, 1,09 à 1,12 fois l'UHP à chaud, 0,93 à 1,0 à froid ; slick, ≈ 1,23 (vu cité). Ce qui ne tient pas, c'est la forme : la raideur de dérive et la position du sommet. D'où deux autres formes au même niveau, l'une de la moyenne de TNO, de PAC2002 et de Chrono (pneus hauts), l'autre de l'UC6 (pneus bas) ; TNO reste aux années 80.

### Supposé, et ce qui manque

- Les deux λ_μ tirés du skidpad, et la forme de TNO prêtée à tous les pneus : un UHP est plus raide en dérive (17,4 par unité de charge dans le fichier générique de Chrono, contre 13,3).
- s_xS = 0,5 et la mise à l'échelle de F_N par l'indice de charge.
- Ni pression de gonflage, ni température, ni usure.
- Le vibreur n'a pas de μ publié ; le gazon tondu, pas de résistance au roulement.
- Le mouillé, la neige, la glace : hors champ.

---

## 3. La suspension

### Fréquences propres

| Catégorie | Fréquence de caisse | Source |
|---|---|---|
| Voitures de tourisme | 0,5 à 1,5 Hz | Giaraffa, OptimumG, *Tech Tip: Springs & Dampers*, partie 1 (lu (copie)) |
| Berlines de course, monoplaces à appui modéré | 1,5 à 2,0 Hz | idem |
| Course à fort appui | 3,0 à 5,0 Hz et plus | idem |
| Routières peu sportives ; sportives | 0,5 à 1 Hz ; 1 à 1,5 Hz | HP Academy (lu) |
| Circuit à faible appui ; appui moyen | 1,5 à 2,5 Hz ; 2 à 3,5 Hz | HP Academy (lu) |
| Renault Clio R.S. 200 EDC, châssis Sport ; Cup | 1,45 / 1,5 Hz ; 1,6 / 1,6 Hz (avant / arrière) | fiche technique Renault, 2013 (lu (copie)) |

Ces fréquences sont celles de la caisse sur ses ressorts, raideur à la roue K_w = 4π²·f²·m_s, sans le pneu (OptimumG). Le pneu en série les abaisse de 3 à 5 % (calculé, tableau plus bas).

**L'arrière plus raide que l'avant** (critère d'Olley) : « un écart courant est de 10 à 20 % », pour que l'arrière rattrape l'avant sur une bosse et limite le tangage ; les voitures de course, mieux amorties, ont parfois l'avant plus raide (OptimumG, lu (copie)).

### Amortissement

| Donnée | Valeur | Source |
|---|---|---|
| ζ des voitures de tourisme | « environ 0,25 » | OptimumG, partie 3 (lu (copie)) : une règle, sans vitesse ni mesure |
| ζ typique des voitures de tourisme | 0,2 à 0,4 | Gillespie, chapitre 5, résumé dans le cours TTC066 (vu cité) |
| ζ de base en course | 0,65 à 0,70 | OptimumG, parties 3 à 6 (lu (copie)) |
| ζ conseillé par PhysX | 0,8 à 1,2 | documentation PhysX 5 (lu) : un choix de jeu, pas une voiture |

**Repris.** Ces règles ne disent pas à quelle vitesse ζ vaut 0,25, et oublient le frottement sec. Les courbes réelles :

| Voiture | Donnée | Source |
|---|---|---|
| Volvo « standard dynamic » | avant, détente / compression (N) à 0,052, 0,131, 0,262, 0,393, 0,524, 1,047 m/s : 459/388, 1153/633, 1449/735, 1653/857, 1837/980, 2673/1592 ; arrière 367/184, 1143/408, 1469/531, 1612/592, 1776/633, 2449/837 ; ζ moyen 0,77 / 0,71 / 0,44 / 0,33 / 0,28 / 0,21 ; ζ de roulis 0,78 à 10 °/s, 0,54 à 20, 0,40 à 30, 0,29 à 60, 0,22 à 115 | Albinsson et Routledge, Chalmers 2013:47 (lu, sur les figures) |
| Honda Civic 2007 | 4,708 kN·s/m à l'avant, 1 à 4 Hz ; 3,662 / 2,452 sur toute la bande ; 54° de phase mesurés au mode de caisse contre 37° du modèle linéaire | Bennett 2012 (lu) |
| Mini Cooper | 48 et 32,2 kN/m, 4500 et 1660 N·s/m : ζ 0,55 et 0,34 | Ibicek, Oxford Brookes 2012 (lu) |
| Hillman Minx 1968 | hydraulique progressif, ζ 0,34 ; 0,41 avec le frottement | Watson, Aston 1970 (lu) |
| Voitures américaines vers 1970 | 12 et 21 % du critique | HVOSM (lu) |
| VAZ-2110 ; Moskvich 2141 arrière, à 0,31 m/s | 752/153 et 799/247 N ; 1127/284 N | tarages d'usine (vu cité) |
| Porsche 964 Carrera RS, à 0,5 m/s | 259/84 et 415/237 daN | forum (vu cité) |
| Mercury Tracer, roulis | ζ 0,21 lâchée à l'arrêt ; 0,56 à 0,70 en roulant | Cameron, Penn State 2005 (lu, calculé) |
| Coude | 0,13 à 0,15 m/s | grille VDA ; Kraft, KIT (lu) |

**Le frottement sec**, par roue : MacPherson avant 135 à 155 N (Civic), 158 (Isuzu D-Max), 222 (Minx), 133 à 245 (berlines américaines, TTI 140-9) ; essieu de torsion 70 à 90 (Civic), 20 (Agila) ; essieu rigide à lames 111 (Minx), 18 à 222 (TTI) ; tige d'amortisseur seule 35 à 50 (Stretz 2012, Kłockiewicz 2023) (lus). Déplacement caractéristique : au plus 0,2 mm à la résolution des boucles de Bennett, aucune valeur publiée. **Pneu**, en vertical : 163 N·s/m à l'arrêt, 109 à 30 km/h, 53 à 45 km/h, 147 à 165 sous 2° de dérive (Besselink et al. 2023, lu).

**La géométrie de côté** : Acura RSX, 16 % d'anti-plongée, 59 % d'anti-soulèvement, 8,8 % d'anti-cabrage en traction (plans mesurés, kktse, lu) ; tourisme 14 à 48 % et 40 à 120 % (Heißing et Ersoy, vu cité), moins de 40 % à l'avant (Polytechnique de Turin, lu) ; Dodge Viper 32, 23 et 30 % (vu cité). **Plongée** : VW Polo, 1,63 °/g, cabrage 2,53 (Jensen et al. 2025, lu). **Carrossage et pince statiques** : Golf −0,5°/−1,33°, 10′ par essieu ; Fiesta −0,7°/−1,5° ; Model Y −0,5°/−1,0° (lus) ; BMW M3 E46, Porsche 991, Corvette C7 (vus cités).

### Roulis et barres

Le gradient de roulis dû aux ressorts et aux barres : φ/a_y = m_s·g·(h_s − h_ra)/K_φ, avec K_φ la raideur totale au roulis et h_ra la hauteur de l'axe de roulis sous le centre de gravité. Les ressorts d'un essieu donnent K_w·t²/2 ; **la barre est ce qui leur manque** pour atteindre le gradient et la part avant visés (calculé, d'après OptimumG partie 2, lu (copie)).

| Donnée | Valeur | Source |
|---|---|---|
| Part avant de la raideur au roulis | point de départ : part avant du poids + 5 points | OptimumG, partie 2 (lu (copie)) |
| SUV génériques modélisés | part avant 64 à 72 % ; 8,3 à 8,4 °/g | Allen et al., SAE 2003-01-0966, tableau 6 (lu (copie)) |
| Voitures de tourisme mesurées | 4,93 et 6,62 °/g (deux voitures GM do Brasil) | Vilela et Barbosa, *JBSMSE* 33(4), 2011 (lu) |
| Berlines de course à faible appui ; voitures à appui | 1,0 à 1,8 °/g ; 0,2 à 0,7 °/g | OptimumG, partie 2 (lu (copie)) |

Aucun gradient de roulis mesuré n'a été trouvé pour une sportive ou une supercar.

### Débattements et butées

| Donnée | Valeur | Source |
|---|---|---|
| Compression d'une routière | au moins 50 mm, de préférence 100 ; une grande berline : 100 mm en compression, 120 à 135 mm en détente | forum eng-tips (vu cité) |
| Butées en polyuréthane microcellulaire | courbe progressive : « plus rigide à mesure que la déformation augmente » ; réglable par sa forme | BASF Cellasto (lu) |
| Une butée mesurée | 550 à 775 N à 50 % de déformation, 793 à 1362 N à 60 %, 65 à plus de 75 % sous 10 kN : un facteur 10 environ entre 60 et 75 % | brevet DuPont US 8 657 271 B2, quasi statique (vu cité) |

Aucune courbe de butée de voiture de série n'a été publiée. Le défaut proposé : une raideur nulle avant l'engagement, puis une loi qui passe de la raideur du ressort à dix fois plus sur les derniers millimètres (supposé, d'après la forme du brevet DuPont).

### Masses non suspendues, pneu, centres de roulis

| Donnée | Valeur | Source |
|---|---|---|
| Honda Civic 2007, 17 pouces, pesée | 38,3 et 38,6 kg à l'avant, 43,3 et 41,0 kg à l'arrière, par coin | Bennett, thèse, Oxford Brookes, 2012, tableau 5-3 (lu) |
| Renault Clio R.S. 200, disques de 320 mm | 110 kg à l'essieu avant, 90 kg à l'arrière | fiche Renault (lu (copie)) |
| Raideur verticale du pneu, 205/60R15 à 2,2 bar | 210 à 218 kN/m (TNO 6.1) ; 237 kN/m (exemple CarMaker) | fichiers `.tir` (lu (copie)) |
| Civic 2007, raideur dynamique au banc | 248 kN/m à l'avant, 226 kN/m à l'arrière ; les 17 pouces « environ 80 N/mm plus raides » à l'arrière que les 16 | Bennett 2012, tableau 6-3 (lu) |
| Battement de roue | 11 à 13 Hz | Gillespie, via TTC066 (vu cité) |
| Centres de roulis, Clio R.S. (pseudo-MacPherson, essieu souple) | 80 mm à l'avant, 150 mm à l'arrière | fiche Renault (lu (copie)) |

Les autres centres de roulis du tableau par carrosserie sont **supposés**, par architecture.

### Les inerties de la caisse

**La base de la NHTSA** (Heydinger et al., « Measured Vehicle Inertial Parameters – NHTSA's Data Through November 1998 », SAE 1999-01-1336, lu (copie)) : 496 mesures de voitures complètes, inerties autour du centre de gravité, à 1 ou 2 % près. Rapportées à la voie T et à l'empattement L (k_x = I_xx/(m·(T/2)²), k_y = I_yy/(m·(L/2)²), k_z = I_zz/(m·(L/2)²)), sur les seules mesures à vide (calculé, médiane et 10ᵉ-90ᵉ centiles) :

| Classe | n | Masse | h CG | k_x | k_y | k_z |
|---|---|---|---|---|---|---|
| Voitures (berlines, coupés, bicorps, breaks) | 91 | 1279 kg | 0,534 m [0,511 ; 0,559] | 0,668 [0,618 ; 0,731] | 0,998 [0,867 ; 1,088] | 1,024 [0,928 ; 1,139] |
| Fourgons et monospaces | 41 | 1727 kg | 0,667 m [0,637 ; 0,765] | 0,759 | 0,947 | 0,990 |
| Moteur central (Pontiac Fiero 1985, Toyota MR2 1986 ×2) | 3 | 1071 à 1256 kg | 0,485 à 0,508 m | 0,54 à 0,62 | 0,86 à 0,89 | 0,91 à 1,01 |

Les grands fourgons (Ford E150, Dodge B-150) ont leur centre de gravité à 0,75-0,79 m à vide : les 0,85 m de `Body::Van` sont ceux d'un fourgon chargé ou à toit haut. Allen et al. (SAE 2003-01-0966, lu (copie)) donnent des régressions sur 407 véhicules qui retrouvent ces médianes à 5 % près, et h ≈ 0,39 fois la hauteur du toit.

Ces inerties sont celles de la voiture complète. **Le solide de l'hôte n'en porte que la caisse suspendue** : on retire à chaque coin m_u·(y² + z²) en roulis, m_u·(x² + z²) en tangage, m_u·(x² + y²) en lacet, soit 13 à 21 % (calculé).

### Les valeurs par défaut de chaque carrosserie

La proposition de l'étude. Les entrées (fréquences, ζ, part au roulis, gradient, masses non suspendues, raideur du pneu, voie) sont choisies dans les plages ci-dessus ; le reste en est **calculé**. Les masses sont celles des préréglages ; la voie, la largeur moins 0,25 m (supposé, comme la NHTSA : 1,43 m de médiane pour les voitures).

| | City | Compact | Coupe | Supercar | Van | Retro | Justification |
|---|---|---|---|---|---|---|---|
| Masse de référence | 1125 kg | 1450 kg | 1500 kg | 1600 kg | 1950 kg | 1100 kg | préréglages |
| Voie | 1,43 m | 1,55 m | 1,60 m | 1,70 m | 1,65 m | 1,40 m | supposé |
| Fréquence avant / arrière, sans pneu | 1,15 / 1,30 Hz | 1,25 / 1,40 | 1,45 / 1,60 | 1,70 / 1,85 | 1,10 / 1,30 | 1,10 / 1,25 | tourisme 0,5-1,5 Hz, arrière +10-20 % ; Clio R.S. 1,45-1,6 ; supercar extrapolée vers les berlines de course |
| Avec le pneu en série | 1,11 / 1,26 | 1,19 / 1,34 | 1,37 / 1,51 | 1,61 / 1,70 | 1,06 / 1,25 | 1,07 / 1,21 | calculé |
| Raideur à la roue, avant / arrière | 15,0 / 13,6 kN/m | 22,5 / 21,6 | 28,6 / 31,8 | 33,5 / 54,2 | 22,7 / 24,9 | 12,3 / 14,0 | calculé |
| ζ moyen sous 0,13 m/s ; part de la pente au-delà (repris) | 0,45 ; 0,30 | 0,50 ; 0,25 | 0,70 ; 0,20 | 0,80 ; 0,20 | 0,45 ; 0,30 | 0,40 ; 0,50 | Volvo, Civic, VAZ, Minx, 964 RS ; détente/compression 1,9 à l'avant, 2,7 à l'arrière |
| Frottement sec avant / arrière (repris) | 130 / 75 N | 145 / 80 | 140 / 80 | 90 / 90 | 200 / 120 | 180 / 100 | Civic, D-Max, Minx, TTI ; double triangle et fourgon supposés |
| Anti-plongée ; anti-soulèvement (repris) | 22 ; 59 % | 22 ; 59 | 25 ; 45 | 32 ; 23 | 22 ; 59 | 15 ; 40 | RSX, Viper ; fourgon et essieu rigide supposés |
| Part avant de la raideur au roulis | 0,65 | 0,63 | 0,57 | 0,48 | 0,62 | 0,58 | part avant du poids + 5 à 7 points |
| Gradient de roulis visé | 6,0 °/g | 5,0 | 3,5 | 2,0 | 7,0 | 5,5 | tourisme 4,9-6,6 mesurés ; course 1-1,8 ; sportive et supercar **supposées** |
| Barre antiroulis, avant / arrière | 13,3 / 1,6 kN·m/rad | 17,1 / 0 | 17,2 / 0 | 20,1 / 0 | 35,6 / 6,9 | 12,6 / 4,2 | calculé : ce qui manque aux ressorts ; à l'arrière, les ressorts dépassent déjà la part visée sur trois carrosseries |
| Centres de roulis, avant / arrière | 80 / 150 mm | 80 / 120 | 60 / 100 | 50 / 80 | 100 / 200 | 100 / 150 | Clio R.S. lue ; le reste **supposé** |
| Débattement à la roue, compression / détente | 90 / 100 mm | 95 / 105 | 75 / 85 | 60 / 70 | 110 / 120 | 90 / 100 | forum (vu cité), supposé |
| Engagement de la butée avant la fin de course | 25 mm | 25 | 20 | 20 | 30 | 25 | supposé |
| Masse non suspendue par coin, avant / arrière | 38 / 33 kg | 42 / 40 | 45 / 45 | 50 / 55 | 60 / 65 | 33 / 32 | Civic 38-43 kg, Clio R.S. 45-55 kg ; le reste supposé |
| Raideur verticale du pneu | 200 kN/m | 230 | 250 | 280 / 300 | 300 | 190 | 205/60R15 210-237 ; Civic 226-248 ; supercar et fourgon extrapolés |
| Battement de roue | 12,0 / 12,8 Hz | 12,3 / 12,6 | 12,5 / 12,6 | 12,6 / 12,8 | 11,7 / 11,3 | 12,5 / 12,7 | calculé ; 11-13 Hz publiés |
| k_x / k_y / k_z | 0,668 / 0,998 / 1,024 | idem | idem | 0,58 / 0,88 / 0,96 | 0,759 / 0,947 / 0,990 | 0,668 / 0,998 / 1,024 | NHTSA ; supercar sur trois mesures seulement |
| I_xx / I_yy / I_zz, voiture complète | 384 / 1685 / 1729 kg·m² | 582 / 2483 / 2548 | 641 / 2769 / 2841 | 670 / 2472 / 2697 | 1007 / 4727 / 4942 | 360 / 1715 / 1760 | calculé |
| Idem, caisse suspendue (pour l'hôte) | 302 / 1461 / 1442 | 473 / 2190 / 2166 | 520 / 2429 / 2392 | 517 / 2099 / 2174 | 760 / 3999 / 4120 | 288 / 1504 / 1493 | calculé |
| Masse suspendue ; hauteur de son centre de gravité | 983 kg ; 0,588 m | 1286 ; 0,581 | 1320 ; 0,525 | 1390 ; 0,433 | 1700 ; 0,932 | 970 ; 0,553 | calculé, roues au centre de la jante |

Le `BodySpec` actuel (empattement, hauteur du centre de gravité, part avant) reste la base de ces calculs : rien n'y change.

### Supposé, et ce qui manque

- Aucun gradient de roulis mesuré de sportive ou de supercar, aucune courbe de butée de série, aucun débattement publié hors forum ; aucune courbe d'amortisseur en newtons d'une citadine ou d'un fourgon modernes, ni d'une supercar hors forum ; aucun temps de retour ni nombre d'oscillations mesurés après un lâcher.
- Les centres de roulis hors Clio.
- La cinématique (carrossage et pince selon le débattement) et les élasticités (braquage induit) : aucune donnée K&C lue. Elles comptent dans le sous-virage (§ 7).

---

## 4. La direction

### Démultiplication, braquage, Ackermann

| Donnée | Valeur | Source |
|---|---|---|
| Démultiplication de la plupart des voitures | « entre 12:1 et 20:1 » | Wikipedia, *Steering ratio* (lu) |
| Ford Explorer 2011 | 15,75:1 ; 70° de butée à butée à la roue, 2,8 tours de volant (14,4:1 en moyenne, calculé) ; 11,86 m de diamètre de braquage | NHTSA ODI, PE12-017 (lu) |
| Renault Clio R.S. 200 | 2,67 tours ; 10,9 m entre trottoirs | fiche Renault (lu (copie)) |
| Porsche 911 GT3 RS (992) | 14,1:1 au centre, variable ; 10,5 m | fiche Porsche (vu cité) |
| Porsche 911 GT3 (991.2) | « 17,1:1 / 13,1:1 / variable » | *sport auto*, Supertest (lu) |
| Volkswagen, direction progressive | 2,1 tours (380°) contre 2,75 tours (500°) | Volkswagen (vu cité) |
| Ackermann | aucun pourcentage routier sourcé ; les voitures de course sans appui ont préféré la direction parallèle, voire l'anti-Ackermann, le pneu intérieur peu chargé atteignant son sommet à une dérive plus faible | *Vehicle Dynamics International* (vu cité) |

### Le couple au volant

Le couple au volant naît du moment d'autoalignement des pneus (§ 2 : chasse pneumatique, qui chute avant le sommet), de la chasse mécanique, et de l'assistance.

| Donnée | Valeur | Source |
|---|---|---|
| Daewoo Matiz, non assistée, à l'arrêt | 25 à 38 N·m au pignon ; jusqu'à 2,57 kN dans les biellettes | Marinescu et al., *Annals of Faculty Engineering Hunedoara*, 2013 (lu) |
| Ford Explorer 2011, effort maximal à la jante en sinusoïde jusqu'à 0,8 g | sans assistance : 73 à 80 lb à l'arrêt, 24 à 53 lb de 5 à 40 mph ; avec : 2,2 à 5,2 lb à l'arrêt, 3,5 à 7,2 lb en roulant | NHTSA ODI, PE12-017 (lu) |
| Idem, en couple (jante de 0,19 m, supposé) | sans assistance 62 à 68 N·m à l'arrêt ; avec, 2 à 6 N·m : l'assistance fournit 93 à 97 % à l'arrêt, 85 à 90 % en roulant (calculé) | calculé |

**Repris.** À la jante de voitures à assistance électrique, vers 100 km/h : gradient à 0 g 18 à 32 N·m/g (Norman 1984, Higuchi et Sakai 2001, Han 2014, Li 2017) ; 2,4 à 2,8 N·m à 0,1 g ; 3,6 à 4,3 à 0,3 g (Volvo, Gil Gómez 2015) et 3,9 à 5,3 sur des sportives (Pfeffer et Harrer) ; 4,3 à 5,8 à 0,5 g, puis un plateau ; 0,9 à 1,7 à 0 g (frottement et retard du pneu) ; 3 à 4 à l'arrêt. Les cartes d'assistance lues : Volvo EPAS (Ljungberg, KTH, fig. 20), VW Golf V (SSP 317), Han 2014, Gröndahl (Chalmers 2018). Retenu : l'effort de la carte de Volvo selon la force de crémaillère et la vitesse, plus 0,7 N·m de frottement.

**Recommandé, avant la reprise.** Couple sur la crémaillère = Σ (M_z + F_y·chasse mécanique) des roues avant, ramené au volant par la démultiplication, multiplié par (1 − assistance(v)) ; l'assistance passe de 0,95 à l'arrêt à 0,85 au-delà de 60 km/h (supposé, d'après l'Explorer). Pour une manette, ce n'est pas un couple qu'on rend mais une vibration : son amplitude peut suivre le couple, et surtout **sa chute** quand la chasse pneumatique s'effondre avant le sommet des pneus avant. C'est ce que le conducteur sent dans un volant quand la voiture sous-vire ; une manette peut le dire par une baisse de la vibration ou un motif à part.

### Les aides du clavier et de la manette

Ce sont des **aides de conduite**, appliquées à la commande avant Revforge, comme l'antipatinage ; elles ne sont pas de la physique et se coupent pour un volant.

| Jeu | Aide | Ce qu'elle fait | Source |
|---|---|---|---|
| Unity, Standard Assets `CarController` | `m_SteerHelper` | fait tourner le vecteur vitesse de la caisse d'une part du lacet : « 0 est la physique brute, 1 la voiture adhère dans la direction où elle pointe » : non physique | code (lu) |
| Unreal, Chaos Vehicles | `SteeringCurve` | braquage maximal selon la vitesse | API (vu cité) |
| Unreal, Chaos Vehicles | `StabilizeControl`, `TorqueControl` | « arcade » : couples appliqués directement à la caisse | API (vu cité) |
| Assetto Corsa, `controls.ini` | `STEER_GAMMA`, `STEER_FILTER`, `SPEED_SENSITIVITY` | courbe, filtre, braquage réduit avec la vitesse | forums (vu cité) |
| Assetto Corsa, *Advanced Gamepad Assist* (communauté) | gamma 140 %, zone morte 12 % ; vitesse de braquage limitée, selon la vitesse ; braquage borné à la dérive optimale des pneus avant ; contre-braquage ; « self-steer » qui imite la chasse | | dépôt GitHub (lu) |
| BeamNG | réduction du braquage à haute vitesse, aides au sous- et au survirage ; filtres *Key (smooth)*, *Gamepad*, *Wheel (direct)* | | *Advanced Steering* (lu), forum (vu cité) |
| Gran Turismo 7 | « Countersteering Assistance » : redresse en survirage ; son intervention réduite en 1.31 | | notes de mise à jour (lu) |
| Forza | direction « Normal » : agit sur l'inertie en lacet « pour garder le contrôle lors de braquages rapides de butée à butée » | | assistance Forza (vu cité) |
| Vehicle Physics Pro | limite de braquage selon la vitesse, qui laisse en sport « l'angle qui donne le plus d'adhérence latérale », relâchée en contre-braquage ; aide au contre-braquage, rapport 0,8-0,9 au clavier, 0,4-0,6 au volant | | vehiclephysics.com (lu) |

**Recommandé pour Revforge**, dans cet ordre, toutes sur la commande de braquage :

1. mise en forme de l'entrée : zone morte et gamma ;
2. vitesse de braquage limitée, plus faible à haute vitesse ;
3. braquage maximal borné, selon la vitesse, par la dérive au sommet des pneus avant (le modèle la connaît : s_yM, § 2), relâché en contre-braquage ;
4. en option, un retour au centre et une aide au contre-braquage, qui imitent ce que la chasse fait sur un vrai volant.

Les aides qui tournent la vitesse ou poussent la caisse (Unity, Chaos) restent au jeu : Revforge ne les fait pas.

**Repris.** Ces aides « au sommet du pneu » visent la piste : aucune n'a d'étage « conduite ordinaire », et au clavier une touche y demande la limite. La commande y devient une demande de virage. Sa loi est un choix (docs/modele.md, « Les aides de direction ») : celle d'un conducteur ordinaire, essayée, ne laissait pas le joueur au clavier prendre une courbe de circuit. Ce que font les conducteurs (m/s², selon la vitesse) : 85ᵉ centile 6,2217·e^(−0,0134·V) (Xu et al. 2015, lu), 3,18 à 50 km/h, 1,86 à 90, 1,09 à 130 ; quantile 0,999, 5,22/√(1 + (v/14,84)⁴) (Bosetti, Da Lio et Saroldi 2014, lu) ; au-delà de 0,4 g, 8 % des épisodes latéraux en ville, 0,5 g 1 % (SHRP2, Ali 2023, lu) ; direction automatique bornée à 3 m/s² et 5 m/s³ (UN R79, lu). Un coup de volant dure ≈ 0,84 s quelle que soit son amplitude (Markkula 2014, lu) ; en urgence, 500 à 1000 °/s (NHTSA, lu). Du code lu : Assetto Corsa Advanced Gamepad Assist (borne à 0,95 du sommet appris, auto-braquage, gamma et zone morte), BeamNG (sortie × (1 − 0,7·a_y/g), ralentissement levé quand ça glisse), Speed Dreams, TORCS, Rigs of Rods, PhysX, VDrift, CARLA (butée en 0,4 à 1,3 s, retour 1,4 à 2 fois plus vite), Vehicle Physics Pro (documentation). Aucun code lu n'inverse la touche en marche arrière.

---

## 5. Freins et aides

### Ce que demande le règlement

Règlement ONU n° 13-H, copie bilingue du ministère japonais des Transports (lu) :

| Exigence | Valeur | Où |
|---|---|---|
| Freinage de service, moteur débrayé, à 100 km/h | distance ≤ 0,1·v + 0,0060·v² ; décélération moyenne pleinement établie ≥ 6,43 m/s² ; effort de 6,5 à 50 daN | annexe 3, § 2.1.1 |
| Frein de stationnement | tenir la voiture en charge sur 20 % de pente ; effort ≤ 40 daN à la main | annexe 3, § 2.3 |
| Répartition sans ABS | l'essieu arrière ne doit pas bloquer avant l'avant pour z de 0,15 à 0,8 ; z ≥ 0,1 + 0,7·(k − 0,2) | annexe 5, § 3.1 |
| ABS | adhérence utilisée ε ≥ 0,75 | annexe 6 |

L'avant bloque d'abord tant que la part avant β de l'effort de freinage vérifie **β ≥ ψ + z·h/L**, ψ la part avant du poids (calculé) ; la contrainte la plus forte est à z = 0,8.

### Couples et répartition

| | City | Compact | Coupe | Supercar | Van | Retro |
|---|---|---|---|---|---|---|
| Répartition β | 0,77 | 0,74 | 0,68 | 0,58 | 0,72 et un répartiteur électronique | 0,70 |
| Couple total maximal | 4320 N·m | 5700 | 5990 | 8500 | 8280 à vide | 3650 |
| Par roue, avant / arrière | 1660 / 500 N·m | 2110 / 740 | 2040 / 960 | 2460 / 1780 | 2980 / 1160 | 1280 / 550 |
| Frein à main : couple arrière pour 20 % en charge | 900 N·m | 1130 | 1110 | 1200 | 2240 | 740 |

Calculé : β = ψ + 0,8·h/L arrondi au-dessus ; couple = 1,3 × μ·m·g·r (μ = 1, 1,2 en supercar ; la marge de 1,3 est supposée, aucune table publiée ne relie couple et diamètre de disque). Le fourgon chargé demande un répartiteur, car sa charge arrière change. Le frein à main agit sur les roues arrière, à câble ou électrique (Porsche 992 : « electrically-operated duo-servo », lu).

Aujourd'hui, « le frein agit toujours sur la caisse, à μ·N au plus, comme un ABS au sommet » (`docs/modele.md`). Il devient un couple sur chaque roue, que le pneu transmet ou non.

### ABS, antipatinage, ESP

| Donnée | Valeur | Source |
|---|---|---|
| Cycles de l'ABS | « 2 à 15 fois par seconde » ; maintien, baisse et montée de pression | BMW, *Fundamentals of ABS*, formation ST056 (lu (copie)) |
| Glissement toléré | « jusqu'à 20-25 % » | idem |
| Consigne de lacet de l'ESP | un modèle monotrace, bornée par « l'accélération latérale [maximale] via la vitesse » : r_max = a_y,max/v | brevet US 5 671 143 (ITT, 1994, lu) |
| Seuil d'angle de dérive | ≈ 5° | idem |
| L'angle de dérive, « indicateur crucial de manœuvrabilité » | | van Zanten, SAE 2000-01-1633 (résumé vu cité ; l'article n'est pas lu) |

**Recommandé.**

- **ABS** (repris) : un ABS Bosch relevé sur une BMW Série 5 (Gérard, thèse, TU Delft 2011, lu) : seuils d'accélération de roue −40, +20 et +50 m/s², −275 / +275 / +15 bar/s, 2,4 cycles par seconde, pression de 60 à 88 bar, glissement de 3 à 40 % ; il tire 0,81 à 0,90 du μ de sommet sur cinq voitures (DOT HS 809 747, lu). Avant : par roue, une boucle sur le glissement s_x, qui vise s_xM (§ 2) avec une hystérésis, en trois phases (maintien, baisse, montée), la pression évoluant à une vitesse finie : la fréquence des cycles en découle, et doit tomber dans les 2 à 15 Hz publiés. Les valeurs de pente de pression restent à trouver.
- **Antipatinage** : celui du moteur existe (`ecu.hpp`, PI sur le glissement). Par les freins, il freine la roue motrice qui patine, comme un différentiel bloqué : utile avec les différentiels ouverts de l'étape 2.
- **ESP** : lacet de consigne r_ref = v·δ/(L·(1 + v²/v_ch²)), borné par μ·g/v (forme de Rajamani, de mémoire ; la borne vient du brevet, lu) ; au-delà d'un écart, freiner une roue pour créer le moment qui manque ; au-delà de 5° de dérive, freiner plus fort. Le facteur de 0,85 sur μ·g/v souvent cité est de mémoire.

L'ESP et l'ABS sont des aides, comme l'antipatinage : réglables, et coupés pour les essais qui le demandent (§ 7).

---

## 6. Aérodynamique

`dragArea` (C_x·S) existe. Il manque la portance, par essieu : C_z·S, positif en portance, négatif en appui, F = ½·ρ·v²·C_z·S (ρ = 1,2 kg/m³ quand la source ne la donne pas).

| Voiture | C_z·S avant | C_z·S arrière | Source |
|---|---|---|---|
| Mercedes CLA250 | +0,348 m² | +0,333 | Sherman, « Drag Queens », *Car and Driver*, juin 2014, soufflerie à 70 mph (lu (copie)) |
| Tesla Model S P85 | +0,174 | +0,129 | idem |
| Chevrolet Volt ; Toyota Prius | −0,114 ; −0,030 | +0,197 ; +0,129 | idem |
| BMW 335i ; Chevrolet Corvette C6 | +0,254 ; +0,286 | +0,148 ; +0,148 | *sport auto* à 200 km/h, repris par un forum en 2006 (vu cité) |
| Renault Mégane R.S. ; VW Golf R32 ; Audi TT | +0,011 ; +0,011 ; +0,122 | +0,079 ; +0,180 ; +0,127 | idem |
| Porsche 997 Carrera S ; Ferrari F430 ; Lamborghini Gallardo | +0,106 ; +0,058 ; +0,079 | +0,037 ; +0,032 ; +0,095 | idem |
| Porsche 911 GT3 (991.2) | −0,085 | −0,281 | *sport auto*, Supertest (lu) |
| Porsche 911 GT3 (992) | −0,265 | −0,498 | idem |
| Porsche Carrera GT ; Mercedes SLR | −0,260 ; −0,101 | −0,212 ; −0,185 | forum, d'après *sport auto* (vu cité) |
| Lamborghini Miura | +0,40 | +0,18 | soufflerie Pininfarina, article republié (vu cité) |

Appui total annoncé par les constructeurs : Porsche 911 GT3 RS (992), 409 kg à 200 km/h, C_z·S = −2,17 m² (lu) ; McLaren Senna, 800 kg à 250 km/h, −2,71 (vu cité) ; Ferrari SF90, 390 kg à 250 km/h, −1,32 (vu cité). Aucune donnée de portance n'a été trouvée pour un utilitaire.

| C_z·S par défaut | City | Compact | Coupe | Supercar | Van | Retro |
|---|---|---|---|---|---|---|
| Avant / arrière | +0,05 / +0,10 | +0,08 / +0,12 | +0,12 / +0,08 | −0,15 / −0,25 | +0,10 / +0,10 | +0,20 / +0,10 |
| D'où | Prius, Mégane, R32, TT | CLA, Mégane, R32, TT | 335i, Cayman S, Carrera S | entre la GT3 991.2 et la Carrera GT | **supposé** | Miura, 575M, C6 |

La portance s'applique à chaque essieu ; la traînée, au centre de poussée, que rien ne place (à mi-hauteur de la caisse, supposé). Elle entre dans la charge des pneus, donc dans le skidpad et le freinage à grande vitesse.

---

## 7. La validation

### Les essais, et ce qu'ils vérifient

| Essai | Ce qu'on mesure | Conditions | Source |
|---|---|---|---|
| Virage stabilisé, ISO 4138 | angle de volant, dérive, roulis selon a_y ; gradient de sous-virage K | trois méthodes : rayon constant, volant constant, vitesse constante | ISO 4138:2012, sommaire (lu) ; procédures de la SAE J266 via Dixit (OSU 2009, lu) |
| Skidpad | a_y maximale moyenne des deux sens | cercle de 300 ft (R = 45,72 m) chez Car and Driver ; 200 ft chez *Popular Mechanics* (1985-86) | Car and Driver, *How we test* (lu) ; archives (lu, OCR) |
| *Slowly Increasing Steer* (FMVSS 126) | A, l'angle de volant qui donne 0,3 g, par régression | 80 km/h, volant à 13,5 °/s | 49 CFR 571.126, S7.6 (lu) |
| Échelon de volant, ISO 7401 | temps de réponse en lacet (de 50 % du volant à 90 % de la réponse), temps au pic, dépassement | 100 km/h (80 en 1988), 4 m/s², volant en moins de 0,15 s | ISO 7401:2011 et 1988, extraits (lu) |
| *Sine with dwell* (FMVSS 126) | déplacement latéral à 1,07 s ≥ 1,83 m ; lacet ≤ 35 % à 1 s et ≤ 20 % à 1,75 s | sinus de 0,7 Hz, palier de 0,5 s, 80 km/h, amplitude de 1,5 à 6,5 A | 49 CFR 571.126 (lu) |
| Freinage 100-0 km/h | distance | ADAC : moyenne de 10 mesures, voiture chargée de 200 kg, ABS ; *sport auto* : dixième freinage, freins chauds | ADAC, *sport auto* (lu) |
| Slalom de 18 m | vitesse moyenne | plots à 18 m, 180 m | *auto motor und sport*, *Auto Zeitung*, *sport auto* (lu) |
| Évitement, ISO 3888-2 (repris) | vitesse d'entrée maximale sans cône touché | 12, 13,5, 11, 12,5 et 12 m ; couloirs de 1,1·W + 0,25, W + 1, 1,3·W + 0,25 et au moins 3 m ; le bord droit du troisième à 1 m à gauche du bord gauche du premier, le cinquième aligné à gauche sur lui ; cinq paires de plots tangents par couloir ; accélérateur lâché 2 m après l'entrée | ISO 3888-2:2002 et 2011 (lues, tableau, figures, annexe A) ; Tidlund et Angelis, KTH/Volvo 2013 (lu) ; km77 (lu) |

Deux constats changent ce que l'on peut tester :

- **Le gradient de sous-virage ne vient pas des seuls pneus.** Calculé sur les carrosseries du § 3, avec le pneu TNO et son report de charge : 0,3 à 0,7 °/g pour la citadine, la compacte et le fourgon, 0,1 à 0,2 pour le coupé, et un **survirage** de −0,55 °/g pour la supercar à pneus égaux (+0,15 °/g avec des pneus arrière plus larges, 305 contre 245, calculé). Les voitures mesurées font 3 °/g (Subaru Outback 3,0 à 3,2, Chevrolet Malibu 3,26, GM do Brasil 3,85 et 4,03 ; Mercury Tracer 0,92). L'écart vient de ce que le modèle n'a pas : braquage induit par le roulis et par la force latérale, élasticité de la colonne sous le moment d'autoalignement (Gillespie, chapitre 6, de mémoire). Sans eux, le *Slowly Increasing Steer* donnerait A ≈ 13° au lieu de 25° sur la citadine (calculé : A = 0,3·N·(K + 1,138·L) à 80 km/h, N = 14). **Ces élasticités doivent être modélisées et sourcées**, pas remplacées par un pneu déformé pour faire tomber K juste.
- **Le niveau d'adhérence de l'UHP et du semi-slick vient du skidpad** (§ 2) : pour eux, seul le freinage vérifie μ.

### Les tests proposés

Les tolérances sont des propositions de l'étude, tirées de la dispersion entre voitures d'une catégorie. Les distances de freinage se comptent dès le frein actionné, avec une montée de pression de 0,1 à 0,2 s, **et** (repris) en tranche de vitesse de 100 à 0 km/h, freinée depuis plus haut : aucun organisme ne publie son déclencheur, Racelogic recommande la tranche (lu), Edmunds l'emploie (vu cité), et la montée pèse 3,1 m à 100 km/h (TRL PPR 227, lu). Les essais du *Slowly Increasing Steer* et de l'échelon dépendent de la démultiplication : le test prend celle de la carrosserie (§ 4) et compare à la voiture citée la plus proche.

| # | Essai | Carrosserie, pneu | Visé | Tolérance | Source |
|---|---|---|---|---|---|
| 1 | Skidpad, R = 45,72 m, ESP coupé | City, toutes saisons | 0,82 g | ±0,03 | Car and Driver : Yaris 0,82 et 0,83, Fit 0,80 et 0,81 |
| 2 | idem | Compact, toutes saisons | 0,84 g | ±0,03 | Mazda 3 0,84-0,87, Golf TSI 0,86, Lancer 0,81 |
| 3 | idem | Compact, été | 0,95 g | ±0,04 | Focus ST 0,93, GTI 0,93 et 0,97, Golf R 0,95-0,99 |
| 4 | idem (fixe λ_μ de l'UHP) | Coupe, UHP | 0,97 g | ±0,05 | Mustang 0,94, Chevrolet SS 0,97, GR86 0,97, M3 1,02-1,03 |
| 5 | idem (fixe λ_μ de l'UHP) | Supercar, UHP | 1,04 g | ±0,05 | Cayman 1,00-1,03, R8 0,98-1,00, 570S 1,05 |
| 6 | idem (fixe λ_μ du semi-slick) | Supercar, semi-slick | 1,11 g | ±0,03 | Huracán Performante 1,11, 720S 1,10, 750S 1,13 |
| 7 | idem | Van, toutes saisons | 0,79 g | ±0,03 | Transit Connect 0,78-0,80, Odyssey 0,77, ID. Buzz 0,80-0,83 |
| 8 | Skidpad, R = 30,48 m | Retro, 14 pouces | 0,78 g | ±0,04 | *Popular Mechanics* 1985-86 : 325e 0,78, 200SX 0,78-0,83 |
| 9 | Gradient de sous-virage, rayon constant de 30 à 60 m | City, Compact, Van | 3,0 °/g, et K > 0 | ±1,0 °/g, l'écart en deçà duquel l'ODI de la NHTSA ne distingue pas deux voitures | Outback, Malibu, GM do Brasil |
| 10 | K selon la méthode | toutes | à vitesse constante et basse > à rayon constant > à volant constant et grand angle | qualitatif | Dixit 2009 : 5,2 > 3,0-3,2 > 2,5 °/g |
| 11 | *Slowly Increasing Steer*, A à 80 km/h | City | 25,0° | ±1,5° | Fiat 500, Mazda2, Fiesta, CR-Z : 24,7 à 25,3° |
| 12 | idem | Compact | 24 à 35° selon N | ±10 % de la voiture copiée | Civic 24,2, Cruze 25,7, Jetta 30,5, Corolla 35,0 |
| 13 | idem | Van | 29,4° (1550 kg) à 35,6° (2350 kg) | ±10 % | Transit Connect, Sprinter |
| 14 | Gradient de roulis, a_y de 0,1 à 0,4 g | City, Compact, Retro | 5,5 °/g | ±1,5 °/g | GM do Brasil 4,93 et 6,62 |
| 15 | Vitesse de dérive nulle, régime établi | City (traction, ≈ 1000-1100 kg) | 51 km/h | ±10 km/h, un seul point | Hamblin et al. 2007, Mercury Tracer |
| 16 | Échelon ISO 7401, ≈ 4 m/s² : temps de réponse en lacet | Compact | 0,18 s | ±0,05 s | Opel Astra H 0,184 s ; essai CATARC 0,16 s |
| 17 | idem : temps au pic en lacet ; dépassement | Compact | 0,30 s ; 20 à 45 % | ±0,08 s ; ±10 points | Astra 0,319 s et 21 % ; CATARC 0,285 s et 43-46 % |
| 18 | idem : réponse et pic de a_y | Compact | 0,27 s ; 0,50 s | ±0,05 ; ±0,1 s | Astra 0,271 et 0,53 s |
| 19 | Échelon, Astra H recopiée (1710 kg, I_z 1870 kg·m², L 2,614 m, voie 1,488 m, 205/55R16, 70 km/h, volant de 40°) | — | gains 0,569 g/rad de volant, 0,282 s⁻¹ | ±5 %, le critère de validation de Kutluay | Kutluay 2012 |
| 20 | *Sine with dwell* : déplacement latéral à 1,07 s, amplitude ≥ 5·A, avec ou sans ESP | toutes jusqu'à 3,5 t | ≥ 1,83 m ; visé 3,3 m | 2,8 à 3,8 m observés | 12 rapports FMVSS 126 |
| 21 | idem, lacet à 1 s et 1,75 s | avec ESP | ≤ 35 % et ≤ 20 % | réglementaire | FMVSS 126 ; BMW 128i < 2 % |
| 22 | Freinage 100-0, ABS, sec | City, été | 34,5 m | ±2,0 m | ADAC : 208 33,2, Clio V 34,0, Clio IV 35,0, Yaris 36,9 |
| 23 | idem | Compact, été | 34,5 m | ±2,0 m | ADAC Golf 8 33,8 ; *Auto Zeitung* 34,3-36,0 |
| 24 | idem (vérifie λ_μ de l'UHP) | Coupe, UHP | 33,5 m | ±1,5 m | ADAC : Supra 32,1, M240i 33,0, Mustang 34,3, BRZ 34,7 |
| 25 | idem, freins chauds (vérifie λ_μ) | Supercar, UHP | 31,0 m | ±1,5 m | *sport auto* : 488 GTB 30,2, 720S 30,6, Huracán P 31,8, Aventador 31,9 |
| 26 | idem, freins chauds (vérifie λ_μ du semi-slick) | Supercar, semi-slick | 29 m | ±1 m | *sport auto* : GT3 RS 991.2 28,2, Senna 28,5, 488 Pista 29,6, SVJ 29,9 |
| 27 | idem | Van, été | 37,0 m | ±2,0 m | ADAC : T6.1 36,1, T7 37,2, EQV 38,3 |
| 28 | Freinage 100-0, **sans ABS** | Retro, 14 pouces | 45 m | ±4 m | Car and Driver 1985 et *Popular Mechanics* 1985-86, convertis : 42,5 à 49,0 m |
| 29 | Slalom de 18 m, ESP en service | City | 62 km/h | ±3 | *ams* 10/2020 : 59,0 à 62,1 |
| 30 | idem | Compact | 64,5 km/h | ±2,5 | *Auto Zeitung* : 61,8 à 66,1 |
| 31 | idem | Supercar | 72 km/h | ±1,5 | *sport auto* : 71,8 à 73,2 |
| 32 | ISO 3888-2, vitesse d'entrée maximale | Compact, été | 76 km/h | ±5 | km77 : moyennes par pneu de 71 à 79, écart-type de 1,9 à 3,5 |
| 33 | idem | Van | 70 km/h | ±4, un seul point | km77, Opel Vivaro-e |

Les tests 1 à 8 et 22 à 28 dépendent surtout du pneu et du report de charge ; 9 à 19, des élasticités et de la direction ; 20, 29 à 33, du pilote aussi. Aucune valeur sourcée n'existe pour une voiture de course (GT3) : ni skidpad, ni freinage, ni gradient. Le slalom des sportives n'a qu'une source faible (Corvette C5 des années 2000, 61,5 à 63,6 km/h).

**Les tests du contrat**, sans valeur publiée, à tenir aussi :

| Test | Attendu | D'où |
|---|---|---|
| Arrêt en pente de 20 %, frein à main, 60 s | aucun glissement mesurable (< 1 mm) | R13-H, annexe 3 ; la variante d'arrêt de Rill |
| Même trajectoire à 50 et 60 Hz d'hôte | écart de position < 1 cm après 10 s de slalom | le contrat du § 1 |
| Départ et arrêt à 50 Hz d'hôte | aucune oscillation de la vitesse latérale sous 3 m/s | le § 1 ; contre-épreuve : forces de pneu calculées une fois par pas |
| Natif et WASM | mêmes trajectoires au bit près | `check_wasm.mjs` |
| Rien ne bouge sans voiture | les empreintes `golden_*` où la voiture ne roule pas restent identiques | `CLAUDE.md` |

Chaque test se contre-éprouve, comme le veut le projet : retirer la relaxation doit faire échouer l'arrêt en pente ; retirer les élasticités, le test 9 ; retirer l'ABS, le test 22.

---

## 8. Les sons du châssis

Quand cette étude a été écrite, Revforge faisait un crissement : un bruit passé dans un passe-bande à 1650 Hz, Q = 7, dont le niveau monte quand le glissement longitudinal dépasse 2,5 m/s, jusqu'à 6 Pa à 1 m (`engine_sound.cpp`) ; et un bruit de roulement en 34·lg v (CNOSSOS). Le modèle a maintenant, par roue, s_x, α, la vitesse de glissement dans l'aire de contact, la charge, la vitesse, le revêtement et le débattement.

**La cadence.** Le châssis tourne à 1 kHz ; un crissement à 700 Hz, ses harmoniques, les chocs d'un gravier jusqu'à 16 kHz n'y tiennent pas. Ces sons se synthétisent à la fréquence audio, à partir des états à 1 ms interpolés : vitesse de glissement, charge, position de la roue sur le relief. La règle de `CLAUDE.md` vaut ici : un nouveau bruit a sa place sur la voiture, `stem(Source::…)`, en pascals à 1 m, à un seul endroit (les roues : `Source::Road` aujourd'hui, une source par roue ou par essieu demain).

### Le crissement

**Le mécanisme.** Une vibration auto-entretenue des éléments de gomme qui glissent dans l'aire de contact, née de la branche descendante du frottement : μ baisse quand la vitesse de glissement monte (Senda, Nakai, Yokoi et Chiba, « Tire Squeal », *Bulletin of JSME* 27(231), 1984, lu). La condition d'apparition se réduit à μ'(v) < 0 : elle tient au caoutchouc, pas à la charge, à la sculpture ni à l'usure. Le frottement de la gomme passe par un maximum entre 1 et 1000 mm/s selon la gomme, puis décroît (Sakai, d'après Savkoor 1966, lu).

**La fréquence** est celle d'un élément de gomme en cisaillement (Senda, lu) : f = (1/2π)·√(E / (ρ·t²·(4,5 + 4t²/b²))), E = 5,88 MPa, ρ ≈ 1050 kg/m³, t l'épaisseur de gomme vibrante (épaisseur moins 2 mm), b la largeur du pain. Pour un pain large, **f ≈ 5600 / t (mm)**. Elle ne dépend ni de la largeur, ni de la sculpture, ni des conditions d'essai.

| Grandeur | Valeur | Source |
|---|---|---|
| Pneu neuf (gomme de 9,7 mm) | 700 Hz | Senda, tableau 1 (lu) |
| Pneu usé (4,4 mm) | 2200 Hz | idem |
| Banc, 175/70R13 | ≈ 700 Hz, puis 1400 et 2100 Hz, harmoniques 5 à 10 dB sous la fondamentale | Sakai, *Nippon Gomu Kyokaishi* 67(2), 1994, fig. 8 (lu) |
| Forme d'onde | presque sinusoïdale, avec des battements | Senda, fig. 2 (lu) |
| Sur acier lisse | « plus aigu » | Sakai (lu) |
| Freinage | 670 → 850 Hz pendant un freinage ; 490 Hz (camionnette) à 1190 Hz (tourisme) | NOISE-CON 2019 (vu cité) |
| Enregistrements téléchargés (ci-dessous) | raie dominante de 0,66 à 1,2 kHz avec un 2f ; 1,5 kHz pour un patinage sur place | calculé, non écouté |

**Le seuil.** En dérive, le crissement commence quand la vitesse de glissement v·sin α atteint **0,8 à 1,0 m/s**, de 30 à 60 km/h (Sakai, lu) ; 1,1 m/s à 30 km/h, 1,35 à 40, 1,6 à 50, 1,75 à 60 km/h (Senda, tableau 3, lu : le seuil monte avec la vitesse, la gomme s'échauffant), sans dépendre de la charge. Il apparaît près de la saturation : F_y/F_z de 0,59 à 0,97 au seuil (calculé sur Senda), « quand les quatre pneus commencent à déraper ». Aucun seuil en glissement longitudinal n'est publié.

**Le niveau.** Au-delà du seuil, il monte presque verticalement, en 0,5 m/s de glissement ou 2 à 3° de dérive, jusqu'à 108-110 dB(A) à 27 cm (Sakai, fig. 9 et 10, lu). Sur tambour, il passe de 78-85 dB de fond à 100-108 dB à 1,2 m (Senda, fig. 6, lu), soit 2 à 5 Pa efficaces à 1,2 m, sans dépendre de la charge.

**Recommandé.** Par roue, une vibration de fondamentale f = 5600/t (t ≈ 8 mm pour un pneu neuf : 700 Hz), avec 2f et 3f 5 à 10 dB dessous, battante (un léger bruit de fréquence, pas une raie pure), qui démarre quand la vitesse de glissement totale dans l'aire de contact dépasse un seuil de 0,8 m/s à 30 km/h montant à 1,75 m/s à 60 km/h, et monte en 0,5 m/s jusqu'à 2,4 à 6 Pa à 1 m (calculé, en 1/r). Le passe-bande actuel à 1650 Hz est celui d'un pneu usé, ou d'un harmonique ; son seuil de 2,5 m/s en long est plus haut que tout ce qui est publié en travers. **L'écoute tranche**, comme pour tout son du projet ; les spectres ne valident rien seuls.

**Ce que l'écoute a dit.** Cette recommandation, codée telle quelle, a été rejetée : « les pneus font le même bruit tout le temps et crissent au moindre virage ». Trois choses y étaient fausses, ou lues trop vite.

- **Le seuil en vitesse de glissement n'est pas un seuil de route.** Sakai et Senda mesurent jusqu'à 60 km/h, sur une toile abrasive et un tambour garni. Tenu constant au-delà, il tombe à 2,8° de dérive à 130 km/h : 55 à 63 % de la limite, là où aucune voiture ne crie. Senda dit pourtant, pour une vraie voiture, que le cri vient « quand les quatre pneus commencent à déraper ». Ses seuils (1,1 à 1,75 m/s) montent avec la vitesse, et Sakai lit les siens aussi en part d'adhérence : à 60 km/h et 5 kN, le cri naît à F_y/F_z = 0,80 pour plus de 1,0 atteint, à 30 km/h à 1,08 pour 1,14 ; à 6 kN, plus tôt qu'à 3 kN. Une seule cause explique les deux séries : un pain ne vibre que le temps qu'il passe dans la zone qui glisse, et emporte sa vibration en sortant (`docs/modele.md`, « Le bruit des pneus », qui retrouve les huit seuils à 7 % près).
- **Le niveau n'est pas un palier.** Les courbes de Sakai et de Senda s'arrêtent à 7° et à 1,8 m/s, en pleine montée : rien n'y dit qu'elles s'aplatissent. Senda donne 97 à 98 dB à 1,2 m au seuil et peu au-delà (1,7 Pa à 1 m) ; les 100 à 108 dB notés plus haut dépassent ce que montre sa figure 6.
- **Avant le cri, il y a du bruit.** Dans l'octave de 700 Hz, Sakai voit +5 à +7 dB entre 0 et 4° ; Senda, de 76 à 90 dB au total entre 0,25 et 1 m/s à 30 km/h. Et le frottement monte aussi en traction : +6 dB au passage à 30 km/h sous 3500 N, +3 à +5 dB à 1500 N, jusqu'à +10 dB près du pneu, au-dessus de 1,5 kHz (Stalter et Gauterin, 2014) ; 4,15 dB de 1250 à 1550 Hz et 12,35 de 2500 à 3400 Hz à 2500 N (Grollius et Gauterin, cités par Leupolz et Gauterin, 2022).

Autres données lues pour la seconde version :

| Grandeur | Valeur | Source |
|---|---|---|
| Vraie voiture (4,5 à 9,8 m/s, braquages de 43 à 9°) : accélération latérale au cri | 0,54 à 0,61 g, quand les quatre pneus dérapent (calculé sur le braquage et la vitesse) | Senda, tableaux 2 et 4 (lu) |
| Deux pneus sur banc plat à 60 km/h | l'un crie de 3 à 6° de dérive, l'autre pas jusqu'à 10° | brevet Yokohama US 7 672 772 B2 (lu) |
| Température du pneu de 22 à 50 °C | le cri vient à F_y/F_z 10 % plus bas | Sakai, fig. 15 (lu) |
| Sculpture usée de 7 à 2 mm | le cri vient **plus tard**, à un F_y/F_z plus haut | Sakai, § 4.8 (lu) |
| Dérive au-delà de 0,5° | le bruit et la résistance au roulement montent nettement ; en virage, autant partout jusqu'à 1 kHz, jusqu'à +10 dB de 5 à 8 kHz | Ejsmont 1990 ; Li 2018 (vus cités) |
| Charge doublée, gonflage inchangé | +0,7 à +1,5 dB(A) | Taryma 1982, cité par Sandberg et Ejsmont 2002 (vu cité) |
| Roulement par octave | A_R 83,1 ; 89,2 ; 87,7 ; 93,1 ; 100,1 ; 96,7 ; 86,8 ; 76,2 ; B_R 30,0 ; 41,5 ; 38,9 ; 25,7 ; 32,5 ; 37,2 ; 39,0 ; 40,0 (63 Hz à 8 kHz, catégorie 1, 70 km/h) | RIVM 2019-0023, § 16.29.2 (lu) |
| Béton brossé face à la référence | +8,2 ; −0,4 ; +2,8 ; +2,7 ; +2,5 ; +0,8 ; −0,3 ; −0,1 dB (63 Hz à 8 kHz) | idem, tableau F-4 (lu) |

### Les vibreurs et les bandes rugueuses

**Le mécanisme.** Des chocs périodiques : f = v / pas, avec des harmoniques. Sous 400 Hz, ce n'est pas le pneu qui rayonne : l'intensité mesurée au pneu est même « négative » sur les bandes ; le son passe par le moyeu, la suspension et la caisse. Dehors, le niveau global vient surtout de 630 à 1600 Hz (Donavan et al., *Effective Low-Noise Rumble Strips*, NCHRP Research Report 1107, 2024, vu cité).

| Donnée | Valeur | Source |
|---|---|---|
| Bande fraisée classique (États-Unis) | 178 × 305 mm, 13 mm de profondeur ; pas de 0,305 m : **88 Hz à 60 mph** | NCHRP 641, via NCHRP 1107 (vu cité) |
| Bande sinusoïdale | longueur d'onde 0,30 à 0,61 m, amplitude 8 à 13 mm | NCHRP 1107 (vu cité) |
| Hokkaido | pas de 300 mm, rainures de 150 mm, profondeur 9 à 15 mm | Asano et al., AIPCR 2003 (lu) |
| Intérieur, Hokkaido | 58-63 dB sans bande ; 74-77 dB à 9 mm ; 75-82 à 12 mm ; 79-85 à 15 mm (40 à 80 km/h) | idem (lu, figure) |
| Intérieur, NCHRP | 73,0 à 80,5 dB(A) filtré de 31,5 à 315 Hz ; 4 à 18 dB d'écart à 80-100 Hz selon le véhicule | NCHRP 1107 (vu cité) |
| Extérieur à 7,6 m, 60 mph | 83,4 à 89,1 dB(A) sur bandes sinusoïdales | idem |
| Vibreur de circuit (FIM, motos) | élément « négatif » de 80 cm descendant à −25 mm | FIM, *Standards for Circuits* 2024, § 4.7.1 (lu, figure) |
| Vibreur de circuit automobile | **aucun profil public** : les plans sont fournis circuit par circuit | FIA, annexe O 2023 (lu) |

**Recommandé.** Le relief fin du revêtement (§ 1) fait bouger la roue à 1 ms ; le son se fait à la fréquence audio, à la position de la roue sur le relief : un choc par bosse, filtré par la caisse (le bruit solidien sous 400 Hz, un chemin de structure comme celui des supports moteur dans l'habitacle, `structureGain`) et par le pneu (630-1600 Hz, dehors). Le profil d'un vibreur de circuit reste à choisir (supposé : le pas et la hauteur d'une bande routière, faute de plan publié).

### Le gravier et l'herbe

**Le mécanisme** (Kebig, *Developing measures against gravel noise in cars*, thèse de master, Chalmers, 2013, lu). La bande de roulement prend des cailloux et les projette sur la caisse : bas de caisse d'abord, portes arrière entre 4 et 16 kHz. Petits cailloux (2-4 mm) : « du sable qui ruisselle » ; gros (4-6 mm) : le « bruit de gravier classique », plus une note creuse vers 1 kHz.

| Donnée | Valeur | Source |
|---|---|---|
| Spectre | chocs à large bande, de 1,3 à 20 kHz ; roulement renforcé de 50 à 1000 Hz | Kebig (lu) |
| Vitesse | peu de projections sous 30 km/h ; de 50 à 90 km/h, niveaux à ±1 dB par octave entre 1 et 16 kHz | idem |
| Intérieur à 60 km/h | ≈ 63-66 dB(A) à 1 kHz, 55-56 à 2 kHz, 51-53 à 4 kHz, 44-50 à 8 kHz, 35-44 à 16 kHz | idem (lu, figure) |
| Pneus | hiver : −10 dB à 1 kHz, −15 dB par octave de 2 à 16 kHz ; l'essieu avant domine | idem |
| Passages de roue garnis | le « ping » devient un « thud » : −3 à −4 dB au-dessus de 1 kHz | Wyerman et Cerrato Jay, SAE 2007-01-2247 (lu) |
| Extérieur | +4 dB(A) à 7,5 m sur gravier, à 50 km/h | Leipus et al., *Baltic J. Road & Bridge Eng.* 5(3), 2010 (lu) |

**Recommandé.** Des chocs aléatoires à la fréquence audio, dont la cadence croît avec la vitesse au-delà de 30 km/h et se stabilise vers 50 km/h, de spectre large au-dessus de 1 kHz, plus le roulement renforcé de 50 à 1000 Hz ; des cailloux plus fins pour les bacs. Un tirage aléatoire de plus décale tout le son qui suit (`CLAUDE.md`) : ce bruit a son propre générateur, comme la boîte.

**L'herbe** : aucune publication et aucun enregistrement libre trouvés. Un roulement faible, sans crissement, reste une hypothèse.

### Le talonnement

La butée de compression est en polyuréthane microcellulaire, à courbe progressive (BASF, lu) ; le raidissement est d'un facteur 10 entre 60 et 75 % de déformation (brevet DuPont, vu cité). Un bulletin de GM (16-NA-101, 2016, lu) décrit un « clunk » de suspension arrière par grand froid, quand les butées durcissent, avec « la sensation que la suspension talonne » ; le remède est une butée plus souple. Le bruit solidien de route va de 30 à 300 Hz ; un berceau arrière y a des modes de 150 à 250 Hz (manuscrit SAE sur la base PAR de la NSF, lu).

**Recommandé.** La force de la butée, à 1 ms, et surtout sa variation, excitent une réponse de caisse dense entre 30 et 300 Hz, comme la « réponse dense propre au moteur » du démarreur (`StarterSound`). **Sans source** : la fréquence et le niveau d'un choc de talonnement, la vitesse d'impact typique, et aucun enregistrement n'a été trouvé.

---

## 9. Le châssis de référence

Les essais du § 7 demandent une caisse sans moteur de jeu. Elle existe déjà : la copie du § 1. Le châssis de référence est cette copie, livrée à elle-même. Il n'y a qu'un code, et ce que les tests valident est ce qui tourne dans un jeu.

| Degrés de liberté | Nombre | Intégration |
|---|---|---|
| Caisse suspendue : position, orientation, vitesses | 6 | Euler semi-implicite à 1 ms, orientation en quaternion |
| Roues : débattement le long de l'axe de suspension | 4 | Euler semi-implicite |
| Roues : rotation | 4 | implicite sur la pente du pneu, comme aujourd'hui, couplée à la transmission de l'étape 2 |
| Pneus : déformation de la carcasse, en long et en travers | 8 | premier ordre (§ 2) |

**Euler semi-implicite** (symplectique) : les forces à l'état du début du pas, puis les vitesses, puis les positions avec les vitesses nouvelles. C'est l'intégrateur des moteurs de jeu courants (Box2D, Bullet, de mémoire), le moins cher qui garde l'énergie d'un oscillateur bornée au lieu de la faire diverger. À 1 ms, les modes les plus rapides sont loin de sa limite (ω·h < 2) : battement de roue ω·h ≈ 0,08, une butée de 2 MN/m (dix fois le pneu) ≈ 0,25, le pneu en travers sur la caisse à l'arrêt ≈ 0,02, le couple roue-pneu de Rill ≈ 0,1. Seule la rotation de la roue sans déformation de carcasse demanderait l'implicite ; elle le garde par prudence.

**La rotation de la caisse.** Vitesse angulaire dans le repère de la caisse, où le tenseur d'inertie est fixe ; équation d'Euler, I·ω̇ = M − ω × I·ω, le terme gyroscopique explicite (une voiture tourne à moins de 2 rad/s) ; orientation par q̇ = ½·ω⊗q, puis q ramené à l'unité à chaque pas. Baraff, *An Introduction to Physically Based Modeling: Rigid Body Simulation I*, SIGGRAPH 1997, § 4 (lu) : le quaternion « dérive bien moins » qu'une matrice de rotation, et se corrige en le renormalisant.

**Le déterminisme.** Sinus, cosinus et arcs tangentes par `revforge::portable`, comme dans `DrivingModel` ; la renormalisation n'utilise que `sqrt`, exacte au dernier bit partout. Le châssis donne donc les mêmes trajectoires en natif et en WASM.

**La suspension : un rayon, et des tables.** Pas de bras ni de contraintes : un rayon depuis chaque point d'attache, le long de l'axe de suspension, et une roue qui coulisse dessus. La géométrie se réduit à ce que mesure un banc de cinématique et d'élasticité : carrossage et pince selon le débattement, centres de roulis, anti-plongée et anti-cabrage, braquage induit par le roulis et par la force latérale. Une suspension à contraintes ne changerait rien de mesurable aux essais du § 7, qui se jouent sous 2 Hz et sur sol plat, et coûterait un solveur. Le braquage induit, lui, compte : sans lui, K reste à moins de 1 °/g (§ 7).

**Le sol.** Un plan par défaut. Pour les bosses : une carte de hauteurs, interpolée bilinéairement, sa normale tirée du gradient, plus le relief fin du revêtement. C'est le sol que le jeu donnerait par ses lancers de rayon : le châssis de référence se teste comme un hôte.

**Le pilote des essais.** Les essais en boucle ouverte (échelon, *Slowly Increasing Steer*, *sine with dwell*) ne demandent qu'un volant programmé. Les autres (rayon constant, slalom, ISO 3888-2) demandent un pilote : un suiveur de trajectoire à point visé (*pure pursuit* ; Coulter, CMU-RI-TR-92-01, 1992, de mémoire) et une régulation de vitesse. Ils dépendent du pilote : leurs tolérances le disent.

**Ce qui reste à décider en codant.** Où vit la copie : dans `DrivingModel`, qui l'intégrerait à son pas à la place de la vitesse scalaire actuelle, ou à côté. La route à une dimension d'aujourd'hui (pente, virage par `setCornerRadius`) devient un cas particulier : un sol incliné, un volant tenu. Les empreintes `golden_*` où la voiture roule ne survivront pas au bit près : c'est un choix à faire une fois, et à écrire dans `CMakeLists.txt`, comme pour le pneu à sommet.

---

## Synthèse

### Le modèle recommandé

| Partie | Recommandation |
|---|---|
| Contrat | Revforge intègre à 1 ms roues, pneus, suspension, transmission et **une copie de la caisse** recalée à chaque pas de l'hôte ; il rend la force et le couple moyens sur le pas (impulsion / h), plus les états par roue. L'hôte donne l'état de sa caisse et, par roue, un rayon ou un balayage : distance, point, normale, vitesse du sol, revêtement |
| Masses | l'hôte porte la caisse suspendue ; Revforge porte les quatre coins (débattement et rotation) |
| Pneu | TMeasy (Rill) : glissement combiné, sensibilité à la charge, carrossage, chasse pneumatique ; dynamique du premier ordre de la carcasse, v_N = 0,01 m/s, variante d'arrêt. Forme de l'exemple TNO 205/60R15 ; niveau par λ_μ selon le pneu ; λ_μ du revêtement |
| Suspension | ressort, amortisseur bilinéaire (coude à 0,13 m/s, courbes mesurées), frottement sec de Dahl, géométrie de côté, barres calculées depuis le gradient visé, butées progressives, centres de roulis, raideur verticale du pneu ; cinématique et élasticités par tables |
| Direction | démultiplication, braquage maximal, Ackermann ; couple au volant par M_z et chasse, assistance selon la vitesse ; aides de manette sur la commande |
| Freins | couple par roue, répartition fixe conforme à R13-H, frein à main arrière ; ABS par roue sur s_x ; antipatinage par le moteur (existant) et par les freins ; ESP sur le lacet de consigne borné par μ·g/v |
| Aérodynamique | C_x·S existant ; C_z·S par essieu |
| Sons | crissement par roue sur la vitesse de glissement, fréquence par l'épaisseur de gomme ; vibreur par le relief ; gravier en chocs aléatoires ; talonnement par la butée : tout synthétisé à la fréquence audio depuis les états à 1 ms |
| Châssis de référence | la copie de la caisse livrée à elle-même ; Euler semi-implicite, quaternion ; suspension à rayon ; sol plan ou carte de hauteurs ; pilote à point visé |

### Les valeurs par défaut par carrosserie

| | City | Compact | Coupe | Supercar | Van | Retro |
|---|---|---|---|---|---|---|
| Masse ; masse suspendue | 1125 ; 983 kg | 1450 ; 1286 | 1500 ; 1320 | 1600 ; 1390 | 1950 ; 1700 | 1100 ; 970 |
| Voie | 1,43 m | 1,55 | 1,60 | 1,70 | 1,65 | 1,40 |
| Pneus (supposé) ; λ_μ | 185/65R15 ; 1,00 | 225/45R17 ; 1,00 ou 1,12 | 235/40R18 ; 1,18 | 245/35R20 et 305/30R21 ; 1,18 ou 1,30 | 215/65R16C ; 1,00 | 195/60R14 ; 1,00 |
| Fréquences avant / arrière | 1,15 / 1,30 Hz | 1,25 / 1,40 | 1,45 / 1,60 | 1,70 / 1,85 | 1,10 / 1,30 | 1,10 / 1,25 |
| ζ moyen sous 0,13 m/s ; part au-delà (repris) | 0,45 ; 0,30 | 0,50 ; 0,25 | 0,70 ; 0,20 | 0,80 ; 0,20 | 0,45 ; 0,30 | 0,40 ; 0,50 |
| Frottement sec avant / arrière (repris) | 130 / 75 N | 145 / 80 | 140 / 80 | 90 / 90 | 200 / 120 | 180 / 100 |
| Forme de pneu (repris) | haute | basse | basse | basse | haute | TNO |
| Part avant au roulis ; gradient | 0,65 ; 6,0 °/g | 0,63 ; 5,0 | 0,57 ; 3,5 | 0,48 ; 2,0 | 0,62 ; 7,0 | 0,58 ; 5,5 |
| Centres de roulis | 80 / 150 mm | 80 / 120 | 60 / 100 | 50 / 80 | 100 / 200 | 100 / 150 |
| Débattement (compression / détente) | 90 / 100 mm | 95 / 105 | 75 / 85 | 60 / 70 | 110 / 120 | 90 / 100 |
| Masse non suspendue par coin | 38 / 33 kg | 42 / 40 | 45 / 45 | 50 / 55 | 60 / 65 | 33 / 32 |
| Raideur verticale du pneu | 200 kN/m | 230 | 250 | 280 / 300 | 300 | 190 |
| I_xx / I_yy / I_zz suspendus | 302 / 1461 / 1442 kg·m² | 473 / 2190 / 2166 | 520 / 2429 / 2392 | 517 / 2099 / 2174 | 760 / 3999 / 4120 | 288 / 1504 / 1493 |
| Démultiplication ; braquage maximal | 14:1 ; 36° | 14,5:1 ; 35° | 14:1 ; 34° | 13:1 ; 31° | 17:1 ; 40° | 16:1 ; 35° |
| Ackermann (source faible) | 60 % | 60 % | 40 % | 20 % | 60 % | 60 % |
| Freinage : répartition ; couple total | 0,77 ; 4320 N·m | 0,74 ; 5700 | 0,68 ; 5990 | 0,58 ; 8500 | 0,72 et répartiteur ; 8280 | 0,70 ; 3650 |
| ABS | oui | oui | oui | oui | oui | non |
| C_z·S avant / arrière | +0,05 / +0,10 m² | +0,08 / +0,12 | +0,12 / +0,08 | −0,15 / −0,25 | +0,10 / +0,10 | +0,20 / +0,10 |

Les démultiplications et braquages donnent, avec ces Ackermann, 9,8 ; 10,8 ; 10,9 ; 11,0 ; 11,6 et 10,2 m de diamètre entre trottoirs (calculé), pour 10,9 m mesurés sur la Clio R.S., 10,5 m sur la GT3 RS, 11,86 m sur l'Explorer.

### Les tests de validation

Le tableau complet est au § 7 (essai, carrosserie, valeur visée, tolérance, source) ; ses tests 1 à 33, plus les cinq tests du contrat. En résumé :

| Famille | Tests | Valeurs visées |
|---|---|---|
| Skidpad | 1 à 8 | 0,78 g (années 80) à 1,11 g (semi-slick) ; les tests 4 à 6 fixent λ_μ et ne vérifient rien d'autre que la cohérence |
| Sous-virage et roulis | 9 à 15 | K = 3,0 ± 1,0 °/g ; A = 25,0 ± 1,5° (citadine) ; roulis 5,5 ± 1,5 °/g ; dérive nulle à 51 ± 10 km/h |
| Échelon | 16 à 19 | lacet à 0,18 ± 0,05 s ; pic à 0,30 ± 0,08 s ; gains de l'Astra H à ±5 % |
| *Sine with dwell* | 20, 21 | ≥ 1,83 m (visé 3,3 m) ; lacet ≤ 35 % et ≤ 20 % avec ESP |
| Freinage | 22 à 28 | 29 m (semi-slick) à 45 m (années 80, sans ABS) |
| Slalom, évitement | 29 à 33 | 62 à 72 km/h ; 70 à 76 km/h |
| Contrat | 5 tests | arrêt en pente, indépendance au pas de l'hôte, stabilité à basse vitesse, déterminisme, empreintes à l'arrêt |

### Les enregistrements téléchargés

55 enregistrements réels, gardés **hors du dépôt** : aucun son enregistré n'est livré, ils servent de référence d'écoute et d'analyse. Les fichiers de Freesound sont les aperçus « hq » (MP3 de 160 à 190 kb/s, 44,1 ou 48 kHz) : l'original demande un compte. Page d'un son : `https://freesound.org/s/<numéro>/`. « Pic » : la raie dominante de la seconde la plus forte, calculée, pas écoutée. Tous vérifiés par `ffprobe`.

| Fichier | Page | Licence, auteur | Durée | Ce qu'on y entend |
|---|---|---|---|---|
| `crissement_virage_chrysler-lhs_ext_fs71736_cc0.mp3` | freesound.org/s/71736 | CC0, audible-edge (2009) | 10,0 s | Chrysler LHS en virages serrés, dehors ; pic ≈ 0,97 kHz, 2f ≈ 1,9 kHz |
| `crissement_virages-multiples_chrysler-lhs_ext_fs71738_cc0.mp3` | freesound.org/s/71738 | CC0, audible-edge | 13,8 s | même voiture, plusieurs virages ; pic ≈ 1,04 kHz |
| `patinage_burnout_nissan-maxima_ext_fs71740_cc0.mp3` | freesound.org/s/71740 | CC0, audible-edge | 8,9 s | patinage court sur place ; pic ≈ 1,45 à 1,6 kHz |
| `patinage_depart_ford-mustang_ext_yle1990_fs454747_ccby4.mp3` | freesound.org/s/454747 | CC BY 4.0, YleArkisto (1990) | 21,1 s | départ roues qui crissent, archive ; pic ≈ 1,0 kHz |
| `freinage_crissement_asphalte_ext_yle1998_fs454687_ccby4.mp3` | freesound.org/s/454687 | CC BY 4.0, YleArkisto (1998) | 16,5 s | arrivée rapide puis freinage crissant près du micro ; pic ≈ 1,07 kHz, raie large |
| `freinage_crissement_mercedes200_int_yle1970_fs325420_ccby4.mp3` | freesound.org/s/325420 | CC BY 4.0, YleArkisto (1970) | 45,4 s | **dans** une Mercedes 200 : roulage, freinage crissant, arrêt saccadé ; pic ≈ 0,66 à 0,70 kHz ; bande ancienne |
| `freinage_urgence_passage_ext_fs268899_ccby4.mp3` | freesound.org/s/268899 | CC BY 4.0, bbjvr04 | 5,6 s | passage puis freinage d'urgence ; pic ≈ 0,69 kHz, 2f ≈ 1,34 kHz |
| `freinage_frottement-pneus_vw-golf2_ext_fs425861_ccby3.mp3` | freesound.org/s/425861 | CC BY 3.0, Soundholder | 12,1 s | Golf II, frottement des pneus au freinage ; pic ≈ 0,95 kHz |
| `freinage_glissade-arret_thunderbird_ext_fs675254_cc0.mp3` | freesound.org/s/675254 | CC0, craigsmith | 22,9 s | Thunderbird qui s'arrête en glissant, puis portes ; pics ≈ 1,1 et 2,1 kHz |
| `frein-a-main_volvo740_ext_fs76804_cc0.mp3` | freesound.org/s/76804 | CC0, audible-edge | 10,4 s | Volvo 740, virage au frein à main ; pic ≈ 0,97 kHz |
| `crissement_4pneus_ext_lasonotheque2371_cc0.mp3` | lasonotheque.org/crissement-de-pneus-4-s2371.html | La Sonothèque, « gratuit et libre de droits », assimilable au CC0 ; auteur Dorian Clair (2021) | 6,8 s | « Réalisme : réel », dehors ; pic ≈ 1,0 à 1,2 kHz ; MP3 de 256 kb/s du lecteur (le WAV passe par un formulaire anti-robot) |
| `crissement_parking_ext_fs185735_ccby4.mp3` | freesound.org/s/185735 | CC BY 4.0, enric592 | 2,8 s | sortie de parking, sol de parking, réverbérant ; pic ≈ 1,02 kHz |
| `crissement_parking-couvert_micro-fenetre_fs148464_cc0.mp3` | freesound.org/s/148464 | CC0, conleec | 3 min 40 | Chevrolet Malibu 2007 dans un parking couvert, micro par la fenêtre ; crissements occasionnels, grincements de suspension |
| `derive_donut_circuit_ext_fs662820_ccby4.mp3` | freesound.org/s/662820 | CC BY 4.0, OroborosNZ | 21,9 s | donut de 1080° sur circuit, près du micro ; le moteur domine |
| `crissement_acceleration-virages_chrysler-lhs_ext_fs71737_cc0.mp3` | freesound.org/s/71737 | CC0, audible-edge | 11,1 s | même voiture, accélération puis virages serrés : bouffées de cri de 0,3 s, note en U de 1,3 à 1,0 kHz |
| `crissement_tours-du-micro_chrysler-lhs_ext_fs71739_cc0.mp3` | freesound.org/s/71739 | CC0, audible-edge | 16,5 s | même voiture qui tourne autour du micro : cri tenu 11 s, **deux raies** (750 et 1050 Hz) et leurs doubles, qui ondulent de 8 % |
| `frein-a-main-2_volvo740_ext_fs76805_cc0.mp3`, `frein-a-main-3_…_fs76806_cc0.mp3` | freesound.org/s/76805, 76806 | CC0, audible-edge | 7,5 et 9,3 s | Volvo 740, frein à main, deux autres prises |
| `frein-a-main_nissan-maxima_ext_fs71741_cc0.mp3` | freesound.org/s/71741 | CC0, audible-edge | 10,4 s | Nissan Maxima, frein à main : 1400 → 1230 Hz |
| `derapage-virage_petite-voiture_70m_ext_fs780196_ccby4.mp3` | freesound.org/s/780196 | CC BY 4.0, klankbeeld | 26,0 s | petite voiture qui dérape en virage, la nuit, à 70 m : 1,8 kHz pendant 1,3 s |
| `derapage_parking_ext_fs178889_cc0.mp3` | freesound.org/s/178889 | CC0, martian | 7,2 s | dérapages dans un parking : raies larges qui glissent lentement |
| `crissement_parking-souterrain_ext_fs444767_cc0.mp3` | freesound.org/s/444767 | CC0, edfuentesg | 57,3 s | manœuvres lentes en parking souterrain, cris brefs à 2 kHz |
| `crissement_freinage_ext_fs850041_cc0.mp3` | freesound.org/s/850041 | CC0, JeffPearson | 34,5 s | cris continus, note qui ondule de 600 à 1100 Hz (basse qualité) |
| `derive_lointaine_ext_fs752837_cc0.mp3` | freesound.org/s/752837 | CC0, LukaCafuka | 11,6 s | voiture en dérive au loin |
| `freinage_route_court_ext_fs446480_cc0.mp3` | freesound.org/s/446480 | CC0, UsuarioLeal | 2,4 s | freinage sur route |
| `patinage_depart_ext_fs271337_cc0.mp3` | freesound.org/s/271337 | CC0, therisingorder | 3,2 s | départ qui patine : 1,3 kHz, raie large |
| `patinage_depart_ford-mustang_int_fs454688_ccby4.mp3` | freesound.org/s/454688 | CC BY 4.0, YleArkisto (1990) | 31,5 s | le départ de la Mustang, **dans** la voiture |
| `roulement_pneus_sans-moteur_ext_fs188507_cc0.mp3` | freesound.org/s/188507 | CC0, petruchio_ru | 61,2 s | **sans cri** : pneus d'été, moteur coupé |
| `roulement_50kmh_yaris-electrique_int_fs477825_ccby4.mp3` | freesound.org/s/477825 | CC BY 4.0, klankbeeld | 160 s | **sans cri** : Yaris hybride, surtout électrique, 50 km/h, enrobé |
| `roulement_90kmh_yaris_int_fs612011_ccby4.mp3` | freesound.org/s/612011 | CC BY 4.0, klankbeeld | 100 s | **sans cri** : la même à 90 km/h tenus |
| `roulement_autoroute-130_fiat-punto_int_fs94305_ccby4.mp3` | freesound.org/s/94305 | CC BY 4.0, aUREa | 169 s | **sans cri** : Fiat Punto vers 130 km/h |
| `roulement_skoda-roomster_autoroute-130_int_fs520999_cc0.mp3` | freesound.org/s/520999 | CC0, blaukreuz | 282 s | **sans cri** : départ, insertion, 130 km/h |
| `roulement_vw-tiguan_int_fs237374_cc0.mp3` | freesound.org/s/237374 | CC0, squareal | 86,2 s | **sans cri** : VW Tiguan, trajet |
| `roulement_rapide_passat_tete_int_fs89950_ccby3.mp3`, `…_micro-plancher_…_fs89951_ccby3.mp3` | freesound.org/s/89950, 89951 | CC BY 3.0, Loffy | 13,7 et 11,1 s | **sans cri** : VW Passat diesel 2007, vite, à hauteur de tête et près du plancher |
| `roulement_route-desert_fenetre-fermee_int_fs685074_cc0.mp3` | freesound.org/s/685074 | CC0, felix.blume | 159 s | **sans cri** : route droite, fenêtres fermées |
| `roulement_suzuki-alto_int_fs591079_cc0.mp3` | freesound.org/s/591079 | CC0, orlandorizo | 88,9 s | **sans cri** : Suzuki Alto, enrobé, bosses et plaques |
| `roulement_autoroute_int_fs817389_cc0.mp3` | freesound.org/s/817389 | CC0, ViveleVent | 44,2 s | **sans cri** : autoroute, bruit des pneus |
| `roulement_route-panneaux_int_fs207795_cc0.mp3` | freesound.org/s/207795 | CC0, ondrosik | 99,3 s | **sans cri** : dalles recouvertes d'enrobé |
| `trajet_petite-essence_ronds-points_int_fs808203_cc0.mp3` | freesound.org/s/808203 | CC0, IanGW | 362 s | **sans cri** : 1.0 essence de 2009, du supermarché à la maison, ronds-points compris |
| `passage_40kmh_ext_fs505374_ccby4.mp3` | freesound.org/s/505374 | CC BY 4.0, klankbeeld | 18,5 s | **sans cri** : passage à 40 km/h |
| `passage_rapide_4fois_ext_fs180324_cc0.mp3` | freesound.org/s/180324 | CC0, martian | 115 s | **sans cri** : quatre passages rapides |
| `passage_rond-point_ext_fs710418_cc0.mp3` | freesound.org/s/710418 | CC0, llhospit | 5,2 s | **sans cri** : une voiture près d'un rond-point |
| `bandes-rugueuses_sortie-autoroute_fs62652_cc0.mp3` | freesound.org/s/62652 | CC0, bsumusictech (2008) | 16,6 s | sortie d'autoroute sur bandes rugueuses, sans doute dans l'habitacle ; raie à 98 Hz et ses harmoniques : 108 km/h au pas de 0,305 m (calculé) |
| `bandes-rugueuses_transversales_int_fs104634_cc0.mp3` | freesound.org/s/104634 | CC0, cognito perceptu (2010) | 31,4 s | berline sur bandes transversales avant un stop, en décélérant (raies de 35 à 45 Hz), puis cigales |
| `bandes-rugueuses_passage_ext_fs176215_cc0.mp3` | freesound.org/s/176215 | CC0, sengjinn | 13,3 s | voiture qui passe sur des bandes, dehors ; raie ≈ 226 Hz |
| `route-musicale_lancaster_coffre_fs210760_ccby4.mp3` | freesound.org/s/210760 | CC BY 4.0, acs272 | 18,4 s | route musicale de Lancaster (Californie), micro dans le coffre ; notes de 300 à 317 Hz : de quoi vérifier f = v/pas |
| `gravier_honda-crv_int_fs784177_cc0.mp3` | freesound.org/s/784177 | CC0, loganzsound (2025) | 2 min 44 | Honda CR-V, banquette arrière, gravier à plusieurs vitesses |
| `gravier_allee_int_fs516663_ccby4.mp3` | freesound.org/s/516663 | CC BY 4.0, _tyler7687 | 36,8 s | intérieur, siège passager, allée gravillonnée |
| `gravier_piste_micro-pneu_fs848759_ccby4.mp3` | freesound.org/s/848759 | CC BY 4.0, Tim Kahn (2026) | 5 min 20 | micro pointé sur le pneu, piste de terre et gravier, nids-de-poule, flaques, un peu d'enrobé au début ; très bonne prise |
| `gravier_accotement_depart-arret_micro-pneu_fs529225_cc0.mp3` | freesound.org/s/529225 | CC0, UnplugTheFridge | 35,6 s | micro près du pneu, départs et arrêts sur un accotement gravillonné |
| `gravier_freinage-glissade_court_fs637161_cc0.mp3` | freesound.org/s/637161 | CC0, kyles | 1,1 s | arrêt en glissade sur gravier |
| `gravier_arrivee-arret_pickup_ext_fs637198_cc0.mp3` | freesound.org/s/637198 | CC0, kyles | 35,4 s | pick-up qui arrive et s'arrête sur une route en gravier |
| `gravier_roulage-lent_ext_fs577501_cc0.mp3` | freesound.org/s/577501 | CC0, TRP (2012) | 3 min 40 | roues au pas sur une route en gravier, prise rapprochée |
| `gravier_piste_landcruiser_micro-fenetre_fs668552_cc0.mp3` | freesound.org/s/668552 | CC0, felix.blume | 11 min 19 | Land Cruiser sur piste (gravier, boue, flaques), micro par la fenêtre ; moteur et vent présents |

Écartés car fabriqués : deux bouillottes traînées sur du carrelage (Freesound 614627, 650934), un bruitage de studio (La Sonothèque s0500), une « simulation » (816212), un clavier (426021), une « imitation » (690197), une prise fortement débruitée (538213). Bons, mais sous licence non commerciale, donc non téléchargés : deux BMW M en dérive (827226, CC BY-NC 4.0), crissements dans un parking souterrain de Bilbao (253594, CC BY-NC 3.0), marches arrière sur gravier et sur terre (366701, 181129), départ sur gravier (786142). La licence des effets sonores de la BBC (RemArc) n'a pas été explorée. Pour la seconde version du bruit des pneus, aucun son généré n'a servi de référence : les prises suffisaient.

Rien n'a été trouvé pour l'herbe, un vibreur de circuit automobile ni un talonnement.

---

## Références

### Moteurs physiques et contrat (§ 1, § 9)

- Unity 6, *WheelCollider*, *ConfigureVehicleSubsteps*, manuel du Wheel Collider : https://docs.unity.com/en-us/engine/current/script-reference/unityengine/wheelcollider (lu)
- NVIDIA PhysX 5.4.1, *Vehicles* : https://nvidia-omniverse.github.io/PhysX/physx/5.4.1/docs/Vehicles.html ; dépôt https://github.com/NVIDIA-Omniverse/PhysX, `physx/include/vehicle/tire/PxVehicleTireParams.h`, `physx/snippets/snippetvehiclecustomtire/VehicleMFTire.h` (lu)
- Godot, *VehicleWheel3D* et *VehicleBody3D* : https://docs.godotengine.org/en/stable/classes/class_vehiclewheel3d.html ; `scene/3d/physics/vehicle_body_3d.cpp`, `main/main.cpp` du dépôt godotengine/godot (lu)
- Rapier, `src/control/ray_cast_vehicle_controller.rs` et `src/dynamics/integration_parameters.rs` du dépôt dimforge/rapier (lu)
- Vehicle Physics Pro, *Misc topics explained* : https://vehiclephysics.com/advanced/misc-topics-explained/ (lu)
- Studio 397, *rF2 TGM Tyre Tool QuickStart* v3 : https://www.studio-397.com/wp-content/uploads/2016/12/rF2_TGM_TyreTool_QuickStart_V3.pdf (lu)
- BeamNG, documentation JBeam : https://documentation.beamng.com/modding/vehicle/intro_jbeam/ (vu cité)
- D. Baraff, *An Introduction to Physically Based Modeling: Rigid Body Simulation I*, SIGGRAPH 1997 : https://www.cs.cmu.edu/~baraff/sigcourse/notesd1.pdf (lu)
- R. C. Coulter, *Implementation of the Pure Pursuit Path Tracking Algorithm*, CMU-RI-TR-92-01, 1992 (de mémoire)

### Pneu et revêtements (§ 2)

- G. Rill, *Vehicle Dynamics*, notes de cours, Hochschule Regensburg, 2009 (tableau 3.4, éq. 3.86 à 3.172, fig. 3.43 et 3.45, § 4.2), copie : http://ftp.demec.ufpr.br/disciplinas/TMEC078/Bibliografia/dinamica/Vehicle_Dynamics_RILL.pdf (lu (copie)) ; *Short Course*, Brasil, 2007 (lu (copie))
- Project Chrono, `src/chrono_vehicle/wheeled_vehicle/tire/ChTMeasyTire.cpp`, `ChPac02Tire.cpp`, `ChFialaTire.cpp` ; `data/vehicle/sedan/tire/Sedan_Pac02Tire.tir` : https://github.com/projectchrono/chrono (lu)
- Exemple MF 6.1 de TNO, `sample.tir` d'ExternData (BSD) : https://github.com/modelica-3rdparty/ExternData (lu (copie), via https://github.com/samvedh4502/mf61-tyre-model)
- J. Y. Wong, *Theory of Ground Vehicles*, 4ᵉ éd., Wiley, 2008, chapitre 1 (extrait de l'éditeur) : https://catalogimages.wiley.com/images/db/pdf/9780470170380.excerpt.pdf (lu) ; il cite Taborek 1957, Bakker, Nyborg et Pacejka (SAE 870421), Bosch
- x-engineer.org, *Tire model for longitudinal forces*, citant Pacejka 2002 (vu cité)
- Règlement (UE) 2020/740, annexe I : https://legislation.gov.uk/eur/2020/740/annex/I/part/1 (lu) ; ISO 28580:2009 : https://law.resource.org/pub/us/cfr/ibr/inc/iso/iso.28580.2009.pdf (lu)
- K. Kusaka, Y. Kitaki, N. Furumoto, *Honda R&D Technical Review*, 2019 : https://global.honda/en/technical-review/PDF/031-1/31-1_76e.pdf (lu)
- P. D. Cenek, N. J. Jamieson, M. W. McLarin, *Frictional Characteristics of Roadside Grass Types*, Opus : https://saferroadsconference.com/wp-content/uploads/2016/05/Peter-Cenek-Frictional-Characteristics-Roadside-Grass-Types.pdf (lu)
- C. C. O'N. Marks, *Pavement Skid Resistance Measurement and Analysis in the Forensic Context* (reprend Baker 1975 et Limpert) : https://saferroadsconference.com/wp-content/uploads/2016/05/4-MARKS-C-Pavement-skid-resistanceFP.pdf (lu)
- M. Ambrož, J. Trajkovski, R. Kunc, « Decelerations of Passenger Vehicles on Gravel Arrester Beds », *Sustainability* 12(5):1761, 2020, doi:10.3390/su12051761 (résumé lu)
- FIA, annexe O, 2021 et 2023 : https://www.fia.com/sites/default/files/appendix_o_2023_published_31.08.2023.pdf (lu)
- Edy, *Pacejka '94 parameters explained* : https://www.edy.es/dev/docs/pacejka-94-parameters-explained-a-comprehensive-guide/ (lu) ; Vehicle Physics Pro, *Tires* : https://vehiclephysics.com/blocks/tires/ (lu)
- A. Sethumadhavan et al., SAE 2026-26-0578 (résumé vu cité)
- J. A. Cabrera et al., « A Procedure for Determining Tire-Road Friction Characteristics Using a Modification of the Magic Formula Based on Experimental Results », *Sensors* 18(3):896, 2018, tableau 2 : https://pmc.ncbi.nlm.nih.gov/articles/PMC5876603/ (lu)
- I. Weber, *Verbesserungspotenzial von Stabilisierungssystemen im Pkw durch eine Reibwertsensorik*, thèse, TU Darmstadt, 2005, tableau 2.2 : https://www.fzd.tu-darmstadt.de/media/fachgebiet_fzd/previous_design/publikationen_3/2005/2005_weber_dissertation.pdf (lu)
- Fichiers `.tir` lus sur GitHub : `C100_Continental_225_50R18.tir`, `TASS_car205_60R15.tir` et `pac2002_235_60R16.tir` (Tencent/TAD_Sim), `KT_MF_Tool_245_60_R16.tir` (mathworks/Vehicle-Dynamics-14DOF-Simscape-Multibody), `mf_185_80R14.tir` et `335_65R22_5_G275MSA_95psi.tir` (projectchrono/chrono) ; MFeval 4.0, `Solver.m` (mathworks/Simscape-Vehicle-Templates)
- Bosch, tableau des coefficients μ_HF (*Kraftfahrtechnisches Taschenbuch*), repris par K. Reif, *Brakes, Brake Control and Driver Assistance Systems*, Springer, 2014, doi:10.1007/978-3-658-03978-3 (vu cité)
- Non lus : H. B. Pacejka, *Tyre and Vehicle Dynamics*, 2006 et 2012 ; G. Rill, *Road Vehicle Dynamics*, CRC, 2011 ; Hirschberg, Rill et Weinfurter, *VSD* 38(2), 2002, et 45 S1, 2007 ; Besselink, Schmeitz et Pacejka, *VSD* 48 S1, 2010 ; Fiala 1954 ; Dugoff, Fancher et Segel, SAE 700377 ; P. van der Jagt, thèse, TU Eindhoven, 2000 (via Rill)

### Suspension, direction, freins, aérodynamique, inerties (§ 3 à § 6)

- M. Giaraffa, OptimumG, *Tech Tip: Springs & Dampers*, parties 1 à 6 : https://optimumg.com/wp-content/uploads/2020/01/SpringsDampers_Tech_Tip_2.pdf (lu) et copie https://lfs.net/attachment/32094 (lu (copie))
- HP Academy, *Suspension frequency* : https://hpacademy.com/courses/suspension-tuning-and-optimization/foundation-concepts-suspension-frequency (lu)
- Renault, *New Renault Clio R.S. 200 EDC, technical data*, 2013 : https://www.autoevolution.com/pdf/news_attachements/renault-clio-200-edc-full-details-revealed-photo-gallery-55223.pdf (lu (copie))
- Cours TTC066, section 5 (résumé de Gillespie) : https://bamason2.github.io/ttc066-module/notes/Section_5.html (lu)
- L. J. Bennett, *Ride and handling assessment of vehicles using four-post rig testing and simulation*, thèse, Oxford Brookes, 2012 : https://radar.brookes.ac.uk/radar/file/7fc3dce7-8da4-4362-a5dc-df16a19c1683/1/bennett2012ride.pdf (lu)
- G. J. Heydinger et al., « Measured Vehicle Inertial Parameters – NHTSA's Data Through November 1998 », SAE 1999-01-1336 : https://www.lfs.net/attachment/44487 (lu (copie))
- R. W. Allen et al., « Estimation of Passenger Vehicle Inertial Properties and Their Effect on Stability and Handling », SAE 2003-01-0966 (lu (copie))
- NHTSA ODI, PE12-017, Ford Explorer 2011 : https://static.nhtsa.gov/odi/inv/2012/INME-PE12017-72278P.pdf (lu)
- G. C. Marinescu, N. Dumitru, V. Oţăt, *Annals of Faculty Engineering Hunedoara* XI(2), 2013 : https://annals.fih.upt.ro/pdf-full/2013/ANNALS-2013-2-19.pdf (lu)
- Règlement ONU n° 13-H, copie bilingue du MLIT : https://www.mlit.go.jp/jidosha/un/UN_R013H.pdf (lu)
- BMW, *Fundamentals of ABS*, ST056, 2003 (lu (copie), archive.org)
- J. Graber (ITT Automotive), brevet US 5 671 143 : https://patents.google.com/patent/US5671143A/en (lu)
- A. van Zanten, « Bosch ESP Systems: 5 Years of Experience », SAE 2000-01-1633 (non lu) ; van Zanten, Erhardt, Pfaff, SAE 950759 (résumé vu cité)
- BASF Cellasto : https://plastics-rubber.basf.com/emea/en/performance_polymers/products/cellasto/automotive/chassis (lu)
- Unity Technologies, Standard Assets, `CarController.cs` (lu) ; adam10603, *AC Advanced Gamepad Assist* et *BeamNG Advanced Steering* : https://github.com/adam10603 (lu) ; Gran Turismo 7, mise à jour 1.31 (lu) ; Epic Games, Chaos Vehicles (vu cité) ; assistance Forza (vu cité) ; vehiclephysics.com, *Steering* et *Vehicle input* (lu)
- D. Sherman, « Drag Queens », *Car and Driver*, juin 2014 (lu (copie))
- *sport auto*, Supertest des Porsche 911 GT3 (992) et (991.2), données techniques : https://www.auto-motor-und-sport.de/test/porsche-911-gt3-992-nordschleife-supertest/technische-daten/ (lu)
- Porsche AG, communiqué de la 911 GT3 RS, 2022 : https://newsroom.porsche.com/en/2022/products/porsche-911-gt3-rs-world-premiere-29177.html (lu)
- Wikipedia, *Steering ratio* (lu) ; *Vehicle Dynamics International*, article sur l'Ackermann (vu cité)
- Reprise, amortissement et frottement : C. Albinsson, J. Routledge, Chalmers 2013:47, https://odr.chalmers.se/server/api/core/bitstreams/da15e2f9-a56b-4a24-8901-edacbcdea924/content (lu) ; C. G. Watson, Aston 1970, https://publications.aston.ac.uk/id/eprint/21277/ (lu) ; S. Ibicek, Oxford Brookes 2012 (lu) ; J. T. Cameron, Penn State 2005 (lu) ; C. Kraft, KIT, https://publikationen.bibliothek.kit.edu/1000021173 (lu) ; R. Stretz, TU Darmstadt 2012 (lu) ; M. Guzek, P. Zdanowicz 2020 (lu) ; TTI 140-9 (lu) ; I. Besselink et al., 2023, https://research.tue.nl/p/file/document/351497023/978-3-031-66968-2_18.pdf (lu) ; G. R. Watts, TRRL LR597, 1973 (lu) ; Jensen et al., *MSSP* 223, 2025 (lu) ; AAFS 2008 C9 (lu) ; kktse, https://kktse.github.io/post/2021/02/19/rsx-suspension-longitudinal-antis (lu)
- Reprise, pneus : https://github.com/Tencent/TAD_Sim, `C100_Continental_225_50R18.tir` (coefficients lus, le fichier n'est pas copié) ; https://github.com/jcmadsen/PacTire_Matlab (PAC2002 235/60R16, lu) ; J. Svendenius, Lund 2007 (lu) ; J. Klempau, TU Darmstadt 2004 (lu) ; DOT HS 811 154 et 809 747 (lus, archive.org) ; Jubel, WHZ (lu)
- Reprise, freins : M. Gérard, thèse, TU Delft 2011 (lu) ; TRL PPR 227 (lu) ; Racelogic, *Brake Testing* (lu) ; FAT 265 (lu)
- Reprise, direction et aides : M. Ljungberg, KTH, diva2:802587 (lu) ; G. Gil Gómez, KTH 2015, diva2:819660 (lu) ; R. Chevatco, KTH 2015, diva2:854670 (lu) ; Z. Han et al. 2014, doi 10.1155/2014/929164 (lu) ; Volkswagen, SSP 317 (lu) ; J. Xu, K. Yang, Y. Shao, G. Lu 2015, doi 10.1155/2015/494130 (lu) ; P. Bosetti, M. Da Lio, A. Saroldi 2014, doi 10.1007/s12544-013-0120-2 (lu) ; G. Markkula 2014 (lu) ; adam10603, Speed Dreams, TORCS, Rigs of Rods, CARLA, PhysX (code lu)
- Reprise, évitement : ISO 3888-2:2002 et 2011 (lues) ; J. Tidlund, S. Angelis, KTH, TRITA-AVE 2013:64 (lu) ; Angelis et al., AVEC'14 (lu) ; J. Bilík, EVU 2023 (lu) ; J. Breuer, ESV 1998 (lu ; une autre piste que l'ISO)
- Non lus : Milliken et Milliken ; Gillespie ; Dixon ; Reimpell ; Heißing et Ersoy ; Hucho ; Katz ; Rajamani ; *Bosch Automotive Handbook* ; ISO 3888-2:2025

### Validation (§ 7)

- 49 CFR 571.126 (FMVSS 126) : https://www.law.cornell.edu/cfr/text/49/571.126 (lu) ; *Federal Register* 72(66), 2007 : https://www.govinfo.gov/content/pkg/FR-2007-04-06/pdf/07-1649.pdf (lu)
- Rapports de conformité FMVSS 126 pour la NHTSA (Fiat 500, Mazda2, Fiesta, CR-Z, Civic, Jetta, Cruze, Corolla, BMW 128i, Juke, Camry, Transit Connect, Sprinter, Avalanche), Crittenden Automotive Library : https://www.carsandracingstuff.com/library/n/nhtsa_fmvsscompliance.php (lu)
- ISO 7401:2011 et 1988, ISO 3888-1:1999, ISO 3888-2:2011, extraits iTeh ; ISO 4138:2012, sommaire DIN (lu)
- G. J. Forkenbrock, P. L. Boyd, ESV 2007, article 07-0456 (lu, via archive.org)
- NHTSA, DOT HS 809 523 (2003) et DOT HS 813 177 (2021) (lu, via archive.org)
- N. R. Dixit, *Evaluation of Vehicle Understeer Gradient Definitions*, Ohio State University, 2009 (lu)
- D. J. Plank, Penn State, 2007 ; B. C. Hamblin et al., ASME 2007 (lu)
- D. Vilela, R. S. Barbosa, *J. Braz. Soc. Mech. Sci. & Eng.* 33(4), 2011 (lu)
- E. Kutluay, *Development and Demonstration of a Validation Methodology for Vehicle Lateral Dynamics Simulation Models*, thèse, TU Darmstadt, 2012 (lu)
- R. Guo, Z. Jiang, L. Yuan, ICMRA 2015, Atlantis Press (lu)
- Car and Driver : *How we test* et essais repris par Yahoo Autos (lu) ; archives de *Popular Mechanics* 1985-86, *Car and Driver* 1985-86, *Motor Trend* 1987 et 1990 (lu, OCR)
- ADAC, critères et rapports Autotest : https://www.adac.de/rund-ums-fahrzeug/tests/autotest/autotest-hintergrundstory/ (lu)
- A. Haupt, « Sportwagen im Test: Wer bremst am besten aus 100 km/h? », *auto motor und sport*, 2020 (lu) ; *sport auto* 11/2020, essai de pneus sur BMW 330i (lu, réédition Maxxis) ; *sport auto*, Top 25 du slalom de 18 m (lu) ; T. Hellmanzik, *ams* 10/2020 (lu, réédition Skoda) ; *Auto Zeitung*, comparatifs (lu, rééditions Cupra)
- km77, méthode et statistiques de l'esquive (lu)
- Non lus : SAE 2007-01-0817 et 0818 ; SAE 840561 ; DOT HS 809 974

### Sons du châssis (§ 8)

- T. Senda, M. Nakai, M. Yokoi, Y. Chiba, « Tire Squeal », *Bulletin of JSME* 27(231), 1984, doi:10.1299/jsme1958.27.2016 (lu)
- H. Sakai, « Study on the Squeal Noise of Tires », *Nippon Gomu Kyokaishi* 67(2), 1994, doi:10.2324/gomu.67.151 (lu)
- T. Li, « Influencing Parameters on Tire–Pavement Interaction Noise », *Designs* 2(4):38, 2018 (lu)
- F. Stalter, F. Gauterin, « Influence of Circumferential Tread Pattern Stiffness on Tire Road Noise Generation under Driving Torque », Inter-Noise 2014 : https://www.acoustics.asn.au/conference_proceedings/INTERNOISE2014/papers/p155.pdf (lu)
- M. Leupolz, F. Gauterin, « Vehicle Impact on Tire Road Noise and Validation of an Algorithm to Virtually Change Tires », *Applied Sciences* 12(17):8810, 2022 (lu)
- RIVM, rapport 2019-0023, *Amendments for CNOSSOS-EU* (lu)
- Vus cités : J. Ejsmont, « Tire/road noise and rolling resistance », Göteborg, 1990 ; Taryma, 1982, par Sandberg et Ejsmont, 2002 ; Grosch et Savkoor, par Senda et Sakai
- P. R. Donavan et al., *Effective Low-Noise Rumble Strips*, NCHRP Research Report 1107, 2024, doi:10.17226/27861 (vu cité)
- P. Kalathas et al., ODOT OR-RD-19-10, 2019 (lu)
- M. Asano, M. Hirasawa, H. Aita, congrès AIPCR, Durban, 2003 (lu)
- FIM, *Standards for Circuits*, 2024 (lu)
- J. Kebig, *Developing measures against gravel noise in cars*, Chalmers, 2013 : https://publications.lib.chalmers.se/records/fulltext/183450/183450.pdf (lu)
- B. R. Wyerman, G. Cerrato Jay, SAE 2007-01-2247 : https://www.bksv.com/media/doc/bn1827.pdf (lu)
- L. Leipus, D. Butkus, T. Januševičius, *Baltic J. Road & Bridge Eng.* 5(3), 2010 (lu)
- GM, bulletin 16-NA-101, 2016 : https://static.nhtsa.gov/odi/tsbs/2016/MC-10112832-9999.pdf (lu)
- Brevet DuPont US 8 657 271 B2 (vu cité) ; brevet Yokohama US 7 672 772 B2 (lu)
- La Sonothèque, licences : https://lasonotheque.org/licences.html (lu)
- Non lus : U. Sandberg, J. Ejsmont, *Tyre/Road Noise Reference Book*, 2002 ; A. Schallamach, *Wear* 17, 1971 ; NOISE-CON 2019, *Tire Braking/Cornering Noise Analysis*
