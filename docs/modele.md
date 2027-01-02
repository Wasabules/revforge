# Le modèle et sa calibration

> **Des chiffres datés.** Chaque section donne ses chiffres tels qu'ils ont été mesurés quand elle a été écrite. Depuis, les finitions ont changé trois choses par défaut : le réseau thermique agit moteur chaud, l'air-air est un faisceau ε-NTU, et le pneu a un sommet d'adhérence. Les 0 à 100 km/h des sections antérieures à « Le pneu, l'antipatinage et le départ » supposent l'ancien pneu, sans sommet ; ceux du code actuel sont dans le tableau de cette section, et les rencontres entre réglages, remesurées après la fusion des finitions, dans « Quand les réglages se rencontrent (2) ». Depuis encore, les coefficients de ce pneu sont ceux d'un seul ajustement publié (TNO) : sont remesurés avec eux le tableau, la section du pneu, les rencontres où les roues patinent et « Les roues d'un hôte ». Le son, enfin : la bouffée d'échappement est maintenant calculée, du cylindre à la ligne (« La bouffée », « Le collecteur »), et la ligne d'origine, les bouches et le niveau de sortie ont été repris avec elle. Les niveaux et les spectres des sections qui ne parlent pas de ce calcul sont d'avant lui ; ceux de « L'échappement », de « L'habitacle », de l'anti-lag et du deux-temps sont remesurés.

## Pourquoi simuler le trajet du gaz

Un vrai moteur n'a rien de périodique : chaque explosion diffère de la précédente et
l'échappement est turbulent. Deux modèles plus simples ont été essayés et écartés à
l'oreille :

- des impulsions dans un tube résonant : « un pet dans une canette » ;
- une somme de raies pures, calées sur la rotation : « un moustique », trop propre.

Un troisième défaut est apparu à l'écoute d'un gros V8 : « une fermeture éclair qu'on monte ».
Sur le spectrogramme, c'était un éventail de raies parallèles, aussi fortes à 3 kHz qu'à 300 Hz,
et un timbre qui montait avec le régime. Les vrais moteurs mesurés montrent autre chose : quelques
raies graves, l'énergie groupée dans des bosses fixes sous 600 Hz, et des raies qui s'effacent peu à peu vers les aigus. La chaîne décrite ici découle de ce constat, précisé plus bas.

## Ce qui fait avancer la voiture

Rien n'est saisi à la main : tout part de la cylindrée, du régime maximal et de l'alimentation.

1. **Couple.** Une pression moyenne au frein (de 10,5 à 14,5 bar en atmosphérique essence, selon
   le régime maximal), une courbe de respiration selon le régime, une perte quand la vitesse de
   piston dépasse 24 m/s, et l'effet de l'échappement : une ligne libre gagne en haut et perd en bas.
2. **Turbo.** Sa pression se règle, au-dessus de la pression atmosphérique : 0,5 à 1,5 bar sur la
   route, jusqu'à 2 bar sur une sportive de série, 3 bar et plus en course. Chaque bar ajoute 90 % d'un
   remplissage. Le calculateur tient ensuite le couple constant : le plateau des moteurs turbo. Le modèle
   ignore la casse et le cliquetis : rien n'interdit 3,5 bar sur un moteur de série. Le temps que met
   cette pression à venir est calculé : voir « Le turbo ».
3. **Moteur.** Inertie selon la cylindrée, frottements, pompage contre un papillon fermé (le frein
   moteur), collecteur qui met du temps à se remplir, régulation de ralenti, démarreur.
   **Rupteur :** la combustion s'arrête au régime maximal et ne reprend que 4 % plus bas, après
   30 ms au moins. Le papillon reste ouvert, donc le moteur ne redescend que sur ses frottements :
   il rebondit de 7 à 15 fois par seconde selon le moteur.
4. **Transmission.** Un embrayage qui patine ou colle selon le couple transmis, un arbre primaire et ses inerties,
   des arbres de roue qui se tordent, et une boîte qui est une pièce à part : voir « La boîte ».
5. **Voiture.** Masse, résistance de l'air et au roulement, transfert de charge, et des pneus dont
   l'adhérence limite le couple : une traction trop puissante patine.

Le 0 à 100 affiché est mesuré en conduisant ce modèle : c'est le meilleur départ d'un essayeur, qui dose
lui-même la pédale quand les roues patinent (« Le pneu, l'antipatinage et le départ »). Ces chiffres restent ceux
d'un modèle : les tests comparent la puissance maximale à de vrais moteurs, à 30 % près.

## Le turbo

`TurboCharger` (`core/src/turbo.cpp`) avance à chaque pas de 1 ms de `DrivingModel`. Il ne contient aucune constante de temps de « retard » : le retard est ce qu'il faut à l'arbre pour accumuler son énergie.

```
J·ω·dω/dt = P_turbine − P_compresseur − P_paliers
```

- **Dimensionnement.** Le moteur choisit son turbo : le débit au point nominal (88 % du régime maximal, à la pression demandée) et la vitesse de bout de pale que demande cette pression donnent le diamètre de la roue. Le réglage de taille multiplie ce diamètre par 0,85 ou 1,2 : la section de la turbine suit en D², l'inertie en D⁵. Plus de pression demande une plus grosse roue.
- **Turbine.** Sa pression d'entrée suit la loi de l'ellipse de Stodola, résolue directement : `p3² = p4² + ṁ²·T3/K²`, où K compte aussi la soupape de décharge si elle est ouverte. La puissance est la détente de ce gaz, avec un rendement selon la vitesse réduite U/c (sommet à 0,65). `T3` vient du carburant brûlé, avec une lenteur pour les parois du collecteur (0,35 s à la montée, supposé). Le gaz sort à débit moyen, mais les bouffées ajoutent à la détente un écart de pression qui décroît avec le régime (0,25 bar à l'arrêt, supposé) : sans lui, l'arbre ne tournerait pas au ralenti, et le bas régime manquerait d'énergie.
- **Compresseur.** La hauteur dépend du débit réduit, à la manière de Moore et Greitzer : sommet à la limite de pompage, pente positive à gauche, chute vers le blocage à droite. La colonne d'air du conduit a son inertie, et le volume de 2,5 à 14 L entre le compresseur et le papillon se remplit. L'air sort chaud (`T2`, selon le rendement), passe l'échangeur (efficacité de 0,86 à bas débit, 0,72 au nominal, avec sa masse thermique) et y perd 0,12 bar au point nominal.
- **Soupapes.** La wastegate, ressort et membrane, ouvre autour de la pression demandée, avec une anticipation du calculateur, et ouvre aussi si les roues dépassent la vitesse qu'elles supportent. Une soupape de décharge ouvre sous le vide du collecteur s'il y a de la pression à vider, et reste ouverte tant que ça passe. Sans elle (réglage flutter), l'air revient par le compresseur : le débit s'inverse, la pression retombe, le compresseur reprend, et ça recommence. Le pompage n'est pas écrit : c'est la pente positive de la ligne de vitesse, chargée par ce volume et cette colonne d'air.
- **La courbe de la fiche** est l'équilibre de ce même bilan (`turboSteady`, deux dichotomies) : ce qu'on obtient en tenant le régime. Un test vérifie que la simulation y arrive. `measurePerformance`, lui, conduit le vrai modèle : il compte le retard.
- **La contre-pression** coûte du couple : ce qui dépasse ce qu'un turbo bien apparié coûterait au même débit. Les couples de référence viennent de vrais moteurs, qui la comptent déjà : le turbo moyen perd très peu, un petit s'étouffe en haut, un gros soulage.

### Face aux chiffres publiés

| | Modèle | Référence |
|---|---|---|
| Inertie de l'arbre, 2,0 L | 2,8·10⁻⁵ kg·m² (taille moyenne) | 1,844·10⁻⁵ (rotor) + 8,786·10⁻⁶ (roue) kg·m² : Chung et Lee, 2016, sur un 2,0 L essence (lu) |
| Montée à 2000 tr/min, 2,0 L | 2,6 s à régime tenu, 2,3 s en quatrième depuis 1800 tr/min (le régime monte) | 2785 ms sur un échelon de charge à 2000 tr/min : Energies 2013, 6(3), 1746 (vu cité, l'article n'a pas pu être lu) |
| Inertie et retard | ×2 sur l'inertie, retard × ≈1,6 (à 3000 tr/min) | -50 % d'inertie, -25 % de retard : Guarda et coll., 2020 (vu cité) ; TiAl, jusqu'à -13 % sur la montée : Park et coll., 2022 (vu cité) |
| Vitesse de l'arbre | 150 000 à 175 000 tr/min (2,0 L moyen), jusqu'à 290 000 (roues de 34 mm) | 185 000 tr/min au plus sur une GTX2860R Gen II : Garrett (vu sur le catalogue). Dans la plage de 100 000 à 250 000 de la plupart des turbos de voiture |
| Pompage sans soupape | 7 à 9 Hz sur le 2,0 L de 6,5 L de volume | 5,1 et 9,6 Hz en pompage léger sur deux compresseurs : thèse d'Imperial College, 2020 (vu cité). La fréquence dépend de la tuyauterie |
| Sortie de compresseur à 2,3 bar | 140 °C | Ordre de grandeur connu (non référencé) |
| Perte de l'échangeur | 0,12 bar au nominal | Ordre de grandeur connu (non référencé), réglé ici : ce n'est pas un résultat |

**Ce qui est supposé :** le diamètre de la roue du moteur mesuré par Chung et Lee (ils ne le donnent pas ; on prend celui que ce calcul donne à 2,0 L et 1,3 bar) ; la part du gaz qui passe la turbine au nominal (moitié, 70 % sur un diesel) ; la forme de la ligne de vitesse ; les rendements maximaux (0,74 et 0,68) ; la lenteur des parois du collecteur ; le frottement des paliers (800 W pour une roue de 49 mm au nominal) ; la vitesse limite des roues (520 m/s).

**Ce qui n'est pas modélisé :** le détail des bouffées dans la turbine (seule leur énergie moyenne compte), la géométrie variable (un diesel y gagnerait beaucoup : le sien réagit comme un turbo fixe), le biturbo séquentiel. Le gros turbo pompe légèrement à très bas régime sous pleine charge : c'est un vrai défaut de turbo surdimensionné, mais le niveau n'a pas été comparé à une mesure. Sur un V, le modèle sonore et le gaz voient un turbo équivalent, même si les vues en dessinent deux.

### Le retard, moteur par moteur

Temps pour atteindre 90 % de la pression établie, à régime tenu, depuis une conduite tranquille :

| Moteur | Taille | 2000 tr/min | 2500 | 3000 | 4000 | 0-100 km/h | Vmax | Couple max | Puissance |
|---|---|---|---|---|---|---|---|---|---|
| 2.0 de 1,3 bar | petit | 1,0 s | 0,7 s | 0,6 s | 0,4 s | 6,4 s | 254 | 350 Nm | 182 kW |
| 2.0 de 1,3 bar | moyen | 2,6 s | 1,2 s | 0,9 s | 0,6 s | 6,9 s | 260 | 357 Nm | 194 kW |
| 2.0 de 1,3 bar | gros | pas de pression | 0,3 de la pression | 2,0 s | 1,1 s | 7,3 s | 262 | 362 Nm | 201 kW |

`hot_hatch_turbo` montait auparavant à 90 % en 2,0 s à 2500 tr/min et en 1,6 s à 3800 tr/min, avec une pression déjà présente à mi-charge ; il monte maintenant en 1,2 s et 0,6 s en partant de presque rien. Le 0-100 passe de 6,84 à 6,89 s, le maximum de 198 à 194 kW.

**La turbine à double entrée** (`twinScroll`, `--twin-scroll`, « twin-scroll ») lance l'arbre plus tôt. Chaque bouffée n'a que la moitié du col, et n'en rencontre aucune autre avant la roue :
le gaz calculé pour le son en tire de 25 à 45 % de travail en plus à 1500 tr/min, de 15 à 30 % à 2500, plus rien au régime maximal. La puissance de la turbine gagne donc jusqu'à 35 %
(`kDividedGain`), dans la proportion des bouffées, qui s'effacent quand le régime monte. En reprise depuis 2000 tr/min, la GTI turbo atteint 25, 50, 70 et 90 % de sa pression 54, 92, 118 et
139 tr/min plus tôt, le cinq cylindres 50, 70 et 90 % 76, 126 et 157 tr/min plus tôt. Les essais publiés ne s'accordent pas : environ 380 tr/min sur un forum de préparateurs, presque rien sur
d'autres bancs, où le carter change aussi de taille.

### Le chemin de l'air, à l'écran

Dans le gaz (`fluidGas.ts`), un moteur atmosphérique garde son simple conduit. Sur un turbo, l'admission est une vraie chaîne de tronçons calculés : boîte à air (grande section, le filtre y freine), conduit d'entrée, compresseur, tube chaud, échangeur (grand volume, qui freine et refroidit, de 6 L environ avec les tubes sur un 2 L, comme en C++), tube froid, décharge, papillon, plénum. Le gaz ne calcule pas son turbo : il reçoit du C++ le rapport de pression, la sortie du compresseur et l'ouverture des soupapes, et sa turbine a la même loi de taille. Sa pression avant la turbine reste à 15 % de celle du C++ au point nominal. Au ralenti des animations, le gaz a douze fois moins de temps physique : le volume met alors douze fois plus de temps à l'écran à se remplir.

Les vues (`turboChain.ts` pour le moteur, 2D et 3D ; `ExhaustView` et `CarStage` pour le reste) dessinent la même chaîne, seulement sur un turbo : deux roues sur un arbre, leurs carters, la boîte à air et son débitmètre, les tubes teintés par la température, l'échangeur à l'avant, la décharge et la wastegate qui bougent selon la télémétrie. Sur un V ou un boxer, un turbo par rangée, comme le collecteur, et un seul échangeur. L'arbre tourne à l'écran proportionnellement à sa vraie vitesse et selon `motion.slow`, avec un ralenti fixe de 60 fois en plus : à 150 000 tr/min, même douze fois ralenti, il fait 200 tours par seconde. Trop vite pour l'œil, ses aubes laissent place à un disque flou.

### Le son du turbo

Le sifflement est à la vitesse de l'arbre : son ordre 2 domine, avec un peu d'ordre 1 (le balourd). La hauteur et le niveau suivent donc le vrai arbre, sa montée après un coup de gaz, sa lente descente sans soupape. Sous `setTurbo`, la décharge et le flutter n'ont plus d'enveloppe : leur niveau suit la force du jet, débit fois racine de la pression (la soupape reste du bruit sur une large bande, autour de 1,8 à 3,8 kHz), ou le retour par la roue du compresseur (le pompage, plus bas). Leurs tirages viennent d'un générateur à part : ils ne décalent aucun autre son. Sans `setTurbo`, un `EngineSound` piloté de l'extérieur garde l'ancien comportement, qui se déduit de la pression.

Le niveau de la décharge et du flutter suit la taille du turbo (`releaseLoudness`) : la puissance d'un jet est en ṁ·Δp, son amplitude en suit la racine, rapportée à un 2,0 L à 1,3 bar. Un turbo de 3,5 bar sur un moteur de 2 000 ch souffle ainsi de 9 à 14 dB plus fort, celui d'un 1,2 L un peu moins. Avant, tous soufflaient pareil, et le pompage d'un gros turbo se perdait derrière son moteur.

**Le pompage, ou « stututu »** (`SurgeSound`). Le rythme vient du calcul : sur `iron_six_warhorse` et son échangeur air-air, de 16 retours d'air par seconde juste après le lever à 8 au creux, de 14 à 18 avec l'anti-lag, pour 12 à 20 sur onze vrais pompages (des sons de jeux, mesurés, jamais copiés). Le timbre, lui, est calé sur eux. Une première version, une bande de bruit autour de 700 Hz derrière le filtre à air, avait le rythme et le niveau, et sonnait faux : aucun aigu, des fronts de 8 ms, une note fixe. Il a maintenant :

- un gonflement rond à chaque retour (6 dB en une vingtaine de millisecondes), et une roue qui reste décrochée entre deux ;
- un souffle de 1,5 à 9 kHz, dont les aigus s'éteignent entre les coups plus que les graves, et un corps vers 620 Hz ;
- la note du décrochage tournant, à la moitié de la vitesse de l'arbre (les études en donnent de 0,5 à 0,9), plus haute au début de chaque coup, et qui descend de coup en coup avec l'arbre : de 1070 à 610 Hz ;
- le niveau d'un jet proche du son, 1e-4 de ce qu'il dissipe (ordre de grandeur de la CEI 60534-8-3, de mémoire) : 3 Pa à 1 m sur un 2,0 L à 1,3 bar, bouche ouverte. Une boîte à air fermée en garde 10 dB et les aigus (supposé).

L'air qui revient charge aussi l'arbre : la roue le brasse quel que soit son sens, P = σ·|ṁ|·U² (Gravdahl et Egeland, 1999). Avant, un turbo sans soupape gardait son élan pendant tout le pompage.

L'ordre dominant et le partage entre ordres restent des choix, et seule l'écoute tranchera.

### La soupape de décharge à l'air libre

Sur une voiture préparée, le gaz qui contourne la turbine ne revient pas dans la ligne : il sort par son propre bout de tube (`openWastegate`, `--open-wastegate`, `OpenGate`). Il part du collecteur, avant
la roue, avec les bouffées entières, et rien ne le retient. Le tube fait 45 cm, de 38 mm (la plus petite soupape externe du commerce) à 76 mm, à la taille de ce qu'il décharge au régime nominal. Il résonne
entre la soupape et l'embouchure, l'embouchure rayonne la dérivée de son débit, et le jet souffle, en U⁸ (Lighthill), donc par bouffées. Soupape fermée, rien ne tourne ni n'est tiré.

Pendant un départ à pleine charge, derrière la voiture, elle ajoute 5 dB(A) à la GTI turbo (85,1 à 90,5), dont la ligne est silencieuse, et 1 dB(A) au moteur de 2 000 ch (110,3 à 111,6). La part de gaz qui passe
par là vient de la régulation du turbo. La part au régime nominal (35 %), la vitesse visée (0,6 fois celle du son) et la longueur du tube sont supposées. Sans objet sur une géométrie variable, qui n'a pas de soupape.

## Le tube du turbo

`turboPipeMm` est la longueur du tube entre les cylindres et la turbine, de 150 à 3000 mm (`core/src/turbo_pipe.cpp`). 400 mm est la référence de la calibration : à cette valeur, rien de ce qui suit ne s'exécute, et aucune empreinte ne bouge. Seul l'écart à cette référence existe, et aucune constante de retard n'y est écrite : le retard reste ce qu'il faut à l'arbre pour accumuler son énergie, avec moins d'énergie.

- **La paroi.** Le gaz passe sur la surface ajoutée, `π·d·ΔL`, à une paroi qui a sa masse. Échange intérieur de Dittus-Boelter (`Nu = 0,023·Re^0,8·Pr^0,4`, majoré de 1,5 parce que le flux pulse), selon le débit ; dehors, 50 W/(m²·K) pour la convection sous la voiture et le rayonnement ; acier de 1,5 mm, soit environ 40 s pour chauffer. À froid ou à faible débit, le gaz y laisse beaucoup de chaleur, donc d'enthalpie à la turbine. C'est la cause dominante.
- **Le volume.** La section du tube sur la longueur ajoutée se remplit : la pression avant la turbine rejoint celle de l'ellipse avec `τ = V·(dp/dṁ)/(γ·R·T)`, et ce qui sort par la turbine n'est pas encore ce qui entre. Quelques dizaines de millisecondes : 37 ms pour 63 % de la montée avec 3 m.
- **Le parcours.** La masse de gaz du tube, renouvelée par le débit : 125 ms à 20 g/s, 12 ms à 200 g/s. Le tube est mélangé, pas un piston : c'est son temps moyen, pas un retard pur.
- **Les bouffées.** Le volume du tube filtre au premier ordre la cadence d'allumage, avec ce même `τ`. L'écart de pression qu'apportent les bouffées est multiplié par le rapport de ce filtre à celui d'un tube de 400 mm : au-dessus de 1 sur un tube court, très en dessous sur un long. Cela compte surtout à bas régime.
- **Le frottement.** `f·(ΔL/d)·½ρv²` s'ajoute à ce contre quoi les cylindres poussent, pas à la pression de la turbine : quelques Nm en haut.
- **Le retour d'air.** Déporté, le compresseur part avec la turbine : `chargeVolumeM3`, la colonne d'air du conduit et sa perte s'allongent de ΔL à la section du conduit. Le pompage ralentit de 8,7 à 3,3 Hz à 3 m : c'est lui que suit le flutter à l'oreille.
- **Plus court que 400 mm.** On ne peut pas retirer un volume qui n'est pas compté : seules restent la chaleur que le tube retiré aurait prise (le gaz est plus chaud, en inversant la loi de la paroi), les bouffées mieux gardées, et moins de chaleur à prendre avant la turbine (un collecteur de 3 kg reste, supposé). Le retour d'air ne change pas : l'échangeur reste à l'avant.

### Ce que cela donne

`hot_hatch_turbo`, 2,0 L à 1,3 bar. `--scenario turbo` : temps jusqu'à 50 et 90 % de la pression demandée. « Froid » : tel que le scénario le joue, le tube n'a roulé que quelques secondes. « Chaud » : après deux minutes de plus à mi-charge.

| Tube | Scénario, froid | Scénario, chaud | Gaz à 90 %, froid | 2500 tr/min tenus, 90 % | 3500 tr/min, 90 % | Gaz établi, 2500 / 5500 tr/min | Couple à 2500 / 5000 | Puissance | 0-100 km/h | WLTC | 90 km/h |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 150 mm | 1,39 / 1,91 s | 1,43 / 1,96 s | 770 °C | 1,06 s | 0,66 s | 794 / 888 °C | 351,1 / 349,0 Nm | 194,6 kW | 6,75 s | 8,89 L/100 | 7,26 L/100 |
| 400 mm | 1,76 / 2,33 s | 1,70 / 2,28 s | 754 °C | 1,21 s | 0,71 s | 782 / 882 °C | 350,2 / 348,4 Nm | 194,4 kW | 6,86 s | 8,90 L/100 | 7,26 L/100 |
| 1000 mm | 2,55 / 3,34 s | 2,39 / 3,16 s | 647 °C | 1,57 s | 0,79 s | 756 / 866 °C | 349,5 / 347,7 Nm | 194,0 kW | 7,14 s | 8,92 L/100 | 7,26 L/100 |
| 2000 mm | 4,19 / 5,31 s | 3,74 / 4,81 s | 519 °C | 2,54 s | 0,99 s | 714 / 841 °C | 348,9 / 346,7 Nm | 193,4 kW | 7,61 s | 8,93 L/100 | 7,20 L/100 |
| 3000 mm | 6,06 / 7,47 s | 5,32 / 6,66 s | 431 °C | 7,97 s | 1,26 s | 675 / 817 °C | 348,4 / 345,8 Nm | 192,7 kW | 8,06 s | 8,95 L/100 | 7,20 L/100 |

Le temps en scénario s'allonge plus que le retard seul : en quatrième, tant que la pression n'arrive pas, le régime monte lentement, et le gaz reste rare. À 2500 tr/min, un tube de 3 m approche la limite d'énergie : les 90 % arrivent en rampant, avec la paroi qui chauffe. La consommation bouge à peine. À 90 km/h, elle baisse de 0,8 % d'un coup entre 1 et 2 m : la cause n'a pas été isolée, ce n'est pas un gain à retenir.

Ce que pèse chaque cause, à 3 m, en la retirant seule (`--no-skip -tc="le tube : poids*"`) :

| Retiré | 3500 tr/min tenus | Scénario, chaud |
|---|---|---|
| Rien | 1,26 s | 6,66 s |
| Échange avec la paroi | 0,87 s | 2,99 s |
| Masse de la paroi (÷ 100 : déjà chaude) | 1,13 s | 4,20 s |
| Filtre des bouffées | 1,19 s | 5,84 s |
| Volume | 1,14 s | 6,50 s |
| Retour d'air froid | 1,14 s | 6,46 s |
| Temps de parcours | 1,24 s | 6,65 s |
| Frottement | 1,26 s | 6,70 s |

### Face aux montages réels

| | Modèle | Référence |
|---|---|---|
| Pleine pression sur un V8 | 500 tr/min plus tard avec 2,6 m en plus (4,8 L, 0,48 bar, gros turbo) | Environ 500 tr/min plus tard avec 3,66 m en plus, 4,8 L, deux GT35 de 61 mm, 0,48 bar, au banc : R. Holdener, EngineLabs (article lu, essai sans publication scientifique ni barre d'erreur) |
| Puissance maximale | -0,4 % sur ce V8 ; -0,9 % à 3 m sur le 2,0 L | 613 → 609 ch : même essai |
| Retour d'air seul | 0,2 s sur 6,7 s en scénario, 0,1 s à 3500 tr/min | 2,44 m de plus au refoulement : presque rien à 0,48 bar, un retard visible à 0,9 bar : même essai |
| Gaz moins chaud à la turbine | -107 °C établi à 2500 tr/min, -65 °C à 5500 ; -296 °C dans le trajet « chaud », paroi encore tiède | « 260 °C de moins » : Turbodynamics, estimation d'un atelier, sans condition de mesure (lu) |
| Volume avant la turbine et réponse | Le retard croît, surtout par les bouffées | SAE 920361 et 2004-01-0926 : un volume mort avant la turbine dégrade le transitoire (résumés lus, sur des diesels) |
| Collecteur intégré | -18 % sur le temps jusqu'à 90 %, +16 °C | Le sens est connu ; aucun chiffre comparable trouvé |

**Ce qui est supposé :** le diamètre du tube (50 mm sur 2 L, celui du gaz à l'écran), la paroi de 1,5 mm, le coefficient extérieur, la majoration de 1,5 de l'échange (Caton et Heywood, 1981, *Int. J. Heat Mass Transfer*, le mesurent bien plus près des soupapes : de mémoire, non relu), le frottement de 0,02, le collecteur de 3 kg, et le filtre du premier ordre pour les bouffées. Aucun n'a été réglé sur le retard ou sur l'essai ci-dessus : l'accord à 500 tr/min près vient d'un seul essai, sur un moteur approché, et ne prouve pas le reste. Le gros de l'effet repose sur la paroi : c'est aussi la partie la moins mesurée. Le turbo n'est pas redimensionné : un vrai montage déporté prendrait souvent une turbine plus petite.

**Ce qui n'est pas modélisé :** les ondes dans le tube pour le bilan de l'arbre (seule leur énergie moyenne compte, comme sur le reste de la turbine), la turbine et la ligne qui raccourcirait d'autant derrière elle, l'huile et son retour sur un turbo déporté, l'air froid sous la voiture qui dispenserait d'échangeur, la chaleur sous le capot autour d'un turbo collé à la culasse.

### À l'écran

Dans le gaz, un tube déporté a ses propres cellules et un volume de plus avant la turbine : les bouffées et la chaleur s'y perdent par le même calcul que le reste, et la partie `hot` de `TURBO_INTAKE` s'allonge de la même longueur qu'en C++. Plus court, ce qui manque manque au volume de la jonction. Le gaz reste un calcul d'affichage, sans retour vers le son.

`turboChain.ts` place le turbo en vraie grandeur : il recule le long du moteur jusqu'à ce que la boîte à air ait passé le volant, puis descend sous le niveau de l'échangeur, puis tout le reste part vers l'arrière ; un test vérifie que les pièces ne traversent ni le volant ni le gabarit du bloc. La 3D garde cette échelle, et son cadre suit : à 3 m, le moteur y est petit, et se regarde en zoomant. La coupe de côté, elle, replie le tube au-delà de 2,5 alésages, avec un trait de coupure et sa longueur écrite, pour que les cylindres restent lisibles. Sur la voiture (`CarStage`), le turbo part vers l'arrière de la vraie longueur, sans sortir de la caisse, et bien déporté le filtre le suit.

### Le son

Il change par ce qui le pilotait déjà, sans une ligne de plus dans `EngineSound` : le sifflement suit l'arbre, sa hauteur et son niveau montent plus tard ; la pression retarde `boost`, donc l'étouffement de la turbine ; le flutter suit le pompage, plus lent. Mesuré sur `--scenario turbo`, de 400 à 3000 mm : les bandes de 4 et 8 kHz perdent 2 dB, le reste 1 dB au plus (`tools/analyze_sound.py`), et le scénario est décalé dans le temps. Rien n'a été ajouté pour la pulsation : le filtre des bouffées vaut en dessous de quelques dizaines de hertz, où le tube est plus court que l'onde ; au-dessus, c'est un guide d'onde qui transmet presque tout, et ses réflexions contre la turbine demanderaient un modèle de cette réflexion et un enregistrement que nous n'avons pas. La place du sifflement ne change pas non plus : il reste dans la source de l'admission, même turbo déporté à l'arrière. L'écoute reste à faire.

## L'anti-lag

Pied levé, un turbo ordinaire perd son gaz : l'injection se coupe, la soupape vide la pression, l'arbre tombe. L'anti-lag (`core/src/anti_lag.cpp`, réglage `--antilag`) continue d'envoyer de l'énergie à la turbine. Aucun système n'a de constante de temps ni de pression visée : chacun change ce qui arrive à la turbine, et le bilan de puissance de `TurboCharger` fait le reste.

Il travaille si le pied est levé (moins de 3 %), si le moteur dépasse 27 % du régime maximal, hors rupteur et coupure de passage, et tant que la pression reste sous le point où s'ouvre la soupape de turbine (wastegate) : ce qu'il apporterait de plus partirait par elle. Le calculateur le suspend là, et le reprend au bas de la bande de cette soupape, de 0,976 à 0,88 de la pression visée (les constantes de sa loi, `turbo.cpp`) : c'est la limite de pression des calculateurs de rallye. Au lever, la pression laissée par le plein gaz le fait donc attendre qu'elle redescende, soupape de décharge ouverte : 0,05 s de plus sur le 2,0 L. Quand il travaille, le calculateur tient la soupape de décharge fermée, ce que font les vraies préparations : sinon la pression s'en irait par là. L'air qui bute contre un papillon presque fermé repasse par la roue : le pompage déjà calculé, ici vers 17 Hz, devient le « chatter » qu'on entend, soupape montée ou non.

- **Retard d'allumage.** Papillon à 30 %, étincelle 55° après le meilleur couple, soit 35° après le point mort haut. Le couple suit une parabole, `1 − (Δ/68°)²`, 0,35 ici : la forme des tables « torque ratio » des calculateurs. Le travail que le piston ne reçoit pas part dans le gaz, moins 20 % dans les parois : `T3` monte vers 1090 °C. Lambda 0,9 : ce surplus ne brûle pas, faute d'oxygène, et il compte.
- **Injection d'air.** Une vanne, de 17 mm sur un 2 L, relie le tube froid au collecteur. Son débit est une loi d'orifice entre la pression de charge et celle avant la turbine, résolue par dichotomie à chaque pas (explicite, elle battrait) ; un clapet l'arrête si le collecteur pousse plus fort. Le calculateur ajoute l'essence qui lui correspond, au plus jusqu'à λ 0,65 dans le cylindre, et 70 % de ce surplus brûle dans le collecteur, s'il y fait assez chaud. La chaleur y arrive sans passer par le cycle. Sur le 2,0 L à 4400 tr/min, compresseur, flamme et turbine s'entretiennent comme une turbine à gaz : sans la limite de pression, la pression tenait à 0,99, soupape de turbine ouverte, sans qu'aucune valeur ne l'ait demandé, et le moteur ne freinait plus (−1,5 Nm pied levé). Le faisceau air-air ε-NTU y suffit : au tiers de son débit nominal, il rend la charge à 306 K, contre 318 avec l'ancienne loi, et ces 3,7 % de densité font rendre au cylindre, à 25 % d'ouverture et 40° de retard, autant que ses frottements et son pompage. Avec la limite, interrompue au lever, la boucle repart sur un collecteur refroidi : la pression redescend à 0,31 au bout de 3 s, et le moteur freine (−19 Nm). Papillon à 25 %, 40° de retard : moins ouvert (15 %), il manque d'air pour porter le surplus, et le système reste bien plus faible.
- **Coupure de cylindres.** Deux explosions sur cinq, dans l'ordre d'allumage (F C C F C) : le motif tourne ainsi d'un cylindre à l'autre sur 4 ou 6 cylindres. Papillon à 35 %. Le mélange des cylindres coupés traverse sans brûler, et 45 % s'enflamme au collecteur si le gaz y dépasse 800 K (entièrement à 1100 K) : à froid il ne s'allume pas, et le collecteur refroidit encore, ce qu'on voit vers 1900 tr/min (260 °C), où le système ne sert plus à rien.

Rien ne régule le couple qui reste. Pied levé, le moteur freine beaucoup moins : sans la limite de pression, l'injection d'air donnait même 9 Nm de plus que ses pertes sur le 5 cylindres en quatrième ; avec elle, il freine de 19 Nm. Au point mort, tous les turbos à essence essayés retrouvent le ralenti (testé).

**Au point mort, il s'arrête après une seconde** (`kAntiLagNeutralS`, supposé : ces calculateurs ont une durée limite réglable), jusqu'au coup de gaz suivant : pas de reprise à préparer, ni de voiture pour freiner le moteur. Sans cette limite, un 3,1 litres à 3,5 bar (`iron_six_warhorse`) restait au-dessus de 5500 tr/min pied levé, ce qui brûlait rendant autant que les frottements. En prise, rien ne change.

**Le diesel n'est pas concerné, par choix.** Ni papillon à entrouvrir, ni étincelle à retarder, ni mélange préparé à faire passer imbrûlé. Une post-injection dans un gaz riche en oxygène existe pour régénérer un filtre, à 600 °C : on n'a trouvé aucun chiffre pour en faire un anti-lag. Le site cache le choix, et tout reste identique au bit près (testé).

### Les quatre choix, chiffres mesurés

`hot_hatch_turbo` (2,0 L, 1,3 bar) sur `--scenario turbo --seconds 32`, relevé avec `--trace`, sauf la reprise après 3 s de lever (`anti_lag_test`), le WLTC (`--scenario wltc --fuel 1`) et le 0 à 100 de la fiche. La moyenne est prise de 0,3 à 3 s après le dernier lever. Remesuré depuis que l'air qui revient par le compresseur freine la roue (`reverseFlowPower`, « Le turbo ») : l'arbre tombe un peu plus vite.

| | Sans | Retard | Air | Coupure |
|---|---|---|---|---|
| Arbre, 1 s après le lever (tr/min) | 51 000 | 100 000 | 125 000 | 103 000 |
| Arbre, 3 s après | 21 000 | 96 000 | 100 000 | 100 000 |
| Pression à 3 s (part de 1,3 bar) | 0,01 | 0,33 | 0,31 | 0,30 |
| 90 % de la pression, après 0,43 s de lever | 0,40 s | 0,26 s | 0,22 s | 0,26 s |
| 90 % de la pression, coup de gaz depuis 1800 tr/min | 2,21 s | 1,64 s | 1,93 s | 2,03 s |
| 90 % de la pression, après 3 s de lever (test, en quatrième) | 0,97 s | 0,53 s | 0,51 s | 0,54 s |
| `T3` au plus haut | 834 °C | 1076 °C | 1094 °C | 922 °C |
| Couple au vilebrequin pied levé | −80 Nm | −38 Nm | −19 Nm | −25 Nm |
| Couple retiré à cette charge d'air | 0 | 52 Nm | 26 Nm | 57 Nm |
| Air envoyé au collecteur | 0 | 0 | 15 g/s | 0 |
| Carburant pied levé | 0 | 1,97 g/s | 2,43 g/s | 2,17 g/s |
| Carburant sur les 32 s | 0,136 L | 0,162 L | 0,166 L | 0,164 L |
| WLTC, L/100 km et g CO₂/km | 8,90 et 210 | 9,48 et 224 | 9,39 et 222 | 9,55 et 225 |
| 0-100 km/h | 6,58 s | 6,39 s | 6,36 s | 6,38 s |

Les écarts ont leur cause. Le retard chauffe sans dépendre de la température du collecteur, mais à faible débit. L'injection d'air est la seule à augmenter le débit dans la turbine, d'où l'arbre le plus haut après une seconde, et la plus chère en essence. La coupure brûle moins bien ce qu'elle envoie. Après 0,43 s de lever, les trois reprennent presque ensemble : la pression laissée par le plein gaz dépasse d'abord la limite, et aucun ne travaille avant qu'elle redescende (sans la limite, la coupure reprenait en 0,18 s, sur un collecteur encore chaud, le retard et l'injection d'air en 0,21 s). La coupure s'éteint plus bas dans les tours, et l'injection d'air s'y refroidit à l'air frais : vers 1800 tr/min, seul le retard gagne franchement.

### La consommation

Le couple au frein passé à `ConsumptionMeter` suit l'air admis, pas le couple rendu : un cylindre retardé ou coupé paie donc déjà tout son carburant. S'y ajoutent `extraFuelGps`, le surplus du retard et de l'injection d'air, et `extraAirGps`, l'air de la vanne. Le CO₂ suit le carburant et le lambda les deux. Rien de cela ne revient vers la physique.

### Le son

Tout passe par `setTurbo` (`TurboDrive::antiLag`), avec un générateur à part. Sans anti-lag, rien de ce code ne s'exécute : aucune empreinte ne bouge.

- L'injection ne se coupe pas : ni `overrun`, ni la chute de pression d'un lever de pied. La pression à l'ouverture de la soupape est multipliée par ce que le retard laisse de chaleur en plus (`evoRatio`).
- La coupure agit sur les forces d'explosion : un cylindre coupé n'a que son air, comprimé puis détendu, à rendre à l'ouverture de la soupape, et ne frappe le bloc qu'au quart (les pistons, la distribution). À régime et charge figés, la raie d'allumage ne bouge pas, et celles du motif, entre les siennes (72 et 96 Hz à 3600 tr/min), gagnent 21 dB : le son est haché par la cause, pas par une enveloppe.
- Sans ses détonations, aucun des trois systèmes n'est plus fort à la sortie que le même lever de pied sans anti-lag (85 à 86 dB(A) à 1 m) : un cylindre qui s'ouvre sous vide aspire le gaz de la ligne, et cette bouffée à l'envers s'entend autant. Ce sont les détonations qui font le vacarme : 95 dB(A) avec elles, sur la coupure.
- Les détonations sortent du même chemin que les `pops`. Une chance par ouverture de soupape, selon que le collecteur peut enflammer ce qui arrive : dans les 3 s qui suivent le lever, on en compte 9 par seconde sur la coupure, 5 sur le retard et 2 sur l'injection d'air. Leur amplitude suit la racine de l'énergie par ouverture, rapportée à une détonation ordinaire de 90 J : environ 360 J pour un cylindre coupé.
- La flamme est un bruit grave, autour de 380 Hz, à la racine de la chaleur libérée, qui traverse la ligne comme le reste. Pied levé, la bande 8-16 kHz reste 5 à 6 dB sous celle du même turbo à plein gaz avec le retard et l'injection d'air ; avec la coupure, ses claquements la portent 5 dB au-dessus.
- Le jet de sortie suit le débit réel, à la température calculée.

**Écoute restant à faire.** Les claquements ont la couleur et la durée de vraies pétarades (« Le lever de pied ») ; les chances, les parts de chaleur et le niveau de la flamme sont supposés, et seule l'écoute tranchera.

### Ce qui est supposé, et ce qui manque

Sources, vues par une recherche et non lues en entier : [Antilag system, Wikipédia](https://en.wikipedia.org/wiki/Antilag_system), [Car Throttle](https://www.carthrottle.com/news/anti-lag-blogpost) et [TorqueCars](https://www.torquecars.com/tuning/anti-lag-systems.php) pour les principes et les ordres de grandeur (allumage de 30 à 45° après le point mort haut, plus de 1000 °C), des sources d'amateurs dont aucun chiffre n'a été confirmé par une mesure publiée. **Supposés :** la parabole du couple (la forme est connue, son zéro à 68° est un ordre de grandeur), les ouvertures de papillon, les 20 % de parois, les parts qui brûlent au collecteur (45 et 70 %), les 800 à 1100 K d'allumage, la section de la vanne, le seuil de 27 %.

**Pas modélisé :**
- **L'usure et la casse.** Rien ne les calcule, donc rien ne casse : un vrai système use vite le collecteur, la turbine et les soupapes, et les vrais calculateurs limitent la durée et la température. Ici, ce temps est sans limite, et `T3` peut rester au-dessus de 1000 °C. C'est écrit dans l'aide du site.
- **Le couple explosion par explosion.** `DrivingModel` garde un couple moyen ; seuls le son et l'acyclisme transmis à la boîte voient le motif, et leurs compteurs ne sont pas en phase.
- **Les vues de la voiture et du moteur.** Seule la vue du gaz dessine la vanne d'air et fait partir l'étincelle tard (`fluidGas.ts`) ; `CarStage` et `EngineView` ne la montrent pas.

## Le compresseur mécanique

`Supercharger` (`core/src/supercharger.cpp`) avance à chaque pas de 1 ms de `DrivingModel`. Son arbre est lié au vilebrequin par une courroie : sa vitesse est un rapport fixe du régime, sans turbine ni inertie à lancer. Le seul temps de réponse est celui du volume entre le compresseur et le papillon (1 L + 0,8 fois la cylindrée) : 80 % de la pression en 0,28 s à 2500 tr/min sur un 2,0 L, contre 1,2 s pour le turbo moyen au même régime.

```
dp/dt = (R·T/V)·(ṁ_compresseur − ṁ_moteur − ṁ_dérivation)
```

- **Volumétriques (Roots, à vis).** `ṁ = ρ·(V_r·N − A_fuite·√(2Δp/ρ))` : le volume engendré, moins des fuites qui suivent l'écart de pression et pas la vitesse. D'où une pression qui tient dès le bas, et un manque tout en bas seulement. Le rapport de poulie vient de la vitesse maximale de l'arbre (16 000 tr/min pour un Roots, 20 000 pour une vis, ordres de grandeur des constructeurs) ; le volume engendré, de la pression demandée à 40 % du régime maximal. Le calcul donne 0,95 L par tour sur un 2,0 L à 1 bar, soit l'ordre d'un Eaton M45 à M62. La section de fuite (`kRootsLeak`, `kScrewLeak`) est supposée : elle donne 85 % de rendement volumétrique à 8000 tr/min et 0,5 bar sur 1,5 L.
- **Le travail.** Un Roots ne comprime pas en lui : la poche s'ouvre sur la sortie, et tout le volume engendré paie `Δp`. Une vis referme d'abord son volume (rapport 1,3, supposé), puis finit à l'ouverture : `w = γ/(γ−1)·p₁·(v^(γ−1)−1) + (p₂ − p₁·v^γ)/v`. Avec `v = 1`, c'est le Roots. Ce même calcul explique deux choses connues : le Roots chauffe plus (tout ce travail finit dans l'air qui sort, 144 °C à 2720 tr/min et 1 bar, contre 104 °C pour la vis), et la vis coûte un peu plus soupape ouverte, puisqu'elle comprime quand même.
- **Centrifuge.** Une roue, comme celle d'un turbo, mais entraînée : hauteur `ψ·U²`, donc une pression qui croît avec le carré de la vitesse. Le point nominal est à 88 % du régime maximal. Avec un débit réduit de 1,5, le calcul donne 101 mm et 67 000 tr/min sur un 6,2 L à 0,8 bar, 60 mm et 120 000 tr/min sur un 2,0 L à 1 bar : l'ordre de ProCharger et de Rotrex. Vitesse de bout de pale plafonnée à 520 m/s : sur un petit moteur, 3,5 bar ne sont plus atteints. Rendement de 72 %, pas de pompage modélisé : la soupape de dérivation est censée l'éviter. Passé le point nominal, elle jette à pleine pression ce que la roue continue de monter, d'où une cassure dans la courbe de couple : un vrai montage sans décharge laisserait plutôt monter la pression, mais ici `boostBar` est tenue.
- **La soupape de dérivation.** Le vide du collecteur l'ouvre (grande ouverte à 70 % de remplissage, fermée à 95 %, en 40 ms) : pédale relâchée, le débit revient à l'entrée, sous quelques kPa. Plein gaz, elle tient aussi la pression demandée, en rendant le surplus : c'est `spillShare`. Ce qu'on rend a quand même été comprimé : à 6500 tr/min, un Roots de 1 bar rend 33 % de son débit et prend 29 kW au vilebrequin.
- **Le couple.** `fullLoadTorqueNm` est ce que donnent les pistons : le couple atmosphérique (compression abaissée de 5 %, comme un turbo), multiplié par `p/T` de l'air après l'échangeur (efficacité de 0,86 à bas débit, 0,72 au nominal, 0,05 bar de perte). L'air plus chaud d'un Roots pèse moins : à même pression, il donne moins de couple brut qu'une vis. L'entraînement se retire à part, comme le pompage, et s'ajoute au frein moteur : c'est de la puissance que l'échappement ne donne pas. Ce sont aussi ses `driveNm` qui font que, sur un Roots, monter la pression au-delà de 2 bar coûte plus qu'il ne rapporte : 3,5 bar donnent moins de couple net que 1 bar. Ce n'est pas un défaut du calcul : c'est pour cela qu'on ne suralimente pas ainsi à forte pression. La détonation n'est pas modélisée, et aucun moteur à 3,5 bar n'y survivrait à cet air-là.
- **Ce qui compare à `Aspiration::Turbo`, et a été décidé un par un.** Comme un turbo : le pic de couple un peu plus tôt (`peakAt`, cames plus sages), la compression de 9,5 du démarreur, le rendement indiqué et l'enrichissement à pleine charge de la consommation, la formule d'Anderton d'un diesel suralimenté, le débit d'échappement sous pression. Sans turbine, contrairement à lui : `popForce` n'est pas amorti, les bouffées ne sont pas lissées (`active.turbo` dans `gasPathSample`), rien n'est pris à l'échappement, pas d'huile en plus pour des paliers d'arbre (les rotors ont leur propre huile, hors de ce chiffre). Le réglage de décharge n'a pas de sens : pas de soupape à l'atmosphère, et le réglage disparaît du volet.
- **La consommation** lit le couple : `burnt_.frictionNm` compte l'entraînement, car les pistons le paient. Soupape ouverte, il reste petit : voir le tableau.

| 2,0 L, 4 cylindres, 6800 tr/min, 1 bar | Couple max | Puissance | 0-100 km/h | Vmax | 90 km/h | WLTC |
|---|---|---|---|---|---|---|
| Atmosphérique | 174 Nm à 4100 | 97 kW | 10,2 s | 209 km/h | 6,8 L/100 km | 8,9 L/100 km |
| Turbo moyen | 311 Nm à 3750 | 170 kW | 7,8 s | 254 km/h | 6,4 L/100 km | 8,9 L/100 km |
| Roots | 260 Nm à 3750 | 138 kW | 8,5 s | 237 km/h | 6,6 L/100 km | 9,2 L/100 km |
| À vis | 280 Nm à 3750 | 150 kW | 8,2 s | 244 km/h | 6,6 L/100 km | 9,3 L/100 km |
| Centrifuge | 235 Nm à 5950 | 146 kW | 9,8 s | 242 km/h | 6,4 L/100 km | 9,2 L/100 km |

Les consommations restent les estimations de `ConsumptionMeter` (voir « La consommation »). Une boîte différente, plus longue quand il y a plus de puissance, y joue autant que le compresseur.

### Le son du compresseur

Le son vient de `SuperchargerSound` (`core/src/supercharger_sound.cpp`), avec son propre générateur : aucun tirage du moteur n'est décalé, et sans compresseur rien de cela ne s'exécute.

- **Volumétriques.** Quand une poche s'ouvre sur la sortie, l'air comprimé y rentre d'un coup : c'est une pulsation de débit, à (poches par tour) × (tours par seconde). Trois lobes sur deux rotors font six poches par tour d'un Roots (1412 Hz à 6000 tr/min sur le 2,0 L). Trois lobes sur le rotor mâle font trois poches par tour d'une vis. La phase de l'arbre suit celle du vilebrequin, acyclisme compris. Le niveau est un monopôle `ρ/(4π)·2πf·Q`, avec `Q = V_poche·part·f`, où `part` est ce que la poche a à rattraper : `Δp/p₂` sur un Roots, l'écart à sa pression interne sur une vis, plus un reste (0,2, supposé). D'où un niveau en `f²·Δp` : presque rien soupape ouverte ou au ralenti, et un sifflement qui monte vite plein gaz. La transmission par le carter et le conduit (36 dB, 31 pour une vis) est supposée, sans mesure.
- **Le timbre.** Quatre harmoniques, un souffle étroit autour de la raie, une légère gigue de phase, des raies voisines d'ordre rotor et la variation d'une explosion à l'autre : ce sont elles qui évitent la sirène. Les modes du carter sont fixes (1,7 kHz) : les raies défilent devant.
- **Centrifuge.** Un ordre 2 de l'arbre, dans un souffle étroit, comme le turbo, et le passage des six aubes, qui s'éteint entre 4 et 12 kHz : sans cela, sur un 2,0 L, la raie restait à 12 kHz devant tout. Niveau en `U³` selon le débit, 0,35 Pa à 1 m au nominal (supposé).
- **Sa place.** Le carter d'un volumétrique rayonne sous le capot (`Source::Bay`). La roue d'un centrifuge et le souffle d'entrée (0,5 Pa au débit nominal, en carré du débit, sous 3 kHz) sortent par le conduit d'admission (`Source::Intake`). Le sifflement n'a pas de niveau fixe, et ne passe donc pas devant au ralenti : à 800 tr/min, soupape ouverte, ni la bande 500-2000 Hz ni la bande 8-16 kHz ne bougent de plus de 1,5 dB (test contre-éprouvé).

Mesuré sur `--scenario launch`, de l'avant, à plein gaz : la raie se lit sur le spectrogramme de 500 à 1500 Hz sans changer le bilan des bandes (500-2000 Hz : −31,7 dB contre −31,3 dB sans compresseur ; 8-16 kHz : −55,7 dB contre −54,2 dB). De derrière, elle reste masquée par l'échappement, comme sur une vraie voiture. **Aucune écoute n'a été faite** : le niveau et le timbre restent à juger.

## Ce qui est simulé dans le son

Une première version, qui détruisait toute raie au-dessus de 850 Hz pour éviter la fermeture éclair, était
allée trop loin : sur de vrais moteurs, les raies restent nettes jusqu'à 2 ou 3 kHz, et un test verrouillait
ce défaut. Inspirée du code d'engine-sim et du Sound Design Toolkit, la chaîne actuelle fait passer tout le gaz par la ligne.

1. **Cylindres.** Chacun s'ouvre sur la pression que sa combustion y a laissée, différente à chaque cycle et liée au remplissage réel, et se vide
   par son orifice dans un tube du collecteur. C'est ce calcul qui fait le son : voir « La bouffée ». Les combustions varient davantage à bas régime.
2. **Vilebrequin.** Il accélère à chaque explosion et ralentit à chaque compression, surtout au ralenti.
3. **Collecteurs.** Un tube par cylindre, que l'onde descend et remonte, de longueur propre à l'architecture ou au collecteur choisi. Un V8
   cross-plane allume à intervalles égaux, mais pas en alternance : deux bouffées de suite dans une rangée s'y gênent, d'où le « glouglou ».
   Voir « Le collecteur ».
4. **Turbine.** Un petit volume que les tubes remplissent et qu'elle vide : elle prend aux bouffées une part de leur force et de leur chaleur, sans
   les étaler.
5. **Turbulence.** Une gigue du trajet (40 µs efficaces dès 60 m/s dans le tube, sous 1,5 kHz, presque rien au ralenti) défait les raies
   progressivement vers les aigus, sans coupure. Deux souffles s'y ajoutent, chacun avec sa cause : le jet au siège des soupapes et la turbulence du
   tube. Voir « Le souffle du gaz » dans « La bouffée », et « Le souffle à haute vitesse ». Le bruit du silencieux, lui, a une couleur qui suit la
   vitesse du gaz (Strouhal) : 1,5 kHz dès 8 m/s dans la sortie, puis en proportion, vers 400 Hz au ralenti (référence calée sur 19 vrais ralentis).
6. **La ligne.** Une réponse impulsionnelle de 4096 points, calculée par matrices de transfert depuis la géométrie :
   tubes, catalyseur, résonateur, silencieux garni, sortie à l'air libre. Elle suit la cylindrée et la longueur de la
   voiture, et tout le gaz la traverse, raies comme souffle ; seuls le bruit de bouche et le grondement la contournent. Avant elle, l'onde se raidit
   dans les tubes nus (« Dans la ligne », plus bas). La pression rayonnée suit la dérivée du débit. Le calcul est
   contrôlé par la formule analytique d'une chambre d'expansion. Convolution partitionnée. Au-dessus de 700 Hz, les
   allers-retours se brouillent peu à peu, et seul le trajet direct reste net : le débit et la température font bouger
   les résonances d'un instant à l'autre. Sans cela, des tronçons de 35 cm forment un peigne de bosses fixes tous les
   680 Hz, entendu comme « un son de canette », et que de vrais moteurs n'ont pas. Voir « L'échappement ».
7. **Le reste.** Admission, grondement sans rythme, souffle mécanique, claquement diesel (large, autour de 1 kHz, sur
   12 ms), vent, pneus (qui perdent leurs aigus au-dessus de 2,2 kHz : sinon, ils couvraient tout, comme une pluie, dès que la voiture roulait), frottement et cri des pneus moteurs qui patinent. Le bloc suit les explosions plus qu'un fond continu, et perd ses aigus au-dessus de
   4,5 kHz : plus continu et plus large, il sonnait comme un bruit blanc sous le capot, de 4 à 8 dB au-dessus de vrais
   compartiments. Une
   soupape ne s'entend qu'en retombant sur son siège, et faiblement hors du capot. Plus fortes et sur chaque mouvement
   de soupape, ces salves à niveau fixe passaient devant l'échappement à bas régime, et sonnaient comme « un truc
   métallique qui claque contre le sol ». Le souffle mécanique et l'admission perdent leurs aigus au-dessus de 3 kHz à
   faible charge : à pleine bande et à niveau presque fixe, ils restaient derrière le moteur comme un bruit blanc,
   de 10 à 18 dB au-dessus de vrais ralentis entre 8 et 16 kHz. Ils le gardent sous le capot.
8. **Écoute et niveau.** Toutes ces sources sont en pascals, à 1 m d'elles, et placées sur la voiture. Voir « D'où l'on
   écoute », « L'habitacle » et « Du niveau réel à la sortie ». Un limiteur agit sur le gain, sans déformer le signal.

Limite assumée : la réponse est calculée quand on change de moteur, et ne suit pas un curseur de cylindrée tant qu'on
ne change pas de pièces. Elle ne suit pas non plus la température du gaz.

L'injection ne se coupe que pied levé (papillon sous 3 %, ou charge sous 15 % quand sa position est inconnue), au-dessus de 1,35 fois le ralenti : une croisière à faible charge brûle encore son
carburant. Avec un seuil plus haut, elle perdait 72 % de sa pression, et le son sautait de 8 dB à régime fixe.

Si on ne lui donne pas le remplissage, le son le déduit de la montée du régime : il peut ainsi
fonctionner avec le seul régime, par exemple lu sur un bus CAN.

## La bouffée

Le son d'un échappement naît là : ce qui sort d'une chambre quand elle s'ouvre, et ce que son chemin en fait jusqu'à la ligne (`ExhaustGas`,
`core/src/exhaust_gas.*`). Avant, chaque explosion rejouait une forme écrite d'avance, étirée selon le régime et la charge. Sur un gros turbo, il n'en
sortait qu'un souffle épais, « un mauvais rugissement ». La bouffée est maintenant un calcul, **le même pour tous les moteurs à combustion** : les
soupapes d'un quatre-temps, la lumière qu'un rotor découvre, celle d'un deux-temps. Seules changent la section de l'orifice, sa loi d'ouverture, et la
course qui vide la chambre.

**Ce qui est enfermé.** À pleine charge, l'échappement s'ouvre sur 5,3 bar (un cylindre rempli à 90 %, un gaz encore à 1 440 K) ; à un cinquième de
charge, sur 1,4 bar, presque à l'équilibre. C'est ce qui sépare un moteur qui tourne d'un moteur qui tire. À vide, il faut encore payer le pompage et une
combustion lente : au ralenti, un dixième du couple coûte de 16 à 20 % du carburant (`ConsumptionModel`), et c'est lui qui remplit la chambre de gaz
chaud. Un diesel, sans papillon, garde tout son air à toute charge.

**L'orifice et son tube, en série.** Le débit suit Saint-Venant, avec un col sonique, et le tube lui oppose son impédance (ρc/S) : les deux se résolvent
ensemble, sans rien qui oscille. L'orifice d'une soupape est le rideau qu'elle découvre, puis son col, au débit que donne `valveTrainOf` ; il s'ouvre
à la vitesse de sa came. Le gaz qu'il contient a une masse, sur 8 mm (supposé) : quand les pressions se croisent, le débit met un dixième de
milliseconde à se retourner. Sans elle, il s'inversait d'un coup sec, jusqu'à 10 dB de trop à 4 kHz au ralenti.

**Le tube du collecteur.** Moitié de l'alésage (42 mm sur un deux-litres), un gaz à 1 000 K. Une onde de cette force ne garde pas sa forme : sa crête va
plus vite que son pied, et le front se raidit. À la jonction, elle rencontre celles des autres cylindres, et ce que la jonction renvoie remonte à la
soupape : 85 % d'un aller et retour dans un collecteur de turbo ; au confluent d'un atmosphérique, dont les tubes n'ont pas tous la même longueur, les
graves (sous 150 Hz) reviennent de même, le reste pour un cinquième.

**La turbine.** Sa volute ne compte que pour 5 % de la cylindrée qui s'y vide : les bouffées arrivent entières à la roue. Un gros volume les étalait, et
il ne sortait de la turbine que du souffle ; c'était la cause du rugissement. Son col est 1,75 fois celui qui égaliserait les pressions avant et après
le moteur, et sa wastegate l'agrandit d'autant qu'elle s'ouvre. Le gaz s'y refroidit en se détendant (12 % à un rapport de pressions de 2, à 70 % de
rendement), et une masse sur 1,5 cm l'empêche de s'y retourner d'un coup : sans elle, pied levé, 10 dB de trop vers 4 kHz sur huit vraies retombées de
turbos. Une turbine à double entrée (`twinScroll`) a deux volutes, chacune nourrie par un cylindre sur deux de l'ordre d'allumage : deux bouffées de
suite n'y tombent jamais dans la même.

**Dans la ligne.** L'onde continue de se raidir le long du plus long tube nu, jusqu'à rattraper ce qui la précède. Là naît un choc, qui avale la crête qui
le pousse : une bouffée garde son gaz, mais s'use, d'autant plus qu'elle est forte (`WaveFront`, la solution exacte de l'équation de Burgers). C'est la
déchirure d'une ligne libre, et ce qui l'empêche de monter sans fin.

**Le souffle du gaz** a deux causes, chacune à sa couleur. Le jet au siège de chaque soupape, le temps d'une décharge : mince et rapide, au-dessus de
3 kHz, il fait l'aigu d'un ralenti. Ses tourbillons vivent le temps que le gaz parcoure deux diamètres de tube : une rafale par explosion à fond, une
houle au ralenti. Et la turbulence du tube, en U³ (60 dB par décade ; 57 mesurés sur un silencieux, Selamet) : rien à bas régime, et l'essentiel de ce
qu'on entend au-dessus de 2 kHz quand un gros turbo souffle à pleine puissance.

**Pied levé**, l'injection se coupe, et un cylindre n'est plus qu'une pompe. L'air en sort froid, mais dans des tubes que la pleine charge a laissés vers
900 K : il y reprend 45 % de la chaleur d'un gaz de pleine charge. Dans des tubes froids, un gaz plus dense portait des ondes assez fortes pour se
raidir en chocs, et une retombée était de 4 à 5 dB trop aiguë à haut régime. Un reste de carburant prend encore un cycle sur douze ; réglé pour
pétarader, de trois à six sur dix.

**Le calcul, face à lui-même.** Une onde forte suit les lois publiées (Fubini avant le choc, Fay et Blackstock après). De 48 à 192 kHz, les
octaves de 125 Hz à 1 kHz changent de moins de 0,4 dB, celle de 4 kHz de 1,4 au plus. C'est ce contrôle qui a montré un défaut de la turbine : l'élan
de son gaz était relu après son refroidissement, et freinait un débit constant ; dehors, à pleine puissance, les turbos y perdaient de 1
à 2,4 dB(A) (`tests/exhaust_gas_test.cpp`).

**Face à de vrais moteurs.** Dix-neuf moteurs connus, du quatre cylindres au W16, enregistrés à l'échappement. Le simulateur suit la même montée en régime,
avec les cotes de chaque moteur, et ses seuls réglages publics : ligne, chemin des gaz, collecteur, vilebrequin, turbine. Octaves pondérées A, face au
total, médiane des moteurs :

| | 63 Hz | 125 | 250 | 500 | 1 kHz | 2 kHz | 4 kHz | 8 kHz |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Montée en régime, vrais (19) | −15,9 | −4,9 | −0,4 | −2,3 | −5,9 | −12,0 | −19,6 | −26,2 |
| simulés | −20,6 | −3,1 | 1,3 | −5,0 | −8,9 | −11,7 | −19,8 | −32,5 |
| Ralenti, vrais (19) | −12,7 | −3,9 | −8,8 | −12,1 | −12,7 | −18,7 | −26,5 | −33,1 |
| simulés | −14,5 | −4,3 | −4,4 | −10,1 | −14,5 | −20,5 | −23,6 | −29,7 |
| Pied levé, vrais (15) | −10,1 | 1,8 | 1,4 | −2,5 | −9,4 | −16,5 | −25,4 | −34,8 |
| simulés | −15,1 | 2,2 | 2,6 | −4,9 | −10,1 | −15,3 | −24,7 | −34,9 |

Ces enregistrements viennent de jeux : leur niveau n'est pas étalonné, et un studio les a peut-être retouchés. Ils disent la couleur et les raies, pas la
force ; elle vient du registre néerlandais (« L'échappement »). Chaque chiffre donné ci-dessus comme supposé, et ceux de la gigue, des souffles et de la
turbine, ont été réglés sur l'ensemble, jamais sur un moteur. **L'écoute tranche.**

**Ce qui manque encore.** L'octave de 8 kHz d'une montée et les graves d'une retombée (63 Hz), trop faibles de 4 à 7 dB. Les ralentis, un peu trop brillants. Un tube
par cylindre jusqu'à une seule jonction : ni collecteur 4-2-1, ni collecteur croisé entre deux rangées.

## Le collecteur

`headers` (`--headers`, « Collecteur » dans le volet de l'échappement) choisit la longueur du trajet de chaque cylindre, donc l'instant où sa bouffée arrive
dans la ligne. Deux bouffées qui n'ont pas le même chemin ne tombent plus à intervalles égaux : des rangs apparaissent sous la cadence des explosions, et
c'est une bonne part de ce qui distingue deux moteurs de même architecture. Ni le couple ni la fiche n'en dépendent.

| Valeur | Longueurs | Ce qu'on entend |
|---|---|---|
| `stock` | presque égales en ligne ; par rangée sur un V ; du simple au double à plat | la signature de l'architecture : le battement d'un quatre à plat |
| `equal` | 62 cm pour tous | l'ordre d'allumage seul, net et régulier |
| `long` | 85 cm pour tous | de même, l'écho de la jonction plus bas |
| `cast` | une fonte le long de la culasse, sortie au bout : un entraxe de plus par cylindre | du grain, d'autant plus que la rangée est longue |
| `cast_center` | la même, sortie au milieu | des écarts moitié moindres |

L'entraxe est de 1,1 alésage (de 1,08 à 1,15 sur des moteurs courants), 0,8 quand deux rangées s'imbriquent (65 mm pour 81 sur le VR6 de Volkswagen). Une
fonte garde la longueur moyenne de sa rangée : elle n'ajoute que des écarts. Un six en ligne à deux turbos en a une par turbine. Le réglage est sans effet
sur un rotatif et sur un deux-temps, dont chaque chambre a son tube accordé.

## L'échappement

Avant, la réponse de la ligne était normalisée, puis un niveau automatique égalisait les moteurs : une ligne directe
sortait 2,4 dB(A) *moins fort* qu'une ligne d'origine, alors que la géométrie seule donnait déjà de 14 à 51 dB de perte
d'insertion. La physique existait, et la normalisation la jetait. La réponse reste maintenant absolue.

**Huit lignes, depuis leur géométrie** (`ExhaustLine`, recopiée pour le dessin dans `EXHAUST_LINES`) : origine (catalyseur,
résonateur de Helmholtz accordé sur le bourdonnement, silencieux à deux chambres), sport (catalyseur plus libre, silencieux droit garni), directe,
sans silencieux, sans résonateur, confort (plusieurs volumes), clapets ouverts et sortie courte. Les matrices de transfert font tout : aucun gain n'est
saisi par ligne. La bouche suit Levine et Schwinger, à travers l'approximation de Silva et al. (2009) pour |R| et la correction de
bout. L'impédance de source est de 2 Zc : ni rigide (résonances trop marquées) ni anéchoïque.

| 4 cyl. sport, à l'arrêt, 0,5 m | Écart à l'origine | Cible (registres, Japon) |
|---|---:|---:|
| Confort | −6,4 dB | sans cible |
| Sans résonateur | +3,9 dB | +1,5 (0 à +3), faible |
| Sport | +4,5 dB | +7 (+3 à +11) |
| Sans silencieux | +8,3 dB | +11 (+9 à +14) |
| Clapets ouverts | +14,7 dB | sans cible |
| Directe | +16,7 dB | +15 (+10 à +25), faible |

**Le niveau, face à un registre public.** Aux Pays-Bas, chaque voiture immatriculée a son bruit à l'arrêt, au micro à 50 cm de la sortie et à 45°
(ISO 5130), au régime de l'essai ([RDW](https://opendata.rdw.nl/)). Soixante-dix essais de voitures connues ont été simulés avec leurs cotes : celles
à ligne d'origine sont à −2,3 dB du registre en moyenne, écart type 4,6, et une voiture seule peut s'en écarter de 11 dB. Par famille : −1,8 pour les
quatre-cylindres de moins de 1,5 L, +2,2 au-delà de 1,7 L, −4,3 pour les six-cylindres, −2,5 pour les V8 et V10, −1,7 pour les turbos, et −8,1 pour les
911, la famille la plus à côté. La section des chambres du silencieux d'origine tient cette moyenne ; aucune voiture n'a sa correction. L'écoute « au micro » (`--listener mic`) est à cette place.

**Clapets ouverts** (`valved`) : un catalyseur métallique, un gros tube, et un silencieux que le gaz traverse par un tube perforé, sans détour. Les graves
n'y voient qu'un tube, les aigus s'échappent par les trous dans la caisse vide et y rebondissent. C'est la ligne des sportives modernes sous charge : elle
est à 5 dB près au niveau du registre sur la Ferrari 488, la Chiron, les Lamborghini V10 et l'Audi R8 V10, trop faible de 6 dB sur la 458, et trop
forte de 9 dB sur l'Audi R8 V8 et la Corvette Z06. **Sortie courte** (`short`) : un mètre de tube nu, du collecteur ou de la turbine à l'air libre.

**Ce que prend chaque pièce**, tiré de sa cause et non d'une perte saisie :

- **Le catalyseur** : un nid d'abeille de canaux d'un millimètre, où le son s'use par viscosité et conduction, en √f. En proportion de f, comme avant, il
  ôtait 23 dB à 10 kHz au lieu de 10.
- **Une chambre garnie** prend d'autant plus que la fréquence monte, jusqu'à 3 kHz : au-delà, elle ne peut prendre plus que ce qui la touche.
- **Un tube perforé dans la laine** laisse passer les graves, et l'aigu dans son axe : dès que l'onde est plus courte que deux diamètres, elle file droit
  sans toucher la laine. La perte culmine vers f·D/c = 0,45, puis tombe à peu près en f^−1,6.
- **Une chambre, dans l'aigu, est une salle.** Au-dessus de sa première fréquence transversale (1,841·c/πD), le son y rebondit en tous sens et n'en sort que
  par ses ouvertures : elle étale l'aigu dans le temps, sans toucher à son spectre. Traînée tirée au hasard, elle gardait des raies fixes de 4,5 dB d'écart
  type vers 4 kHz, quand dix-neuf vraies montées en ont 0,8 : c'était un métal qui ne bougeait pas quand le régime montait.
- **Le résonateur** suit la section du tube : le même volume pour tous étouffait les petites voitures de 3 à 5 dB.

**La taille du silencieux** (`mufflerPercent`, `--muffler-size`, de 30 à 200 % du volume de celui de la ligne) : des chambres plus larges, une garniture
plus longue. Le résonateur, au milieu, ne change pas. À pleine charge, au micro à 50 cm :

| | 30 % | 50 % | 200 % | Ce qui bouge |
|---|---:|---:|---:|---|
| Origine | +4 à +7 dB(A) | +2 à +5 | −2 à −6 | les médiums, de 500 Hz à 2 kHz (±10 dB) |
| Confort | +5 à +13 | +2 à +9 | −6 à −12 | de même, et l'octave de 250 Hz |
| Sport | +3 à +5 | +2 à +3 | −4 à −5 | les graves et l'aigu au-dessus de 2 kHz (−5 à −8 dB à 200 %) |
| Clapets ouverts | moins de 1 | moins de 1 | −1 | presque rien : le gaz passe tout droit |

Une même ligne ne va pas à toutes les voitures : sur dix-sept moteurs enregistrés, cinq sonnent plus juste avec un silencieux plus gros que celui de leur
ligne (de 1,4 à 2 fois). À 100 %, le son est celui de la ligne seule, au bit près. Sur un deux-temps, la ligne entre dans l'accord, donc dans le couple.

Une perte par écoulement dans les chicanes a été essayée, puis retirée : elle rapprochait les lignes de série, et ne laissait plus que 2 dB entre l'origine et
le sport.

**Une ou deux sorties.** Sur un moteur en V ou à plat d'au moins 4 cylindres, si l'on ne choisit pas une seule sortie, deux lignes sont réellement simulées, chaque rangée
dans la sienne, à moitié de cylindrée et de section. Le pont en H mêle les deux rangées avant les sorties, le pont en X encore plus.
Une ligne qui passe tous les tests de perte par transmission peut sonner comme une canette : le test du peigne porte
sur toutes les lignes.

**Ce que les détonations et le jet doivent à la ligne.** Une détonation sort par la ligne : autant retenue que ses médiums.
Le débit moyen donne la vitesse du gaz en sortie, donc le souffle de bouche (57 dB par décade de régime, Selamet) et, tout près,
le vent du jet : ½ρU² sur l'axe, en U ∝ 6D/z, sur un cône de 5,4° à mi-vitesse, où l'oreille reçoit vent et bouffées.

**Limite connue.** La réflexion du sol vers le micro est celle d'une source ponctuelle : ses creux sont un peu trop marqués vers 8 kHz.

Un test ne suffit pas à juger ces lignes : à la même charge et au même endroit, aucun enregistrement comparant plusieurs échappements sur une même voiture, au même micro, n'a été trouvé. Les écarts viennent de mesures constructeur japonaises et de registres, les timbres sont à
écouter.

## D'où l'on écoute

Dix sources sont placées sur la voiture (`Source`, `carAcousticsOf`) : sorties A et B, admission, compartiment moteur, plancher,
route, et les quatre roues, muettes sans les sons du châssis (« Les sons du châssis ») tant que rien ne patine. Le démarreur est dans le compartiment, le
turbo à l'admission, la boîte sous le plancher, au milieu (à l'arrière d'un moteur arrière). Aucun gain n'est saisi par
position : tout découle de ce plan et de `SoundField`, dans cet ordre :

1. **Directivité** de la bouche, selon l'angle et ka (Levine et Schwinger, par un pôle et un zéro par angle), plus l'effet de l'écoulement
   (1 + M cos θ, Masovic), autour de l'axe de la sortie (`outletAxis`) : vers l'arrière, ou vers le flanc pour une sortie courte à moteur avant.
   Au-delà de ka ≈ 5, le jet diffuse : le gain sur l'axe plafonne.
2. **Le jet chaud.** Le gaz chaud porte le son plus vite que l'air et le courbe hors de son axe : derrière une sortie s'ouvre un « cône de
   silence » (`jetShadowDb`, `SoundField::setJet`). La loi est celle de Masovic et al. (DAGA 2017), mesurée sur un tube à 300 °C et Mach 0,25 ;
   elle redonne ce que Gorazd et al. (2012) lisent dans l'axe d'un tube froid à Mach 0,036, 10 dB de moins à ka = 6 et au-delà. Avec un tube
   de 50 mm et un gaz à 500 K : dans l'axe, −6 dB à 1 kHz et −8 à 2 kHz, jamais plus de −10 ; à 26°, −1 dB à 2 kHz ; à 45°, rien. Sous 2 m/s,
   le gaz chaud monte au lieu de faire un jet (supposé). La réverbération du lieu, elle, n'y perd rien.
3. **La caisse** : le plus court trajet qui la contourne, par le toit ou les côtés, et l'atténuation de Maekawa, adoucie en 10·log(1 + 20 N).
   Quand la tête en franchit le bord, l'ombre vient ou s'efface en 15 ms.
4. **L'air** : ISO 9613-1, à 20 °C et 50 %. Rien de près, 6 dB à 8 kHz à 50 m.
5. **Le retard et 1/r.** Une ligne à retard par source et par oreille : l'effet Doppler et l'arrivée tardive viennent seuls. La pression
   d'un monopôle suit 1/r à toute distance, sans terme de champ proche (Rienstra et Hirschberg, §6.2). Ce qui borne le niveau de près, c'est
   l'étendue de la source : 0,35 fois le rayon pour une sortie, à partir de son centre acoustique, 0,61 rayon en aval de la bouche.
6. **Le sol** : l'image de la source, réfléchie sur un enrobé (Delany et Bazley). Sous 250 Hz, elle reste en phase ; plus haut, une part
   seulement (25 %) reste cohérente, car de vrais enregistrements ne creusent pas de peigne au-delà de 3 dB.
7. **Le lieu** : un peu de réverbération, pour ne pas écouter dans le vide. Aux positions du site, son niveau ne dépend pas de la distance. Pour la
   caméra d'un jeu (`setPose`), qui s'éloigne plus et à la vitesse de la voiture, il part de la voiture : son retard, sa distance et son Doppler, 10 dB
   sous elle à 6 m et 6,5 dB au loin (supposé). Sans cela, il la couvrait dès 18 m, à la note du moteur : un passage n'avait plus de Doppler.
   Un jeu date ses places (`ListenerPose::time`) : `ListenerPath` en garde le trajet et le parcourt à l'horloge du son, par des cubiques de
   Hermite, juste assez en retard pour avoir la place suivante. Sans date, une image longue ou un fil du son réveillé toutes les 32 ms faisait
   sauter la vitesse de l'oreille, et la note tremblait de 45 centièmes de demi-ton à 145 km/h, d'un demi-ton et plus à 500.
8. **La tête** : stéréo par Brown et Duda. Trajet autour d'une sphère de 8,75 cm jusqu'à chaque oreille (donc l'écart de temps), et étagère
   d'ombre α(θ) (donc l'écart de niveau). Pas de HRTF : coût d'une convolution par source et par oreille, données mesurées à embarquer,
   pour un gain sur l'élévation et le devant-derrière, de 3 à 10 dB sur l'ombre derrière la tête. Sans elle, la localisation avant-arrière
   est faible : le casque ne dit pas si la voiture est devant ou derrière.

La tête **glisse** vers sa place (`setTarget`, 6 m/s pour une position toute prête), sans clic. `render` reste mono, au centre de la tête : c'est le
chemin des tests et des empreintes ; `renderStereo` donne les deux oreilles, et le site s'en sert.

**Le capot.** Fermé, le compartiment rayonne par son ouverture avant et par le bas (les aigus restent dedans, −10 dB au-dessus de 3 kHz).
En approchant du bloc (`bayOpen`), la source glisse vers lui et s'ouvre.

Écarts mesurés, ralenti et plein gaz (dB par octave, voir `tests/acoustics_test.cpp` pour ce qui est verrouillé). Les références viennent de vraies
prises, mêmes voitures, mêmes micros : BBC, La Sonothèque, Mercedes 190E, Saturn ION, Volvo S60. Seuls des chiffres en sont tirés : aucune de ces prises n'est dans ce dépôt.

| | 125 | 250 | 500 | 1 k | 2 k | 4 k | 8 k |
|---|---:|---:|---:|---:|---:|---:|---:|
| Cabine − dehors, ralenti, réel (BBC, n=14) | 0 | −3 | −4 | −8 | −11 | ≤−14 | ≤−10 |
| Citadine, simulée | +5 | −5 | −2 | −10 | −14 | −16 | −17 |
| V8, simulé | +3 | −3 | −1 | −8 | −14 | −15 | −15 |

Hors plage, connu : sous le capot, de 1 à 8 kHz, encore 4 à 6 dB au-dessus du gabarit, et les graves y manquent (A−Z de −0,2 pour −3,5) ; 4 cylindres
en sport, ralenti : 6 dB de trop à 125 Hz, 6 dB de moins à 500 Hz. Le comparateur perceptif (`tools/perceptual_compare.py`) le dit aussi.

**Ce que la voiture envoie tout autour** (`SoundField::around`, pour un jeu) est la somme de ses sources à 1 m, sans la caisse ni la distance. En
moyenne sur toutes les directions, la bouche d'un tube rend à 1 dB près ce qu'elle reçoit (les pôles et zéros de Levine et Schwinger, pondérés par
l'angle solide) : aucune directivité n'y reste, seulement ce que le jet diffuse au-delà de ka ≈ 5, et le capot fermé. Cette somme garde le retard du
trajet, donc le Doppler. C'est ce que reçoivent les parois d'un tunnel : six mètres devant un V8 à pleine charge, la tête entend 16 dB de moins que
six mètres derrière, les parois reçoivent la même chose.

## L'habitacle

Trois groupes de sources (échappement, moteur, route et plancher) traversent chacun un filtre à phase minimale de 1024 points à 48 kHz (21 ms, et autant de
millisecondes à plus haute fréquence d'échantillonnage : à 192 kHz, 1024 points ne faisaient plus que 5 ms, et perdaient tout sous 200 Hz), calculé par cepstre à l'application
d'une voiture, puis convolué. Ce filtre vient d'un bilan d'énergie sur dix parois (plancher, toit, deux portes, deux vitres, cloison, paroi arrière, pare-brise, vitre arrière), chacune
avec sa loi de masse, sa fréquence de coïncidence pour le verre et sa part qui fuit (`cabinTransfer`). De près, chaque source voit plus fortement la paroi
qu'elle regarde. Les supports moteur font entrer les bas ordres directement, sans passer par l'air (`structureGain`). La cabine y ajoute ses modes et sa
courte réverbération.

| Insonorisation | Tôle | Vitres | Cloison | Fuites | Citadine, ralenti | Citadine, plein gaz |
|---|---:|---:|---:|---:|---:|---:|
| Course | 4 kg/m² | 4,8 | 6,5 | 0,3 % | 54,1 | 89,3 |
| Sportive | 5,5 | 8 | 9 | 0,08 % | 41,2 | 78,9 |
| Normale | 7 | 10 | 12 | 0,025 % | 36,5 | 74,4 |
| Confort | 10 | 13 | 17 | 0,008 % | 33,2 | 71,0 |
| Luxe | 15 | 20 | 26 | 0,002 % | 29,6 | 66,7 |

Les vitres ouvertes transforment la vitre du conducteur en trou (30 % de fuite) et font monter le bruit de route, par les passages de roues : de +4 à +11 dB(A) en conduite selon la voiture, réel +5 en route. Au ralenti, sur le 2.0 atmosphérique à ligne sport, +1 dB(A) seulement (46,9 → 47,9) : il est fait de graves, qui traversent déjà la caisse, et la vitre ne laisse passer de plus que ses aigus (+8 dB à 500 Hz, +14 à 1 kHz, +17 à 2 kHz). La citadine y gagne 4 dB. Ce niveau bat de ±2 dB avec le ralenti, qui respire en 2,5 s environ.

**La fréquence d'échantillonnage.** Le site calcule le son à 48 kHz quelle que soit la carte son (`SIMULATION_RATE`, engine.ts) : le simulateur n'y est pas invariant. Ses bruits filtrés gardent leur variance par échantillon, et perdent 6 dB de densité quand la fréquence quadruple ; à 192 kHz (celle que prend Chromium sans fenêtre), le ralenti dans l'habitacle passait de 43,7 à 46,5 dB(A), vitres ouvertes ne gagnaient plus que +0,7 dB, et le test des vitres échouait une fois sur deux. La CLI rend toujours à `--rate`, 44,1 kHz par défaut.

**Le détail du calcul** (`EngineSound::setDetail`). Un téléphone n'a pas de quoi calculer quatre voitures en entier. Le calcul réduit est le même modèle, à la moitié de la
fréquence : le même gaz, la même ligne, les mêmes pièces, et un suréchantillonnage par deux (`dsp::HalfBandUp`, 47 points, plat jusqu'à 10 kHz, 59 dB de moins à 14 kHz). Rien n'y est
recopié ni enregistré. Trois choses ne se transportent pas telles quelles d'une fréquence à l'autre. Un bruit tiré à chaque échantillon a deux fois plus de densité quand il y en a
deux fois moins : `dsp::noiseShare` la rend. Les partitions des convolutions retardent leur source d'une durée qui dépend de la fréquence : `dsp::sameTime` garde les
mêmes durées, sans quoi l'échappement et l'admission ne se mêleraient plus pareil. La réponse de la ligne commence au même instant dans les deux calculs
(`ExhaustLine::startWith`).

De l'un à l'autre, le nouveau calcul reprend l'état du premier (`State::follow`), son vilebrequin est tenu en phase (`leader`), il tourne 0,45 s sans s'entendre, puis un fondu de
60 ms. Ce qu'un moteur a de long, sa ligne et son habitacle, se calcule par morceaux (`prepare`) pendant que l'ancien son joue encore, y compris quand on change de
voiture : 9 à 12 ms d'un seul bloc auraient fait un trou. Au détail `distant`, les quatre roues ne sont plus qu'une source, et un pneu roule avec la puissance des quatre ; les deux sorties
d'échappement restent séparées, car elles soufflent tour à tour et se détruiraient en un même point (−6,6 dB sur un W16).

Face au calcul complet, chaque octave jusqu'à 4 kHz reste à 1 dB près, celle de 8 kHz perd de 2 à 6 dB, et l'aigu s'arrête vers 11 kHz (`tests/detail_test.cpp`). Les écarts
connus : le bloc de `bike_four` à très haut régime (+6,5 dB vers 250 Hz, sans doute l'instant des chocs arrondi à l'échantillon, deux fois plus long), celui de
`bike_supercharged` (+3,4 dB), l'admission et le soubassement de `iron_six_warhorse` à 4 kHz (+2,8 et −3,7 dB), l'échappement de `three_cyl_turbo` à 4 kHz (+1,6 dB).

**L'emplacement du moteur** (`placement`) change la place du bloc et de l'admission, celle du siège et de la cloison, la longueur de la ligne (environ 0,4 fois en central, 0,25 fois
en arrière), et la part de la masse sur l'avant : ces effets sont liés. Dans l'habitacle, le bloc et l'admission gagnent de 3 à 5 dB derrière les sièges. **À plein gaz, la sortie
reste devant et masque cet écart.** Citadine, ligne d'origine : avant 74,4, central 70,7, arrière 74,5 dB(A) ; ligne confort : 67,0, 66,0 et 68,5.

Absent : la ventilation. De vrais ralentis de citadine et de berline sont de 3 à 6 dB plus forts que le modèle, et un ventilateur au ralenti peut ajouter 15 dB(A) sur une Volvo 240.

## Le souffle à haute vitesse

À fond, un souffle continu couvrait le moteur, « un bruit blanc quasiment omniprésent ». Chaque source de bruit a été coupée à part, et le reste
comparé à de vrais enregistrements : sept habitacles à 90-130 km/h, fenêtres fermées, et seize passages de moteurs pleins gaz (micros d'échappement, passages,
sous le capot, à bord). Quatre causes, aucune dans le limiteur ni dans le repliement :

| Cause | Avant | Maintenant |
|---|---|---|
| **Le vent** | un bruit large centré sur 1500 Hz | centré sur 500 Hz (supposé, calé sur les habitacles ci-dessous), même loi en 60·lg(v) |
| **Les fuites de la caisse** | la même perte à toute fréquence : au-dessus de 1 kHz, tout passait par elles | 12 dB par octave de perte au-dessus de 2 kHz (supposé) : un joint débouche derrière des garnitures |
| **Le souffle de l'échappement** à pleine charge | un bruit proportionnel au débit, devant les raies au-dessus de 1 kHz | deux souffles, chacun avec sa cause : le jet des soupapes et la turbulence du tube (« La bouffée ») |
| **La gigue du gaz** | tirée à chaque échantillon, jusqu'à 10 kHz : elle changeait les raies en bruit blanc jusqu'en haut du spectre | sous 1,5 kHz, et selon la vitesse du gaz : elle défait les raies autour d'elles |

**L'habitacle à 130 km/h**, citadine, octaves pondérées A face au total :

| | 500 Hz | 1 kHz | 2 kHz | 4 kHz | Total |
|---|---:|---:|---:|---:|---:|
| Sept vraies cabines (médiane) | −5,6 | −7,1 | −14,6 | −24,1 | |
| Avant | −6,0 | −6,3 | −9,4 | −18,9 | 68,2 dB(A) |
| Maintenant | −5,4 | −8,0 | −13,8 | −26,3 | 68,8 dB(A) |

**À fond**, un indice : le bruit entre les raies, de 1 à 11 kHz, face au son entier (dB(A) ; plus il est bas, moins on souffle).

| Plein gaz (V8 à 220 km/h, V12 à 340, sportive à 187) | Avant | Maintenant | Vrais enregistrements |
|---|---:|---:|---|
| V8, derrière la voiture | −3,4 | −5,0 | dehors : −2,2 à −17,3, médiane −6,6 |
| V12, derrière la voiture | −3,7 | −4,9 | |
| V8, habitacle | −9,3 | −15,1 | à bord : −19,5 et −20,5 (deux enregistrements seulement) |
| V12, habitacle | −5,7 | −11,4 | |
| Compacte sportive, habitacle | −13,4 | −12,1 | |

Dans la compacte, ce qui souffle est le vent et les pneus : sa ligne sport, ramenée au niveau du registre, les couvre moins. Sans eux (« Bruit du
vent » et « Roulement des pneus » du volet d'écoute, `--wind-noise 0 --tyre-noise 0`), l'indice est de −18,0 ; de −18,5 dans le V8, et de −13,8 dans le V12, dont les raies vont plus haut.

Dehors, ce qui reste à cette vitesse est surtout physique : à 220 km/h, les pneus (CNOSSOS, prolongé au-delà de ses 130 km/h) et l'air font à eux deux presque autant de bruit
que le moteur d'une voiture à ligne d'origine. Les niveaux des enregistrements ne sont pas étalonnés, leur propre bruit de fond compte dans l'indice, et leur régime est
inconnu : ils donnent une plage, pas une cible. **L'écoute reste à faire.**

## Du niveau réel à la sortie

Le sonomètre (`LevelMeter`) lit la pression avant le volume : filtre A de la norme IEC 61672 (classe 1 aux taux courants, le pôle aigu corrigé de la déformation de la transformée
bilinéaire), constante de temps « fast » de 125 ms. C'est le chiffre affiché : **une estimation**, qu'aucun micro n'a contrôlée.

Une oreille à 118 dB(A) et un haut-parleur à 70 dB ne peuvent rien avoir en commun : `toneGain` resserre le niveau réel, par morceaux et sans jamais inverser l'ordre, vers un niveau
de sortie : 40 dB(A) vers −31 dB, 60 vers −24,5, 80 vers −19, 100 vers −14,5, 120 vers −11. Ce que l'on pose en sortie est une sonie, pas un dB(A) : tout compte à partir de 40 Hz
(UIT-R BS.1770, sans son relief d'aigus). Réglée en dB(A), qui oublie les graves, une voiture pied léger, faite de graves, sortait aussi fort que plein gaz. Le gain se pose en 0,25 s
quand le son monte, 0,04 s quand la tête se déplace, et ne remonte qu'en 2 s : au lever de pied, le son tombe de tout son écart, et les détonations en sortent. Une
détonation n'est pas un moteur qui monte : le temps qu'elle sonne, le gain ne se pose qu'en 4 s. Il la prenait pour un coup de gaz, et le moteur sortait 6 dB plus bas
pendant deux secondes. Le volume reste à part.
Un plafond d'efficace à 0,25, puis le limiteur, gardent la forme d'onde : à plein gaz, son gain moyen est de 0,9999 (un essai le tient).

**Lois** : la charge agit surtout sur l'échappement, comme sur de vraies prises (Saturn : +15 à +22 dB au-dessus de 500 Hz au micro d'échappement, rien au micro moteur). Le bloc ne perd que 5 dB à vide, 2 dB sur un diesel.

| Loi | Cible | Mesuré |
|---|---:|---:|
| Bloc, dB(A) à 1 m, pleine charge | Anderton, 50 log N + 60 log B − 203 (essence ; les diesels ont leurs formules) | ±2 dB dès 3750 tr/min, jusqu'à −5 à 2000 |
| Échappement à vide | 10 dB par doublement du régime (de 7 à 14) | 12,1 |
| Pleine charge − à vide | +12 (+10 à +15) | +14,4 |
| Ralenti − essai à l'arrêt | −25 (±6) | −25,8 |
| Route à 7,5 m, 130 km/h | CNOSSOS : 72 + 34 lg (v/70) | 80,7 pour 81,1 |

La montée avec le régime sort seule du calcul de la bouffée et des fronts : aucune pente n'est ajoutée. `exhaustLaw` ne garde que deux facteurs fixes : 0,9 pour le gaz, qui se contracte en refroidissant dans la ligne, et 0,5 sur un diesel, pour son filtre et sa turbine (les registres le donnent 4 dB sous un moteur à essence de même taille).

| Préréglage | Essai à l'arrêt (R51.03, 0,5 m) | Cible | Habitacle, ralenti | Cible | Habitacle, plein gaz | Cible |
|---|---:|---:|---:|---:|---:|---:|
| Citadine 1.4 | 76 | 78 ±4 | 36,5 | 40-46 | 74,5 | 72-76 |
| 4 cyl. sport | 88,5 | 86 ±4 | 46 | 45-56 | 74 | 82-98 |
| GTI turbo | 89,5 | 88 ±6 | 51 | 41-52 | 78,5 | 78-85 |
| Diesel | 76,5 | 74 ±4 | 41,5 | 43-50 | 70 | 68-75 |
| 6 en ligne | 84 | 87-93 ±3 | 54 | 45-56 | 83,5 | 82-98 |
| V8, clapets ouverts ; ligne sport | 99,5 ; 89,5 | 93 ±4 | 55 ; 51,5 | 45-56 | 92 ; 77 | 82-98 |
| Flat 6, clapets ouverts ; ligne sport | 98,5 ; 90,5 | 96 ±3 | 51,5 ; 48 | 45-56 | 93 ; 84,5 | 82-98 |
| V12, clapets ouverts ; ligne sport | 104 ; 91,5 | 108 ±4 | 56 ; 53,5 | 52-72 | 87,5 ; 83,5 | 88-98 |
| V10, ligne directe, course | 106,5 | 112 ±6 | 67 | 56-61 | 107,5 | 98-108 |

Une vraie voiture à clapets est homologuée clapets fermés : le registre se compare à la seconde valeur. Restent sous leur cible la citadine au ralenti dans l'habitacle (3,5 dB), le
4 cylindres sport plein gaz (8 dB) et le V12 clapets fermés à l'arrêt (12 dB) ; au-dessus, le ralenti du V10 (6 dB). Au point d'essai d'une voiture de circuit, aux trois quarts du régime,
le V10 donne 113,6 dB(A).

Ces cibles viennent de la base néerlandaise RDW (cartes grises, valeurs U.1 et U.3) et d'*auto motor und sport*. Elles disent qu'un niveau est plausible, pas qu'un son est juste.

**Ces chiffres ne disent pas si ces positions et ces lignes sonnent juste : l'oreille tranche.**

## Le démarrage

Cinq essais ont été écartés à l'oreille : un sifflement et du souffle, « un aspirateur » ; des sinusoïdes
pures, « un vaisseau extraterrestre » ; des chocs aléatoires sur des résonances molles, « des cailloux dans
une boîte en plastique » ; un frottement sur des résonances très fines, « un ballon en latex » ; une note
forte qui glisse à volume constant, « un DJ qui fait drifter un CD ». Tous avaient un rythme et un spectre
moyen justes : ces mesures ne suffisent pas.

Le modèle est maintenant calé sur neuf vrais démarrages : une Mazda MX-5, une Shelby GT500 et sept prises
rapprochées de [La Sonothèque](https://lasonotheque.org/search?q=demarrage) (dont Peugeot 106 et 107, Citroën
Saxo, Ford Courrier, Kia Carnival et Iveco Daily). Des sons générés par ElevenLabs ont servi de références
complémentaires, pour le V8 notamment : ils guident à l'oreille, sans valoir une mesure. Rien de tout cela
n'est dans ce dépôt, et le son du site reste entièrement simulé. `tools/analyze_starter.py` refait une partie de ces mesures (raie d'engrènement, rythme, contraste) sur vos propres enregistrements.

Ce que ces enregistrements ont appris :

- **C'est surtout du bruit façonné, pas des raies.** Au-dessus de 800 Hz, les raies des neuf références ne se
  distinguent pas d'un témoin à phases aléatoires. Blanchi, le résidu est gaussien : ni trains d'impulsions ni
  peigne, et un seul pic, vers l'engrènement, sous 800 Hz.
- **Une structure fine fixe.** Des bosses de 40 à 100 Hz de large et de 2 à 5 dB, qui ne bougent pas pendant
  le lancement (corrélation de 0,5 à 0,97 entre deux moitiés de prise, sur sept références sur neuf). Une partie
  vient peut-être de la pièce où l'on a enregistré.
- **L'attaque.** Un précurseur de -22 à -35 dB, 8 à 20 ms de montée, un sommet de 10 à 15 dB au-dessus du
  lancement (15 à 25 dB dans l'aigu), retombé en 30 à 60 ms, avec plusieurs pics. Sur un diesel, le sommet
  n'est qu'à 4 à 7 dB.
- **Deux sources distinctes.** Entre deux compressions d'un diesel, les médiums tombent de 12 à 19 dB, et les
  aigus de 3 à 7 dB seulement : le contact des dents suit le couple, les balais suivent le courant.

Deux hypothèses de la littérature n'ont pas été retenues, faute de les retrouver dans ces prises : la roue libre
à deux inerties, et une résonance plus amortie sous couple.

Ce qui est simulé (`StarterSound`) :

- **Le démarreur dépend du moteur.** À réducteur (petit moteur rapide, train planétaire, denture inclinée) ou à
  entraînement direct (gros moteur lent, denture droite, plus rugueux) ; puissance, couronne et pignon suivent
  la cylindrée.
- **Le vilebrequin.** Moteur à courant continu contre compressions calculées d'après la géométrie, avec des gaz
  qui perdent de la chaleur et des cylindres inégaux : le régime et son balancement sortent de cet équilibre, et
  le modèle transmet au son le couple qui passe vraiment par les dents. Quand ce couple s'annule, les dents se
  séparent, puis reprennent contact.
- **Le bruit de contact et les balais.** Le premier suit le couple, avec un coude à 2 kHz ; les seconds suivent
  le courant. Une raie d'engrènement faible et intermittente sort à peine du bruit.
- **La structure.** Tout passe par une réponse dense, propre à chaque moteur et convoluée : elle donne les bosses
  fixes et l'impression de carter.
- **La séquence.** Plusieurs chocs : relais, plongeur, pignon, reprises de contact. Puis le moteur prend, le pignon
  sort, et le démarreur retombe discrètement.
- **Le moteur prend.** Le calculateur enrichit : il part même très bas, monte à 1,45 fois son ralenti, qui
  redescend en une seconde environ.

Le calage est automatique (CMA-ES borné sur neuf démarrages, vérifié sur cinq autres), retouché à la main sur
l'attaque, le V8 et le diesel. Limites connues : il manque des graves sous 400 Hz au V8, sans doute l'air pompé
dans l'échappement, et les arcs mobiles d'une des prises vers 2,6 kHz ne sont pas reproduits. Le V8 repose sur
très peu de prises, et le diesel de 2 L sur des prises de 3 L. Le son étant surtout du bruit, son risque principal
reste « l'aspirateur », que seule l'oreille peut écarter.

## La course

La course n'est pas un réglage stocké : `V = π/4 × alésage² × course × cylindres` la déduit de la cylindrée et de l'alésage, qui restent ce que le lien de partage garde. Le curseur est une autre façon d'écrire la cylindrée, comme sur un vrai moteur : un vilebrequin plus long à alésage constant, un « stroker ». Quand il bouge, l'alésage reste et la cylindrée s'ajuste, arrondie à l'entier ; quand la cylindrée, l'alésage ou le nombre de cylindres bougent, il suit. `web/src/lib/stroke.ts` fait le calcul, `--stroke` de la CLI aussi (`displacementForStroke`).

**Bornes.** De 40 mm (un V8 de Formule 1 de 2,4 L, 98 mm d'alésage, soit 39,8 mm) à 130 mm (Bugatti Royale, 125 × 130), resserrées pour que la cylindrée reste entre 600 et 7000 cm³. Le pas de 0,5 mm garde l'aller-retour exact : sur le plus petit cylindre, l'arrondi de la cylindrée à l'entier déplace la course de moins de 0,09 mm, moins que le demi-pas. Revenir au cran de départ rend la cylindrée de départ, celle d'un préréglage comprise. Hors de ces bornes, un préréglage, un lien ou les deux autres curseurs restent permis : le texte dit la vraie course, le curseur reste en butée, et rien n'est réécrit tant qu'on n'y touche pas. Les vues dessinent à l'échelle tout ce que le curseur atteint, de 0,36 à 2,2 alésages.

**Ce que la course change vraiment.**

- *Le couple*, seulement par la vitesse moyenne du piston : au-delà de 24 m/s, `breathing` perd `0,012 × excès²`, sans descendre sous 0,55. C'est un bon indicateur : le débit par les soupapes, dont la section suit l'alésage, se lit sur la vitesse du piston (indice de Mach de Taylor). Un V8 de Formule 1 de 39,8 mm à 18 000 tr/min fait 23,9 m/s. Sous cette limite, à cylindrée égale, la courbe ne bouge pas.
- *Le son*, par deux chemins qui bougent ensemble à cylindrée constante, séparés en retirant chacun à son tour. Les soupapes et la tubulure suivent l'alésage : à volume égal, une longue course vide son cylindre par un trou plus petit, et la bouffée dure plus longtemps. L'écart reste petit, et change de sens avec le trajet : derrière la voiture, −0,4 dB de 69 à 110 mm sur un départ à plein gaz, +1,3 dB à 5000 tr/min tenus à pleine charge ; au bout du tube, l'aigu ne bouge pas (8-16 kHz face à 500-2000 Hz, à 0,3 dB près). L'alésage règle le bruit du bloc (loi d'Anderton, `60 log10 alésage`) : dans le compartiment, 108,6 dB(A) à 96 mm d'alésage, 102,9 à 76. Le débit moyen et la ligne, eux, suivent la cylindrée.
- *Le dessin et le gaz* : la manivelle, la bielle (1,6 course), la hauteur du bloc, le volume de chaque cylindre et la section du piston.
- *La cylindrée*, si l'alésage reste : tout ce qui en découle.

**À 2 L et 4 cylindres, 6800 tr/min** (carrosserie compacte, ligne sport) :

| | Super-carré, 96 × 69,1 | Carré, 86 × 86,1 | Longue course, 76 × 110,2 |
|---|---|---|---|
| Couple max | 173,6 Nm à 4100 tr/min | identique | identique |
| Puissance max | 132 ch à 6250 tr/min | identique | identique |
| Vitesse du piston au rupteur | 15,7 m/s | 19,5 m/s | 25,0 m/s |
| WLTC | 8,85 L/100 km | identique | identique |
| 90 km/h | 6,70 L/100 km | identique | identique |
| LAeq, départ, derrière | 86,6 dB(A) | 86,5 dB(A) | 86,2 dB(A) |
| LAeq, départ, à la sortie | 117,9 dB(A) | 117,7 dB(A) | 117,2 dB(A) |
| LAeq, départ, compartiment moteur | 108,6 dB(A) | 105,8 dB(A) | 102,9 dB(A) |

À 8500 tr/min, la longue course atteint 31,2 m/s : 182 ch à 6750 tr/min au lieu de 191 ch à 7800.

**Ce que la course ne change pas, et pourquoi.** Trois effets réels manquent, et les ajouter déplacerait toutes les empreintes, puisque tout moteur a une course : le frottement (`frictionTorqueNm` suit le régime, pas la vitesse du piston), l'inertie (`engineInertia` suit la cylindrée, pas le rayon de manivelle ni la masse du piston) et le régime du pic de couple (une part fixe du régime maximal). La consommation à cylindrée égale ne dépend donc pas de la course. Ajouter le seul frottement à la consommation ne serait pas plus juste : une longue course frotte plus, mais perd moins de chaleur par ses parois et brûle plus vite (Filipi et Assanis, *International Journal of Engine Research* 1(2), 2000, lu seulement à travers des résumés de seconde main). Le modèle n'a ni l'un ni l'autre, et n'en montrer qu'un donnerait le mauvais sens : ce bilan reste à faire. Le plancher de 0,55 reste un choix de modèle : au-delà de 30 m/s, aucun moteur réel ne donne de référence.

## La boîte

Une pièce qu'on choisit et qu'on règle (`GearboxConfig`), indépendante du moteur : on peut monter la même sur deux
moteurs, y compris une boîte mal adaptée. Une valeur nulle laisse le constructeur décider : le pont et le couple
admissible s'adaptent alors à la voiture et au moteur, ce que font les préréglages. Un pont et un couple choisis, et plus
rien ne dépend du moteur.

**Des dents, pas des rapports.** Chaque paire a des nombres de dents entiers, premiers entre eux si possible, à entraxe
à peu près constant. Rapports, vitesses, fréquences d'engrènement en découlent. L'entraxe suit le couple admissible
(70 mm pour 300 Nm, au cube), le module fixe le nombre de dents. Un module trop petit pour le couple demandé abaisse
ce que la boîte admet : la dent du pignon de première casse la première (Lewis). Un pont de traction est une paire
hélicoïdale ; en propulsion ou en intégrale, la boîte est longitudinale (une paire en prise constante, une prise directe
si un rapport tombe à 1) et le pont un couple conique.

**Boîte mal adaptée :** trop courte, le rupteur arrive avant la vitesse de pointe ; trop longue, ça se traîne et ça cale
en manuelle. Au-delà de ce qu'elle admet, elle s'use selon la règle de Miner, en puissance sixième du couple : 30 s juste au-dessus de sa limite, environ une demi-seconde à deux fois sa limite. Puis une dent cède.

**Les types.** Synchros : le cône met les arbres à la même vitesse, T = µFR/sin α (Socin et Walters), en un temps J·Δω/T.
C'est donc plus long sur un grand écart. Crabots : pas de cône, les crabots tombent tant que l'écart le permet, et le choc
vaut ½J·Δω². Séquentielle : barillet, moins de 100 ms, allumage coupé à la montée, et à la descente le temps que les crabots sortent, pied au plancher ; l'embrayage reste
fermé et patine sous le choc. Double embrayage : le rapport suivant est déjà engagé, le couple passe d'un disque à l'autre
sans trou. Automatique : convertisseur de couple, qui multiplie par deux au décollage, puis se ponte. CVT : deux poulies et une
courroie d'acier, sans rapports (« La CVT »). Électrique : un
réducteur à deux étages.

**Un passage a des étapes :** débrayage, sortie du rapport (impossible sous charge, les dents sont plaquées), course,
synchronisation, engagement, rembrayage. Assisté, le levier actionne l'embrayage. Au pied, passer sans débrayer gratte à
la descente, car le cône ne freine pas tout un moteur ; à la montée, il suffit d'attendre que le régime tombe, comme un
double débrayage. Un coup de gaz au point mort, moteur embrayé, remonte le primaire : c'est lui, le double débrayage.

**Plus de minuterie à la place de cette pièce.** L'arbre primaire est une vraie inertie : disque, arbre, pignons. Au
point mort, il tourne avec le moteur si l'embrayage est fermé, ce qui est le cas pédale relevée. Les arbres de roue se
tordent (6000 Nm/rad) : le mode propre va de 2 à 3 Hz en première à une dizaine de hertz en haut de boîte, et donne les
à-coups quand on remet les gaz. Le rendement vient des étages (hélicoïdal 98,5 %, droit 99 %, conique 95,5 %) et d'une
traînée selon la vitesse.

### Son bruit

Rien n'est joué : tout est une force sur les roulements, qui traverse une seule réponse, fixe, celle du carter. Plus de
99 % de ce bruit passe par la structure (Rust, Brandl et Thien, 1992), et les raies défilent devant ses résonances. Le
son ne lit jamais le régime du moteur pour faire siffler les dents : seulement les vitesses des arbres et le couple. Il a
son propre générateur, et sans `setGearbox` il reste muet et ne coûte rien.

- **Le sifflement** est l'erreur de transmission des paires chargées, dent par dent. La profondeur de chaque harmonique
  vient des rapports de conduite : 2 Sinc(k εα) Sinc(k εβ) (Velex, 2012), plus un reste dû aux défauts, car un recouvrement
  entier n'efface rien sur de vraies dents. Avec le couple, elle passe par un minimum là où le profil est corrigé, comme
  sur le banc de la NASA (TM-105331), et elle dépend du flanc : le flanc de retenue est moins soigné. Hors charge, elle
  s'éteint. Sur une boîte de route, les raies restent discrètes ; en denture droite, on les entend nettement : 16 dB
  d'écart en moyenne en régime tenu, de 7 à 22 dB selon la charge. La NASA mesure 7 à 17 dB, 22 au mieux (TM-106511).
- **Ce n'est pas une sinusoïde.** Mesuré sur de vraies marches arrière (Peugeot 106, Saxo, Golf), en denture droite même sur
  une voiture de route : une raie bat de 2,6 à 4,5 dB d'une fenêtre de 46 ms à l'autre, et disparaît parfois une seconde
  entière ; autant d'énergie dans une jupe de ±100 Hz que dans son pic ; les harmoniques baissent d'environ 3 dB chacun.
  D'où un faux-rond par tour et un défaut par dent, qui reviennent tous les pignon × roue dents, une jupe et un
  balancement sur chaque harmonique, une vitesse jamais tenue à mieux que quelques centimètres par seconde.
- **Le claquement** n'est pas déclenché : les roues folles sont simulées dans leur jeu, secouées par l'acyclisme du primaire.
  Il naît au-dessus du seuil de Rust, J·α > traînée, et se tait dès qu'on débraye, car plus rien ne secoue le primaire. Un
  V12 tourne trop rond pour cela, un diesel à volant simple claque, un double volant l'efface, un convertisseur aussi.
  Les chocs tombent en phase avec les explosions.
- **Les passages :** le cône qui frotte, le baladeur (deux chocs, la double bosse), le choc d'engagement, la reprise de jeu quand
  le couple change de sens, bien plus forte sur de larges crabots. Quand le baladeur force, une dent frappe à chaque passage,
  irrégulièrement, à la fréquence de l'écart de vitesses, et le levier rebondit vers 120 Hz : mesuré sur un vrai
  grattement, comme les bosses du carter vers 700 Hz, 2,1, 4 et 6 kHz.
- **La marche arrière** est en denture droite et sans correction dans le simulateur, comme sur beaucoup de voitures : ses défauts dominent même à
  faible charge, ce qui fait d'elle le bruit de boîte le plus fort d'une voiture de route.
- **Le reste :** l'huile et les roulements, l'embrayage qui patine, la butée pédale enfoncée.

Limites assumées. Le module et l'angle d'hélice réels des boîtes de série sont introuvables : ils sont supposés. Aucun
enregistrement isolé de claquement au ralenti n'a été trouvé : sa forme vient de la littérature (une bouffée à chaque
explosion, au-dessus de 1 kHz), et d'un ralenti de voiture de rallye dont les aigus battent à la cadence d'allumage. Le
son ne suit pas la température de l'huile, ni l'usure, et les boîtes automatiques n'ont pas de train épicycloïdal : leurs
raies sont celles d'une boîte à arbres parallèles. **Les mesures disent que la structure est celle d'un vrai bruit de boîte, pas que
cela sonne juste : l'oreille tranche.**

### La CVT

Deux poulies dont les joues s'écartent, et entre elles une courroie d'acier qui pousse : quelques centaines d'éléments enfilés sur deux jeux d'anneaux.
L'une des poulies s'ouvre, la courroie y descend, l'autre se ferme et la courroie y monte : le rapport glisse de 2,65 à 0,38 sans jamais couper
le couple. Devant, le convertisseur de couple de l'automatique ; derrière, un réducteur et le pont (`GearboxKind::Cvt`, `cvt.hpp`).

**La géométrie décide.** La longueur de la courroie est fixe : au rapport i, ses deux rayons s'en déduisent (`cvtRadii`), et la vitesse de la courroie,
la place des joues et le couple admissible avec eux. La poulie primaire est la plus petite au rapport le plus court : c'est là, au départ, qu'elle passe
le moins de couple. La boîte de référence est une Jatco CVT8 ; une autre taille s'en déduit par le couple admissible (les longueurs au cube, comme les
autres boîtes).

**Ses pertes sont mesurées.** Le banc de l'EPA (2019, essais de FEV) donne le rendement, la pression et la pompe de cette boîte, à 85 °C. Le serrage
suit T/R au-dessus d'un plancher (`cvtClampBar`, 1 bar d'écart type sur 294 points) ; la pompe se paie selon la pression et le régime ; les anneaux
et les éléments, qui ne vont pas à la même vitesse sur deux rayons différents, frottent d'autant plus qu'on les serre. Le tout retrouve les
couples perdus à 1,3 Nm près (écart type) sur les points gardés par le test. C'est ce qui la distingue d'une boîte à pignons : au rapport 0,4 et à 2000 tr/min, la
boîte mesurée prend déjà 10 Nm pour en passer 25 (60 % de rendement), et pas même le double pour en passer 150 (88 %).

**Le calculateur** cherche, pour la puissance que demande le pied, le régime qui brûle le moins (`cvtLineOf`, tirée du même bilan que le compteur de
consommation, sans table par voiture), avec un plancher vers 1150 tr/min (EPA). D'où l'effet élastique : pied au plancher, le moteur monte à son régime de
puissance et y reste pendant que la voiture accélère ; à vitesse tenue, il tourne à peine, papillon très ouvert. L'accélérateur est électronique :
la pédale demande une part de ce que la voiture peut donner à cette vitesse, pas une ouverture. Normal garde 20 % de réserve, Éco aucune. En **Sport**,
en **Piste**, aux **palettes** et en manuelle, il imite des rapports (sept, réglable de 2 à 10), que le variateur rejoint sans couper le couple.

**Le rapport ne change pas instantanément.** La pompe doit remplir la poulie qui se ferme, et la courroie ne change de rayon qu'en tournant : une
reprise monte d'abord en régime, puis pousse, et le calculateur borne ce que l'inertie du moteur reprend aux roues. Un arrêt d'urgence ne laisse pas le
temps de revenir au rapport court.

**Ses limites.** Au-delà du couple admissible, la courroie glisse sur la poulie primaire, chauffe, se raye, puis casse. La boîte d'origine est dimensionnée
pour son moteur et ne glisse jamais ; une boîte choisie trop faible, si.

**Son bruit** (`VariatorSound`) : chaque élément se cale en entrant dans une poulie, puis s'en va. La raie est à la vitesse de la courroie divisée par
l'épaisseur d'un élément : 2,7 kHz à 4 m/s, avec les 1,5 mm d'une courroie récente. Les premières, de 2,2 mm, sonnaient à 2,27 kHz à 5 m/s
(SAE 2004-40-0032), ce que donne la même division. Elle glisse avec la vitesse, sans marche de passage. S'y ajoutent l'ondulation de la pompe,
le bruit de frottement d'une courroie qui glisse, et les pignons du réducteur et du pont.

Mesuré par `--scenario wltc --fuel 1`, `--scenario cruise --kmh 100` (`--gearbox cvt`, `converter`, `synchro`) :

| Moteur | Boîte | WLTC (l/100 km) | 100 km/h tenus (l/100 km) | Régime à 100 km/h | 0 à 100 km/h |
|---|---|---|---|---|---|
| `city_14` | CVT | 5,55 | 4,61 | 1935 | 12,0 s |
| | automatique | 6,71 | 6,33 | 3310 | 13,4 s |
| | synchros | 6,76 | 6,12 | 3258 | 13,5 s |
| `hot_hatch_na` | CVT | 6,47 | 5,29 | 1614 | 7,7 s |
| | automatique | 8,84 | 7,67 | 3062 | 8,7 s |
| | synchros | 9,06 | 7,43 | 3013 | 9,0 s |
| `inline_six` | CVT | 8,69 | 6,34 | 1428 | 6,1 s |
| | automatique | 12,33 | 9,33 | 2674 | 6,9 s |
| | synchros | 13,07 | 9,04 | 2628 | 6,9 s |

**À lire avec prudence** : une bonne part de cet écart vient des autres boîtes, que le simulateur étage court (leur dernier rapport tombe près de la vitesse de
pointe), et non de la CVT seule. Une automatique récente à huit ou neuf rapports a une ouverture proche de la sienne, et l'écart y serait bien plus petit.

**Supposé, faute de source** : l'entraxe (171 mm) et le plus petit rayon (32,5 mm), les surfaces des pistons, la part du débit de la pompe qui bouge les
poulies, les parts d'inertie que s'autorise le calculateur, l'énergie qui détruit une courroie, l'inertie de la poulie d'entrée, et, dans le son, la part de
l'échelon qui reste à la fréquence de passage, les défauts des éléments, l'ondulation de la pompe et la rugosité du glissement. Les pertes sont celles d'une
boîte chaude : elles ne suivent pas la température de l'huile. **Aucun enregistrement isolé n'a servi : l'oreille tranche.**

Sources : [EPA, « 2013 Nissan Jatco CVT8 Transmission - Test Data Package »](https://19january2021snapshot.epa.gov/sites/static/files/2019-07/2013-nissan-jatco-cvt8-transmission-test-data-package-dated-07-15-19.zip) ;
[SAE 2016-01-1141](https://19january2021snapshot.epa.gov/sites/static/files/2016-10/documents/2016-01-1141-model-mid-size-car-w-cvt-using-alpha.pdf) (le plancher de régime) ;
[Honda R&D 31-2](https://global.honda/en/technical-review/PDF/031-2/31-2_74e.pdf) (l'angle de 11°) ;
[SAE 2004-40-0032](https://saemobilus.sae.org/content/2004-40-0032) (la fréquence de passage).

### Le variateur à galets

La boîte d'un scooter (`GearboxKind::Rollers`, `roller_variator.hpp`, `driving_rollers.cpp`) : une courroie de caoutchouc entre deux poulies, sans
calculateur, sans pompe et sans convertisseur. Personne ne commande le rapport, il sort d'un équilibre.

**Deux poussées qui s'opposent.** Dans la poulie menante, six galets que la rotation chasse vers l'extérieur montent une rampe et serrent les flasques :
plus le moteur tourne, plus la courroie monte. Derrière, un ressort et une came de couple serrent l'autre poulie et la font redescendre. Le régime où les deux
s'équilibrent est celui que tient le moteur, à toute vitesse : des galets plus légers le font tourner plus haut, un ressort plus raide aussi. En côte, le
couple pousse sur la came, et la boîte rétrograde seule.

**La courroie.** Sa longueur est fixe : ses deux rayons et la course des flasques s'en déduisent au rapport i (`rollerRadii`, `rollerTravelAt`). Son effort
suit Euler le long de l'arc qui glisse (`rollerBelt`). Elle perd ce qu'elle dépense à se coincer dans les gorges et à en sortir : un seul coefficient
(0,122) rend les 500, 750 et 1000 W mesurés à 3150, 4560 et 6000 tr/min par Łatas et Kot. Elle glisse de 8 % au rapport court et de 2 % au long, à pleine
charge (Honda) : la même loi rend les deux.

**L'embrayage centrifuge** est derrière, sur la poulie menée. Ses masselottes frottent dans une cloche au-dessus d'un régime (`rollerClutchNm`) : le moteur
tourne donc au ralenti sans avancer, et sans pédale. En dessous, roues et moteur sont séparés : un scooter n'a pas de frein moteur jusqu'à l'arrêt.
La courroie, elle, tourne toujours : la régulation de ralenti compte ce qu'elle prend, comme une vis de ralenti réglée courroie en place.

**Le dimensionnement** (`designRollers`) part du moteur : la courroie grandit avec le couple, le ressort et la came avec elle, et la masse des galets est
celle qui tient le régime de puissance maximale. Quatre réglages s'en écartent : la masse d'un galet, le régime de prise, la raideur du ressort, et les deux
rapports extrêmes. Une courroie trop chargée glisse, chauffe, puis casse, comme celle de la CVT.

Sur `scooter_50` (`--scenario launch --seconds 40 --trace`), régime du moteur à chaque vitesse, départ arrêté gaz en grand :

| Masse d'un galet | 20 km/h | 30 km/h | 40 km/h | 50 km/h | 40 km/h atteints à (ralenti du début compris) |
|---|---:|---:|---:|---:|---:|
| 4,5 g | 7938 | 7850 | 7752 | 7716 | 10,3 s |
| 6,3 g (d'origine) | 7168 | 6966 | 6859 | 6806 | 9,4 s |
| 8 g | 6422 | 6130 | 6018 | 6394 | 10,4 s |

Trop légers ou trop lourds, les galets coûtent une seconde : le moteur n'est plus à son meilleur régime. À 8 g, la boîte est au bout de sa course avant
50 km/h, et le régime remonte avec la vitesse. Les 6,3 g calculés tombent dans la plage du commerce pour un 50 (4 à 8 g), et la prise à 3190 tr/min dans
celle d'un Yamaha Vino 125 (3200 ± 300).

**Son bruit** (`VariatorSound`, le même que la CVT, avec du caoutchouc) : les crans qui entrent dans les poulies, moulés donc réguliers, amortis dix fois plus que
l'acier, et le frottement d'une courroie qui glisse. **Aucune mesure isolée n'a été trouvée : l'oreille tranche.**

**Supposé, faute de source** : la rampe des galets et leur course (27 à 39,5 mm de l'axe), l'angle de la came (elle fait la moitié de la poussée au rapport
court), la raideur du ressort, le pas des crans (9 mm), le frottement du caoutchouc (0,26), la part de la flexion perdue, les inerties de la poulie menée et de la
cloche, le régime où l'embrayage passe tout le couple, la vitesse des flasques, l'énergie qui détruit une courroie, et tout le niveau du bruit. La courroie
ne s'use pas et son frottement ne suit pas sa température.

Sources : [Łatas et Kot, 2023](https://journals.pan.pl/Content/127898/PDF/BPASTS_2023_71_5_3457.pdf) (courroie de 17,5 × 765 mm, 0,13 kg/m, ses pertes) ;
[Honda R&D 17-1](https://global.honda/en/technical-review/PDF/017-1/017-1_73e.pdf) (l'angle, le glissement) ;
[Yamaha Technical Review 28](https://global.yamaha-motor.com/jp/design_technology/technical/pdf/chapters/YMC-TR28_Product_01.pdf) (les rapports 2,493 à 0,789) ;
[les galets d'un 50](https://scooterfocus.bobatkins.com/scooter_variator_tuning_roller_weight.html).

## Les modes de la boîte automatique

Cinq modes (`ShiftMode`, `core/src/shift_logic.cpp`). Aucun régime n'est écrit par voiture : tous les points viennent de `ShiftMap`, calculé à chaque changement de moteur ou de voiture à partir de la courbe de couple, du couple et de la puissance maximaux, et de l'écart entre les rapports. **Normal reste la logique d'origine sur route plate, à une règle près** : aucun mode ne monte un rapport pendant que les roues motrices patinent au-delà du sommet du pneu (« Le pneu, l'antipatinage et le départ »).

| | Point de montée, pied léger | À fond | Rétrograder | Autre |
|---|---|---|---|---|
| **Éco** | juste assez pour retomber au-dessus de son plancher | entre le couple max et la puissance max (35 %) | kick-down à 96 % de pédale ; au frein, sous 30 % du régime max | monte aussi au lever de pied ; pontage dès 84 % de glissement |
| **Normal** | `max(2,6 × ralenti, 0,38 × max)` | 96,5 % du max | kick-down à 85 % sous 42 % du max | d'origine |
| **Sport** | au-dessus du plancher (55 % du régime de couple max), multiplié par l'écart de rapports | le croisement des forces aux roues, entre 97,9 et 98,5 % du max | kick-down à 65 % ; au frein dès que le moteur reste sous 75 % ; coup de gaz | ne monte pas en virage ; garde 4 s la mémoire du pied |
| **Piste** | 92 % au plus de son point à fond | 99,5 % du max, pratiquement au rupteur | kick-down à 45 % ; au frein sous 88 % | ne monte pas en virage ; garde 10 s la mémoire du pied ; passages plus courts ; pontage à pleine charge |
| **Palettes** | jamais de lui-même | au rupteur (99,8 %), pour protéger le moteur | sous son plancher, pour ne pas caler | le conducteur décide ; ce qui ferait sur-régimer est refusé par `requestShift` ; le pilote automatique ne s'en sert pas et conduit en normal |

À même pédale, Éco < Normal < Sport ≤ Piste à toute demande et sur tous les rapports (`upshiftPoint`, vérifié sur tous les préréglages). La **demande** est la position de la pédale ; en sport et en piste s'y ajoutent sa vitesse (une pédale qui s'enfonce vite compte d'avance) et sa mémoire (lever le pied un instant ne fait pas repasser en douceur). Le freinage et le virage la remontent : le rapport reste pour la sortie.

**Le croisement** est le régime où le rapport suivant tire autant aux roues que celui-ci, calculé sur la courbe. Il sert au sport tant qu'il reste sous le rupteur, mais sur ces courbes il ne tombe sous le régime maximal que sur les hauts rapports du V10 : presque partout, tirer jusqu'au bout est ce qui pousse le plus. Le sport passe donc au-delà de la puissance maximale, pas à elle. Et à fond le mode normal va déjà à 96,5 % : c'est à mi-pédale que les modes diffèrent le plus, pas au plancher, où Normal, Sport et Piste sont à une centaine de tours les uns des autres. Mesuré, régime au départ du passage de 1re en 2e, depuis l'arrêt :

| Moteur | Pédale | Éco | Normal | Sport | Piste |
|---|---|---|---|---|---|
| Citadine 1.4 | 60 % | 2890 | 3664 | 5393 | 6059 |
| | 100 % | 4401 | 5985 | 6109 | 6171 |
| 6 cylindres (8000 tr/min) | 60 % | 3495 | 4728 | 6846 | 7832 |
| | 100 % | 5817 | 7725 | 7883 | 7964 |
| Diesel 4 cylindres (4500 tr/min) | 60 % | 2451 | 2987 | 3898 | 4401 |
| | 100 % | 3165 | 4345 | 4435 | 4480 |

**Pour ne pas hésiter :** on ne monte que si le moteur retombe au-dessus du plancher (2 % de marge), et si le rapport suivant tire, 10 % sous le régime d'arrivée, une part de la résistance de la route choisie pour ne pas retomber sous le seuil de kick-down (1,25 à 2,6 fois). On ne rétrograde pour accélérer que si le moteur reste à moins de 88 % du point de remontée du rapport inférieur et si les roues y gagnent, en tenant compte de ce que les pneus peuvent transmettre : un rapport de moins sur des roues qui patinent n'apporte rien. Juste après un passage, on ne revient en arrière que si la voiture n'avance vraiment plus. Et si la route change sous le rapport (une côte, une remorque) au point qu'il ne tienne plus la réserve qu'on lui demandait pour y monter, que le pied demande plus que cette réserve n'en laisse (au-delà de 1/réserve) et que la voiture n'avance plus (moins de 0,3 m/s²), on reprend le rapport inférieur, s'il tire plus et ne remonterait pas aussitôt : sous le seuil de kick-down, rien d'autre ne le faisait. Une voiture faible restait ainsi en 4e à 1500 tr/min dans une côte de 3 %, à 0,25 km/h par seconde, quand la 3e tirait 1,8 fois plus aux roues ; les huit empreintes de trajets (six cylindres en ligne, du mode éco au mode piste) n'ont pas bougé. Tout cela est réservé aux modes autres que Normal, et à Normal dès que la route n'est plus plate (pente, remorque) : sur le plat, sa logique d'origine ne connaît pas ces gardes, et peut encore hésiter un instant 1re-2e à très petite pédale.

**Au bout de la plage, on n'attend pas.** Entre deux passages, la logique laisse un délai (`gapSec`, 2,5 s en normal), qui n'est là que pour ne pas hésiter. Une voiture de mille chevaux traverse un rapport plus vite que cela : elle restait au rupteur le reste du temps. En mode normal, pied au plancher et moteur au-delà de son point de montée à fond, le rapport monte donc dès 0,4 s après le précédent (`upshiftDue`), sur les roues d'un hôte aussi. Les autres modes le faisaient déjà au rupteur.

**La durée des passages** reste celle de la boîte, avec une exception assumée : le sport (0,85) et la piste (0,7) raccourcissent l'embrayage piloté et le relais, et coupent davantage le couple pendant la montée d'une boîte à double embrayage ou à convertisseur. C'est ce que font les vrais calculateurs : plus de pression hydraulique, embrayage plus franc, au prix d'un passage plus dur. La séquentielle n'y gagne rien : son barillet a sa propre durée. Une boîte manuelle n'est jamais touchée.

**Le pontage du convertisseur** dépend du mode : à partir de 84 % de vitesse turbine/pompe en éco (90 % ailleurs), et jusqu'à pleine charge en sport et en piste, à partir de la première en piste.

**Conséquences :** à adhérence tenue (antipatinage sport), le 0 à 100 est toujours aussi bon en sport qu'en éco (vérifié sur tous les préréglages et toutes les boîtes). Sans antipatinage non plus, depuis que la boîte ne monte plus pendant que les roues patinent (vérifié de même) : avant, l'éco gagnait dans sept cas sur cent quinze, jusqu'à 0,89 s (`v8_supercharged`, convertisseur), parce que monter plus tôt retirait du couple à des roues qui ne le passaient pas ; sur un trajet de ville, l'éco consomme moins que le sport (`consumption()`).

## Les trajets du pilote automatique

`step` suit un trajet (`DriveScenario`, `core/src/driver_scenarios.cpp`) : une liste de données, sans logique. Une étape donne son début, sa vitesse visée, la pédale au plus, la pente, le rayon du virage et de quoi la nommer. Le trajet a aussi une façon de conduire (vitesses de pédale, gain, marge et force de freinage, anticipation, accélération latérale acceptée) et peut tirer une remorque. `City`, le premier, est la boucle d'origine, valeurs inchangées : ses empreintes n'ont pas bougé.

| Trajet | Ce qu'on y entend |
|---|---|
| `city` | ville, feu, voie rapide, dépassement : la boucle d'origine |
| `stop_go` | bouchon : première et seconde, très peu de gaz, jamais plus de 40 km/h |
| `country` | lignes droites à 90, virages de 45 à 150 m, petites côtes |
| `motorway` | bretelle à fond, croisière à 130, dépassement avec kick-down, faux plat, sortie |
| `mountain` | 8 à 10 % à la montée, épingles de 18 m, puis la descente |
| `drag` | 16 s à pleine charge depuis l'arrêt, gros freinage, retour au pas |
| `track` | pleine charge, gros freinages, virages à 0,95 g ; ne repasse pas par l'arrêt à chaque tour |
| `hill_start` | à l'arrêt sur 12 puis 16 %, on repart |
| `towing` | 1500 kg de plus à tirer, côte à 5 %, descente |

**Ce que la voiture sent :**

- **La pente** ajoute `m g sin θ` à la résistance, et charge l'arrière comme une accélération : une propulsion y patine moins qu'une traction. Elle change progressivement, de 2 % par seconde.
- **Le virage** limite la vitesse à `√(a R)`, avec l'accélération latérale `a` du conducteur, et coûte 5 % de la force latérale (dérive des pneus). Il fait aussi tenir leur rapport aux modes sportifs.
- **La remorque** ajoute sa masse à accélérer et à freiner (elle a ses propres freins), ses pneus et son air.

**Le conducteur** garde le calcul d'origine (pédale pour tenir la vitesse, plus l'écart à la consigne), et y ajoute sur les nouveaux trajets l'anticipation : la vitesse à ne pas dépasser maintenant pour arriver à celle de l'étape suivante, à la décélération voulue. C'est ce qui le fait freiner avant le virage. `underpowered()` dit quand, pied au plancher, la voiture n'atteint pas la consigne ; le site l'affiche. Il le dit aussi quand le conducteur, pressé (une étape où il appuie au moins à 0,7), est à son plafond de pédale et qu'à ce train la voiture n'atteindra pas la vitesse de l'étape avant qu'elle finisse : elle accélère encore, mais n'en a pas la force. Ce signal ne change rien à la physique.

**Changer de trajet en roulant** garde la vitesse : on prend le nouveau trajet à sa première étape qui roule, et la pente arrive progressivement.

**Ce que le modèle ne sait pas faire :** la voiture ne recule pas (la vitesse reste positive), donc un démarrage en côte suppose une aide au démarrage. L'adhérence ne dépend que de la gomme choisie : ni largeur de pneu, ni appui, ni transfert de charge latéral. Le virage n'est donc pas plus rapide sur une voiture plus large. La trajectoire et la position sur la route n'existent pas : une étape dure un temps, pas une distance, et une voiture faible n'arrive simplement pas à sa vitesse avant la fin de l'étape. Les modes reposent sur des courbes à l'équilibre : le retard du turbo n'entre pas dans le calcul des points.

## Le calage

En boîte manuelle, rien ne protège le moteur. Sous le ralenti, la combustion devient instable et le couple
s'effondre. Trop bas en prise, chaque explosion donne un à-coup : ça broute. Sous 68 % du ralenti, si
l'embrayage relie le moteur aux roues, il cale : plus de combustion, et il faut relancer le démarreur.
Enfoncer l'embrayage l'évite. Seule exception, pour pouvoir partir au clavier : en première, l'embrayage
reste assisté tant qu'il n'a pas collé. L'embrayage piloté d'une boîte automatique s'ouvre à temps.

**Avec un vrai pédalier** (`setClutchFoot`, `revforge_vehicle_set_clutch_foot`), cette aide s'en va : la pédale seule ferme l'embrayage, départ compris.
Le disque mord du quart aux 85 % de la course relâchée, selon le carré de ce qui reste, et le plateau suit un pied qui lâche tout en 60 ms (supposés).
Lâché d'un coup sans gaz, tout moteur cale ; une citadine part en dosant une seconde et demie à mi-gaz ; une F1, au ralenti à 3 800 tr/min et au premier rapport long,
cale encore en deux secondes et demie et demande d'en patiner cinq. Passer un rapport sans débrayer gratte, sauf si le régime tombe juste. Une séquentielle ne demande la pédale
que pour partir, son calculateur coupant l'allumage en roulant ; une boîte sans pédale n'y change rien. Le levier d'une grille en H (`requestGear`) va droit au
rapport demandé, avec les refus de l'autre : pas de sur-régime, pas de marche arrière en roulant. Essais : `tests/levier_test.cpp`.

## Le rupteur

Un test le protège : sans la coupure, le son ne varie que de 4 à 6 dB et ressemble à une note tenue.

- **Coupure franche :** la pression tombe de 95 % à l'explosion suivante, sans lissage, et ce qui suit
  le débit tombe avec elle : pompage, souffle, admission, grondement. Le son bégaie avec 15 à 20 dB de contraste.
- **Jamais deux rebonds identiques :** le calculateur reprend à une explosion près.
- **Pas de décharge du turbo :** le papillon reste ouvert, il n'y a pas de vide pour ouvrir la soupape. Le test le vérifie sur le modèle.
- **Détonations :** du carburant arrive encore pendant la coupure, et peut s'enflammer à la reprise.

## Le lever de pied

- **Coupure d'injection :** la pression d'échappement chute, le moteur n'est plus qu'une pompe.
- **Détonations :** du carburant imbrûlé s'enflamme dans le tube, surtout juste après le
  lever de pied, jamais au ralenti, sous charge ni sur un diesel. C'est une onde qui fait
  résonner le tube selon sa longueur et la cylindrée. Force, brillance, durée et fréquence
  dépendent de l'échappement. Un premier essai en claquements de bruit blanc sonnait comme
  « un caillou sur le fond de caisse ».
- **Leur force** suit la racine de leur énergie : une poche ordinaire, 90 J ; ou, réglées sur
  « fortes », la charge entière d'un cylindre qu'on laisse passer, 1,2 kJ dans un demi-litre,
  et davantage si le compresseur souffle encore.
- **Plus fort à haut régime :** une flamme dans un tube est turbulente, et avance comme l'agitation du gaz à la puissance
  0,7. La sortie rayonne la variation du débit qu'elle pousse : elle compte deux fois, d'où la vitesse du piston à la
  puissance 1,4, à partir de 9 m/s. À force égale, un coup dépassait le moteur de 15 à 20 dB à mi-régime et s'y noyait
  près du rupteur ; dix-huit vraies retombées sont de 10 à 20 dB entre 1 et 8 kHz. Un coup franc y est maintenant de 8 dB
  (flat-six) à 19 (V10) au-dessus, à 85 % du régime maximal.
- **Par rafales :** près d'une fois sur deux, le tube encore chaud allume la charge suivante, de
  deux à quatre coups espacés de 42 à 64 ms.
- **Leur couleur** est celle de trente-quatre pétarades enregistrées : les octaves de 500 Hz à
  2 kHz à 5 à 8 dB sous le total, encore −13 dB à 4 kHz et −17 à 8 kHz, en dB(A), qui
  s'éteignent ensemble en 30 à 40 ms. Un claquement franc et large, pas un grondement.
- **Turbo :** la soupape de décharge s'ouvre sous le vide du collecteur et vide le conduit ; sans elle, l'air revient par le compresseur, par à-coups (flutter). L'arbre garde son élan : son sifflement redescend lentement, plus vite si la soupape le laisse encore pomper de l'air. Voir « Le turbo ».

## La consommation

Essence, huile ou énergie sont une **lecture** de ce que fait le moteur : elles s'intègrent à chaque pas de 1 ms de
`DrivingModel` (`core/src/consumption.cpp`) et rien n'en revient vers la physique. La masse ne baisse pas avec le carburant,
le son ne change pas : les empreintes sont les mêmes avec et sans le compteur, vérifié en le retirant sur une copie.

### La méthode : un bilan d'énergie

```
puissance du carburant = (couple au frein + frottements + pompage derrière le papillon) × ω × enrichissement / rendement indiqué
```

- **Couple au frein et frottements :** ceux du modèle, à chaque pas.
- **Pompage :** il vient d'un écart de pression, donc jamais plus d'une atmosphère derrière un papillon fermé, soit 1 bar de
  pression moyenne au plus. Il dépend de la pression du collecteur, elle-même du travail demandé : une droite, résolue
  directement. Au-dessus de la pleine charge atmosphérique, plus de papillon. Un diesel n'en a pas.
- **Rendement indiqué :** 0,405 en essence atmosphérique, 0,375 en turbo (moins de compression), 0,46 en diesel. Il perd jusqu'à
  8 % sous 2000 tr/min (le gaz cède sa chaleur aux parois) et jusqu'à 22 % à faible remplissage (10 % en diesel). Une came qui n'est pas
  celle d'origine le multiplie par le travail qu'elle tire de chaque gramme d'air (« La came »).
- **Enrichissement :** à partir de 85 % de la pleine charge, jusqu'à λ = 0,88 en atmosphérique et 0,82 en turbo, d'autant plus que la
  puissance est élevée. Le diesel reste pauvre.
- **Carburant :** essence 0,745 kg/L, 42,9 MJ/kg, 3,17 g de CO₂ par gramme ; diesel 0,832 kg/L, 43,1 MJ/kg, 3,15 g/g. Valeurs courantes,
  citées de mémoire et non relues dans le rapport JEC que je cherchais ; seul le diesel d'une table de l'EPA irlandaise a été vu
  (43,31 GJ/t, 73,3 t de CO₂/TJ). Contrôle : Ford annonce 268 g/km pour 11,8 L/100 km, soit 2,27 kg/L, contre 2,36 kg/L ici.

Cela fait émerger sans réglage : zéro au rupteur, contact coupé, calé, ou pied levé en prise (le couple est aussi négatif que
celui d'un moteur entraîné), un ralenti non nul, une pleine charge plus chère que le meilleur point, une faible charge bien plus
chère encore, un gros moteur qui dépense plus à la même vitesse, un rapport court qui dépense plus, et un embrayage ou des pneus
qui patinent et brûlent pour rien. **Le moteur froid est dans « La thermique » :** les chiffres ci-dessous sont à chaud.

### Pourquoi pas le débit d'air, et ce qu'il confirme

La seconde méthode part de la cylindrée, du régime et du remplissage. Elle sert de vérification (`lambdaAverage`, affiché par
`--fuel 1`). Le couple du modèle étant proportionnel au remplissage, elle revient à diviser par un rendement la combustion
`remplissage × pleine charge`.

Elle n'a pas été retenue, car ce remplissage porte un **pompage de 3,2 bar** (`pumpingTorqueNm`) : plus que ce qu'un écart
de pression peut donner, parce qu'il règle aussi le frein moteur. À faible charge, le modèle ouvre donc plus le papillon qu'un vrai moteur.
Si les deux méthodes étaient d'accord, λ vaudrait 1 en essence. On lit :

| | Ralenti | 90 km/h | 120 km/h | WLTC |
|---|---|---|---|---|
| Citadine 1.4 | 0,51 | 1,16 | 1,12 | 1,13 |
| 2.0 atmosphérique | 0,43 | 1,01 | 0,96 | 1,01 |
| 2.0 turbo | 0,45 | 1,05 | 1,03 | 1,03 |
| V8 5.0 | 0,48 | 1,22 | 1,15 | 1,13 |
| Diesel, utilitaire | 8,0 | 3,0 | 2,9 | 3,4 |

En roulant, les deux méthodes s'accordent à 25 % près. Le débit d'air donnerait plus de carburant, et s'éloignerait des chiffres
publiés : 7,9 L/100 km en WLTC sur la citadine, au lieu de 7,0. Au ralenti, la comparaison ne vaut rien : le remplissage du modèle
n'y équilibre que les frottements, sans pompage.

### L'huile

Elle passe aux segments et aux guides de soupape, et s'évapore sur la chemise. Le modèle est un **ordre de grandeur, à un facteur trois
près** : `(0,6 × litres × krpm + 0,1 × kW)` g/h, multiplié par 1,3 en turbo et 1,2 en diesel, tant que le moteur tourne, même sans combustion.
Ces deux facteurs sont supposés : la source dit « plus », sans chiffre. Ni l'âge, ni le niveau, ni la pression, ni la température d'huile ne sont simulés.

Les sources ne s'accordent pas entre elles. La brochure de Kolbenschmidt/MS Motorservice (lue) dit à la fois : 0,5 à 1 g/kWh au banc
pour une bonne étanchéité, moins de 0,05 % du carburant sur un moteur moderne (40 mL/1000 km à 8 L/100 km), et une limite de 0,5 % (0,4 L/1000 km).
Or 0,05 % du carburant fait environ 0,13 g/kWh. La fourchette de 0,1 à 0,5 g/kWh de la demande initiale n'a pas été retrouvée dans une source
lue ; GM admet 1 quart pour 2000 miles (vu cité). Le modèle se place entre les deux : voir le tableau.

### L'électrique

Puissance à la batterie : celle de la machine divisée par un rendement supposé de 0,90, et multipliée par lui en récupération. Ni carburant, ni huile, ni CO₂.
Ni pertes de charge, ni chauffage, ni auxiliaires.

### Face aux chiffres publiés

Rien n'est réglé préréglage par préréglage : seuls trois rendements et les deux coefficients d'huile sont des choix globaux.
Mesuré avec `revforge-render --out none --preset X --scenario idle|cruise|wltc [--kmh N] --fuel 1`, à chaud, sans arrêt automatique, sur route plate,
avec la boîte automatique du modèle. Le WLTC est la vraie trace de la classe 3b. Valeurs mesurées avec le nouveau modèle du turbo, encore en cours de réglage : les préréglages turbo peuvent bouger de 1 à 2 %.

| Mesure | Préréglage | Cible | Source | Modèle | Écart |
|---|---|---|---|---|---|
| Meilleur g/kWh, essence | `city_14` | 225 à 250 | Wikipédia : 1NZ-FXE, Saturn (citant Muta et al.) | 245 | dans la plage |
| Meilleur g/kWh, turbo | `hot_hatch_turbo` | 245 | Wikipédia : Ford EcoBoost | 240 | −2 % |
| Meilleur g/kWh, diesel | `diesel_four` | 197 à 205 | Wikipédia : 1.9 TDI, N47 | 196 | juste sous la plage |
| À pleine puissance, essence | `city_14` | pas de source lue | | 304 | |
| Ralenti, 2,0 L essence | `four_cyl_sport` | 0,61 L/h | DOE, Fact #861 (vu cité) | 0,77 | +26 % |
| Ralenti, V8 | `v8_cross_plane`, 5,0 L | 1,48 L/h pour un 4,6 L | DOE (vu cité) | 1,83 | +24 %, +14 % ramené à la cylindrée |
| Ralenti, 2,0 L diesel | `diesel_four` | 0,64 L/h | DOE (vu cité) | 0,46 | −28 % |
| 77 km/h, 1.4 TSI | réglage proche, 1270 kg | 4,5 L/100 | km77, Golf VI 1.4 TSI DSG (lu) | 5,1 | +12 % |
| 98 km/h, 1.4 TSI | même réglage | 5,6 L/100 | km77 (lu) | 6,2 | +10 % |
| 120 km/h, citadine | `city_14` | 6,0 à 6,4 | km77, i10 1.2 de 84 ch (vu cité) | 7,35 | +15 à +23 % |
| 120 km/h, GTI | `hot_hatch_turbo` | 7,1 | km77, Golf GTI 220 ch, route en pente (lu) | 8,31 | +17 % |
| 120 km/h, diesel | réglage proche, 1400 kg | 5,9 | km77, Golf GTD, même route (lu) | 7,3 | +24 % |
| WLTC, citadine | `city_14` | 5,3 à 5,5 | Sandero 1.0, i10 1.2 (annonces, vu cité) | 6,76 | +23 à +28 % |
| WLTC, GTI | `hot_hatch_turbo` | 7,1 à 7,3 | Volkswagen (vu cité) | 8,90 | +22 à +25 % |
| WLTC, V8 | `v8_cross_plane` | 11,8 à 12,1 | Ford, fiche Mustang EU 2022 (vu cité) | 13,9 | +15 à +18 % |
| WLTC, diesel | `diesel_four` | 6,9 à 8,3 | T6.1 2.0 TDI, auto-data (vu cité) | 7,58 | dans la plage, le conducteur a relancé le moteur une fois |
| WLTC, électrique | `electric`, 1800 kg | 13,0 à 14,4 kWh | Model 3, Tesla et FIA (vu cité, à la prise) | 17,5 kWh, à la batterie | +22 à +35 % |
| Huile, part du carburant, WLTC | `city_14` | moins de 0,05 %, limite 0,5 % | MS Motorservice (lu) | 0,10 % | deux fois plus qu'« usuel » |
| Huile, mL/1000 km, WLTC | `city_14` | 40 à 400 | MS Motorservice (lu) | 62 | dans la plage |
| Huile, g/kWh, autoroute | `city_14` | 0,13 à 1 | MS Motorservice (lu, et déduit) | 0,23 | dans la plage |

« Lu » : la page elle-même. « Vu cité » : un extrait de recherche ou une reprise, sans le document d'origine. La vitesse de 90 km/h et celle de 130 km/h n'ont pas de source lue :
le modèle donne 5,8 et 8,3 L/100 km sur la citadine, 7,5 et 9,3 sur la GTI, 10,9 et 11,9 sur le V8, 6,4 et 10,3 sur l'utilitaire diesel.

### Ce qui manque

**Le modèle lit trop haut sur route :** de 15 à 25 % environ en régime établi et en WLTC, sauf l'utilitaire diesel. Les lignes à 77 km/h, 98 km/h et du diesel sur mesure datent d'avant la correction de la résistance au roulement, qui les baisse un peu ; elles n'ont pas été remesurées.
Les chiffres officiels incluent un départ à froid (qui coûte) et souvent l'arrêt automatique (qui rapporte), absents ici : ils jouent en sens contraires. Le départ à froid, mesuré depuis avec `--start cold`, coûte ici de 1 à 3 % sur le cycle (voir « La thermique ») ; l'arrêt automatique n'est pas mesuré. Sur la citadine en WLTC, l'écart de 29 % se décompose en :

- un peu d'énergie à fournir, malgré une résistance au roulement ramenée à 0,0095 : le préréglage pèse 1100 kg et perd 7 % dans la boîte, plus sa traînée ;
- environ 8 % de rendement : 361 g/kWh sur le cycle, pour environ 335 estimés.

La boîte automatique du modèle joue peu : un conducteur qui suit des rapports plus longs, à la façon du règlement, ne gagne que 3 à 8 %.

**L'électrique lit encore trop haut :** CdA de 0,70 pour 0,47 sur une Model 3, et un chiffre à la batterie comparé à des chiffres officiels à la prise, qui comptent les pertes de charge et flattent donc cette comparaison. Les corrections du roulement et de la traînée du moteur l'ont fait passer de 22,2 à 17,5 kWh/100 km.

**Le ralenti diesel lit bas, les ralentis essence lisent haut,** et les trois tournent à des régimes de 850 tr/min, plus hauts que d'autres moteurs réels. Aucun alternateur ni accessoire n'est simulé.

**En boîte automatique, le moteur peut encore s'éteindre** sur `diesel_four`, une fois pendant le WLTC, à faible vitesse en première, embrayage ouvert : sa régulation de ralenti ne le rattrape pas. Il se déclare maintenant calé, et le site propose de le relancer, mais la cause reste.

**Les réglages de turbo et de boîte comptent** : ces chiffres suivent le couple et la pression réels du modèle, et bougeront si ces parties changent.

## La carrosserie des années 80

`Body::Retro` est un coupé trois volumes à arêtes franches. Elle n'ajoute aucun calcul : `BodySpec` donne ses chiffres et tout en découle, traînée, vitesse de pointe, pont, place des sources, longueur de ligne, tête du conducteur. Les autres carrosseries ne bougent pas.

| Grandeur | Retenu | D'où ça vient |
|---|---:|---|
| Cx | 0,40 | Liste Wikipédia (lue) : Capri III 0,374, 280ZX 0,38, Mark VII 0,38, Cougar 1983 0,40, XJS 0,40, Volvo 740 de 1982 0,41 ; mais Sierra 0,34 et E30 M3 0,33 : tout le monde n'en était pas là. Choisi dans la plage demandée, en haut d'une plage réelle plus large |
| Surface frontale | 1,85 m² | **Supposée.** Aucune valeur publiée lue. La règle 0,84 × largeur × hauteur (vue citée, sans la page d'origine) donnerait 1,88 m². Contrôle : le CdA de 0,808 m² de la Volvo 740 Turbo, lu, avec Cx 0,41, implique 1,97 m² pour une voiture plus grosse |
| CdA | 0,74 m² | Le seul chiffre que lit la physique : Cx et surface n'y sont pas séparés |
| Dimensions | 4,25 × 1,65 × 1,36 m, empattement 2,50 m | E30 325i coupé (Auto-Data, lu) : 4,325 × 1,645 × 1,38 m, 2,57 m. Capri 2.8i (vu cité) : 4,35 × 1,70 × 1,30 m, 2,565 m. Plus courte qu'elles : **choix** d'un empattement court |
| Masse | 1100 kg au choix de la carrosserie, 1150 kg au préréglage | E30 325i : 1145 kg (Auto-Data, lu), 1180 kg (vu cité). Capri 2.8i : 1170 kg (vu cité) |
| Jantes | 14 pouces | 5,5J × 14 en 195/60 R14 sur la 325i (lu). Le rayon reste la formule commune : 273 mm, pour environ 295 mm réels |
| Boîte | 5 rapports | Fréquent à l'époque, sans source lue pour le fixer : la Capri a existé en 4 et 5 rapports (vu cité) |
| Centre de gravité, part sur l'avant, temps de passage | 0,52 m, 53 %, 0,36 s | **Supposés**, entre le coupé et la citadine |
| Ligne | 0,98 fois celle d'une compacte | Suit la longueur, comme les autres carrosseries |
| Isolation | Sportive au choix de la carrosserie | **Supposée :** peu de garnissage, vitres fines. Aucune mesure d'habitacle d'époque lue. Le site la règle en choisissant la carrosserie et la retire en la quittant, sauf si on l'a changée à la main. En ligne de commande, `--body retro` ne la change pas : donner `--insulation light` |

Le préréglage `retro_coupe` est un 6 cylindres en ligne de 2,5 L, 84 mm d'alésage, 6400 tr/min, à arbre unique. Rien n'y est réglé pour coller à un chiffre publié, et le modèle donne moins de puissance que la référence : 137 ch et 208 Nm, pour 171 ch et 222 Nm (Auto-Data, lu). Ces chiffres comptent l'arbre unique : voir « Le simple arbre ».

| | Coupé, préréglage | Compacte, même moteur, réglages de la compacte | Compacte, même moteur, même masse et mêmes jantes |
|---|---:|---:|---:|
| Cx, surface | 0,40, 1,85 m² | non saisis | non saisis |
| CdA | 0,74 m² | 0,70 m² | 0,70 m² |
| Masse, jantes, transmission | 1150 kg, 14", propulsion | 1350 kg, 18", traction | 1150 kg, 14", propulsion |
| Rapports | 5 | 6 | 6 |
| Vitesse maximale | 207 km/h | 212 km/h | 210,5 km/h |
| 0 à 100 km/h | 8,75 s | 9,71 s | 8,58 s |
| WLTC | 9,65 L/100 km | 9,67 L/100 km | 9,56 L/100 km |
| 120 km/h | 9,51 L/100 km | 9,13 L/100 km | 9,21 L/100 km |
| Habitacle, ralenti, plein gaz | 47,0, 80,5 dB(A) | 42,7, 75,2 dB(A) | avec la même isolation : 47,5, 79,9 dB(A) |
| Dehors, à 5 m, plein gaz | 77,8 dB(A) | 77,1 dB(A) | 77,1 dB(A) |

Mesuré par `measurePerformance`, `--fuel 1` et `soundSheet`. Les niveaux restent des estimations.

Face aux chiffres publiés : 8,3 s et 217 km/h en manuelle (E30 325i, vus cités, Cx donné à 0,38), 10 s et 206 km/h en automatique à 4 rapports (Auto-Data, lu, Cx donné à 0,35) ; 8 s et 210 km/h pour la Capri 2.8i (vus cités). Consommation : 12,7 L/100 km en ville et 6,8 sur route pour cette automatique, dans une norme d'époque qui n'est pas le WLTC.

**Ce que la caisse change peu :** le CdA de la compacte, à 0,70 m², est déjà haut pour une voiture récente, et une petite surface frontale rattrape un mauvais Cx. L'écart de traînée n'est donc que de 6 %. Cela vaut 3,5 km/h en pointe, et 3,3 % à 120 km/h ; en WLTC, à basse vitesse, l'écart se confond avec celui des rapports. Dans l'habitacle, presque tout l'écart vient de l'isolation : à isolation égale, les deux caisses sont à moins de 1 dB.

**Ce qui manque :** la résistance au roulement (0,0095) et l'adhérence sont celles de pneus récents, pour toutes les voitures. Le moteur n'a ni carburateur ni allumage d'époque : c'est le même modèle de couple, et sa consommation garde l'écart du tableau « Face aux chiffres publiés ».

## La berline des années 90

`Body::Sedan` est une familiale à hayon de grande diffusion, traction, moteur en travers devant l'essieu. Comme la précédente, elle n'ajoute aucun calcul : `BodySpec` et `chassisChoiceOf` donnent ses chiffres.

| Grandeur | Retenu | D'où ça vient |
|---|---:|---|
| Cx, surface, CdA | 0,30, 2,03 m², 0,61 m² | Cx publié ; la surface est **supposée**, 0,84 × largeur × hauteur |
| Dimensions | 4,44 × 1,755 × 1,38 m, empattement 2,74 m, voies 1,485 m | Cotes publiées d'une voiture de cette classe |
| Masse, jantes | 1300 kg, 15 pouces | Publiées |
| Poids sur l'avant, centre de gravité | 61 %, 0,54 m | **Supposés** |
| Suspension | 1,05 Hz devant, 1,15 Hz derrière, 5,8 °/g de roulis | **Supposée**, réglée pour le confort : des ressorts d'acier, pas une suspension hydraulique |

Le préréglage `sedan_16v` est un 2,0 l à seize soupapes, 86 mm d'alésage, 10,4:1, 6300 tr/min. Rien n'y est réglé pour coller à un chiffre publié : le modèle donne 165 N·m et 85 kW pour 97 à 99 kW publiés, et 11,05 s de 0 à 100 km/h pour 10 à 11,4 s.

## Le filtre à air

Quatre filtres (`AirFilter`, `core/src/air_filter.cpp`) : papier d'origine dans sa boîte, panneau sport dans la même boîte, cône à l'air libre, cornets. Le papier est la référence : les couples sont calibrés sur lui, et avec lui aucun de ces calculs ne s'exécute. Tout le reste est écrit par rapport à lui. Le réglage n'agit pas sur un moteur électrique, qui n'a pas de filtre.

**La perte de charge** suit `ΔP = k·ṁ²`. Au point de dessin, 0,11 kg/s, soit 2 L à 6000 tr/min :

| | Perte | D'où vient le chiffre |
|---|---|---|
| Papier et boîte | 3 kPa | Réglé sur le meilleur filtre monté dans une boîte d'origine : 2,56 kPa à 6 m³/min (fastcar.co.uk, banc d'un magazine, lu en résumé). Déjà la valeur de `kRatedFilterPa` du turbo |
| Panneau | 2,55 kPa | Même boîte, élément plus libre. Une boîte d'origine sans aucun élément perd déjà 1,25 kPa (5 po d'eau : Bob Is The Oil Guy, essai d'amateur, lu en résumé) : retirer du papier ne retire pas la boîte |
| Cône | 1,21 kPa | Le plus fermé des cônes du même banc fastcar.co.uk, à 6 m³/min |
| Cornets | 0,2 kPa | Supposé : une bouche arrondie et presque pas de grille |

`k` dépend du moteur. Une boîte grandit comme une boîte, sa surface en V^(2/3) : un 5 L n'a pas une boîte 2,5 fois plus grande qu'un 2 L, et il y perd plus. Le constructeur ne dépasse quand même pas 5 kPa sur un filtre neuf, car la limite usuelle d'un filtre chargé est de 20 à 25 po d'eau, soit 5 à 6 kPa (ordre de grandeur lu dans un brevet de filtration). Sur un turbo, `k` est celui du turbo existant, 3 kPa au débit nominal, multiplié par le rapport de ce tableau.

**La température.** Sans boîte, le filtre respire l'air du compartiment moteur. Sa hausse suit un bilan : ce qui est rejeté suit la puissance, donc le régime, et ce qui ventile suit la vitesse de la voiture, avec une part de ventilateur (`kFanShare`, 35 %, supposé). À pleine charge, en rapportant le régime `r` au point nominal, `ΔT = ΔT₀ · r / (0,35 + 0,65·r)`. `ΔT₀` vaut 12 K sur un moteur avant, 16 K à l'arrière, 20 K au centre, où l'échappement est enfermé avec le moteur : **ces valeurs sont supposées**. On n'a pas trouvé d'essai contrôlé capot fermé ; les récits vont de 10 à 30 K, et un banc capot ouvert ne voit presque rien, ce qui explique que le cône « gagne » au banc et perde sur la route. La température ne dépend ni de la charge ni de la vitesse réelle : c'est le chiffre à pleine charge, que voit aussi la fiche, sans inertie thermique. L'accumulation de chaleur à l'arrêt n'est pas simulée, ni l'encrassement. Une moto, un scooter et une monoplace n'ont pas de capot : leur filtre respire l'air du dehors, quel qu'il soit (`openAir`).

**Le couple.** Sur un atmosphérique, la masse d'air admise suit la pression et la densité derrière le filtre, et n'agit que sur le travail des gaz : `C = (C_réf + C_frott)·r_remplissage − C_frott`, plus le pompage en moins (`ΔP·V/4π`). Sur un turbo, la soupape de décharge tient la pression : la perte n'enlève pas de couple au plateau, elle change l'arbre. L'air entre au compresseur à `inletPa` et à sa température, ce qui change le débit réduit, la hauteur et la sortie du compresseur (`TurboSpec::inletFilter`). Seule la température de la charge touche le couple, atténuée par l'échangeur (`turboChargeDensityShare`). Le turbo reste dimensionné sur le papier d'origine, et la boîte de vitesses aussi : changer de filtre ne change pas les rapports (`gearingOf`).

**Les cornets.** Leur longueur se choisit : accordée à 72 % du régime maximal, elle vaut 28 cm sur un 2 L à 6800 tr/min, soit un quart d'onde de `f = c/(4(L + 0,61a))`, 294 Hz. L'onde qui revient dans le tube change ce que trouve la soupape à sa fermeture (accord par inertie : Heywood, *Internal Combustion Engine Fundamentals*, § 7.6, cité de mémoire et non relu). Le modèle en tire `−A·cos(2π·f·25/N)`, amorti avec le nombre d'allers-retours (`A` = 3 %, `Q` = 6, **supposés**). Le pic de couple se déplace donc vers le régime accordé, avec un creux au-dessus. Au-delà de 14 700 tr/min environ, cette longueur tomberait sous les 12 cm qui séparent la soupape de la bouche : le tube s'accorde alors sur la première demi-période de l'onde au lieu de la troisième (30 cm sur un V10 à 19 000 tr/min), et l'onde, qui a fait moins d'allers-retours, y est plus forte. Coupé trop court, comme avant, il tirait de l'air au mauvais moment. Les cornets d'un turbo sont une seule bouche sur l'entrée du compresseur : ni accord, ni plénum retiré.

**Le son.** C'est l'effet le plus marqué. `IntakePath` (`core/src/intake_path.cpp`) calcule par matrices de transfert les deux trajets, de la soupape à l'air libre : conduit, boîte, élément, prise d'air, bouche pour le papier ; conduit court, élément et cône pour le cône ; un tube par cylindre pour les cornets. Comme le niveau du papier est calibré, seul leur **rapport** passe, à phase minimale, sur tout ce qui sort de l'admission (bruit de bouche, raies, sifflement et décharge du turbo). Il n'y a ni nouveau bruit, ni nouveau tirage. La boîte fuit par ses parois (loi de masse, 2,5 kg/m²) : c'est ce qui borne le gain à la retirer, et aucun niveau n'est saisi par filtre. Au-dessus de 3 kHz, le rapport retombe : la boîte cachait là une partie de la source que le modèle n'a jamais décrite, et sans cela les cornets faisaient un bruit blanc tout près du bloc (8-16 kHz à 3 dB sous 0,5-2 kHz au ralenti, 21 dB une fois corrigé, contre 14 dB avec le papier). Ces 3 kHz sont un choix, voisin de `kNoiseTopHz`.

Gain calculé pour un 2 L : le panneau reste à 2 dB au plus. Le cône et les cornets perdent 1 à 7 dB sous 100 Hz, où la boîte résonne sur sa prise d'air, puis gagnent 10 à 25 dB entre 200 Hz et 2 kHz. Sans boîte, l'admission s'ouvre dans le compartiment : elle sort avec lui (`Source::Bay`, capot fermé), et non plus par une prise derrière la calandre. Ces niveaux ne sont comparés à aucun enregistrement : **seule l'écoute tranchera**.

**Les chiffres.** Calculés par ce modèle, voiture compacte de 1300 kg à traction (coupé de 1650 kg à propulsion pour le V8), régime maximal de 6800 tr/min. Le niveau est un LAeq estimé pendant un départ à pleine charge de 8 s, jamais une mesure.

| Moteur | Filtre | Couple max (Nm) | Puissance max (kW) | Air à la puissance max (°C) | Perte à la puissance max (kPa) | 0-100 km/h (s) | WLTC (L/100 km) | Habitacle, départ (dB(A)) | Devant, départ (dB(A)) |
|---|---|---|---|---|---|---|---|---|---|
| 2,0 L atmo | Papier | 174 | 96,8 | 20 | 2,1 | 9,82 | 8,80 | 74,5 | 88,1 |
|  | Panneau | 174 | 97,2 | 20 | 1,8 | 9,82 | 8,80 | 73,7 | 88,1 |
|  | Cône | 168 | 93,2 | 32 | 0,8 | 10,05 | 8,77 | 79,2 | 88,5 |
|  | Cornets | 172 | 93,5 | 32 | 0,1 | 9,98 | 8,77 | 82,6 | 89,1 |
| V8 5,0 L | Papier | 434 | 242,1 | 20 | 3,8 | 6,53 | 15,49 | 74,8 | 89,6 |
|  | Panneau | 436 | 244,1 | 20 | 3,2 | 6,52 | 15,50 | 74,5 | 89,5 |
|  | Cône | 423 | 236,6 | 32 | 1,4 | 6,59 | 15,44 | 77,9 | 89,2 |
|  | Cornets | 438 | 238,8 | 32 | 0,2 | 6,55 | 15,43 | 81,2 | 90,2 |
| 2,0 L turbo 1,3 bar | Papier | 358 | 193,5 | 20 | 2,9 | 8,29 | 8,69 | 74,8 | 89,5 |
|  | Panneau | 358 | 193,6 | 20 | 2,5 | 8,30 | 8,69 | 75,0 | 89,5 |
|  | Cône | 354 | 190,1 | 32 | 1,1 | 8,28 | 8,69 | 79,3 | 89,7 |
|  | Cornets | 355 | 190,3 | 32 | 0,2 | 8,30 | 8,69 | 81,6 | 90,8 |

Sur le turbo, à 6000 tr/min : arbre à 176 600 tr/min avec le papier, 176 400 avec le panneau, 179 500 avec le cône. Le temps pour atteindre 90 % de la pression à 2500 tr/min passe de 1,38 s à 1,42 s avec le cône : l'air chaud coûte plus que la perte ne rapporte. Le 0-100 de ce turbo n'y perd pourtant rien, avec moins de couple : cette traction de 350 Nm patine, et avec quatre roues motrices, le même cône perd 0,09 s (6,13 à 6,22 s). La consommation WLTC bouge à peine, et c'est attendu : à charge partielle, c'est le papillon qui étrangle, pas le filtre.

À régime tenu, l'écart dépend beaucoup du régime dans l'habitacle, où les modes de la caisse peuvent tout couvrir : à pleine charge, sur le 2 L, le cône va de −4 dB à 5000 tr/min à +7 dB à 6500, les cornets de 0 à +10 dB. À 30 % de charge, celui du cône reste sous 2 dB ; derrière la voiture, l'échappement reste maître, à moins de 1 dB. Au ralenti, le niveau ne bouge pas de plus de 1 dB dans l'habitacle, et de 3 à 9 dB la tête au-dessus du moteur : la place à bas régime tient, l'échappement discret ne se fait pas couvrir par un fond fixe.

**Le gaz à l'écran** (`AIR_FILTER_GAS`, `fluidGas.ts`) : le frottement suit le même rapport, la section d'entrée se réduit sans boîte, et l'air entre plus chaud. Le volume entre le compresseur et le papillon ne change pas. **Les vues** dessinent la boîte, le cadre d'un panneau, le cône, ou un cornet par cylindre sans plénum ni papillon central. La jauge de dépression affiche l'air admis, seulement sur un cône ou des cornets : c'est `intakeAirK`, ce que voit le couple.

**Ce qui n'est pas modélisé :** la filtration et l'usure qu'elle épargne (les cornets n'arrêtent rien), l'encrassement, le cliquetis que favorise l'air chaud, l'effet d'un boîtier de cornets alimenté en air frais, et le calculateur qui compenserait la densité sur un turbo.

## Le simple arbre

Le modèle d'origine est un double arbre : `Camshaft::Dohc` ne passe par aucun calcul de cette section, et aucune empreinte n'a bougé. `Camshaft::Sohc` lui compare un arbre en tête par rangée, deux soupapes par cylindre et des culbuteurs (`core/src/valvetrain.cpp`, recopié pour le dessin et le gaz dans `web/src/lib/valves.ts`).

**La section, depuis ce qui tient dans l'alésage.** Deux soupapes côte à côte : d = (alésage − 2 × 2,5 mm de bord − 5 mm de pont) / 1,83, l'échappement faisant 83 % de l'admission. Quatre soupapes, chacune dans son quart, les admissions écartées de 100° et les échappements de 80°, avec un pont de 4 mm. Ces marges sont supposées, mais elles retrouvent de vrais moteurs à 6 % près : 41,5 mm à 86 d'alésage (C20NE, 41,8, de mémoire), 36,1 et 32,2 mm à 93,4 (S38, 37 et 32, lu). La levée suit l'alésage (0,12 fois). La section efficace moyenne met en série la jupe de la levée moyenne et la gorge du siège, avec Cd = 0,7 ; ramenée à la tête, elle donne 0,35, dans le coefficient de 0,3 à 0,4 de Taylor. À 86 mm : 473 mm² à l'admission contre 676, 363 à l'échappement contre 566. Deux grandes soupapes laissent 30 % de section de moins que quatre petites, et leur rapport bouge à peine avec l'alésage : c'est **la vitesse du piston, donc la course, qui décide** quand cela devient gênant.

**Le remplissage décroche selon la vitesse du gaz.** L'indice de Mach de Taylor (SAE 520259, vu cité) Z = Ap·Sp / (Aeff·a) vaut 0,53 sur un 8 soupapes de 2 L à 5200 tr/min, et 0,43 sur un 16 soupapes à 6000 tr/min : de vrais moteurs sont dimensionnés sous 0,55 environ à leur régime de puissance. `tools/valve_filling.py` intègre le remplissage quasi stationnaire d'un cylindre, sans résonance : fill(Z) = (1 + (Z/0,8)⁴)^(−1/4), à 1,8 % près de Z = 0,2 à 2. Sa limite étranglée, 0,76/Z, recoupe le 0,75/Z des cours de moteurs (vu cité). `breathing` multiplie sa forme par le rapport des deux remplissages, ce qui ne touche rien du double arbre.

**L'échappement coûte en haut.** Le même script vide un cylindre ouvert sur 5 bar et 1250 K : trop tôt, on perd de la détente ; trop tard, le piston pousse. Le travail perdu passe par un creux, puis monte vite : 0,3 bar à Z = 0,35, 1,2 bar à Z = 0,5 (`kExhaustLossTable`). Rapporté à 12 bar de pression moyenne indiquée (supposé), il entre dans `breathing`.

**Le couple vient plus tôt.** L'accord d'admission suit la racine de section sur longueur et volume (Engelman, de mémoire) : le pic descend de √(section) = 0,84. En bas, le simple arbre est donc devant, ce que disent aussi de vrais couples de moteurs. Ce décalage suppose des conduits proportionnés aux soupapes.

**Frottement et inertie, modestes.** Le ressort total reste le même, deux soupapes deux fois plus lourdes ayant un ressort deux fois plus fort, mais le culbuteur charge la came de son rapport et ajoute son axe : 50 % de plus sur le contact came-poussoir, environ 0,03 bar à 90 mm de course (Patton, Nitschke et Heywood, 1989, de mémoire : leur article n'a pas pu être relu). Le palier d'un arbre en moins pèse moins de 0,01 bar (Petroff), négligé. Un arbre et sa roue de moins par rangée, à demi-vitesse : −0,1 % d'inertie.

| Moteur | Arbre | Couple maximal | Puissance maximale | 0 à 100 km/h | WLTC |
|---|---|---|---|---|---|
| 2 L, 86 × 86, 6500 tr/min, compacte de 1200 kg | double | 168,5 Nm à 3900 | 122 ch à 5950 | 9,95 s | 8,40 L/100 |
| | simple | 166,9 Nm à 3050 | 108 ch à 5700 | 10,38 s | 8,48 L/100 |
| `hot_hatch_na` | double | 194,1 Nm à 4500 | 160 ch à 6750 | 8,72 s | 9,07 L/100 |
| | simple | 188,8 Nm à 3400 | 131 ch à 6100 | 9,42 s | 9,07 L/100 |
| `inline_six`, haut régime (8000) | double | 335,3 Nm à 4950 | 303 ch à 7400 | 6,48 s | 13,08 L/100 |
| | simple | 325,0 Nm à 3650 | 243 ch à 6600 | 6,47 s | 13,24 L/100 |
| `v8_cross_plane` | double | 428,9 Nm à 3700 | 291 ch à 5550 | 6,95 s | 13,90 L/100 |
| | simple | 424,0 Nm à 3000 | 264 ch à 5400 | 6,78 s | 14,13 L/100 |

Le 0 à 100 km/h ne suit pas toujours la puissance : `gearingOf` raccourcit le pont quand la vitesse maximale baisse, et le V8 gagne ainsi 0,17 s. Une vraie voiture déclinée garderait souvent son pont.

Face à de vrais moteurs déclinés, à cylindrée égale :

| | 8 ou 12 soupapes | 16 ou 24 soupapes | Écart |
|---|---|---|---|
| Opel 2,0 L, 86 × 86 (lu, régimes sur un forum) | 115 ch à 5200, 170 Nm à 2600 | 150 ch à 6000, 196 Nm à 4500 | −23 %, −13 %, pic ×0,58 |
| Mercedes 2,3 L (lu, sources en désaccord sur le 8 soupapes) | 136 ch à 5200, 200 Nm à 3500 | 185 ch à 6200, 235 Nm à 4500 | −26 %, −15 %, pic ×0,78 |
| BMW 3,4 L et 3,5 L (M30 lu, M88 de mémoire) | 218 ch à 5800, 310 Nm à 4200 | 286 ch à 6500, 340 Nm à 4500 | −24 %, −9 %, pic ×0,93 |

Le modèle donne de −9 à −20 % de puissance, de −1 à −3 % de couple, et un pic à ×0,74 à ×0,81. **Le sens et le haut régime sont justes ; l'écart sur un 2 L à régime modeste et sur le couple maximal reste plus faible qu'en réel.** Ces couples réels ne diffèrent pas que par leurs soupapes : le 16 soupapes a aussi des cames plus pointues, plus de compression et un rupteur plus haut, que ce réglage ne touche pas. Aucune constante n'a été ajustée pour coller à ce tableau.

**Le son.** Le cylindre se vide par la section d'une seule soupape (« La bouffée ») : la bouffée monte moins vite et dure plus longtemps. S'y ajoute le remplissage perdu vers le rupteur. Mesuré à régime tenu, dehors, `hot_hatch_na` : −0,6 dB(A) au ralenti, puis à pleine charge −2,5 à 4000 tr/min et −3,0 à 6000 ; `v8_cross_plane` : −0,9, −2,1, −1,5. Rejoués ainsi, de vrais moteurs à deux soupapes ont la couleur de leurs enregistrements à 3 dB près, comme les quatre soupapes.

La distribution change de voix, et chaque part est un choix marqué. Sous une tête plus grande, le siège résonne plus bas (raideur en d, masse en d³) : 2,85 kHz au lieu de 3,6. Chaque fermeture ne frappe qu'une tête ; la masse totale étant presque égale, l'énergie du choc reste la même. Le souffle mécanique perd 0,7 dB, la distribution y comptant pour 30 % (supposé) avec deux fois moins de cames. Surtout, le culbuteur rattrape son jeu à chaque ouverture : un tic autour de 2,4 kHz (supposé), à son propre générateur, qui vit dans le plancher du ralenti et suit la vitesse de la came, bien moins vite que le bloc. Sa force (`kRockerShare`) n'est pas dérivée : elle est choisie pour se détacher sous le capot au ralenti, sans ressortir de la voiture. Relief de 1,8 à 3,2 kHz, en fenêtres de 1 ms : sous le capot, de 9,6 à 11,0 dB à 800 tr/min, de 9,8 à 10,3 à 1500, de 5,9 à 6,1 à 6000 ; dehors à 800 tr/min, de 7,1 à 7,4. **Le bruit mécanique ne passe donc pas devant l'échappement**, et le rapport 8-16 kHz sur 500-2000 Hz au ralenti dehors ne bouge que de 0,4 dB (−27,7 à −27,3). Un rattrapage hydraulique supprimerait ce tic ; le modèle suppose un jeu mécanique.

**Ce qui n'est pas modélisé.** La chambre elle-même : bougie décentrée, combustion un peu plus lente, moins d'avance. La consommation n'en sait donc rien, et ne bouge que par le frottement, la démultiplication et la charge : de 0 à +1,7 % au WLTC. Les gaz résiduels, plus nombreux quand le cylindre se vide mal à très haut régime, ne réduisent pas le remplissage suivant. Le bruit de l'air dans la soupape reste celui du double arbre. Le calage reste le même, et la chaîne ne fait pas de bruit à elle, sur aucun des deux.

**La vue.** `engineLayout` déduit tout de la queue de soupape : le culbuteur est perpendiculaire à la queue à mi-levée, son patin perpendiculaire au rayon de came à mi-levée, et l'angle est résolu exactement à chaque image (`rockerAngle`), car il atteint une vingtaine de degrés. Le bossage vaut la levée divisée par le rapport du culbuteur (1,4). L'arbre au milieu de la culasse prend la place de la bougie : elle passe à côté, penchée de 30° vers l'échappement. La chaîne ne fait le tour que du vilebrequin et d'une roue. Le gaz à l'écran reçoit les mêmes rapports de section, sans allocation ni changement de `EVO`, `EVC`, `IVO`, `IVC`.

## Le carburateur

`FuelSystem` : `Injection` (la référence, inchangée au bit près), `Carburetor` (un col et une pipe communs) ou `MultiCarb` (un corps par cylindre). `core/src/carburetor.cpp`. Sans effet sur un diesel ni sur un moteur électrique.

**Le venturi.** Le col se dimensionne à la puissance maximale : `d = k √(V × N)`, en mm, litres et milliers de tr/min. Un corps par cylindre suit la règle de Weber (k = 20, sur le volume d'un cylindre). Un col partagé vaut k = 10 sur toute la cylindrée, soit 32 mm sur le 2 L à 5500 tr/min d'une BMW 2002 (Solex 40 PDSI). La perte vient ensuite du débit : `Δp = (K₁ + K₂ (d/D)⁴) × ½ρv² × F × (1 + M²/4)`, où `F = <v³>/<v>³` est calculé en additionnant les bouffées qui passent par ce col (environ 10 pour un cylindre seul, 1,1 pour quatre). K₁ = 0,9 est supposé, entre ce que donnent les débits annoncés par Holley à 1,5 inHg sur un quatre corps et à 3 inHg sur un double corps. Le résultat, 7 kPa à la puissance maximale sur un 2 L à carburateur unique et 3 kPa avec un corps par cylindre, tombe dans cet ordre de grandeur. Cette perte retire de la charge sans retirer les frottements, et s'ajoute au pompage : `breathing` en tient compte au frein. Rien n'est ajouté à bas régime : la pipe longue aide à tenir le débit, mais je n'ai pas de chiffre qui justifie un gain sur l'injection de référence, qui a elle aussi ses conduits accordés.

**Le mélange.** Le gicleur vise le cylindre le plus pauvre, donc la moyenne est d'autant plus riche que la distribution est inégale : ± 7 % sur une pipe commune, ± 3 % avec un corps par cylindre (de ± 5 à 10 % chez Heywood, 3 % supposés). À charge partielle, λ = 1 − écart ; à pleine charge, λ = 0,88 × (1 − écart), 0,82 sur un turbo ; au circuit de ralenti, λ = 0,9. La soupape d'enrichissement suit la dépression et ignore la puissance, contrairement au calculateur. Pied levé, le circuit de ralenti débite encore, à son gicleur fixe : autant qu'au ralenti, à tout régime. Au rupteur, l'étincelle est coupée mais le carburateur continue. Rien n'en revient vers le couple en régime établi : la consommation lit. La pompe de reprise, elle, se compte en plus.

**Le film.** C'est le modèle x-τ d'Aquino (1981), intégré à chaque pas de `DrivingModel`, en temps physique. La colonne de carburant retarde le débit de `2L/v`, avec v tiré de la dépression au col par Bernoulli (L = 5 cm supposé) : c'est la lenteur à bas régime. Une part `x = (1 − e^(−L/0,5)) × 40/(40 + v) × (0,4 + 0,6 × remplissage)` se dépose, selon le chemin parcouru, et moins à forte vitesse d'air, où les gouttes sont fines (Nukiyama et Tanasawa). Elle repart en `τ = 0,35 s × (50/v)^0,75 × remplissage`. Ces valeurs tombent dans les plages publiées à chaud (x de 0,2 à 0,6, τ de 0,1 à 1 s ; Hires et Overington, 1981) sans y être calées point par point. Ce qui reste en suspension attend dans le collecteur, et n'arrive aux cylindres qu'avec l'air qui en sort. La pompe donne 0,4 cm³ par litre sur une course, en 0,25 s, surtout sur les parois, et seulement si le pied va franchement vite : une course lente repart au réservoir. Le couple est multiplié par `f(richesse réelle)/f(richesse établie)` : plat vers 1,15, en baisse côté pauvre, avec des ratés sous λ = 1,6 (d'après les courbes de Heywood, chapitre 5, lues à la main).

**Au son.** Pour le souffle, une turbulence confinée : `W = K ρ A v⁶ / c³` au col, soit un rendement acoustique de `2K M³` (K = 10⁻³ supposé, d'après Nelson et Morfey, 1981). La pression suit donc v³ : presque rien à bas régime, ce qui respecte « tout ce qui ne vient pas de l'échappement garde sa place à bas régime ». Sa bande suit Strouhal, 0,5 v/d, et ses aigus suivent la charge comme le bruit d'admission. Sur un corps par cylindre, chaque col suit sa propre bouffée, et les puissances s'ajoutent. La boîte à air garde 12 dB de ce souffle sur un carburateur unique, 3 dB avec de petits filtres plats (supposés). Toujours avec un corps par cylindre, le conduit droit résonne en quart d'onde, et l'aspiration perd sa boîte : 6 dB de plus, en bas de ce que retire une boîte à air (de 10 à 20 dB, supposé). Sur une pipe commune, les cylindres diffèrent selon `f` : ± 3,5 % une explosion sur deux, découlant de l'écart, et rien sur un corps par cylindre. Pied levé, le mélange du ralenti brûle encore environ un cycle sur deux (supposé) : la pression à l'ouverture tombe moins, et des détonations restent possibles même sans en demander, d'autant plus avec un échappement libre. Le creux de reprise s'entend, car `load()` le transmet au son. Rendus mesurés sur fichiers à 1500 tr/min pleine charge : 8-16 kHz face à 500-2000 Hz ne bouge pas de plus de 0,1 dB derrière la voiture.

**Suralimentation.** Montage soufflé, comme la Renault 5 Alpine Turbo : le carburateur est après le compresseur, dans une boîte sous pression. Le débit volumique ne change pas, et ρ suit la pression : la perte reste la même part de la pression, et le même facteur s'applique à `breathing`. Le film suit la masse volumique au col. Non simulé : la pression d'essence à suivre, l'échauffement dans le compresseur, un montage aspiré (un Roots surmonté de ses carburateurs, qui verrait la perte dans son rapport de pression et un mélange humide). `Aspiration::Supercharger` passe par le même `breathing`, donc par la même hypothèse.

**Chiffres.** `revforge-render --out none --carb … --scenario tipin --rpm 1500`, `--scenario wltc --fuel 1`. Compacte 1200 kg, 2 L atmosphérique, et coupé 1600 kg, V8 5 L. Creux : baisse maximale du couple due au mélange, dans la première seconde. Admission : LAeq devant la voiture, à plein gaz, un seul chiffre indicatif, jamais une mesure.

| | Couple | Puissance | 0-100 | WLTC | CO₂ | Couple 1ʳᵉ s à 1500 tr/min | Creux à 1500 / 4000 | LAeq devant |
|---|---|---|---|---|---|---|---|---|
| 4 cyl., injection | 173,4 Nm | 96,8 kW | 9,73 s | 8,62 L | 203 g | 130,8 Nm | 0 / 0 % | 88,1 dB(A) |
| 4 cyl., carburateur | 167,2 Nm | 89,2 kW | 9,98 s | 10,03 L | 237 g | 120,7 Nm | 23,0 / 11,5 % | 88,0 dB(A) |
| 4 cyl., multiples | 170,5 Nm | 93,4 kW | 9,97 s | 9,62 L | 227 g | 120,9 Nm | 15,2 / 12,7 % | 89,2 dB(A) |
| V8, injection | 401,3 Nm | 197,5 kW | 7,07 s | 13,73 L | 324 g | 287,7 Nm | 0 / 0 % | 87,4 dB(A) |
| V8, carburateur | 387,0 Nm | 182,5 kW | 7,30 s | 16,02 L | 378 g | 274,0 Nm | 11,8 / 1,2 % | 87,5 dB(A) |
| V8, multiples | 394,4 Nm | 190,7 kW | 7,27 s | 15,47 L | 365 g | 275,2 Nm | 9,2 / 1,9 % | 91,1 dB(A) |

Écart de puissance attendu : les BMW 2002 à un carburateur, à deux et à injection annoncent environ 100, 120 et 130 ch, avec une compression et des cames qui diffèrent aussi. Ici, l'écart ne vient que de l'alimentation, et reste donc plus faible. Entre un carburateur et une injection à boucle fermée, la consommation différait historiquement de 10 à 20 % selon les époques et les réglages : un ordre de grandeur, pas une cible.

**Simplifications et limites.** Le starter et la came de ralenti accéléré sont dans « La thermique » ; le film, lui, reste celui d'un moteur chaud. Pas de double corps progressif, de correcteur d'altitude, de niveau de cuve, de givrage, ni d'effet des virages sur la cuve. Le refroidissement de l'air par l'évaporation et le chauffage de la pipe sont supposés se compenser, sans les calculer. Le pauvre et le riche passagers ne changent pas le rendement de la combustion ailleurs que dans `f`. L'air d'un corps par cylindre ne pulse pas dans le film : seule sa dépression le fait. Le gaz à l'écran n'a qu'un conduit : plusieurs corps y sont un seul col, qui garde le rapport de chacun à sa pipe. Il n'y perd que ses changements de section, sans le coefficient de perte du C++ : 2,4 kPa dans le plénum à 6000 tr/min sur un 2 L à carburateur unique, 0,3 kPa avec un corps par cylindre, pour 7 et 3 kPa à la puissance maximale au couple. Les sources sont citées de mémoire : Heywood (*Internal Combustion Engine Fundamentals*, 1988, chapitres 5 et 7), Aquino (SAE 810494), Hires et Overington (SAE 810495), Nelson et Morfey (*J. Sound Vib.*, 1981), Nukiyama et Tanasawa (1939), le manuel de préparation des Weber de Passini pour la règle de 20 √(V N), les fiches Holley. À recouper avant de les citer ailleurs. L'écoute reste à faire.

**Au contact des autres réglages.** Le filtre à air (`withAirFilter`) et le venturi sont en série : leurs pressions s'ajoutent au premier ordre, car leurs facteurs se multiplient et restent petits. Le souffle du venturi rejoint `Source::Intake` directement : il ne passe pas par la réponse du filtre, et n'en suit donc pas l'emplacement. Avec un filtre « cornets » et un corps par cylindre, la boîte serait retirée deux fois : 6 dB ici, et ce que retire déjà le filtre. Un filtre qui n'a pas de sens sur un corps par cylindre n'est pas interdit.

## Le moteur rotatif

`Layout::Rotary`, un moteur Wankel. `cylinders` y compte les rotors, `displacementCc` la cylindrée habituelle : une chambre par rotor, 654 cm³ sur le moteur de référence. `isRotary(config)` existe en C++ (`engine_config.hpp`) et sur le site (`rotary.ts`, réexporté par `config.ts`) : c'est lui que lisent les réglages qui n'ont pas de sens ici.

**Géométrie.** Rayon générateur R, excentricité e, largeur b, avec V = 3√3·R·e·b par chambre. R 105, e 15, b 80 mm donnent 654,7 cm³. `rotaryGeometry` les déduit de la cylindrée aux mêmes proportions : ni alésage, ni course. Le carter est la trace d'un sommet, H(u) = R·(sin u, cos u) − e·(sin 3u, cos 3u). Une couronne de 30 dents, de primitif 3e, roule sur un pignon fixe de 20 dents, de primitif 2e : le rotor tourne au tiers de l'arbre. `rotatif.spec.ts` vérifie sur le dessin que le volume mesuré entre le flanc et le carter donne la cylindrée, et suit V₀ + V/2·(1 − cos(2A/3)).

**Cycle : la seule chose qui change les comptes.** Chaque chambre fait ses quatre temps en trois tours d'arbre, et chaque rotor a trois chambres : une explosion par rotor et par tour d'arbre, là où un cylindre en donne une pour deux tours. Une seule grandeur le porte, `sweptCcPerTwoTurns` : le volume balayé en deux tours vaut deux fois la cylindrée. Couple (`bmepToNm`, soit p·V/2π), débit d'air, turbo (`displacementM3`), pompage, papillon et consommation en découlent sans autre coefficient. Un birotor de 1,3 L avale donc comme un quatre temps de 2,6 L.

**Rendement : la cause, pas un chiffre visé.** `rotaryEfficiencyShare` multiplie trois effets. Le taux de compression, 9,4 (8,5 en turbo), par le cycle idéal. La chambre allongée : `rotaryWallRatio` compare sa surface au point mort haut, une longue lame, à celle d'un cylindre carré de même volume, et trouve environ 1,8. À 12,5 % du rendement par unité d'écart, ordre de grandeur tiré des 10 à 15 % de l'énergie du carburant qui passent aux parois (Heywood), cela retire 10 %. Les fuites aux sommets, 5 %, sont supposées. Il en sort 0,83, qui s'applique à la pression moyenne et au rendement de `ConsumptionModel`. Les frottements, ramenés au volume balayé, valent 75 % de ceux d'un moteur à pistons, sans distribution ni bielles : c'est supposé.

**Huile.** Un rotatif en brûle volontairement, dosée pour graisser ses segments : environ 8 g/h par litre et par 1000 tr/min, soit de l'ordre de 25 mL/h à 2000 tr/min. Le chiffre vient d'un souvenir de la pompe de dosage de 13B, **non retrouvé sur une fiche constructeur** ; il reste, comme le reste de l'huile, à un facteur trois près. Il n'y a ni usure ni segments d'apex simulés : ils n'existent que par ces fuites et cette huile.

**Démarrage.** Trois chambres par rotor sur un cycle de trois tours, à 2/3 du bras de levier (`rotaryCompressionLoadNm`). Le gaz fuit par les sommets à bas régime : on prend n = 0,96, qui donne 8,6 bar au point mort haut, proche de la valeur d'atelier du 13B-MSP ([830 kPa à 250 tr/min, table Mazda](https://www.foxed.ca/rx7manual/2003mazdarx8/esicont/en/srvc/html/BHE010002000T04.html)), contre 13 à 14 sur un moteur à pistons. La table donne ce chiffre à un taux de 10,0 : on l'applique à 9,4, écart négligé. Le démarreur et le volant se dimensionnent sur le volume balayé : le premier comprime autant par tour qu'un 2,6 L, le second encaisse les mêmes explosions.

**Son.** `firing` reste un cycle de deux tours : deux explosions par rotor, à 360°/rotors d'arbre. `cylinders` et `firingCount` du profil valent donc deux fois les rotors, et `boreM`, `strokeM` donnent un cylindre carré du volume d'une chambre : tout ce qui suit le débit, ligne comprise, tombe juste. Ce qui vient ensuite est propre au rotatif :

- Des lumières (`kPortEvo`…) : ouverture à 195° d'arbre après le point mort haut, fermeture à 588°, admission de 572° à 850°, sur le cycle de 1080°. **Ce calage est celui d'un 13B à lumière périphérique, de mémoire, et n'a pas été recoupé sur un manuel constructeur** ; un Renesis, à échappement latéral, en diffère sensiblement.
- Une seule largeur de lumière rend ce calage possible : le sommet d'avant l'ouvre, le sommet d'arrière la referme 120° de rotor plus loin, donc (588 − 195 − 360)/3 = 11° de rotor, 33° d'arbre. Le segment la découvre sur ces 33°, doucement puis franchement : ses coins sont arrondis, et elle est une fois et demie plus large que haute (supposés).
- La bouffée sort du même calcul que celle d'un cylindre (« La bouffée », `ExhaustGas`) : la chambre suit un sinus pur sur 540° d'arbre par course double, et se vide par une lumière de 14 cm² sur la référence (supposé, à 30 % près). Le gaz s'ouvre sur 15 % de pression de plus, par une détente plus courte.
- Le rotor chasse le même volume sur 393° au lieu de 240° : un débit plus continu.
- Aucun bruit de distribution : aucune soupape ne retombe. Bloc à −5 dB (40 bar de pression maximale au lieu de 70, **ordre de grandeur non recoupé**), plancher au ralenti à −3 dB, moins d'à-coups (supposés).
- **Une mémoire par chambre, et non par explosion.** Les gaz résiduels passent d'un cycle au suivant dans la même chambre, donc tous les trois tours, là où un cylindre les retrouve tous les deux tours. C'est de là que viennent les tiers d'ordre, et que disparaissent les demi-ordres, sans gain ajouté pour les obtenir. Un écart fixe entre les trois faces d'un rotor a été essayé, puis retiré : il ne changeait rien de mesurable, et le chiffre aurait été inventé.

Rangs mesurés à 4000 tr/min, ligne d'origine, régime tenu (`tools/analyze_orders.py`, en dB sous le rang le plus fort) : les deux moteurs ont les mêmes rangs 2 et 4, ceux de la cadence, mais pas les mêmes sous-rangs.

| Rang | 1 | 5/3 | 2 | 5/2 | 3 | 4 | 6 | moyenne demis | moyenne tiers |
|---|---|---|---|---|---|---|---|---|---|
| Birotor 1,3 L | −29,4 | −31,4 | 0 | −35,5 | −16,9 | −23,2 | −17,3 | −41,9 | −36,3 |
| 4 cylindres 2,15 L | −28,7 | −43,7 | 0 | −35,1 | −18,4 | −11,4 | −28,6 | −40,7 | −48,3 |

Un bicylindre à 360°, mesuré de même, a son plus fort rang à 1. `tests/rotary_test.cpp` protège les tiers et les demis.

**Face à un 4 cylindres de même puissance** (même coupé de 1300 kg, 9000 tr/min, ligne d'origine) :

| | Birotor 1,3 L | 4 cylindres 2,15 L |
|---|---|---|
| Couple | 227 Nm à 5400 tr/min | 225 Nm à 5400 tr/min |
| Puissance | 167 kW à 8250 tr/min | 166 kW à 8150 tr/min |
| 0-100 km/h | 7,1 s | 7,2 s |
| WLTC | 13,35 L/100 km | 10,94 L/100 km |
| Meilleur point de la carte | 287 g/kWh | 241 g/kWh |
| Huile, WLTC | 707 mL/1000 km | 103 mL/1000 km |

L'égalité de couple et de puissance vient du choix de la cylindrée du 4 cylindres, pour la comparaison. Le birotor lui-même n'a pas été réglé : ses 167 kW et 227 Nm sont à −2 % et +8 % des 170 kW et 211 Nm du 13B-MSP de même cylindrée (chiffres de mémoire), écart laissé tel quel. Sur une ligne sport, il passe à 181 kW et 242 Nm.

**Ce qui reste simplifié.** Pas d'usure, pas de segments, pas de « ring-a-ding » au ralenti, pas de lumières variables : une admission à un seul calage. La température d'échappement du turbo suit la même loi qu'un moteur à pistons, alors qu'un rotatif rejette plus chaud. Dans `EngineView`, ce qui se branche sur ses lumières (turbo, compresseur, carburateurs, filtre) reste un schéma, sans roues animées : la chaîne complète reste sur la vue du gaz et sur la voiture. Le gaz à l'écran (`GasNetwork`) calcule vraiment trois chambres par rotor, sur 1080°, avec un tube par rotor : leur volume s'y écrit comme un piston à bielle infinie, en degrés de cycle.

## Quand les réglages se rencontrent

Chaque réglage a sa section. Ici, seulement ce qui n'existe que réuni, avec ses mesures. Les tests sont dans `tests/jonctions_test.cpp` et `web/tests/jonctions.spec.ts`.

**Filtre et compresseur.** L'air passe par le filtre avant le compresseur : `airInletBehind` donne sa pression et sa température d'entrée, `filterDrop` suit le filtre, et le compresseur reste celui du papier d'origine. La densité perdue sort du calcul même du compresseur, par la température de sortie de l'échangeur (`coolK`), qui entre déjà dans `superchargerAirShare`. `turboChargeDensityShare` n'est donc pas appliqué en plus : il compterait la même chaleur deux fois. Il sert de recoupement, à 1 % près dans le test. Le gaz à l'écran lisait déjà `AIR_FILTER_GAS` à travers `CHARGER_INTAKE`.

| V8 de 6,2 L, Roots, 0,7 bar | Papier | Panneau | Cône | Cornets |
|---|---:|---:|---:|---:|
| Perte à 88 % du régime maximal | 2,89 kPa | 2,46 kPa | 1,14 kPa | 0,19 kPa |
| Air à l'entrée | 20 °C | 20 °C | 32 °C | 32 °C |
| Après l'échangeur | 40,1 °C | 39,9 °C | 43,3 °C | 42,9 °C |
| Entraînement | 76,2 Nm | 75,8 Nm | 74,5 Nm | 73,7 Nm |
| Puissance | 393,6 kW | 394,1 kW | 390,1 kW | 391,2 kW |

Sur un compresseur, un cône perd donc 1 % : il respire mieux, mais de l'air plus chaud, qu'on recomprime. Les cornets n'accordent rien ici : l'onde de `stackRamGain` n'atteint pas la soupape à travers le compresseur.

**Carburateur et filtre.** Les facteurs de `breathing` se multiplient : ce sont deux pertes en série. Dans le son, un seul retrait de la boîte à air : celui des corps par cylindre (`kCarbOpenInlet`) s'efface devant la réponse calculée d'un cône ou de cornets, qui le contient déjà. Cornets et corps multiples à 3000 tr/min, devant la voiture, entre 100 et 800 Hz : +4,3 dB face à l'injection avant cette correction, +1,0 dB après. Sur le papier d'origine, rien ne change au bit près.

Le souffle du col dépend du montage, et c'est la position du col qui décide. Un col unique est derrière le filtre : son souffle remonte le même chemin que l'aspiration, donc par la réponse du filtre, et sort là où il sort. Chaque corps d'un carburateur par cylindre a sa bouche : son souffle n'a que l'air devant lui, et il n'y a pas de réponse à traverser, seulement l'endroit où ces bouches s'ouvrent. Le papier d'origine reste le chemin calibré.

**Carburateur et suralimentation.** `Supercharger` et `TurboCharger` reçoivent `breathing`, perte du col comprise : le couple la compte une fois. Part du couple gardée sur le V8 à 5000 tr/min, col unique : 0,926 en atmosphérique, 0,926 en turbo, 0,920 en compresseur, dont l'entraînement ne baisse pas avec elle. Comptée deux fois, elle serait à 0,857. En bas, le turbo la cache sous son plateau de calculateur. Le compresseur reçoit la densité au col et le mélange de pleine charge du turbo, qu'il n'avait pas.

**Carburateur et anti-lag.** Un carburateur ne dose pas sur commande : le retard et l'injection d'air ne peuvent plus demander de surplus de carburant, le seul surplus est le mélange qu'il débite déjà (`carbRichness`), que `fuelGps` a déjà compté. Sur 2 L à 1,3 bar, pied levé, surplus de 0,20 g/s en injection et 0,13 g/s sur carburateur au retard, 1,05 et 0,12 g/s à l'injection d'air : celle-ci n'a presque plus rien à brûler au collecteur, c'est la cause et non un malus. La coupure n'en demande pas. L'anti-lag exige `!cut_` et l'absence de coupure n'y change rien : le circuit de ralenti reste un plancher, qui ne s'ajoute pas. Dans le son, la pression d'ouverture du mélange qui brûle encore s'écrit avant `evoRatio`. L'écart ne fait que 0,3 dB : aucun test ne peut l'y garder.

**Anti-lag et tube.** La chaleur de l'anti-lag entre dans `stepHeat` comme une autre. Ce qui arrive imbrûlé s'enflamme au collecteur, et non à la turbine : `collectorK`. Sur 2 L à 1,3 bar, 3 s pied levé en quatrième :

| Tube | Sans | Retard | Air | Coupure |
|---|---:|---:|---:|---:|
| 400 mm, arbre à 3 s | 21 700 tr/min | 93 700 | 104 200 | 95 800 |
| 400 mm, reprise | 0,97 s | 0,53 s | 0,51 s | 0,54 s |
| 3000 mm, arbre à 3 s | 21 900 tr/min | 57 700 | 76 400 | 59 800 |
| 3000 mm, reprise | 2,18 s | 1,41 s | 1,26 s | 1,50 s |
| T3 au plus haut, 400 puis 3000 mm | 813, 435 °C | 1072, 455 °C | 1030, 485 °C | 927, 442 °C |

Toujours utile, moins sur un tube long : la paroi prend sa part. L'injection d'air à 400 mm se met à pomper au bout d'une seconde dans cette reprise en quatrième : l'arbre tombe de 149 000 à 104 000 tr/min. C'était déjà le cas avant de réunir les branches.

Au passage, le tube court inversait la loi de paroi jusqu'à 2051 °C sans débit, pied levé : l'inversion s'arrête au débit d'un ralenti soutenu, 20 g/s sur 2 L.

**Rotatif.** `valvetrain()` et `effectiveBoreMm()` disent ce qu'il n'a pas : arbre à cames et alésage y sont sans effet, au bit près dans le son. `strokeMm()` y donne le cylindre carré de sa chambre, et `--stroke` est ignoré avec un avertissement. Compresseur, carburateur et tube passent par `sweptCcPerTwoTurns` : le compresseur d'un birotor de 1,3 L déplace autant que celui d'un piston de 2,6 L, à 10 % près. Un corps de carburateur voit deux bouffées par cycle. Toute suralimentation prend le taux de compression du turbo.

Le motif de coupure F C C F C garde un sens sur deux rotors, et il reste tel quel. Cinq est impair : il passe d'un rotor à l'autre, comme d'un cylindre à l'autre sur un 4 ou un 6, et chaque rotor allume 8 événements sur 20. À 3600 tr/min, les raies du motif gagnent 11 dB sur un moteur rond. Personne n'a écouté, et aucune préparation réelle n'a été consultée : c'est une déduction, pas une mesure.

**Vues.** Le filtre choisi se voit sur un compresseur comme sur un turbo. Un carburateur soufflé n'a pas de second filtre. Le rotatif montre en schéma ce qui se branche sur ses lumières, sans roues animées.

## Calibration

Le réglage est comparé à dix enregistrements de voitures de Wikimedia Commons (série « engine and
exhaust sound », CC BY 3.0 : Shelby Cobra, Mustang GT, Shelby GT500, Lexus RC F, Honda S2000, Mazda
MX-5, Porsche 911 GT3 RS, Ferrari F12, Audi S1, Alfa Romeo GTV6). Ils ont servi à la mesure seule et
ne sont pas dans ce dépôt. `tools/analyze_sound.py` reproduit ces mesures et trace les spectrogrammes.

Moyennes sur les fenêtres les plus fortes, en dB par octave. La simulation est mesurée sur six
préréglages, avec le scénario `lap` :

| | 63 Hz | 125 | 250 | 500 | 1 k | 2 k | 4 k | 8 k |
|---|---|---|---|---|---|---|---|---|
| Réel | −11 | −9 | −11 | −14 | −19 | −24 | −30 | −42 |
| Version précédente | −13 | −5 | −10 | −14 | −18 | −22 | −27 | −32 |
| Simulation, avant la refonte de l'acoustique | −10 | −4 | −9 | −15 | −23 | −28 | −31 | −37 |

Ces moyennes bougent peu d'une version à l'autre, alors que le son a beaucoup changé : l'ancienne
version avait déjà le bon spectre moyen, et sonnait pourtant comme une fermeture éclair. Le défaut
est temporel, et se voit sur un spectrogramme de montée en régime. Un test le protège (« les raies s'effacent progressivement vers les aigus, sans disparaître »).

Ces mesures disent si le son est plausible, pas s'il plaît : seule l'écoute tranche. Sur ce tableau, seul le 8 kHz reste au-dessus du réel : un son plus sombre avait été jugé étouffé. Limites
connues : les graves restent plus forts qu'en réel autour de 125 Hz, et les rafales sont moins
marquées que sur les enregistrements les plus bruts, comme la Cobra.

## Reproductibilité

Le rendu est identique au bit près entre le natif et WebAssembly : calculs en `double` arrondis en
`float`, ordre des tirages aléatoires figé, pas de contraction en virgule flottante, physique à pas
fixe. La parité avec la version Kotlin d'origine (CANCitroen) a été abandonnée lors de cette
refonte. `tools/compare_wav.py` compare deux rendus.

## Les architectures : VR, W, V14 et V16

Un moteur se décrit par son ordre d'allumage et par la place de chaque numéro : sa culasse, sa rangée dans la culasse, son rang le long du vilebrequin. Tout le reste s'en déduit (`core/src/architecture.cpp`, recopié dans `web/src/lib/architecture.ts`) : l'instant de chaque allumage, la ligne où il souffle, l'angle de chaque maneton. Les moteurs d'avant (en ligne, V, V8 croisé, boxer) y ont leur ligne, recopie de `FIRING_ORDERS` et de l'ancien `placementOf`, mais leur son ne passe pas par là : il reste au bit près. Seuls les VR, les W et les moteurs de plus de douze cylindres l'utilisent (`ownArchitecture`).

### Le modèle

- **Allumages.** À intervalles égaux, le rang s allume à 720·s/N degrés. Sur des manetons communs à un angle de V qui ne divise pas le cycle (le V14), la gauche allume tous les 720/(N/2) degrés et le cylindre de droite du même maneton l'angle du V plus tard : les intervalles en découlent, inégaux.
- **Désaxage.** Sur un VR et un W, l'axe de chaque rangée passe à e = 12,5 mm du vilebrequin, vers l'extérieur de sa culasse (VW, SSP 248). Le point mort haut est atteint quand maneton, axe de piston et vilebrequin sont alignés, soit à asin(e/(l+r)) de l'axe de la rangée : la course du piston vaut r·cos a + √(l² − (r·sin a − e)²). Le maneton d'un cylindre est donc à φ = β + asin(e/(l+r)) − θ, θ l'angle de son allumage.
- **Manetons.** Sur un VR6, les paires communes d'un six en ligne (1/6, 2/5, 3/4) s'écartent de 15° + 2·asin(12,5/(164 + 45,15)) = 21,85° ; le SSP 248 dessine 21,833°. Sur un W, les deux cylindres d'une même manivelle s'écartent de l'angle des culasses moins leur écart d'allumage : +12° sur le W12 (72 − 60), −18° sur le W8 (72 − 90), les « splitpins » du SSP 248. Le W16 et le V16 tombent sur des manetons communs (90 − 90, 45 − 45). Le dessin prend une bielle de 1,6 course : 22,6° sur le VR6 dessiné.
- **Son.** `applyArchitecture` (`engine_config.cpp`) donne à chaque allumage son instant (inégal sur le V14), la culasse où il souffle (`bank`, donc la ligne A ou B quand il y en a deux) et la longueur de son conduit : 0,62 m sur une culasse seule, 0,55 et 0,72 sur deux, comme en ligne et en V. La rangée loin de l'échappement traverse en plus la culasse de l'écart des deux rangées au plan de joint, 2·(H·sin(α/2) + e·cos(α/2)) avec H = 2,1·course + 0,36·alésage : 57 mm de plus sur le VR6. Aucun gain n'est réglé pour l'irrégularité : elle vient de l'ordre et du partage entre les lignes. Un VR n'a qu'une culasse, donc une seule ligne, quelle que soit la sortie choisie.
- **Un moteur en ligne à deux turbos.** En parallèle ou en séquence, il a deux groupes de cylindres, chacun sa turbine, et celui de l'arrière rejoint la ligne commune 6 cm plus loin (`kRearGroupHeaderM`, supposé). Sur un six (1-5-3-6-2-4), l'allumage passe d'un groupe à l'autre : cet écart fait les rangs 1,5 et 4,5, qu'un collecteur unique n'a pas. Le rang 4,5 tombe de 9 à 17 dB sous le plus fort, pour 8 à 16 sur l'enregistrement d'un trois-litres séquentiel d'origine ; deux autres, préparés, en ont moins. Seul `iron_six_biturbo` est concerné.
- **Démarreur.** `compressionLoadNm` place les compressions aux vrais angles d'allumage.
- **Vues et gaz.** Le dessin tire placement, angles et manetons de l'architecture ; un VR a une manivelle par cylindre en quinconce (sept paliers pour six), un W deux bielles par manivelle. Le gaz relie chaque conduit au collecteur de sa culasse, et les bouffées partent à leur angle. Sur le V10, le V12 et le V8 à plat, qui soufflaient jusqu'ici par la parité du numéro (les impairs d'un V12 allumaient six fois de suite dans le même collecteur), chaque cylindre souffle maintenant dans la culasse où il est dessiné.

**Des manetons communs** (`sharedPins`, `--shared-pins`). Un V à 90° n'a des explosions régulières que si ses cylindres tombent juste : un V8 oui, un V2, un V6 ou un V10 non, sauf à décaler les manetons. Quand les
deux cylindres face à face partagent le leur, la droite allume 90° après la gauche : 90 et 150° sur un V6, 90 et 54° sur un V10, 270 et 450° sur un V2. Le rythme boite, et des ordres entiers et demis apparaissent sous
la note d'allumage. Sans effet ailleurs ; ces trois moteurs passent alors par `architectureOf` pour leur son.

### Les moteurs, et leurs sources

| Moteur | Angles | Ordre | Intervalles | Par culasse | Source |
|---|---|---|---|---|---|
| VR5 | rangées 15°, e 12,5 mm | 1-2-4-5-3 | 144° | une culasse | Wikipedia (VR5), Motor1 |
| VR6 | rangées 15°, e 12,5 mm | 1-5-3-6-2-4 | 120° | une culasse | Wikipedia (VR6), SSP 248 |
| W8 | culasses 72°, rangées 15° | 1-5-4-8-6-3-7-2 | 90° | 180, 270, 180, 90° | SSP 248 |
| W12 | culasses 72°, rangées 15° | 1-12-5-8-3-10-6-7-2-11-4-9 | 60° | 120° | SSP 248 |
| W16 | culasses 90°, rangées 15° | 1-14-9-4-7-12-15-6-13-8-3-16-11-2-5-10 | 45° | 135, 45, 135, 90, 45, 135, 45, 90° | Bugatti (« ordre asymétrique », 45°) ; l'ordre, d'après un communiqué de 2006 cité par un wiki |
| V14 | 45° | 1-8-2-9-4-11-6-13-7-14-5-12-3-10 | 45 et 57,86° | 102,86° | calcul, ci-dessous |
| V16 | 45° | 1-9-6-14-2-10-5-13-8-16-3-11-7-15-4-12 | 45° | 90° | Cadillac 452 : deux huit-en-ligne à 45° sur un vilebrequin |

Ce qui est supposé :
- les numéros alternent d'une rangée à l'autre le long du vilebrequin (zigzag), et ceux d'un W vont de la culasse gauche à la droite, comme le SSP 248 le fait pour le W12 ; aucune source ne le dit pour le VR6 ni pour le W16. Avec cette numérotation, les deux cylindres de chaque manivelle du W16 allument à 90° l'un de l'autre, l'angle des culasses : des manetons communs, ce qui la rend plausible ;
- le V16 : l'ordre de la Cadillac n'a pas été trouvé. Chaque rangée y prend celui d'un huit-en-ligne (1-6-2-5-8-3-7-4), la droite 45° après la gauche. La Cizeta V16T, deux V8 à plat de 90° dans un bloc, ferait souffler chaque culasse par paires ; elle n'est pas modélisée ;
- le V14 : aucune voiture de série n'en a eu. Le seul V14 trouvé est un diesel marin ou de centrale (MAN 14V32/44CR, carter en V de 45°, source de seconde main), dont l'ordre n'est pas publié. Sept manetons sont pris en étoile, à 720/7 degrés d'allumage, et l'ordre de la rangée gauche est celui qui annule le mieux les couples de basculement Σ xᵢ·exp(j·k·φᵢ) pour k = 1 et 2 (xᵢ la place du maneton, φᵢ son angle), parmi les 720 ordres possibles : 1-2-4-6-7-5-3, M₁ = 0,27 et M₂ = 1,01 (en r·m·pas), contre 4,48 et 3,59 pour 1-2-3-4-5-6-7.

### Ce que l'on mesure

Ordres de l'arbre en régime tenu (`tools/analyze_orders.py`, dB sous le plus fort, même cylindrée, deux lignes sauf le VR6) :

| | Rang dominant | Demi-ordres |
|---|---|---|
| VR6, 4000 tr/min | 3 (0) | 5/2 à −25, 7/2 à −27, 11/2 à −28 |
| Six en ligne, mêmes cotes | 3 (0) | 5/2 à −33, 7/2 à −38, 11/2 à −37 |
| W16, 3000 tr/min | 5/2 (0), 8 à −3,6 | moyenne −13,6 |
| V16 | 4 (0), 8 à −4,8 | moyenne −25,5 |
| W8 | 4 (0) | moyenne −24,9 |
| V8 à plat | 4 (0) | moyenne −32,8 |
| W12 | 3 (−1,8) | moyenne −26,3 |
| V12 | 3 (−2,0) | moyenne −32,2 |
| V14 à 45° | 7 (0) | moyenne −28,4 |

- Le VR6 tient le rang 3 d'un six, mais ses rangées allument trois par trois (1, 5, 3 puis 6, 2, 4) et la rangée lointaine a son conduit plus long : ses demi-ordres montent de 8 à 11 dB face au six en ligne.
- Le W16 et le W8 font entendre chaque culasse à son rythme irrégulier : des demi-ordres 8 à 12 dB plus forts qu'un V de même nombre. Bugatti décrit un moteur « équilibré à faible charge, qui devient un fauve qui gronde » ; aucune analyse publiée en ordres de l'arbre n'a été trouvée pour le confirmer.
- Le W12 sonne comme un V12 : même rythme par culasse.
- Sur le V14, un test (`architecture_test.cpp`) isole les instants : forces et conduits égaux, le rang 3,5 est 9,7 dB plus fort qu'avec des intervalles égaux.

Les préréglages, face aux chiffres publiés ; rien n'y est réglé pour coller :

| | Couple simulé | Publié | Puissance simulée | Publiée | 0-100 simulé | Publié |
|---|---|---|---|---|---|---|
| VR6 2.8 (Golf III) | 233 Nm à 3050 | 235 Nm à 4200 | 110 kW à 5650 | 128 kW à 5800 | 9,1 s | 7,8 s |
| W12 biturbo (Continental GT 2003) | 778 Nm | 650 Nm de 1600 à 6100 | 406 kW à 5950 | 412 kW à 6100 | 5,4 s | 4,8 s |
| W16 (Veyron 16.4) | 1306 Nm | 1250 Nm | 671 kW à 5850 | 736 kW à 6000 | 3,6 s | 2,5 s |
| V16 (Cadillac 452, 1930) | 456 Nm à 1950 | 367 à 432 Nm | 138 kW à 3600 | 123 à 138 kW | 12,4 s | — |

- Le VR6 respire moins bien que le vrai, avec ses deux soupapes par cylindre (`camshaft: sohc`, le 12 soupapes).
- Le W12 et le W16 ont deux turbos en parallèle, un par culasse (biturbo) ; la Veyron en a quatre, deux par culasse, que le modèle réunit en deux. Le couple et la puissance sont des équilibres, les mêmes qu'avec un turbo ; le 0 à 100 km/h, lui, gagne 0,2 s (3,8 s avec un seul turbo sur le W16).
- La Cadillac comprimait à 5,35 (Old Cars Weekly). La plage du taux descend donc à 4:1 (intégration), et le préréglage prend ce taux : à 10,5, celui du socle, elle faisait 578 Nm et 179 kW, ceux d'un moteur moderne de même cylindrée. Le couple reste 6 % au-dessus du haut de la fourchette publiée.
- Sources des préréglages : auto-motor-und-sport et auto-data pour la Golf VR6 (rapports 3,30, 1,94, 1,31, 1,03, 0,84, pont 3,68, 1285 kg) ; supercars.net (ZF 6HP26 de 4,17 à 0,69, pont 3,52, 2385 kg) et australiancar.reviews (0,7 bar) pour la Continental GT ; Bugatti, auto-motor-und-sport (rapports de la Super Sport) et conceptcarz (environ 18 psi) pour la Veyron ; son pont publié (3,64) donnerait 306 km/h au rupteur en septième, loin des 407 km/h : il est laissé au calcul de la boîte ; Wikipedia et Old Cars Weekly pour la Cadillac (3 × 4 pouces, pont 4,39, de 2400 à 3000 kg).
- Les régimes maximaux du VR6 (6500), du W12 (6500), du W16 (6400) et de la Cadillac (4000, la puissance maximale tombant à 3400) sont supposés. À 3800, les modes de passage automatiques de `shift_modes_test.cpp` ne tenaient plus leur hystérésis sur cette boîte à trois rapports.

### Seize cylindres

`kMaxCylinders` passe de 12 à 16 ; les rotors restent bornés à six (`kMaxRotors`). Le WASM atteint 1 255 492 octets au lieu de 1 249 204, soit 6 ko de plus sur 4 Mo fixes. Le rendu de seize cylindres n'alloue pas (test) et calcule 4,1 s de son en 0,4 à 0,7 s en natif. Le gaz à l'écran prend 3,9 ms par image sur le W16, 3,7 sur le V16, 3,4 sur un V12, mesurés sous la charge d'autres compilations ; sur une machine saturée, 6,8, 8,3 et 4,3 ms : au-delà du budget, la qualité du gaz baisse d'elle-même. La cylindrée du site monte à 8 L : le W16 fait 7993 cm³.

### Limites

- La culasse d'un VR ou d'un W est dessinée large, sur ses deux rangées, mais les soupapes suivent l'axe de chaque cylindre et les arbres à cames celui de la culasse : sans les linguets qui les relient, le dessin n'est qu'approché. Le fond plat de la culasse et les pistons à tête inclinée ne sont pas dessinés.
- Le frottement ne dépend pas de l'architecture : les sept paliers d'un VR6 coûtent autant que les quatre d'un V6.
- Une ligne par culasse : les quatre turbos d'une Veyron, deux par culasse, chacun sur quatre cylindres, ne sont pas modélisés.
- L'écoute reste à faire, en particulier du W16 et du VR6 face à de vrais enregistrements.

## La traînée et l'appui réglables

`CarConfig::dragArea` (Cx fois la surface frontale, m²) et `downforceArea` (l'appui, m²) remplacent ceux de la carrosserie ; 0, le défaut, les garde, et rien ne change au bit près. Les deux modèles de conduite les lisent par `dragAreaOf` et `downforceAreaOf`. La brique véhicule partage l'appui entre les essieux comme les ailerons de la carrosserie si elle en a, sinon comme le poids. Clés `dragArea` et `downforceArea` d'un préréglage, `--drag-area` et `--downforce-area` en ligne de commande, deux réglages du volet de la voiture sur le site.

Le préréglage `sedan_record` s'en sert : la berline des années 90 refaite pour la ligne droite. **Tout y est un choix plausible**, aucune voiture réelle n'en a donné les chiffres : V8 biturbo de 7,0 l à l'E85, 2,4 bar, 2271 N·m à 4350 tr/min et 1656 kW à 7400, séquentielle à six rapports, quatre roues motrices, 1500 kg, `dragArea` 0,46 m² (un Cx de 0,24 sur 1,9 m²), `downforceArea` 0,30 m². Mesuré sur la brique véhicule, à plat, pleins gaz depuis l'arrêt :

| Ce qui change | 400 km/h | 500 km/h | Après 70 s |
|---|---|---|---|
| le préréglage | 14,3 s, 795 m | 26,9 s, 2431 m | 520 km/h |
| `dragArea` 0,43 | 14,2 s, 785 m | 25,5 s, 2246 m | 525 km/h |
| 1650 kg | 15,3 s, 863 m | 30,6 s, 2849 m | 515 km/h |
| roues arrière motrices | 19,9 s, 1114 m | 32,8 s, 2771 m | 516 km/h |

Elle s'arrête de sa pointe en 10,1 s et 691 m. Avec la traînée et l'absence d'appui de la berline de série, le même moteur ne passe pas 500 km/h en 30 s (`tests/aero_test.cpp`). À l'E85 d'été, elle démarre à 15 °C et pas par −20 °C.

**Limites.** La portance ne dépend ni de l'assiette ni de la garde au sol ; les pneus n'ont ni limite de vitesse ni échauffement : aucun pneu de route n'est fait pour 500 km/h. Le son de ce moteur n'a pas été jugé à l'écoute.

## L'air ambiant

Deux réglages, la température de l'air (`ambientC`, −30 à 50 °C) et l'altitude (`altitudeM`, 0 à 4500 m), donnent l'air du
jour : `ambientAirOf` (`core/include/revforge/atmosphere.hpp`), recopié pour le gaz à l'écran par `web/src/lib/atmosphere.ts`.

### Le calcul

- Pression de l'atmosphère type (ISA, OACI), dans la troposphère : p = 101 325·(1 − 2,25577·10⁻⁵·h)^5,25588. 89 875 Pa à
  1000 m, 79 495 à 2000 m, 70 109 à 3000 m, 57 728 à 4500 m, à moins de 1 Pa de la table publiée. La température n'y suit
  pas le gradient de 6,5 K/km : on règle celle du jour à part.
- Température dans le kelvin du modèle : T = 293 + (θ − 20). Tous les calculs du moteur supposaient 293 K à 20 °C ; l'écart
  de 0,15 K avec 293,15 change la masse volumique de 0,05 %.
- Gaz parfait, ρ = p/(R·T) avec R = 287 ; vitesse du son c = 343·√(T/293), soit 312 m/s à −30 °C et 360 à 50 °C (331,3 et
  343,2 publiés à 0 et 20 °C).
- Absorption de l'ISO 9613-1 (`airAbsorptionDbPerM`, déjà là) à la température et à la pression du jour, et à une humidité
  relative de référence de **50 %**, celle des mesures de passage : l'humidité n'est pas un réglage. Le test la confronte
  aussi au tableau 2 de l'ISO 9613-2 à 15 °C (20, 50 et 80 %) et à 30 °C.

**Dans l'air de référence, 20 °C et 0 m, rien ne change, au bit près.** Chaque usage reçoit sa constante d'avant, pas un
rapport qui arrondirait autrement : p vaut exactement 101 325 (1^5,25588 = 1 dans `portable::pow`), T exactement 293, et
δ = p/p₀, θ = T/T₀, σ = δ/θ et √θ valent exactement 1. Les constantes qui différaient restent les leurs : 1,2 kg/m³ pour la
traînée, 1,204 pour le son, 343 et 340 m/s. En dehors de la référence, chacune devient constante × σ (ou × √θ, × δ) : le calcul
physique, qui redonne la constante à 20 °C et 0 m. Les quatre empreintes `altitude_*` et `ambient_*` protègent le reste.

### Ce qui se dimensionne une fois pour toutes

Le turbo, le compresseur, la boîte et son pont, la capacité de l'embrayage, le convertisseur et la carte de passage sont des
pièces et un étalonnage : ils sont calculés sur le même montage ramené à l'air de référence (`withReferenceAir`). Monter à
3000 m ne change ni le diamètre de la roue, ni l'inertie de l'arbre, ni les rapports.

### Le remplissage

Le couple indiqué suit l'air piégé ; les frottements restent (C_frein = (C + f)·s − f). L'air piégé est réchauffé par les
parois du conduit et de la chambre avant la fermeture de l'admission :

  T_piégé = T_air + ε·(T_paroi − T_air), s = (p / p_réf)·T_piégé(T_réf)/T_piégé(T_air)

avec les parois à l'eau du moteur chaud, 90 °C (`kWarmWallK`, à lire chez le sujet « thermique »). Un air plus chaud reçoit
moins des parois : c'est ce qui fait suivre au remplissage T^−0,5 plutôt que T^−1, comme le mesurent les essais (Taylor) et
comme le corrige SAE J1349. ε = 0,45 est choisi pour que l'exposant local vaille 0,5 à 20 °C ; l'air y gagne 31 K, l'ordre de
l'échauffement de la charge par les parois et les gaz résiduels (supposé). Un filtre sous le capot ajoute son échauffement à
l'air de n'importe quel jour.

- **Turbo** (`turboAmbientChargeShare`) : la soupape à ressort tient une pression **relative**, puisque l'autre face de sa
  membrane voit l'atmosphère. En altitude, la charge vaut donc l'atmosphère plus cette pression ; le rapport de pression
  monte, l'air sort du compresseur plus chaud, et l'échangeur le rend à l'air du jour.
- **Compresseur** (`superchargerAmbientChargeShare`) : il déplace un volume ; en altitude, la même vitesse donne moins de
  masse, donc moins de pression relative, et l'air piégé se calcule de même.
- **Carburateur** : ses gicleurs, choisis dans l'air de référence, débitent en √(ρ_carburant·Δp) et l'air en √(ρ_air·Δp) :
  le mélange s'enrichit en 1/√σ, ×1,20 à 3000 m. Le couple perd en plus ce que coûte ce mélange trop riche
  (`torqueOfRichness`), et la consommation le paie. Sa perte de charge se compte en part de l'atmosphère du jour.
- **Diesel** : traité comme le reste, couple en proportion de l'air (limite de fumée). Une pompe mécanique sans correcteur
  altimétrique fumerait plutôt que de perdre ce couple : non modélisé.

Face à SAE J1349 (2004, allumage commandé : CF = 1,18·(99/p)·√((T+273)/298) − 0,18), couple maximal rapporté à 20 °C et 0 m :

| | 1000 m | 2000 m | 3000 m | −30 °C | 0 °C | 35 °C | 50 °C |
|---|---|---|---|---|---|---|---|
| SAE J1349 | 0,869 | 0,754 | 0,654 | 1,119 | 1,043 | 0,971 | 0,944 |
| 2.0 atmosphérique (`hot_hatch_na`) | 0,868 | 0,749 | 0,642 | 1,108 | 1,041 | 0,971 | 0,943 |
| sa puissance | 0,854 | 0,724 | 0,607 | 1,120 | 1,045 | 0,968 | 0,938 |
| 2.0 turbo (`hot_hatch_turbo`) | 0,943 | 0,891 | 0,843 | 1,106 | 1,040 | 0,972 | 0,945 |
| V8 à compresseur (`v8_supercharged`) | 0,903 | 0,793 | 0,692 | 1,110 | 1,042 | 0,970 | 0,942 |

L'atmosphérique colle à J1349 à 1000 et 2000 m ; à 3000 m, hors du domaine de la norme (environ 90 à 105 kPa), les frottements
pèsent davantage que ses 15 % fixes, surtout en haut du compte-tours, d'où une puissance qui baisse plus que le couple. Le
turbo perd deux fois moins : la pression relative revient.

### Le turbo en altitude

À 4000 tr/min, pleine charge, 2.0 turbo à 1,3 bar : rapport de pression 2,33 au niveau de la mer, 2,49 à 1000 m, 2,69 à
2000 m, 2,91 à 3000 m ; l'arbre passe de 160 700 à 168 500, 177 100 puis 186 400 tr/min. À 5500 tr/min et 3000 m, la roue est
à 99,8 % de sa vitesse limite (`tipLimit`) ; à 4500 m, le calculateur ouvre la soupape pour la protéger, et la pression
demandée n'est plus tenue (82 %). À 3000 m, la puissance maximale du diesel recule de 4150 à 3900 tr/min (83,0 kW au lieu de
113,5) ; elle reculait à 2800 tr/min tant que l'équilibre gardait la soupape fermée aux roues limites (voir « En altitude, la fiche »).

Le retard, régime tenu, de 20 % à 100 % de remplissage, jusqu'à 90 % de la pression demandée : 1,21 s au niveau de la mer,
1,41 s à 1000 m, 1,66 s à 2000 m, 1,96 s à 3000 m (à 2500 tr/min) ; 0,59, 0,67, 0,77 et 0,89 s à 4000 tr/min. En quatrième
depuis 1800 tr/min (`--scenario turbo`) : 2,21, 2,62, 3,12 et 3,72 s. L'arbre doit monter plus haut, et le moteur lui envoie
moins de gaz.

Une régulation électronique qui viserait la même pression **absolue** qu'au niveau de la mer (sujet « pression », qui lit
`TurboSpec::ambientPa`) demanderait plus encore : rapport 3,38 à 3000 m et 4000 tr/min, la roue à sa limite dès 2000 m en haut
du compte-tours et dès 3000 m à 4000 tr/min, et un retard de 2,17 s au lieu de 1,96 à 2500 tr/min. Ces chiffres sont calculés
en remplaçant `targetBar` par la pression absolue moins l'atmosphère du jour : la fiche le fait maintenant (`fullLoadTurboSteady`).

### La route et la consommation

La traînée suit σ, celle d'une remorque aussi : à 130 km/h, 715 N au niveau de la mer, 597 N à 2000 m, 547 N à 3000 m. Le
pompage derrière un papillon fermé et le frein moteur suivent δ : le collecteur se vide sous l'atmosphère du jour. Le
démarreur lance plus facilement : chaque compression part d'une atmosphère plus basse (creux de 175 à 195 tr/min sur le
diesel à 3000 m).

| | 0-100 km/h | V max | WLTC | 90 km/h |
|---|---|---|---|---|
| 2.0 atmosphérique, 0 / 1000 / 2000 / 3000 m | 8,72 / 9,62 / 10,35 / 11,87 s | 224,5 / 220,5 / 216,5 / 212,0 km/h | | |
| 2.0 turbo, 0 / 1000 / 2000 / 3000 m | 6,86 / 7,38 / 7,96 / 8,65 s | 260,5 / 264,5 / 268,5 / 260,0 km/h | | |
| Citadine 1.4, 0 m / 2000 m | | | 6,76 / 6,13 L/100 km | 5,57 / 4,84 L/100 km |
| Citadine 1.4, −10 °C / 40 °C | | | 6,98 / 6,63 L/100 km | 5,84 / 5,42 L/100 km |
| Électrique à 130 km/h, 0 m / 2000 m / −10 °C / 40 °C | | 208 km/h partout (régime du moteur) | | 26,0 / 22,1 / 28,1 / 24,9 kWh/100 km |

Le turbo va plus vite en haut à 2000 m qu'au niveau de la mer : il perd 13 % de puissance, l'air 22 % de traînée. Par grand
froid, l'atmosphérique gagne 12 % de puissance mais perd en vitesse de pointe : la traînée a gagné 21 %. Le départ à froid du
moteur lui-même (sujet « thermique ») n'est pas compté ici : à −10 °C, seuls l'air et la traînée changent.

### Le son

- **Propagation** : la vitesse du son fait les retards jusqu'à l'oreille, la bouche du tube (ka), la diffraction par la
  caisse, l'effet du jet, les modes de l'habitacle et la réponse de l'admission. À 30 m, le son arrive 1,098 fois plus tard
  à −30 °C.
- **Absorption** : celle de l'ISO 9613-1 du jour. À 8 kHz : 10,5 dB/100 m à 20 °C, 14,8 à 0 °C, 1,2 à −30 °C (l'air très froid
  porte peu d'eau), 7,4 à 50 °C.
- **Rayonnement** : un débit rayonne en ρ·Q̇/4πr, une paroi en ρc·v. À même température, les deux valent σ ; d'une
  température du réglage à l'autre, ils ne diffèrent que de √θ, 0,4 dB au plus. Toutes les sources à 1 m sont donc
  multipliées par σ, une fois, avant le champ et l'habitacle ; les supports moteur, qui ne passent pas par l'air, non. À
  3000 m, le niveau estimé baisse de 3,2 dB (66,4 → 63,2 dB(A) au régime d'essai) ; `toneGain` en rend une partie à la sortie.
- **Accords** : les cornets, coupés dans l'air de référence, résonnent plus haut dans l'air chaud ; leur gain de remplissage
  se décale avec. L'indice de Mach des soupapes d'un simple arbre se compte avec la vitesse du son du jour.
- **Ce qui ne change pas** : la ligne d'échappement (`ExhaustLine`) garde son gaz chaud (500 m/s, 0,6 kg/m³) : sa
  température vient de la combustion, pas de l'air du jour.

L'écoute reste à faire : un rendu à 3000 m doit sonner comme le même moteur, un peu plus doux et plus lent à prendre ses tours,
pas comme un autre moteur.

### Le gaz à l'écran

`GasNetwork` s'ouvre sur l'air du jour (`pAtm`, `tAmb`) : la ligne débouche à cette pression, l'admission avale cet air, la
soupape du turbo tient sa pression au-dessus de lui, et le panache monte selon l'écart à sa température. Les jauges de
suralimentation (`rf_turbo_*`) se lisent au-dessus de l'atmosphère du jour, comme un vrai manomètre. Le volet de la voiture
affiche la pression, la masse volumique et la vitesse du son qui en découlent.

### Limites et valeurs supposées

- ε = 0,45 (réchauffement par les parois) est calé sur l'exposant de J1349 à 20 °C, pas mesuré sur ce moteur.
- L'humidité reste à 50 % : elle ne change ni la masse volumique (air sec) ni le remplissage, seulement l'absorption.
- La perte d'un filtre suit ṁ² sans la masse volumique : en altitude, elle baisse comme σ² au lieu de σ.
- Le carburateur soufflé par un turbo prend σ de l'air du jour, sans la pression de charge.
- Les niveaux supposés du sifflement d'un compresseur et des bruits aérodynamiques suivent σ comme le reste, sans mesure.
- Ni le refroidissement du moteur, ni la détonation, ni le calculateur ne lisent encore l'air du jour : sujets « thermique »,
  « combustion », « calculateur », « pression ». Ils trouvent ici `ambientAirOf`, `trappedAirK` et `TurboSpec::ambientPa`.

## La thermique

Les températures du moteur viennent d'un réseau de quatre capacités (`ThermalNetwork`, `core/src/thermal.cpp`), qu'intègre `DrivingModel` toutes les 10 ms : le métal (culasse, chemises, haut du bloc), l'eau côté moteur, l'eau du radiateur, et l'huile avec ce qu'elle mouille (vilebrequin, bielles, carter, bas du bloc). Un échangeur eau-huile relie l'huile à l'eau (finitions).

```
C_m dT_m/dt = Q_parois + (1 − a)·P_f − G_me·(T_m − T_e) − G_mh·(T_m − T_h) − G_ma·(T_m − T_air)
C_e dT_e/dt = G_me·(T_m − T_e) − ṁc·(T_e − T_r) + Q_eh
C_r dT_r/dt = ṁc·(T_e − T_r) − Q_radiateur
C_h dT_h/dt = a·P_f + G_mh·(T_m − T_h) − G_ha·(T_h − T_air) − Q_eh
```

- **Chaleur aux parois.** Q_parois = s·P_carburant, avec s = 0,28·(φ/0,25)^−0,25·(T_g − T_m)/(T_g − 100 °C), où φ est le débit de carburant rapporté à celui de la puissance maximale. La loi d'échelle est celle de Taylor et Toong (Nu ∝ Re^0,75, donc Q ∝ ṁ^0,75) ; le niveau est calé sur le bilan d'énergie de Heywood (*Internal Combustion Engine Fundamentals*, 17 à 26 % à l'eau à pleine charge sur un moteur à essence, de mémoire). s vaut 0,20 à pleine charge et jusqu'à 0,5 au ralenti ; une paroi froide reçoit un peu plus (gaz à 1100 °C en moyenne, supposé). L'énergie du carburant vient de la même fonction pure que le compteur (`ConsumptionModel::fuelGps`), pas du compteur ; l'enrichissement à froid, qui ne brûle pas, ne chauffe rien.
- **Frottements.** P_f = couple de frottement × ω : a = 45 % à l'huile (paliers, distribution, pompe, environ la part de ces termes chez Patton et al.), le reste aux chemises.
- **Calorstat à cire.** Il commence à s'ouvrir à 87 °C (l'une des trois valeurs courantes : 82, 87, 92 °C) et il lui faut 8 K pour s'ouvrir en grand, comme celui du Land Rover Freelander 2 (83 à 91 °C, manuel d'atelier, vu cité). Le jeu de la cire le referme 2 K plus bas : c'est l'hystérésis (supposée). L'orifice de purge laisse passer 0,5 % du débit (supposé). La pompe débite 0,25 L/s par litre de cylindrée et par 1000 tr/min (supposé : environ 2 L/s à 6000 tr/min sur un 1,4 L).
- **Radiateur.** ε-NTU, courants croisés, les deux fluides non brassés : ε = 1 − exp(NTU^0,22/C_r·(exp(−C_r·NTU^0,78) − 1)). L'air traverse le faisceau à 30 % de la vitesse de la voiture, plus 3 m/s au ventilateur et 0,3 m/s de tirage naturel (supposés) ; UA ∝ ṁ_air^0,6 (ailettes à persiennes). Il est dimensionné comme un motoriste le ferait pour son cas le plus dur, ici supposé : 60 % de l'énergie maximale du carburant à 50 km/h, 40 °C dehors, eau à 110 °C en entrée, ε = 0,6. Le ventilateur suit un thermocontact au bas du radiateur : 95 °C en marche, 84 °C à l'arrêt (VW T3, contact simple, catalogue Mecatechnic).
- **Masses.** Supposées, par litre de cylindrée : 30 kg de métal à 600 J/(kg·K) côté eau, 15 kg à 500 J/(kg·K) côté huile ; 1,2 L + 1 L/L d'eau dans le moteur, 1 L + 0,6 L/L dans le radiateur (eau glycolée, 3,64 kJ/(L·K)) ; 2,5 L + 0,8 L/L d'huile. L'eau ne dépasse pas 129 °C : elle bout sous le bouchon, et le réseau ne suit plus.
- **Échangeur eau-huile** (finitions). Un échangeur à plaques sur le petit circuit d'eau, traversé calorstat fermé, comme sur la plupart des moteurs de série depuis les années 1990 : Q_eh = ε·C_min·(T_h − T_e), à contre-courant, ε = (1 − e^(−NTU·(1 − C_r)))/(1 − C_r·e^(−NTU·(1 − C_r))). Côté huile, la pompe volumétrique : 0,12 L/s par litre de cylindrée et par 1000 tr/min, jusqu'à son clapet de décharge vers 3000 tr/min (1,7 kJ/(L·K)) ; côté eau, 15 % du débit de la pompe à eau ; UA = 150 W/K par litre, tenue fixe, l'huile restant laminaire entre les plaques. Tout cela est supposé, de l'ordre d'un échangeur de 6 à 12 plaques (2 à 4 kW pour 20 à 30 K d'écart). Sans lui, l'huile finissait le WLTC entre 111 et 126 °C et tenait 130 °C à 130 km/h sur la citadine ; un carter mesure 90 à 110 °C sur route. Avec lui, voir le tableau plus bas. Au départ à froid, l'eau, qui chauffe plus vite, réchauffe l'huile par lui : la citadine atteint 80 °C d'huile en 354 s sur le WLTC, contre 371 s.

### L'huile et les frottements

**Viscosité, loi de Vogel.** μ = a·exp(b/(T + c)), a = 3,477·10⁻⁵ Pa·s, b = 1345,6 K, c = 144,9 °C, ajustée exactement sur trois points de la fiche d'une 5W-30 synthétique (Motorcraft, « Product typicals », lue) : 60 mm²/s à 40 °C, 10,5 mm²/s à 100 °C, 4250 mPa·s à −30 °C (viscosité au démarreur), densité 0,853 et dilatation de 6,5·10⁻⁴/K. À 20 °C, elle est 14 fois plus épaisse qu'à 100 °C ; une revue italienne citée parle de « jusqu'à 15 fois ».

**Frottements hydrodynamiques.** Ceux du modèle de Patton, Nitschke et Heywood (SAE 890836) : paliers 3,03·10⁻⁴·N·D³·L·n_b/(B²·S·n_c) et jupes 294·v̄_p/B, en kPa, mm, tr/min et m/s, avec des paliers de 0,67 × 0,25 alésage (ligne) et 0,56 × 0,22 alésage (bielles). Ces coefficients sont ceux que reproduisent les travaux qui en partent, pas relus dans l'article. Vérification : Petroff (couple = π·μ·ω·D³·L/(4c), jeu radial de 1 ‰ du rayon, huile à 100 °C) donne 5,7 kPa pour les paliers de la citadine à 2000 tr/min, la formule 5,9 kPa. Ils sont proportionnels au régime. Un deux-temps n'a que les jupes : son vilebrequin tourne sur des roulements.

**Mise à l'échelle.** Comme Sandoval et Heywood (SAE 2003-01-0725), les termes hydrodynamiques suivent la viscosité : ici (μ/μ₁₀₀)^0,5. L'exposant est cité de mémoire ; leur résumé, lu, dit que l'huile froide donne « environ deux fois » les frottements du moteur chaud. Ici : 1,57 fois à 20 °C et 2000 tr/min, 2,15 fois à 0 °C (`frictionFactor`). Finitions : au-delà de 100 °C, le même rapport retire des frottements, 10 % de leur part hydrodynamique à 110 °C, 26 % à 130 °C (`coldViscosityExcess`, négatif). Le glissement vers le régime mixte (Stribeck), qui en rendrait une part sur une huile très fluide, n'est pas modélisé.

### Ce que change l'écart à la référence

Finitions : le réseau agit toujours, parti chaud (`startTemp: warm` : eau à 90 °C, huile à 100 °C, métal à 95 °C) ou froid (`--start cold` : tout à l'air ambiant). Chaque effet passe par l'écart de l'eau ou de l'huile à la référence chaude, `kWarmCoolantC` et `kWarmOilC`, et vaut exactement zéro quand elle est atteinte :

- **Frottements.** L'huile ajoute ses frottements hydrodynamiques au couple, ou en retire au-delà de 100 °C, au lancement et moteur calé compris : froide, le démarreur tourne moins vite et le moteur cale plus facilement. La combustion, elle, reste celle du moteur chaud.
- **Ralenti visé.** Le calculateur de la Saab 9-5 (Trionic, manuel d'atelier en ligne, lu) vise 1200 tr/min à −30 °C d'eau et 825 tr/min une fois chaud : +45 % à −30 °C, en ligne droite jusqu'à 70 °C (fin supposée), donc +23 % à 20 °C. Un carburateur fait la même chose par sa came de ralenti accéléré.
- **Enrichissement.** Le carburant qui reste liquide sur les parois froides et repart imbrûlé. Supposé : λ ≈ 0,87 à 20 °C d'eau avec un calculateur, 0,77 avec un starter, qui n'a pas de sonde, en ligne droite jusqu'à 70 °C. Il se paie à la consommation, sans couple ni chaleur. Rien sur un diesel, qui n'a ni papillon ni starter.
- **Film de carburant.** L'injection indirecte et le carburateur lisent l'eau du réseau (`portFilmParameters`, `coldFilmShare`) : froide, le film grossit et appauvrit la reprise ; le calculateur ne compense que celui d'un moteur à 90 °C.
- **Air piégé.** La paroi qui réchauffe la charge est le conduit d'admission, dans la culasse, refroidi par l'eau : `T_piégé = T_air + 0,45·(T_paroi − T_air)`, `T_paroi = 363 K + (T_eau − 90 °C)` (`trappedAirK`, atmosphère). L'intégration lisait le métal du réseau, de 5 à 15 K plus chaud que l'eau sous charge : moteur chaud, il aurait retiré 1 à 2 % de couple à la référence elle-même.
- **Cliquetis.** La carte est tabulée à 90 °C et à 20 °C d'eau, et le modèle de conduite y lit l'eau du réseau (« La combustion »).
- **Ralenti accéléré.** Tant que l'eau n'a pas atteint 70 °C, la vanne de ralenti a l'autorité du démarrage (0,8 du remplissage), ensuite 0,45, comme moteur chaud : c'est l'eau que lit le calculateur.

**Parti chaud.** Le moteur s'équilibre près de la référence : l'eau vers 86 à 90 °C (le calorstat), l'huile vers 95 à 102 °C (l'échangeur). La consommation reste à moins de 0,5 % de celle d'avant, quand le réseau ne faisait que les jauges (`--fuel 1`, intégration puis finitions ; sur les deux suralimentés, l'air-air ε-NTU y est compris) :

| Préréglage | WLTC | 90 km/h | 130 km/h | Huile, fin du WLTC | Huile à 90 et 130 km/h |
|---|---|---|---|---|---|
| `city_14` | +0,15 % | +0,12 % | −0,54 % | 116,8 → 100,7 °C | 111,0 → 98,2 ; 129,9 → 108,8 °C |
| `hot_hatch_turbo` | +0,09 % | +0,09 % | −0,15 % | 113,8 → 97,9 °C | 115,4 → 98,8 ; 125,4 → 104,2 °C |
| `v8_cross_plane` | +0,33 % | +0,34 % | +0,10 % | 110,9 → 95,2 °C | 112,7 → 95,4 ; 118,9 → 98,2 °C |
| `diesel_four` | +0,14 % | +0,26 % | −0,15 % | 115,5 → 98,8 °C | 109,8 → 96,4 ; 127,8 → 105,4 °C |
| `carb_twin_cam` | +0,20 % | | | 116,0 → 99,7 °C | |
| `v16_cadillac` | +0,12 % | | | 125,8 → 100,7 °C | |

À 130 km/h, la citadine dépense 0,54 % de moins : son huile, à 109 °C, freine moins. Un test compare dix minutes de ville au même moteur tenu à la référence (`holdThermalReference`) : +0,01 %. Au ralenti par 45 °C, l'eau tient vers 96 à 98 °C, le ventilateur tournant une à une minute et demie par demi-heure, et l'huile reste vers 100 °C : rien ne surchauffe tant que le ventilateur marche. La fiche (0 à 100 km/h, vitesse de pointe) se mesure moteur chaud, même après un départ à froid.

**Le son.** Rien n'a été ajouté au son : il suit le régime et la charge réels. Parti chaud, le couple ne change que de quelques dixièmes de pour cent : le niveau des rendus bouge de 0,5 dB au plus, mais le régime se décale d'un rien et l'onde se déphase (60 empreintes changent, expliquées dans `CMakeLists.txt`). Le ralenti part plus haut et redescend à mesure que l'eau chauffe, en une dizaine de minutes au ralenti par 20 °C, en quatre minutes et demie sur le WLTC. Par −10 °C, le ralenti du V8 respire davantage : son niveau varie de 2,4 dB (écart type sur 50 ms) contre 1,3 dB à chaud, la régulation ouvrant plus pour tenir des frottements presque doubles. L'écoute reste à faire.

**Sur l'électrique, rien de tout cela** : pas de réseau, pas de jauge, et les fonctions renvoient l'air ambiant ou zéro.

### Face aux chiffres publiés

Mesuré avec `revforge-render --out none --preset X --scenario wltc|idle --start cold|warm --fuel 1` (et `--seconds 589` pour la première phase), par 20 °C.

| Préréglage | Phase basse, chaud → froid (L/100 km) | WLTC complet, chaud → froid | Eau à 70 °C | Calorstat ouvert | Huile à 80 °C | Ralenti 15 min, chaud → froid (L/h) | Eau à 70 °C au ralenti |
|---|---|---|---|---|---|---|---|
| `city_14` | 8,72 → 9,75 (+12 %) | 6,77 → 6,90 (+3 g/km) | 270 s | 385 s | 354 s | 0,56 → 0,67 (+20 %) | 651 s |
| `hot_hatch_turbo` | 12,84 → 14,23 (+11 %) | 8,91 → 9,10 (+5 g/km) | 225 s | 301 s | 297 s | 0,84 → 1,00 (+19 %) | 604 s |
| `v8_cross_plane` | 24,08 → 26,97 (+12 %) | 13,95 → 14,33 (+10 g/km) | 290 s | 411 s | 370 s | 1,88 → 2,22 (+18 %) | 631 s |
| `diesel_four` | 8,61 → 9,20 (+7 %) | 7,59 → 7,67 (+2 g/km) | 292 s | 430 s | 376 s | 0,47 → 0,56 (+19 %) | 733 s |
| `carb_twin_cam` | 13,57 → 15,19 (+12 %) | 8,96 → 9,17 (+5 g/km) | 246 s | 346 s | 324 s | 0,87 → 1,06 (+21 %) | 594 s |

Sur `diesel_four`, le conducteur relance le moteur une fois pendant le WLTC, à chaud comme à froid (voir « La consommation »). Par −20 °C, la citadine au ralenti met 17 minutes à atteindre 70 °C d'eau, et dépense 48 % de plus que chaude.

| Mesure | Modèle | Publié | Source |
|---|---|---|---|
| Ralenti visé, eau à −30 °C | 1,45 fois le ralenti chaud | 1200 tr/min pour 825 | Saab 9-5, Trionic (lu) : le modèle est calé dessus |
| Ralenti à 20 °C, `city_14` | 985 tr/min pour 815 à chaud (1,21), 1105 juste après le démarrage | 1100 pour 950 à 20 °C (1,16) dans un exemple de réglage ; « de 1200 à 1800 » au démarrage | HP Academy, engineerfix.com (vus cités) |
| Durée du ralenti accéléré, au point mort par 20 °C | 9,5 à 12 min, le temps que l'eau atteigne 70 °C | « une à deux minutes » pour le pic ; chauffe du catalyseur pendant jusqu'à 5000 allumages, environ 2 min | engineerfix.com (vu cité), Saab WIS (lu) |
| Eau à 70 °C, WLTC froid | 3,8 à 4,9 min | la période froide des essais en conduite réelle (RDE) finit à 70 °C d'eau, et dure 5 min au plus | règlement (UE) 2017/1151 (vu cité) |
| Huile après l'eau | 4 à 5 K derrière l'eau pendant la mise en température du WLTC (l'échangeur la tire), puis au-dessus | « environ 10 °C de retard » sur un diesel de poids lourd | *Applied Sciences* 2020 (MDPI, vu cité) |
| Surcoût, première phase | +7 % (diesel) à +12 % (V8, carburateurs) sur 589 s | +20 % sur la phase froide de la FTP (505 s) face à la phase chaude, par 24 °C ; +40 à +80 % par −6,7 °C | Taylor et Stewart, SAE 2001-01-0221 (résumé lu) |
| Surcoût, WLTC complet | +2 à +10 g/km de CO₂ (+1 à +3 %) | +6,1 g/km en moyenne sur 20 voitures | Tsokolis et al., *Applied Energy* 2016, JRC102610 (résumé lu) |
| Frottements à froid | ×1,57 à 20 °C, ×2,15 à 0 °C, à 2000 tr/min | « environ deux fois » | Sandoval et Heywood, SAE 2003-01-0725 (résumé vu cité) |

« Lu » : la page ou le document lui-même. « Vu cité » : un extrait de recherche ou une reprise. Le ralenti accéléré du modèle dure plus que le pic que décrivent les conducteurs, qui est la chauffe du catalyseur : le modèle ne la simule pas, et garde le ralenti du calculateur selon l'eau, qui redescend avec elle.

### Ce qui manque

- **Le surcoût d'un départ à froid lit environ moitié moins que les chiffres publiés.** Le modèle ne compte que le moteur : ni l'huile de boîte et de pont, ni les pneus froids, ni la chauffe du catalyseur (allumage retardé vers 10° après le point mort haut chez Saab, pendant jusqu'à 5000 allumages), ni la combustion moins bonne sur des parois froides (de l'ordre de 1 à 2 %), ni le chauffage. Rien n'a été réglé pour rattraper cet écart.
- **Supposés** : la fin du ralenti accéléré et de l'enrichissement à 70 °C, l'enrichissement lui-même, les masses, les conductances, le cas de dimensionnement du radiateur, les vitesses d'air, la part des frottements qui va à l'huile, la température moyenne des gaz.
- **L'échangeur eau-huile est sur tous les moteurs**, la Cadillac de 1930 comprise, qui n'en avait pas : son huile, dans un grand carter refroidi par l'air, se trouverait plus chaude que ce que montre le réseau.
- **Le cliquetis en surchauffe.** La carte d'un moteur d'origine n'est pas calculée : au-delà de 94 à 100 °C d'eau selon le moteur, à pleine charge, il commencerait à cliqueter sur quelques cycles, et un vrai calculateur retarderait l'allumage. Le réseau n'y monte qu'au ralenti par grosse chaleur (97 °C) ou ventilateur en panne.
- **La surchauffe** : avec un ventilateur qui marche, le ralenti par 45 °C ne surchauffe pas (l'eau tient vers 97 °C) ; ni le condenseur de climatisation, ni l'air chaud qui revient sous le capot ne sont simulés. Ventilateur en panne, l'eau dépasse 115 °C (test). Au-delà de 129 °C, l'eau bout : ni perte de liquide, ni protection du calculateur.
- Le rotatif n'a que ses paliers dans les frottements hydrodynamiques (pas de jupes), au même quart de moins que ses frottements (supposé). Le gaz à l'écran et la chaleur de la page (`Motion.heat`) ne lisent pas ce réseau, et la vapeur d'un échappement froid n'est pas dessinée.

### Ce que lisent et exposent les autres sujets

Lu : la température ambiante (`EngineConfig::ambientC`, 20 °C par défaut). Exposé, en fonctions pures : `oilViscosityPaS`, `hydrodynamicNmPerRpm`, `coldFrictionNm`, `frictionFactor`, `coldIdleRise`, `coldEnrichment`, `wallHeatShare` ; et dans `DrivingModel::thermal()` : `coolantC`, `oilC`, `metalC`, avec `coldIdleRpm`, `coldEnrichment`, `coldFrictionNm` de ce qui agit. Exposés aussi : `counterFlowEffectiveness`, `ThermalNetwork::oilCoolerW`. Un effet branché sur ces températures passe, comme ici, par un écart à la référence chaude (`kWarmCoolantC`, `kWarmOilC`), exactement nul quand elle est atteinte : le réseau agit toujours (`thermalCoupled()`), sauf pendant un essai qui le tient à la référence (`holdThermalReference`).

## La combustion

Trois réglages du volet du moteur, section « Combustion » : le **taux de compression** (0 = celui d'origine), le **carburant** (SP95,
SP98, essence de course 102, E85, méthanol), et ce qui en découle, le **cliquetis**. Le code est dans `core/src/combustion.cpp`
(fonctions pures et `KnockMap`), `DrivingModel::stepKnock` (le capteur) et `core/src/knock_sound.cpp` (le son). Au défaut, rien de tout
cela ne s'exécute : `combustionStock` renvoie vrai, `fullLoadTorqueNm` garde son chemin d'origine, aucune carte de cliquetis n'est
construite, le son ne tire rien de plus, et les 29 empreintes restent au bit près.

### Le taux de compression

Le moteur d'aujourd'hui suppose 10,5:1 en atmosphérique, 9,5:1 suralimenté, 18:1 en diesel, 9,4 ou 8,5:1 sur un rotatif
(`stockCompressionRatio`, les valeurs du démarreur). Le réglage est borné à ce qui existe (`compressionRatioOf`) : un diesel ne descend
pas sous 14:1, le plus bas d'un diesel de série (Mazda Skyactiv-D), et un rotatif ne dépasse pas 11,9:1, le plus haut d'un rotatif de
série (Mazda 8C, 2023), faute de creux dans le rotor (supposé) ; l'essence va de 4 à 24, pour les moteurs d'avant-guerre (Ford A,
4,2:1 ; Cadillac V16, 5,35:1). Un deux-temps part de son taux géométrique, 7,5:1.

Le rendement indiqué suit le cycle air-carburant, puis ce que perdent les parois :

```
η(r) = η_ac(r) · (1 − k · (2 (r − 1) · B/S + 4))
η_ac = 1 − r^(1−γ)                                   Otto, γ = 1,3 (Heywood, ch. 5)
η_ac = 1 − r^(1−γ) · (β^γ − 1) / (γ (β − 1))         Diesel, rapport d'injection β = 2 (supposé)
```

Le second facteur est la surface de la chambre au point mort haut, rapportée à l'alésage : elle croît avec le taux, et la chaleur
perdue avec elle. k = 0,00533 met l'optimum à 17:1 sur un moteur carré, comme l'ont mesuré Caris et Nelson (1959, cité par Heywood).
De 10,5 à 12,5:1, le rendement gagne 2,5 % ; un diesel à 18:1 est déjà près de son optimum, et 16:1 ne lui coûte que 0,75 %, ce que
montrent les diesels récents descendus à 15,5 ou 16:1. Ces essais ont été faits à 2000 tr/min, sur un moteur de 86 mm : au-dessus de
9500 tr/min de zone rouge, un cycle dure cinq à dix fois moins, et ce qu'il laisse aux parois suit la loi de Woschni, donc
B^−1,2·C^0,8·N^−0,2 à forme et pression égales (`raceWallShare`, introduit progressivement de 9500 à 12 000). Sur un rotatif, le même calcul passe par sa chambre allongée
(`rotaryCycleEfficiency`, voir « Le moteur rotatif »).

Ce rapport `η(r)/η(r₀)` multiplie le travail des gaz, pas les frottements, dans `fullLoadTorqueNm` ; la consommation multiplie son
rendement par le même rapport, si bien que le carburant par kilogramme d'air ne change pas. Le taux change aussi le démarreur
(`compressionLoadNm` lit le taux réel) et la détente à l'ouverture de l'échappement : la pression d'Otto `p₄/p₁ = 1 + q/(c_v·T₁·r^(γ−1))`
baisse quand le taux monte, et la force des bouffées du son suit (`releasePressureShare`). La boîte reste celle du moteur d'origine,
comme pour le filtre à air : son pont ne bouge pas.

### Les carburants

| | PCI (MJ/kg) | Pouvoir comburivore | kg/L | RON / MON | Vaporisation (kJ/kg) | Énergie par kg d'air |
|---|---|---|---|---|---|---|
| SP95 (référence) | 42,9 | 14,7 | 0,745 | 95 / 85 | 350 | 2,92 MJ |
| SP98 | idem | idem | idem | 98 / 88 | idem | idem |
| Essence de course 102 | idem | idem | idem | 102 / 90 | idem | idem |
| E85 | 29,3 | 9,75 | 0,782 | 107 / 89 | 831 | 3,01 MJ (+3,0 %) |
| Méthanol | 19,9 | 6,47 | 0,792 | 109 / 89 | 1168 | 3,08 MJ (+5,4 %) |
| Gazole | 43,1 | 14,5 | 0,832 | — | 250 | — |

L'essence garde exactement les chiffres de la consommation d'origine. Le 98 et le 102 n'en diffèrent que par l'octane (EN 228 pour le
98 ; valeurs courantes, supposées, pour le 102). L'E85 n'est pas saisi : il est calculé à partir de 85 % d'éthanol en volume et de 15 %
d'hydrocarbures (Heywood, annexe D ; NIST pour les chaleurs de vaporisation à 25 °C), sauf ses indices d'octane, mesurés et non
mélangeables (valeurs courantes, à quelques points près). Les masses molaires et les températures d'ébullition donnent la tension de
vapeur par Clausius-Clapeyron.

La vaporisation refroidit la charge : `evaporationCoolingK` prend la chaleur latente de la part du carburant qui se vaporise aux dépens
de l'air, jusqu'à saturation de sa vapeur à la température atteinte. En injection indirecte et au carburateur, cette part vaut 0,15
(supposé : l'essentiel se vaporise sur la soupape et le conduit chauds) : 3,6 K pour l'essence, 12,7 K pour l'E85. Tout vaporisé dans
l'air à 320 K, l'E85 saturerait à 40 K et le méthanol à 49 K, bien avant les 84 et 182 K que sa chaleur latente permettrait. La charge
plus froide est plus dense, mais sa vapeur prend la place d'un peu d'air : `fuelTorqueShare` fait le produit de l'énergie par kilogramme
d'air et de cette densité, face à l'essence de référence, dans `fullLoadTorqueNm`. La consommation en litres suit la densité et le PCI de
chaque carburant.

Rien de cela ne s'applique au diesel : ni indice d'octane (il s'allume par compression, d'où l'absence du choix dans le volet), ni
cliquetis d'étincelle, ni refroidissement par vaporisation (le gazole est injecté vers le point mort haut, après la fermeture de
l'admission). Son taux, lui, compte : rendement, démarreur, et claquement. Ce dernier suit la part du carburant qui brûle d'un coup,
donc le délai d'auto-inflammation de Hardenberg et Hase (1979), calculé au point mort haut d'une compression polytropique (n = 1,35)
depuis 330 K et 1 atm : à 15:1, le délai s'allonge de 26 %, à 22:1 il raccourcit de 11 % (`dieselKnockScale`). La montée de pression, donc
le claquement (`kDieselKnock`) et le bruit de combustion du bloc (loi d'Anderton), suivent en proportion : +2 dB à 15:1, −1 dB à 22:1.

### Le cliquetis

**La chambre.** `endGasCycle` déroule une combustion à une zone, degré par degré, de la fermeture de l'admission (50° après le point
mort bas, le calage d'origine du son) à l'ouverture de l'échappement : bielle de 3,2 fois le rayon de manivelle, γ = 1,3, combustion
de Wiebe (a = 5, m = 2) sur 45° après un noyau de flamme de 0,35 ms, 95 % de l'énergie de l'air libérés, et les parois qui en reprennent
leur part pas à pas (voir « Le meilleur couple », plus bas). La charge arrive du collecteur, réchauffée par les parois (20 % de l'écart à l'eau plus 40 K, moins quand elle est
dense : h ∝ (ρv)^0,8), refroidie par la vaporisation, et mêlée à 4 % de gaz résiduels à 1000 K. Sa masse est celle que donne le
remplissage du modèle de couple (0,92 × la respiration), à la température qu'elle a vraiment. Ce cycle donne, à 3000 tr/min et pleine
charge, 60 bar au plus et 12 bar de pression moyenne indiquée sur un atmosphérique de 10,5:1 : l'ordre de grandeur des vrais.

**Le bout de chambre.** Les gaz frais sont comprimés par le piston puis par la combustion, à γ = 1,30 (pertes aux parois comprises) :
`T_u = T_FA · (p/p_FA)^((γ−1)/γ)`. Leur délai d'auto-inflammation est celui de Douaud et Eyzat (1978) :

```
τ = 17,68 · (ON/100)^3,402 · p^−1,7 · exp(3800/T)     ms, p en atm, T en K, ON l'indice d'octane recherche
I = ∫ dt / τ                                          Livengood et Wu, jusqu'à 90 % brûlé
```

Le cycle moyen cliquette si l'intégrale atteint 1 avant que la flamme n'ait brûlé 90 % du mélange.

**La carte.** Le calcul est trop lent pour chaque pas de 1 ms : `KnockMap` le fait une fois par réglage, sur 10 régimes et
15 avances, et le garde (`knockMapOf`, quatre moteurs à la fois, sans allocation). La pression n'y est pas tabulée : à température
égale, toute la trace de pression est proportionnelle à celle de la fermeture, et l'intégrale suit sa puissance 1,7. À une pression de
charge `k` fois celle de la pleine charge, la limite est l'avance où l'intégrale vaut `k^−1,7`. Le meilleur couple (MBT) est le sommet
du travail du cycle, ci-dessous.

**Le meilleur couple, et ce que coûte un écart.** Le cycle perd sa chaleur aux parois pas à pas, de l'étincelle à l'ouverture de
l'échappement, par la corrélation de Woschni (1967 ; Heywood, éq. 12.19) :

```
h = 3,26 · B^−0,2 · p^0,8 · T^−0,55 · w^0,8          W/m²K, B en m, p en kPa, T en K
w = 2,28 · v_p + 3,24·10⁻³ · (V_d·T₁ / (p₁·V₁)) · (p − p_entraîné)
dQ_parois = h · A · (T − T_paroi) · dt,  A = πB²/2 + πB·x,  T_paroi = T_eau + 60 K (supposé)
```

La combustion libère 95 % de l'énergie de l'air (Heywood, ch. 4 : 95 à 98 % de rendement de combustion, moins les imbrûlés des
interstices ; supposé), au lieu des 80 % nets d'avant, qui ramassaient parois et imbrûlés en un seul chiffre. La compression reste
adiabatique (la charge y est d'abord plus froide que les parois, puis plus chaude : un petit bilan, le même à toute avance). Un rotatif
prend le cylindre carré de sa chambre, faute de mieux pour l'aire de ses parois. Le **meilleur couple** de la carte est le sommet du
travail de ce cycle (`KnockMap::rowBest`, la parabole de `rowWork` par les trois points les plus hauts) ; la carte d'origine part de
celui du moteur d'origine. Ce sommet tombe de lui-même là où le dit Heywood (la moitié du mélange brûlée 8 à 10° après le point mort
haut) : 11 à 12° à 1500 tr/min, 7 à 8° à 3000, 5° à 6000, plus tard à bas régime, où les parois ont le temps de prendre leur chaleur.
Sans les parois, il tombait au point mort haut, 9° plus tôt que le critère d'avant.

| Retard face au meilleur couple | 5° | 10° | 20° | 25° |
|---|---|---|---|---|
| Le cycle (atmosphériques et turbos à 9,5-10,5:1, 1500 à 6000 tr/min) | 0,75 à 0,97 % | 2,9 à 3,6 % | 10,3 à 12,2 % | 15,2 à 17,6 % |
| Ayala, Gerty et Heywood (SAE 2006-01-0229), en retard de la combustion | 0,9 % | 3,4 % | 11,2 % | 15,9 % |
| CRC CM-137-11-1b (éq. 2, les mêmes mesures rapportées à l'étincelle) | 1,3 % | 5,1 % | 20,5 % | |

Le cycle brûle à durée fixe : son étincelle et sa combustion reculent ensemble, et il retrouve la corrélation d'Ayala (sur la phase de
la combustion, toutes charges, régimes et richesses) à un point près jusqu'à 15°, deux à 25°. Rapportées à l'étincelle, les mêmes mesures
coûtent un peu plus (CRC) : une étincelle tardive brûle aussi plus lentement, dans une charge qui se détend, et le modèle ne le fait pas.
Le calculateur prend cette corrélation, `1 − 0,168·(√(1 + 0,004443·Δ²) − 1)`, là où il n'a pas de carte (voir « Le calculateur ») ; un
test la tient au cycle. La Cadillac à 5,35:1 est moins sensible (sa détente dépend moins de l'instant où le gaz brûle), le rotatif aussi
en degrés d'arbre : ni l'un ni l'autre n'entre dans le domaine des mesures (9,8 à 13,4:1). Ces pertes aux parois rapprochent aussi la
limite de cliquetis de 3 à 5° : la combustion libère plus de chaleur pendant que les gaz frais attendent.

**Un cycle n'est pas l'autre.** La phase de combustion varie d'un cycle à l'autre (supposé : 1,5° d'écart type, une cloche bornée à
trois écarts types, somme de trois tirages uniformes). La **limite de cliquetis** est l'avance où un cycle sur cinquante cliquette,
deux écarts types sous celle du cycle moyen.

**La carte d'origine** est réglée comme le fait un calibrateur : le meilleur couple, sauf là où il cliquetterait, où elle reste 2° sous
la limite du moteur d'origine, au SP95, dans l'air de référence. Même son cycle le plus rapide reste alors sous la limite du cycle moyen :
**aucun préréglage ne cliquette à ses réglages**, et le couple calibré des préréglages est celui de cette carte. Elle reste la même
quand on change le taux ou le carburant : c'est la carte du calculateur, pas celle d'un moteur re-réglé.

| Préréglage | Taux | Marge la plus faible | à | Retard le plus grand face au MBT | à | MBT atteint dès |
|---|---|---|---|---|---|---|
| `city_14` | 10,5 | 2,0° | 1000 tr/min | 4,7° | 1000 tr/min | 3000 tr/min |
| `four_cyl_sport` | 10,5 | 2,0° | 1000 | 6,5° | 1000 | 3500 |
| `three_cyl_turbo` | 9,5 | 2,0° | 1000 | 25,2° | 2000 | jamais |
| `hot_hatch_turbo` | 9,5 | 2,0° | 1000 | 26,3° | 2250 | jamais |
| `hot_hatch_na` | 10,5 | 2,0° | 1000 | 6,8° | 1000 | 3500 |
| `five_cyl_turbo` | 9,5 | 2,0° | 1000 | 28,5° | 2250 | jamais |
| `inline_six` | 10,5 | 2,0° | 1000 | 6,6° | 1000 | 3500 |
| `v6_gt` | 10,5 | 2,0° | 1000 | 7,0° | 1000 | 3500 |
| `flat_six` | 10,5 | 2,0° | 750 | 6,7° | 750 | 3250 |
| `boxer_four_turbo` | 9,5 | 2,0° | 750 | 24,5° | 2250 | jamais |
| `v8_cross_plane` | 10,5 | 2,0° | 750 | 8,4° | 750 | 3750 |
| `v10_open` | 10,5 | 2,0° | 1000 | 4,5° | 1000 | 2750 |
| `v12` | 10,5 | 2,0° | 1000 | 4,4° | 1000 | 3000 |
| `retro_coupe` | 10,5 | 2,0° | 1000 | 5,7° | 1000 | 3000 |
| `v8_supercharged` | 9,5 | 2,0° | 750 | 17,6° | 1500 | 6000 |
| `carb_twin_cam` | 10,5 | 2,0° | 1000 | 5,5° | 1000 | 3000 |
| `twin_rotor_13` | 9,4 | 2,0° | 750 | 9,6° (d'arbre) | 750 | 2750 |
| `vr6_golf` | 10,5 | 2,0° | 1000 | 6,7° | 1000 | 3000 |
| `w12_continental` | 9,5 | 2,0° | 1000 | 15,8° | 2250 | 5750 |
| `w16_hypercar` | 9,5 | 2,0° | 1000 | 23,3° | 2250 | jamais |
| `diesel_four`, `electric` | | sans étincelle | | | | |

Pleine charge stabilisée, de 1000 tr/min au régime maximal, par `revforge-render --out none --preset X --scenario steady --seconds 1 --knock 1`,
qui écrit la carte régime par régime ; le test « aucun préréglage ne cliquette à ses réglages » le vérifie de 50 en 50 tr/min, depuis le
ralenti. Les atmosphériques sont limités sous 2750 à 3750 tr/min, ce que font les vrais à 10,5:1 au SP95 ; les turbos de 9,5:1 à 1,2 à
1,5 bar le sont jusqu'en haut, avec une demi-combustion vers 33° après le point mort haut à 2250 tr/min sur la GTI, l'ordre de grandeur
des moteurs suralimentés à 20 bar de pression moyenne (de mémoire : 25 à 35°, sans source relue).

Ce que le modèle donne, à 1500 tr/min pleine charge sur la citadine : −3,4° par point de compression, +0,65° par point d'octane,
−0,71° pour 10 °C d'air en plus. Soit environ 5 points d'octane par point de compression, quand la règle des motoristes en dit 3 à 5, et
la CRC (CM-137-11-1b) 4 à 5 : avant les pertes aux parois pas à pas, le modèle en disait 6.

**Le capteur.** Chaque cliquetis détecté retire 1,5° à son cylindre, l'avance revient de 1° par seconde quand il se tait, jamais plus de
20° retirés (supposés, ordres de grandeur des calculateurs de série). En moyenne : `dρ/dt = 1,5° × part des cycles qui cliquettent ×
combustions par seconde et par cylindre − 1°/s`. Il s'équilibre vers 2 % de cycles qui cliquettent, à la limite. **Un carburateur n'a pas
de capteur** : il cliquette. Le travail des gaz suit l'avance appliquée, rapportée à celle de la carte d'origine, par le même cycle
(`KnockMap::torqueShare`), sur le couple produit à chaque pas ; la fiche prend l'état stabilisé. Le carburant, lui, suit l'air : retarder
gaspille, ne dépense pas moins.

**Ce que cela donne**, avec `revforge-render --out none --preset X [réglage] --scenario wltc --fuel 1` :

| Réglage | Couple max | Puissance max | 0-100 km/h | WLTC | Meilleur point |
|---|---|---|---|---|---|
| `city_14` | 111,4 Nm | 56,6 kW | 13,34 s | 6,76 L/100 | 245 g/kWh |
| à 12,5:1 | 114,6 (+2,9 %) | 58,5 (+3,4 %) | 12,96 s | 6,61 (−2,2 %) | 238 |
| à l'E85 | 119,0 (+6,8 %) | 60,9 (+7,6 %) | 12,47 s | 9,48 (+40 %) | 356 |
| au méthanol | 128,1 (+15 %) | 66,0 (+17 %) | 11,68 s | 13,88 (+105 %) | 522 |
| `hot_hatch_turbo` | 357,0 Nm | 194,4 kW | 6,86 s | 8,90 L/100 | 240 g/kWh |
| à l'essence 102 | identique | identique | identique | identique | identique |
| à l'E85 | 380,1 (+6,5 %) | 208,1 (+7,0 %) | 6,50 s | 12,49 (+40 %) | 350 |
| à 10,5:1 | 355,2 (−0,5 %) | 193,9 (−0,3 %) | 6,85 s | 8,76 (−1,6 %) | 235 |
| `carb_twin_cam` | 171,5 Nm | 89,5 kW | 8,65 s | 8,94 L/100 | 253 g/kWh |
| à 12:1 (cliquette, sans capteur) | 175,6 (+2,4 %) | 91,8 (+2,6 %) | 8,51 s | 8,78 (−1,8 %) | 247 |
| `diesel_four` | 315,1 Nm | 113,5 kW | 12,94 s | 7,58 L/100 | 196 g/kWh |
| à 16:1 | 312,5 (−0,8 %) | 112,5 | 13,02 s | 7,63 (+0,7 %) | 198 |
| à 22:1 | 314,6 | 113,3 | 12,95 s | 7,59 | 196 |
| `twin_rotor_13` | 226,7 Nm | 167,3 kW | 7,13 s | 13,35 L/100 | 287 g/kWh |
| à 11:1 | 237,9 (+4,9 %) | 176,7 (+5,6 %) | 6,92 s | 12,88 (−3,5 %) | 274 |

Un taux plus haut paie en bas, où le capteur retire l'avance (jusqu'à 7,4° sur la citadine à 13:1, plein gaz en quatrième depuis
1800 tr/min), et gagne en haut. Un meilleur octane ne change rien tant que la carte reste celle d'origine : il donne de la marge, que le
décalage d'avance du calculateur pourra prendre. L'E85 et le méthanol gagnent par leur énergie par kilogramme d'air et leur charge plus
froide, et coûtent 40 % et 105 % de litres en plus, le rapport de leurs énergies par litre. Ces gains à avance égale sont un peu au-dessus
de ce qu'on lit d'ordinaire pour l'E85 (3 à 5 %, sans source relue) : la part vaporisée dans l'air est supposée.

**L'eau du moteur** (finitions). La charge à la fermeture de l'admission prend la chaleur du conduit et de la chemise, à l'eau plus 40 K (`kWallOverCoolantK`). La carte est tabulée à 90 °C et à 20 °C d'eau (`KnockMap::at(rpm, charge, eau)`), et le modèle de conduite y lit l'eau du réseau thermique : le logarithme de l'intégrale de Livengood-Wu suit 1/T des gaz frais, donc l'eau presque linéairement, et la lecture linéaire reste à un dixième de degré du calcul direct à 55 °C. La carte d'origine, réglée moteur chaud, ne bouge pas : un moteur froid y gagne de la marge, un moteur trop chaud en perd. Sur la citadine à 1500 tr/min, pleine charge, la limite vaut 29,5° par −20 °C d'eau, 20,6° à 20 °C, 16,4° à 90 °C et 14,5° à 129 °C, pour une carte d'origine à 14,4° : environ 0,5° pour 10 K autour de 90 °C. Le 1.4 à 13:1, plein gaz en quatrième juste après un départ à froid (eau vers 25 °C), voit le capteur retirer 4,7° au plus, contre 7,1° moteur chaud. Un moteur d'origine n'a pas de carte calculée : au-delà de 94 °C (birotor) à 100 °C d'eau selon le moteur, à pleine charge, il cliquetterait sur quelques cycles (limite connue, « La thermique »).

### Le son du cliquetis

Quand les gaz frais s'enflamment d'eux-mêmes, la pression saute et la chambre résonne sur ses modes acoustiques (Draper, 1938) :

```
f_mn = α_mn · c / (π · alésage)       α = 1,841 (1er circonférentiel), 3,054 (2e), 3,832 (1er radial)
c = √(γ R T)                          gaz brûlé : γ = 1,25, R = 289,7 J/(kg·K), T du cycle à 90 % brûlé (≈ 2580 K)
```

Soit 6,59 kHz pour 86 mm d'alésage, 6,75 kHz pour 84 mm, 7,55 kHz pour 75 mm. Face aux mesures publiées :

- la règle des préparateurs, 1800/(π × alésage en mm) kHz, donne 6,66 kHz pour 86 mm, à 1 % du modèle (forums HP Academy, vu cité) ;
- Mittal (SAE 2018-01-1666) trouve le premier mode circonférentiel vers 6 kHz sur un moteur actuel, Eng (SAE 2002-01-2859) entre 5 et
  6 kHz (résumés lus) ;
- un moteur au gaz de 126 mm d'alésage (Physics, 2021, extrait vu cité) montre des bandes à 4,3-5,4, 6,4-7,7, 8,9-9,6, 10,3-11,4 et
  12,2-13,1 kHz : le modèle place ses cinq premiers modes à 4,50, 7,46, 9,36, 10,26 et 12,99 kHz, dans chacune (un test le vérifie).

Sur un rotatif, la chambre est une lame entre deux sommets : son premier mode est en longueur, `c/(2L)`, L la corde (√3 fois le rayon
générateur), soit 2,7 kHz sur le birotor de 1,3 L ; puis en largeur, et le deuxième en longueur.

Chaque combustion tire, à son propre générateur (`KnockSound`), sa phase dans la dispersion d'un cycle à l'autre ; si elle passe la
limite, la chambre sonne à 15° après le point mort haut. La crête de l'oscillation (MAPO) vaut 0,3 bar à la limite et croît d'un
facteur e tous les 3° au-delà, 10 bar au plus (supposé ; c'est l'allure que montrent les essais). Elle s'éteint en 1 ms (supposé), sur
trois modes de poids 0,6, 0,25 et 0,15, et sa fréquence descend pendant qu'elle sonne : le gaz se détend, `f ∝ V^−(γ−1)/2`. Le bloc la
rayonne au compartiment moteur (`Source::Bay`), avec 100 dB d'atténuation entre la chambre et 1 m (ordre de grandeur des courbes
d'atténuation de structure de Priede, supposé) : 1 bar d'oscillation donne 1 Pa à 1 m, 94 dB. Elle ne passe pas par la caisse, qui ne
rayonne pas ces aigus.

Sous le capot, les carburateurs à 12:1 en quatrième, plein gaz depuis 1900 tr/min, font 249 cliquetis en 16 s, deux tiers des
combustions vers 2000 tr/min ; la bande de 5,5 à 8 kHz monte de 10 dB face au moteur d'origine, puis retombe vers 3400 tr/min, où il
cesse. Le spectrogramme en fenêtres de 3 ms montre des traits brefs à 6,7, 11 et 14 kHz, qui penchent vers le bas. **L'écoute reste à
faire** :

```
./build/revforge-render --out cliquetis.wav --preset carb_twin_cam --compression 12 --scenario turbo --seconds 20 --listener bay
./build/revforge-render --out origine.wav --preset carb_twin_cam --scenario turbo --seconds 20 --listener bay
./build/revforge-render --out capteur.wav --preset city_14 --compression 13 --scenario turbo --seconds 20 --listener cabin
./build/revforge-render --out diesel15.wav --preset diesel_four --compression 15 --scenario idle --seconds 10 --listener bay
```

### Ce qui est lu, et ce qui est exposé

Lu, à sa valeur de référence tant que les autres sujets ne sont pas branchés (`KnockMap::Inputs`) : l'air ambiant (293,15 K,
101 325 Pa), l'eau (363,15 K), la fermeture de l'admission (50° après le point mort bas) et les gaz résiduels (4 %), le refroidissement
de charge par l'injection directe ou l'eau (0), le décalage de la carte d'avance (0). La pression et la température de charge d'un moteur
suralimenté sont celles du modèle actuel à l'équilibre (`TurboSteady::coolerOutK`, ajouté, et `chargePa` ; `SuperchargerSteady`). La
richesse à pleine charge est celle de la consommation (0,88 atmosphérique, 0,82 suralimenté).

Exposé : `fuelProperties`, `energyPerAirJPerKg`, `evaporationCoolingK` (avec saturation), `compressionRatioOf`, `indicatedEfficiency`,
`compressionEfficiencyShare`, `fuelTorqueShare`, `douaudEyzatDelayS`, `endGasCycle`, `KnockPoint::mbtDeg`, `knockingShare`, `draperHz`,
`dieselIgnitionDelayDeg` ; `KnockMap::at` donne, pour un régime et une pression de charge, le meilleur couple, la **carte d'origine**
(`stockDeg`, à prendre comme avance demandée de référence) et la limite de cliquetis ; `DrivingModel` donne l'avance appliquée, la limite,
l'avance retirée et la part des cycles qui cliquettent (`rf_spark_advance`, `rf_knock_limit`, `rf_knock_retard`, `rf_knock_share`). La
carte n'est construite que si la combustion n'est plus celle d'origine (`knockMapOf`) : une fois branchés, l'air, l'eau, la came ou
l'avance demandée devront aussi la déclencher.

### Ce qui est supposé, et ce qui manque

- Le cycle à une zone, ses constantes (chaleur au gaz, noyau de flamme, durée de Wiebe, réchauffement par les parois, gaz résiduels) et
  la dispersion d'un cycle à l'autre sont supposés, réglés pour donner des pressions et des avances de l'ordre des vraies. Douaud et
  Eyzat ont ajusté leur loi sur des carburants de référence (isooctane et heptane) : l'indice d'octane recherche y tient lieu d'indice,
  sans la sensibilité (RON − MON) qui avantage les alcools sur les moteurs suralimentés, et la loi est extrapolée au-delà de 100.
- Le cliquetis ne coûte au couple que l'avance retirée : ni la chaleur supplémentaire aux parois, ni l'usure des pistons, ni la casse.
- L'avance que retire le capteur ne réchauffe pas l'échappement et ne lance pas le turbo, comme le ferait un vrai : c'est le calculateur
  qui donnera la température d'échappement selon l'avance.
- L'E85 et le méthanol ne brûlent pas plus vite que l'essence dans le modèle, et leur rendement propre n'est pas meilleur.
- La part du carburant vaporisée dans l'air (0,15), l'atténuation de la structure (100 dB), la crête et la durée de l'oscillation sont
  supposées : l'écoute tranchera.
- Le gaz à l'écran suit le taux de compression (son volume mort), pas le carburant ni le cliquetis ; les vues 2D et 3D ne changent pas.
- Un diesel ne refuse pas de démarrer à froid sous un taux trop bas : le réglage s'arrête à 14:1.

## Le calculateur

Le calculateur (`core/src/ecu.cpp`, `ecu.hpp`) a deux parties. Sa **carte**, l'avance et la richesse, est faite de fonctions pures que lisent le couple, la consommation, la turbine et le son. Ce qu'il **fait à chaque pas** de `DrivingModel`, le rupteur, le launch control, le passage à fond et l'antipatinage, sort par `EcuAction`, et va au son par `EcuDrive`, avec son propre générateur. Au défaut, rien de tout cela ne s'exécute : les empreintes et `check_wasm` sont inchangés, et un test vérifie qu'un tour entier sans réglage ne voit jamais le calculateur agir.

### La carte d'avance

Le couple selon l'avance vient d'un seul modèle : le cycle de la carte du cliquetis, avec ses pertes aux parois pas à pas (voir « Le
meilleur couple, et ce que coûte un écart », dans « La combustion »). Il place le meilleur couple (MBT) au sommet de son travail, la moitié
de la combustion 5 à 12° après le point mort haut, et il coûte 0,8 à 1,0 % à 5°, 2,9 à 3,6 % à 10°, 10 à 12 % à 20°. Là où le calculateur
n'a pas de carte construite (le pas du launch control, de l'antipatinage et du rupteur, le rendement de la consommation, la chaleur du gaz),
`sparkTorqueShare` prend la corrélation publiée que ce cycle retrouve, celle d'Ayala, Gerty et Heywood (SAE 2006-01-0229) :
`T/T_MBT = 1 − 0,168·(√(1 + 0,004443·Δ²) − 1)`, Δ l'écart au meilleur couple en degrés de vilebrequin : 0,9 % à 5°, 3,4 % à 10°, 11 % à
20°, quadratique près du MBT et presque droite au-delà. Un test les tient l'un à l'autre (un point jusqu'à 15°, deux à 25°). Avant, une
parabole `1 − (Δ/68°)²` (2,2 % à 10°) disait le coût, et le cycle plaçait son sommet 9° plus tôt que le critère du calculateur : +6°
gagnaient 1,6 %. Au défaut, l'avance demandée reste la carte d'origine, et rien ne se calcule. L'anti-lag garde sa parabole pour ses 40 et
55° de retard, au-delà des mesures (25 à 30°) et de ce que le cycle sait faire (une combustion si tardive brûle mal, ce qu'il ne compte
pas).

Sur un quatre-temps à étincelle, l'avance demandée est celle de la carte d'origine de la carte du cliquetis, plus le décalage. Sur un
deux-temps ou un diesel, qui n'en ont pas, la fiche prend `demandedAdvanceDeg`, qui part de `ecuMbtAdvanceDeg` : l'étincelle qui place la moitié de la combustion vers 8° après le point mort haut. De l'étincelle à cette moitié, 34° à 3000 tr/min plein gaz, × (N/3000)^0,25 (la turbulence suit le piston : la durée en degrés croît peu), × (1 + 0,6 (1 − remplissage)) à faible charge. Il en sort 26° à 3000 tr/min plein gaz, 32° à 6000, 31° à mi-charge à 1500 ; des cartes publiées d'atmosphériques donnent 25 à 35° à pleine charge. Ordre de grandeur, supposé : seule la fiche d'un deux-temps ou d'un diesel le lit.

Le travail que le piston ne reçoit pas part dans le gaz, moins 20 % dans les parois : `ΔQ_gaz = η_i (1 − T/T_MBT) × 0,8` de l'énergie du carburant, η_i = 0,405 (0,375 suralimenté), le rendement de `ConsumptionModel`. Du côté avancé, ce travail part dans les parois, pas dans le gaz. **Limite :** près du MBT, la hausse de température d'échappement est sans doute sous-estimée, puisque la baisse des pertes aux parois avec le retard n'est pas comptée (Heywood, chap. 12) : +27 K pour 10° de retard à pleine charge, quand on cite souvent quelques dizaines.

### La richesse

`--lambda` règle la richesse à pleine charge, de 0,70 à ce que l'allumage enflamme (« Le mélange pauvre et la préchambre ») ; 0 garde celle d'origine, 0,88 (0,82 suralimenté), celle de `ConsumptionModel`. Le couple par kilogramme d'air suit la courbe que lit déjà le carburateur (`torqueOfRichness`, d'après Heywood, chap. 5) : un sommet plat vers λ 0,87, puis −6,3 % à λ 1, −12,7 % à λ 1,1 et −3,4 % à λ 0,70 face à λ 0,88. La richesse ne s'écarte de la boucle fermée (λ 1) qu'au-dessus de 85 % de remplissage, la rampe de la consommation : le couple à charge partielle ne change pas. Un carburateur dose par ses gicleurs, un diesel brûle toujours en excès d'air : le réglage ne leur fait rien, et le site le cache.

L'échauffement du gaz suit la température de flamme adiabatique d'un hydrocarbure dans l'air à 298 K (tables usuelles, ordre de grandeur) : un sommet vers φ = 1,05, −2 % à λ 0,88, −6 % à 0,82, −14 % à 0,70. **Limite :** sur un vrai moteur, enrichir refroidit davantage l'échappement, en partie parce que cela permet d'avancer sans cliquetis : cette part reviendra au cliquetis.

### Ce que la carte change

Le couple de pleine charge (`fullLoadTorqueNm`, donc les courbes, la fiche et la conduite) est multiplié hors frottements : `(T + T_f) × part − T_f`. La consommation suit l'air : à air égal, une étincelle décalée tire moins de chaque gramme, et la richesse règle ce qu'il faut de carburant par gramme d'air. Sur un quatre-temps à étincelle, le décalage passe par la carte du cliquetis, après l'air : le couple que la conduite donne à la consommation suit déjà cet air, et le rendement de `ConsumptionModel` ne le compte plus une seconde fois (il le faisait depuis l'intégration : 9,80 L/100 au lieu de 9,46 à −10°) ; la fiche retrouve l'air par la part de la carte. La turbine reçoit le gaz plus chaud ou plus froid (`TurboSpec::ecu`, le turbo restant celui d'origine), et le son ouvre la soupape sur autant de pression en plus (`evoRatio`, le même bilan que l'anti-lag).

Mesuré sur `hot_hatch_na` (2,0 L, 7300 tr/min) ; consommation en WLTC, à chaud :

| | Origine | Avance −10° | −5° | +5° | λ 1,0 | λ 0,80 | λ 0,75 | λ 1,1 |
|---|---|---|---|---|---|---|---|---|
| Couple maximal (Nm) | 194,1 | 187,1 | 192,3 | 192,3 | 179,7 | 194,0 | 191,3 | 165,5 |
| Puissance maximale (kW) | 117,8 | 113,3 | 116,6 | 116,6 | 108,2 | 117,7 | 115,9 | 98,6 |
| g/kWh à la puissance maximale | 304 | 316 | 307 | 307 | 291 | 334 | 362 | 290 |
| Gaz à la sortie des cylindres, puissance maximale | 863 °C | +27 K | +7 K | 0 | +20 K | −41 K | −69 K | −18 K |
| WLTC (L/100 km) | 9,07 | 9,46 | 9,17 | 9,18 | 9,05 | 9,07 | 9,07 | 9,03 |
| 0-100 km/h (s) | 8,72 | 8,90 | 8,78 | 8,76 | 9,14 | 8,72 | 8,80 | 9,60 |

Sur `hot_hatch_turbo` : λ 1 retire 6,9 % de couple (0-100 en 7,15 s au lieu de 6,86), 10° de retard 13 % du couple maximal (309 Nm au lieu de 357 : sa carte d'origine, bornée par le cliquetis, est déjà à 26° du meilleur couple, et le coût croît avec l'écart) et 5,4 % de carburant en WLTC (9,38 L/100 km au lieu de 8,90).

λ 0,80 ne change presque rien au couple, mais coûte 10 % de carburant de plus à la puissance maximale ; λ 1 en économise 4 %, pour 8 % de puissance en moins. Le WLTC touche rarement la pleine charge : la richesse n'y change presque rien, l'avance si.

### Le rupteur

- **D'origine (`stock`), le comportement d'avant ce calculateur, inchangé.** Au régime maximal, la combustion est coupée, injection et étincelle (un carburateur, lui, continue de débiter), pendant 30 ms au moins, et ne reprend que 2,6 à 5,4 % plus bas : 4 % × (0,65 + 0,7 u), u tiré d'un générateur à congruence à chaque reprise, pour que deux rebonds ne soient jamais identiques. Le papillon reste ouvert : peu de pompage, pas de décharge du turbo. Au son, la pression des bouffées tombe de 95 %, et tout ce qui suit le débit avec elle (voir « Le rupteur », plus haut).
- **Progressif (`soft`).** Sur les 3 % sous le régime maximal, l'étincelle recule jusqu'à 15° (7 % de couple) ; au-delà, une part croissante des cylindres est coupée, tous à +2 % : une coupure d'injection, explosion par explosion, dans l'ordre d'allumage (au son, un accumulateur qui en saute la part voulue). Sur un 2,0 L au point mort, pied au plancher, il tient à +1,4 % sans une seule coupure franche, avec 40 % des explosions.
- **Coupure d'allumage (`ignition_cut`).** Le même rebond que l'origine, mais seule l'étincelle est coupée : le carburant est toujours injecté. Le mélange du cylindre coupé arrive au collecteur, où 45 % en brûle si le gaz y dépasse 800 K, entièrement à 1100 K : les chiffres de la coupure de cylindres de l'anti-lag. Sur un turbo, cette chaleur va à la turbine ; sur un atmosphérique, c'est le gaz à la sortie des cylindres, suivi avec la même inertie des parois que celui de la turbine (0,35 s pour chauffer, 0,9 s pour refroidir), qui dit s'il s'enflamme. Au son, chaque ouverture d'un cylindre coupé a 45 % × allumage de chances de détoner, à l'amplitude √(E/90 J) d'une détonation ordinaire, E l'énergie de ce qui brûle : environ 760 J par cylindre sur un 2,0 L à 7200 tr/min, deux fois celle d'un cylindre coupé par l'anti-lag. Trois coups de gaz au rupteur sur un 2,0 L : 23 détonations contre aucune, et 47 mL d'essence contre 25 en 14 s. **Pas fait :** le gaz à l'écran montre cette coupure comme celle d'origine, des bouffées qui n'ont pas brûlé, sans la flamme du collecteur.

Un diesel n'a pas d'étincelle : sa coupure d'allumage redevient la coupure d'injection d'origine, et le progressif n'y coupe que l'injection. Le régime du rupteur passe par `limiterRpmFor` : le régime maximal, ou 2 % sous l'affolement des soupapes s'il arrive avant (sujet « culbuteurs », 0 tant qu'il n'est pas branché).

### Le launch control

Il s'arme pied au plancher (90 %), voiture arrêtée, moteur désaccouplé : embrayage enfoncé, ou boîte pilotée qui garde l'embrayage ouvert tant que le pied reste sur le frein. Il tient le régime choisi par la coupure d'allumage (même rebond), avec 25° de retard (supposé : l'ordre de grandeur des calculateurs de préparation). Le retard et le mélange qui brûle au collecteur chauffent la turbine : à l'arrêt, la pression monte. Il lâche dès que la voiture roule (1 m/s) ou que l'embrayage a rattrapé le moteur : l'embrayage se ferme alors depuis ce régime, sur tout le couple. Le 0-100 de la fiche s'en sert : trois secondes de frein et de pied au plancher, chronomètre au lâcher du frein. `--scenario launch_control` fait le même départ et écrit ses chiffres.

| 0-100 km/h de la fiche, chronomètre au lâcher du frein | Sans | Launch control |
|---|---|---|
| `hot_hatch_turbo` (2,0 L turbo, quatre roues motrices), à 4500 tr/min | 6,86 s (pneu d'aujourd'hui : 6,57) | 6,13 s (6,15 ; 6,21 avec l'antipatinage sport) |
| V8 de 7,0 L atmosphérique, propulsion, 1700 kg, à 3500 tr/min | 6,18 s (pneu d'aujourd'hui, pied au plancher : 6,95 ; 6,49 avec l'antipatinage sport) | 6,03 s (6,74 ; 6,32) |

À l'arrêt, `hot_hatch_turbo` à 4500 tr/min : 4406 tr/min et 1,03 de la pression demandée au lâcher du frein, le gaz avant la turbine jusqu'à 1129 °C (899 sans launch control), 27 détonations en trois secondes.

Sur le site, un bouton (ou la touche L) fait toute la séquence : tenu, il freine la voiture jusqu'à l'arrêt, prend la première et met pied au plancher contre le frein ; lâché, la voiture part, à fond jusqu'à ce que le conducteur touche une pédale. Un moteur sans launch control en reçoit un, à 60 % de son régime maximal et au plus 4000 tr/min (`launchRpmFor`).

**Limite :** sans launch control, la boîte pilotée laisse déjà l'embrayage patiner contre les freins (à 2350 tr/min sur `hot_hatch_turbo`), ce qui charge aussi le turbo : ce départ en force, irréaliste pour un embrayage sec, donne même 5,94 s depuis le lâcher, contre 6,10 avec le launch control. C'est le comportement d'avant, gardé. De même, frein serré, les roues motrices patinent (le frein agit sur la caisse) : l'antipatinage y coupe le moteur.

### Le passage à fond

À la montée, pied au-delà de 80 %, sur une boîte à synchros ou à crabots que pilote le robot : le pied n'est plus levé. Le calculateur coupe l'étincelle, le carburant passant toujours, tant que le moteur dépasse le régime du rapport suivant : il l'y tient pendant le passage. Papillon ouvert, pas de vide : la soupape de décharge reste fermée, et le mélange qui brûle au collecteur garde la turbine lancée. Sur une séquentielle, la coupure d'origine laisse aussi passer le carburant. Une double embrayage ou un convertisseur passent déjà sous charge : rien n'y change. Sur `hot_hatch_turbo`, plein gaz : la pression au plus bas pendant les passages reste à 0,99 à 1,02 de la pression demandée au lieu de tomber à 0,16 à 0,23 ; 150 km/h en 13,3 s au lieu de 13,8 ; 0-100 en 6,54 s au lieu de 6,86 ; une à quatre détonations par passage.

### L'antipatinage

Une régulation proportionnelle et intégrale du glissement des roues motrices que calcule déjà `DrivingModel` (m/s), vers la part du couple à retirer : `u = kp e + ∫ ki e dt`, ses gains placés sur la transmission du rapport engagé (« Le pneu, l'antipatinage et le départ », plus bas ; avant les finitions, 0,1 et 1,0 réglés à l'essai). L'intégrale ne grossit pas dans le sens où la commande sature (anti-emballement) : sans cela, une fois les roues reprises, elle tenait le moteur coupé jusqu'à 550 tr/min. Le retard d'abord, jusqu'à 25° (15,9 % de couple, corrélation d'Ayala), puis des cylindres coupés, à l'injection. Sur une voiture électrique, le couple du moteur directement. Il n'agit que roues tenues par le moteur, ou au départ, quand le robot ne serre l'embrayage que jusqu'au couple annoncé : un embrayage qui patine ne transmet que sa capacité, et couper l'allumage ne ferait sinon que caler le moteur.

**La cible, et ce que le pneu en fait.** Depuis les finitions, le pneu a un sommet d'adhérence (Pacejka, à 12 % de glissement) : la cible est un glissement κ, le sommet en sport, 90 % du sommet en complet, et les gains se placent sur la transmission du rapport engagé. Voir « Le pneu, l'antipatinage et le départ », plus bas, qui remplace ce qui suit. Le glissement moyen, une fois l'embrayage serré, tient à ces cibles à 25 % près (testé).

| 0-100 km/h de la fiche | Sans | Sport | Complet |
|---|---|---|---|
| V8 de 7,0 L, propulsion, ancien pneu sans sommet | 6,18 s | 6,20 s | 6,86 s |
| Le même, pied au plancher, pneu d'aujourd'hui | 6,95 s | 6,49 s | 6,61 s |
| `hot_hatch_turbo`, quatre roues motrices | 6,57 s | 6,57 s | 6,57 s |

Le pneu à sommet de l'essai de l'intégration (`sin(1,4 atan(0,92 s))`, s en m/s) donnait 6,38, 5,86 et 6,10 s. Le 2,0 L turbo à quatre roues motrices ne glisse jamais jusqu'à ses cibles dans un départ ordinaire.

### Le son, et ce qui reste à écouter

Tout passe par `setEcu` : la pression à l'ouverture des cylindres allumés (retard, richesse), les explosions sautées de la coupure partielle, et les détonations d'un cylindre dont seule l'étincelle est coupée, par le chemin des `pops`. Mesuré en coups de gaz (2,0 L) : au rupteur, la bande 30-120 Hz gagne 2,6 dB avec la coupure d'allumage ; le progressif efface les rayures du rebond sur le spectrogramme. Au launch control, la coupure en rafales s'y voit comme une suite de bandes verticales, à l'arrêt. **Rien n'a été écouté :** la chance de détoner, l'énergie qui brûle et la part de 90 J sont reprises de l'anti-lag, et seule l'écoute dira si ces détonations sonnent comme une vraie coupure d'allumage. Commandes : voir le compte rendu, ou `revforge-render --out x.wav --cylinders 4 --cc 2000 --bore 86 --redline 7200 --exhaust sport --limiter ignition_cut --scenario blips`, `--preset hot_hatch_turbo --launch 4500 --scenario launch_control`, `--preset hot_hatch_turbo --flat-shift 1 --scenario launch --seconds 16`.

### Ce qu'il lit, et ce qu'il expose

| Grandeur | Fonction | Valeur tant que rien n'est branché |
|---|---|---|
| Lue : avance retirée par le cliquetis (combustion) | paramètre `knockRetardDeg` | 0 |
| Lue : régime d'affolement des soupapes (culbuteurs) | `limiterRpmFor(redline, valveFloatRpm)` | 0 : le régime maximal |
| Lue : température d'eau (thermique) | `warmupRichness(coolantC)`, `demandedLambda(…, coolantC)` | 90 °C : aucun enrichissement |
| Lue : air ambiant (atmosphère) | gaz à la sortie des cylindres, `kPortIntakeK` | 293 K |
| Exposée : avance demandée (° avant PMH) | `demandedAdvanceDeg(e, rpm, load, knock)`, `ecuMbtAdvanceDeg` | |
| Exposée : richesse demandée | `demandedLambda(e, load, coolantC)`, `fullLoadLambdaOf` | |
| Exposée : couple et chaleur selon l'avance et λ | `sparkTorqueShare`, `sparkExhaustGain`, `lambdaTorqueShare`, `lambdaHeatShare`, `ecuFullLoadShare` | |
| Exposée : ce qu'il fait au pas | `DrivingModel::ecuAction()`, `ecuAdvanceDeg()`, `ecuLambda()` | |

Télémétrie : `rf_ecu_advance`, `rf_ecu_lambda`, `rf_ecu_fired`, `rf_ecu_limiter`, `rf_ecu_launch`, `rf_ecu_flat`, `rf_ecu_traction` (voyants et tableau des grandeurs) ; fiche : `rf_ecu_full_share`, `rf_ecu_spark_deg`, `rf_ecu_exhaust_c`. `--trace` en écrit les colonnes.

## Le mélange pauvre et la préchambre

Quatre réglages (`core/src/lean_burn.cpp`, `lean_burn.hpp`), pour n'importe quel moteur à étincelle que dose un calculateur : la préchambre (`prechamber`, `--prechamber none|passive|active`), le λ à charge partielle (`leanLambda`, `--lean`), le débit d'essence permis (`fuelFlowKgH`, `--fuel-flow`, en kg/h) et le régime où il est permis en entier (`fuelFlowRpm`, `--fuel-flow-rpm`). `fullLoadLambda` peut maintenant dépasser 1. Au défaut, rien ne s'exécute. Un diesel, un carburateur et un deux-temps n'ont ni mélange pauvre ni préchambre, et un rotatif n'a pas de préchambre.

**Ce que gagne un mélange pauvre.** Dilués dans plus d'air, les gaz brûlent moins chaud : ils se dissocient moins et se détendent mieux. Le rendement vient d'un cycle air-carburant d'isooctane calculé à l'équilibre chimique (`tools/lean_fits.py`, avec Cantera) : +6,6 % à λ 1,4, +11,2 % à λ 2, +12,8 % à λ 2,3, à 12:1 ; un peu plus si le moteur comprime moins. Mais le même air porte moins d'essence, et le couple par gramme d'air baisse comme η/λ : −24 % à λ 1,4. À charge partielle, le calculateur ouvre donc davantage le papillon pour rendre le même couple (`airAtLoad`), et le moteur pompe moins. Quand l'air vient à manquer, le mélange se resserre, sans marche, jusqu'à la richesse de pleine charge (`MixtureMap::richness`).

**Jusqu'où l'on va.** Il faut que la flamme prenne : λ 1,4 à la bougie, 1,5 avec une préchambre passive, 2,3 avec une préchambre qui a son propre injecteur (`leanLimitLambda`). Les deux derniers chiffres viennent de la revue *Energies* 16(3):1236, lue ; celui de la bougie en est rapproché.

**La durée de la combustion** (`leanBurnDeg`) va de 45 à 65° à la bougie, et de 32 à 45° avec une préchambre, dont les jets allument toute la chambre à la fois. **Ces quatre chiffres sont supposés** : on n'a trouvé aucune table publiée. Le travail que cela coûte ou rend (`burnWorkShare`) est ajusté sur le cycle de la carte du cliquetis, qui reçoit la même durée et le même λ : une combustion plus courte laisse moins de temps aux gaz en bout de chambre.

**Le débit limité.** `fuelFlowLimitGps` suit la règle de la Formule 1 (règlement technique 2022, article 5.2.4, lu) : 100 kg/h au-dessus de 10 500 tr/min, 0,009·N + 5,5 au-dessous. Pour un autre débit, la règle garde ses proportions. `FuelFlowCap` cherche, régime par régime, le travail qui remplit juste ce débit ; la fiche s'y borne, et la conduite referme le papillon d'autant (`flowShare_`). Le compteur de consommation, qui ne sait rien de cette borne, ne lit jamais plus de 99,5 kg/h pied au plancher, passages de rapport compris.

Mesuré sur `hot_hatch_na` (2,0 L), consommation en WLTC, à chaud :

| | Couple | Puissance | WLTC | λ moyen |
|---|---|---|---|---|
| D'origine | 194,1 Nm | 117,8 kW | 9,06 L/100 km | 1,01 |
| Mélange pauvre à la bougie, λ 1,4 | 194,1 | 117,8 | 8,20 (−9 %) | 1,39 |
| Préchambre passive, sans mélange pauvre | 196,2 | 119,2 | 8,98 (−1 %) | 1,02 |
| Préchambre passive, λ 1,5 | 196,2 | 119,2 | 7,91 (−13 %) | 1,48 |
| Préchambre alimentée, λ 2,2 | 196,2 | 119,2 | 7,12 (−21 %) | 1,98 |
| Préchambre alimentée, λ 2,2, 13:1 | 203,8 | 124,3 | 6,95 (−23 %) | 2,00 |

**Le capteur de cliquetis.** Un moteur à injection directe a maintenant le sien : seule l'injection indirecte en avait un, ce qui était un oubli. Un carburateur n'en a toujours pas.

**Ce qui manque.** Les oxydes d'azote, que λ 1,4 n'évite pas et qui interdisent ce réglage à un catalyseur trois voies. L'irrégularité d'un cycle à l'autre près de la limite, au couple comme au son. L'essence que prend l'injecteur de la préchambre, et la chaleur que perdent ses parois. L'enrichissement à froid ne change pas : un moteur pauvre démarre et chauffe comme un autre. Au son, le mélange pauvre n'agit que par la charge et la pression à l'ouverture de l'échappement.

## L'injection

`FuelSystem::Direct` (injection directe d'essence), `DieselInjection` (pompe mécanique, la référence, ou rampe commune), `egr` et `particulateFilter`. `core/src/injection.cpp`, `core/src/particulate_filter.cpp`, `core/src/injector_sound.cpp`. Au défaut (injection indirecte, pompe mécanique, sans recirculation ni filtre), rien de ce qui suit ne s'exécute : les 29 empreintes d'origine ne bougent pas. Tout est écrit en fonctions pures qui reçoivent la température d'eau, le carburant et l'air de charge en paramètres, à leur valeur de référence tant que leurs agents ne sont pas branchés.

**Refroidissement de la charge.** Vaporiser le carburant prend sa chaleur latente : `ΔT = (m_f/m_a)·L_v / (c_p,air + (m_f/m_a)·c_p,vap)`, avec `m_f/m_a = 1/(AFR·λ)`. Pour une essence RON 95 (L_v = 305 kJ/kg, Heywood, annexe D), 18,5 K à λ = 1, 20,8 K à λ = 0,88. La question est de savoir à qui cette chaleur est prise. Une injection indirecte vise la soupape fermée : l'essentiel vient de la soupape et du conduit (Anderson et al., SAE 962018), 20 % de l'air (supposé). Une injection directe pulvérise dans l'air du cylindre : 70 % (supposé, environ 30 % du jet atteint le piston et la chemise, Zhao, Lai et Harrington, 1999). La loi en d² dit si les gouttes ont le temps : diamètre de Sauter de 13 µm à 200 bar (en p^−0,25), K = 5·10⁻⁸ m²/s, 170° entre le début d'injection et la fermeture de l'admission. À tout régime d'une voiture, tout est vaporisé avant la fermeture. D'où, à pleine charge, 14,5 K de moins à la fermeture de l'admission (4,2 K en indirecte), et 29 K au point mort haut d'une compression effective de 9 (`chargeCooling`, pour le cliquetis). Le remplissage gagne `T/(T − ΔT) − 1` sur une charge à 323 K, soit 3,3 % : Anderson et al. mesurent 2 à 3 % face à une injection indirecte de série, Wyszynski et al. (SAE 2002-01-0839) 9 % sur un monocylindre. `fullLoadTorqueNm` l'applique au travail des gaz, pas aux frottements.

**La pompe haute pression.** Une pompe à piston, entraînée par une came de l'arbre : `C = Q_carburant·p_rampe/(η·ω)`, η = 0,8 (supposé). La rampe va de 40 bar au ralenti à 200 bar à pleine charge (une génération Bosch HDEV5). 0,38 Nm à 4000 tr/min sur un 2 L : la combustion la paie comme un frottement, et la courbe de la fiche la retire.

**Le tic.** Chaque injecteur frappe deux fois par injection : l'induit sur sa butée à l'ouverture (60 % de la force, supposé), l'aiguille sur son siège à la fermeture, poussée par son ressort et la rampe, d'une amplitude en √(p/200 bar). L'injection commence 60° après le point mort haut d'admission ; sa durée est `m/(ρ·Cd·A·√(2Δp/ρ))`, avec un injecteur de 15 cm³/s à 100 bar pour un cylindre de 500 cm³ : 0,4 ms au ralenti, 2,5 ms à pleine charge au régime maximal. La pompe claque à chaque course de sa came (autant de bossages que de cylindres jusqu'à quatre, trois sur un six, quatre au-delà), calée pour finir 30° avant l'injection. Des chocs de 0,1 ms (bruit, jamais deux identiques) sur deux modes de la culasse, 6,3 et 9,8 kHz, et un demi-sinus de 0,3 ms sur deux modes de la rampe, 1,6 et 3,4 kHz : sans ce contact plus mou, la pompe débordait sur la bande des injecteurs. Les bandes viennent de SAE 2011-01-0930 : des contre-mesures sur un moteur à injection directe y ont retiré 3 dB au-dessus de 5 kHz (injecteurs suspendus) et de 5,8 à 7,5 dB(A) vers 1,6 kHz (pompe). Les niveaux sont calés là-dessus, face au plancher du bloc au ralenti, sous le capot : +5,8 à +7,0 dB dans le tiers d'octave de 1,6 kHz, +2,5 à +3,6 dB au-dessus de 5 kHz, sur trois préréglages. C'est une source du compartiment moteur (`stem(Source::Bay)`), à son propre générateur, coupée avec l'injection au lever de pied et au rupteur. Elle garde sa place : derrière la voiture, moins de 0,1 dB nulle part ; à 3000 tr/min sous le capot, moins de 1,4 dB ; le rapport 8-16 kHz sur 500-2000 Hz bouge de −0,9 à +1,5 dB au ralenti sous le capot. LAeq sous le capot au ralenti, `hot_hatch_na` : 64,2 dB(A) en indirecte, 67,1 en directe.

**Le film d'une injection indirecte.** Le modèle x-τ d'Aquino (SAE 810494), partagé avec le carburateur (`WallFilm`). La part déposée `X = 0,55·(1 − E(T_éq))` : 55 % du jet touche la soupape et le conduit (supposé), moins ce qui distille d'un coup sur la paroi. `E` est la courbe de distillation d'une essence EN 228 (E70 33 %, E100 56 %, E150 88 %, au milieu des classes d'été), lue à la température que la paroi aurait à la pression atmosphérique pour la même évaporation : `1/T_éq = 1/T_paroi + ln(p/p₀)/B`, B = L_v·M/R = 3668 K (Clausius-Clapeyron, M = 0,1 kg/mol). La paroi est à l'eau plus 15 K (supposé). Le film repart en s'évaporant, `τ_év = 0,25 s·exp(B(1/T − 1/T_réf))·p/p₀`, ou entraîné par l'air, `τ_air = 2 s·(50/v)^0,75` : `1/τ = 1/τ_év + 1/τ_air`. À chaud et à pleine charge, X = 0,22 et τ = 0,23 s ; à 20 °C, X = 0,53 et τ = 1,3 s ; sous vide (0,3 bar), X tombe à 0,05. Le calculateur compense par le modèle inverse, `injecté = (voulu − film_estimé/τ̂)/(1 − X̂)`, avec X̂ et τ̂ de sa calibration à 90 °C. À 90 °C il tombe juste à l'accélération ; au lever de pied, il coupe tout mais ne peut pas retirer ce qui s'évapore de la paroi. À froid, le mélange s'appauvrit à l'accélération (moins de 0,85 de la richesse voulue) et s'enrichit au lever de pied (plus de 1,1) ; le couple suit `torqueOfRichness`, celle du carburateur. `DrivingModel` lit la température d'eau par `setCoolantC`, 90 °C tant que l'agent thermique ne la donne pas : à 90 °C, le film ne s'exécute pas, et le modèle reste au bit près. Le carburateur reçoit la même correction à froid (`coldFilmShare`), rien à 90 °C. L'injection directe n'a pas de film.

**Le diesel.** `mechanical` est le diesel d'origine, au bit près. La combustion se calcule point par point (`dieselBurn`). Délai d'allumage de Hardenberg et Hase (1979, Heywood éq. 10.37) : `τ(°V) = (0,36 + 0,22·S̄p)·exp[E_A(1/(R̃T) − 1/17190) + (21,2/(p − 12,4))^0,63]`, `E_A = 618 840/(IC + 25)`, au point mort haut d'une compression polytropique (n = 1,35, ε = 18), gazole EN 590 (indice de cétane 51). La pompe mécanique refoule par sa came, le même volume par degré à tout régime ; sa pression en découle, de 150 à 850 bar (supposé). Ce qui est injecté pendant le délai brûle d'un coup, en triangle de 0,8 ms (Heywood : de 5 à 10°). La rampe commune débite par un orifice, de 250 à 1600 bar selon la charge et le régime ; une injection pilote de 1,5 mg (pour 500 cm³, de 1 à 2 mg publiés) brûle 12° avant, et la principale arrive dans sa flamme : il ne reste que le délai physique d'un jet qui se brise, `t = 28,65·ρ_l·d/√(ρ_a·Δp)` (Hiroyasu). Le reste brûle en diffusion (Wiebe, m = 1), sur la durée de l'injection plus un mélange de 30°·√(800 bar/p), en degrés parce que le tourbillon suit le régime (Heywood : de 40 à 60° à tout régime). La pente de pression est `(γ − 1)·(dQ/dθ)/V` à chaque pic (pilote, prémélange, diffusion), là où il tombe autour du centre de gravité, réglé à 8° après le point mort haut. Au ralenti du 2 L de série : 5,2 bar/° à la pompe, 2,5 bar/° en rampe commune (de 5 à 10 et de 2 à 5 bar/° publiés), soit 6,4 dB de moins. Le claquement (`knockEnv`) et la loi d'Anderton du bloc diesel prennent cet écart, tiré de 81 points de charge et de régime à chaque changement de moteur. LAeq au ralenti : 78,0 → 73,5 dB(A) sous le capot (−4,5), 47,0 → 44,0 derrière (−3,0) ; PSA annonce 3 dB pour la pilote, Denso 6,5 dB au ralenti pour sa rampe à 1800 bar. À pleine charge, la diffusion plus rapide donne de 2 à 4 dB de plus que la pompe : un résultat du modèle, non vérifié. Le rendement suit le degré d'isochore, `η(θc) + ½·η''(θc)·σ²`, σ² l'étalement de la combustion. Le couple à pleine charge suit la limite de fumée, `λ_min = 1 + c/√p`, avec λ = 1,43 à 600 bar : l'excès d'air de la pleine charge d'origine (8,5 bar de PME plus 2 bar de frottements à 46 % de rendement indiqué).

| `diesel_four`, 2 L turbo | Couple | Puissance | 0-100 | WLTC | Meilleure CSE | Ralenti, capot |
|---|---|---|---|---|---|---|
| Pompe mécanique | 315,1 Nm | 113,5 kW | 12,94 s | 7,58 L | 196 g/kWh | 78,0 dB(A) |
| Rampe commune | 364,6 Nm | 124,1 kW | 12,08 s | 7,54 L | 189 g/kWh | 73,3 dB(A) |
| Recirculation | 315,1 Nm | 113,5 kW | 12,94 s | 7,55 L | 196 g/kWh | |
| Filtre à particules | 313,4 Nm | 112,4 kW | 13,04 s | 7,62 L | 196 g/kWh | |

La rampe commune donne +29 % de couple à 1000 tr/min, +22 % à 1500, +9 % à 4000 : Denso annonce +35 % de couple et +24 % de puissance face à son système précédent, PSA passe de 196 Nm (1.9 TD) à 250 Nm (2.0 HDi 110). À charge partielle, la pilote brûle tôt : de 1,5 à 3,6 % de plus en consommation spécifique, à calage égal. Le modèle ne crédite pas le calage que le calculateur optimise, la principale source du gain réel.

**La recirculation.** Une part des gaz d'échappement dans la charge, selon la charge et le régime : jusqu'à 15 % sur un essence (EGR externe refroidi), entre 30 et 55 % de charge, rien au ralenti ni à pleine charge ; jusqu'à 30 % sur un diesel à faible charge, rien au-delà de 75 % ; rien au-dessus de 85 % du régime maximal (supposés, dans les plages publiées). Sur un essence, la vitesse de flamme laminaire suit Metghalchi et Keck (1982), `S_L ∝ 1 − 2,06·x^0,77` (0,52 à 15 %), la combustion s'allonge en `S_L^−1/3` (×1,24), et le bruit de combustion baisse d'autant (−1,9 dB). La flamme diluée est plus froide de `x·ΔT_ad` : les pertes aux parois baissent selon Woschni (`h ∝ T^−0,53`, 22 % de l'énergie aux parois à charge partielle), et pour le même air frais le collecteur est plus plein de `1/(1 − x)` : moins de pompage. Consommation spécifique à 2000 tr/min et 2 bar : −2,7 % (de 2 à 5 % publiés) ; WLTC de la citadine : 6,76 → 6,56 L (−3 %). Sur un diesel, seul l'oxygène en moins (`1 − x/λ`) refroidit la flamme et ralentit la diffusion : la consommation ne bouge presque pas (−0,3 %), le bruit baisse de 0,4 à 0,7 dB. Un rotatif n'en a pas : il garde ses gaz brûlés d'une chambre à l'autre.

**Le filtre à particules.** Sur un diesel ou une injection directe d'essence. Un monolithe de 1,25 fois la cylindrée, 15 cm de long, 0,8 m² de parois par litre. La contre-pression suit Darcy dans la paroi (0,3 mm, k = 10⁻¹²) et le gâteau de suie (100 kg/m³, k = 3·10⁻¹⁴, Konstandopoulos et al.), plus l'entrée des canaux : 3,7 kPa propre, 16 kPa à la suie moyenne, 26 kPa plein, à pleine charge à 4000 tr/min (de 2 à 5 et de 15 à 30 kPa publiés). Le piston la paie, `Δp·V/4π` : −1,7 Nm et −1,1 kW au sommet, la combustion ne la voit pas. La suie suit un indice d'émission qui monte vers la limite de fumée (de 0,4 à 6 g/kg) ; le calculateur d'un diesel demande la régénération à 7 g/L et l'arrête à 1 g/L. La post-injection brûle dans le catalyseur d'oxydation et porte le gaz à 620 °C : `ṁ_carburant = ṁ_gaz·c_p·ΔT/(PCI·0,95)` ; la suie brûle selon Arrhenius (150 kJ/mol). À 2000 tr/min et 35 % de charge, une régénération dure 4 min 43 et coûte 190 g de gazole ; ce point remplit le filtre en une dizaine d'heures : de l'ordre de 0,5 % de surcoût moyen (de 1 à 3 % publiés). Ce carburant passe par `extraFuelGps`, comme celui de l'anti-lag : la consommation le lit, rien n'en revient. Un filtre d'essence se régénère seul, en coupure d'injection sur un filtre chaud. Le filtre démarre à mi-chemin entre deux régénérations, sa moyenne : une régénération ne se voit pas dans un trajet ordinaire. Dans la ligne, il prend place après le catalyseur : ses canaux perdent par viscosité et conduction (Kirchhoff, 0,0675 Np/m/√Hz à 0,55 mm de rayon), et ses parois sont une résistance en série, 0,20 ρc/S à la suie moyenne. −2,9 dB de 100 à 500 Hz, −4,9 de 500 à 2000, −5,7 de 2 à 8 kHz. Le diesel d'origine a déjà 6 dB de moins à l'échappement (`kDieselFilter`), attribués à « une turbine et un filtre » : avec ce réglage, une partie peut être comptée deux fois. À trancher par l'écoute et l'intégration ; le défaut ne change pas.

**Ce que je lis, ce que j'expose.** Je lis la température d'eau (`setCoolantC`, `PortFilmInput::coolantC`, `CarburetorInput::coolantC`, 90 °C par défaut), le carburant (`InjectedFuel`, `DieselFuel`, RON 95 et EN 590 par défaut), l'air d'admission (`intakeAirK`) et la pression de charge (`DieselPoint::intakeBar`). J'expose `chargeCooling` (refroidissement à la fermeture de l'admission et au point mort haut, pour le cliquetis), `vaporizationDropK`, `directFillGain`, `dieselBurn` (délai, prémélange, pente de pression, rendement), `smokeLimitLambda`, `egrRate`, `egrEfficiencyShare`, `exhaustStateOf` (débit, température et richesse des gaz) et `ParticulateFilter` (suie, contre-pression, régénération).

**Simplifications et limites.** Pas d'injection directe stratifiée ni de double injection ; pas de film à froid sur le piston d'une injection directe ; pas de NOx, de suie à l'écran, de niveau d'huile diluée par la post-injection. La rampe commune n'a ni multiples injections pilotes, ni régulation de la pression de rampe ; le tic de ses injecteurs n'est pas simulé, son claquement le couvre. La pompe mécanique n'est pas distinguée entre pompe en ligne, distributrice ou injecteur-pompe. Le filtre ne change pas la pression à la sortie de la turbine. Le gaz et les vues à l'écran ne montrent ni injecteur, ni filtre, ni recirculation. Les sources sont citées de mémoire : Heywood (1988, chapitres 7, 9 et 10), Zhao, Lai et Harrington (*Prog. Energy Combust. Sci.*, 1999), Anderson et al. (SAE 962018), Wyszynski et al. (SAE 2002-01-0839), Aquino (SAE 810494), Hardenberg et Hase (SAE 790493), Hiroyasu et Arai (1990), Metghalchi et Keck (*Combust. Flame*, 1982), Konstandopoulos et al. (SAE 2000-01-1016), SAE 2011-01-0930 ; les chiffres de PSA et de Denso viennent de leur communication. À recouper avant de les citer ailleurs. L'écoute reste à faire.

## La came

Le profil de came, le calage variable et ce qu'ils font au remplissage, au ralenti et au son : `core/src/cam.cpp`, recopié pour le dessin et le gaz à l'écran dans `web/src/lib/cam.ts`. La came d'origine ne passe par aucun de ces calculs (`camIsStock`) : les 29 empreintes n'ont pas bougé. Sur un rotatif et un deux-temps, il n'y a pas de came, et ses réglages sont ignorés.

**La loi de levée.** L(θ) = Lmax · g(x), avec x = (θ − axe)/demi-durée siège à siège et g(x) = (1 − x²)²(1 − x⁴) = 1 − 2x² + 2x⁶ − x⁸. C'est le polynôme 3-4-5-6 d'une came à simple arrêt, (1 − x²)³ (Norton, *Cam Design and Manufacturing Handbook*, de mémoire), rempli par (1 + x²) : levée, vitesse et accélération sont nulles au siège, donc continues avec le cercle de base. Ce remplissage donne une durée à 1,27 mm sur durée à 0,15 mm de 0,84 à 0,86, comme les catalogues américains (0,83 à 0,84, de mémoire), et une décélération au nez de 64 % de l'accélération d'ouverture maximale. g″(0) = −4, d'où la décélération au nez `camNoseDecelerationMs2` = 4·L·ω²/demi-durée², en carré du régime : 313 g à 7000 tr/min sur la came d'origine d'un 2 L. Un jeu de 0,25 mm (supposé) reste à rattraper avant que la soupape décolle.

**Le profil.** Les réglages se lisent comme une fiche européenne, à 1 mm de levée : durée, levée à la soupape, angle entre cames. L'axe d'admission est à l'angle entre cames après le point mort haut (came calée « droite »), l'échappement autant avant. La came d'origine, 240° à 1 mm, 110° entre cames, levée de 0,12 fois l'alésage (celle de `valvetrain.cpp`), ouvre l'échappement à 130°, le ferme à 370°, ouvre l'admission à 350° et la ferme à 590° : exactement les `kEvo`… du son, qui gardent leur valeur. Siège à siège, elle tient 308°. Une levée trop faible pour une durée trop longue ne peut pas tenir : le bossage, siège à siège, est borné à 420° pour ne jamais couvrir le point mort haut d'allumage, et la durée à 1 mm se lit à ce qui en reste (260° au plus à 5 mm de levée). Sous les 0,25 mm de jeu, la soupape ne décolle pas.

**Le remplissage, calculé.** Un cylindre à zéro dimension (masse, énergie, part de gaz brûlés), sur trois cycles, au demi-degré sous 3000 tr/min et au degré au-dessus :

- les soupapes en orifice compressible, section efficace Cd·(1/A_jupe² + 1/A_gorge²)^(−1/2), Cd = 0,7, jupe π·d·L, gorge 0,636·d², les diamètres de `valveTrainOf` ;
- l'admission : un conduit coulé de 0,15 fois la cylindrée unitaire, puis une colonne d'air de la section des gorges, qui a de l'inertie, ρ·L·du/dt = p_plénum − p_conduit − ½ρK·u|u| − ζρc·u, K = 1 et ζ = 0,15 (supposés) ; ce qui reflue contre la soupape y reste en bouchon et revient le premier ;
- l'échappement : 0,3 fois la cylindrée unitaire, puis un tube primaire de 0,62 m, ζ = 0,25, vers une contre-pression de 8 kPa au régime nominal, en carré du régime (supposé, ligne d'origine) ;
- la combustion, d'un coup au point mort haut : 0,75 × 2,9 MJ par kg d'air enfermé, soit 5 bar à l'ouverture de l'échappement, comme `tools/valve_filling.py`.

Le conduit est accordé pour la came d'origine : sa longueur sort de la résonance de Helmholtz avec le cylindre à mi-course, f = c/2π·√(A/(L·V)), placée à 2,5 fois la fréquence de rotation au pic de couple du modèle de base (Engelman, de mémoire : de 2 à 3). Rien n'y est ajusté à la came. On lit le travail du cycle, ∮p·dV : la pression moyenne indiquée nette, où comptent l'air enfermé, la détente perdue par une ouverture précoce et le pompage. `breathing` en reçoit le rapport à la came d'origine, frottements tenus à part, comme pour le carburateur : ((pme + pmf)·r − pmf)/pme. Quatorze régimes, de 600 tr/min à 1,25 fois le régime maximal, chacun partant de l'état laissé par le précédent ; un moteur coûte de 10 à 80 ms en natif, de 40 à 130 ms en WebAssembly (mesuré sur une machine chargée), et quatre sont gardés en mémoire. Le turbo, le compresseur et la boîte restent ceux de la came d'origine, comme pour le filtre.

**La fermeture de l'admission place le meilleur remplissage.** Fermée tard, la soupape laisse refluer ce qui est entré quand le piston remonte lentement, et garde ce que la colonne pousse encore quand il remonte vite. **La compression effective** se lit au même point : ε_eff = 1 + (ε − 1)·V(IVC)/V_d, bielle de 3,2 rayons de manivelle : 9,25 sur la came d'origine à 10,5, 8,3 sur une came de course (fermeture à 66° après le point mort bas). **Le croisement** laisse repasser le gaz brûlé, au ralenti surtout.

| 2 L, 86 × 86, 6800 tr/min, compacte de 1200 kg | Couple maximal | Puissance | 0 à 100 km/h | WLTC (`hot_hatch_na`) | Ralenti : collecteur, résiduels, COV |
|---|---|---|---|---|---|
| Origine, 240°/10,3 mm/110° | 173,4 Nm à 4100 | 96,8 kW à 6250 | 9,53 s | 9,06 L | 38,9 kPa, 15 %, 3,0 % |
| Route rapide, 265°/11/110° | 162,8 Nm à 4850 | 95,5 kW à 6550 | 10,10 s | 9,19 L | 44,5 kPa, 21 %, 5,2 % |
| Course, 280°/12/106° | 150,8 Nm à 4850 | 91,7 kW à 6800 | 10,60 s | 9,25 L | 49,4 kPa, 31 %, 20 % |
| Origine, rupteur à 8000 | 193,1 Nm à 4800 | 126,7 kW à 7350 | 8,14 s | | |
| Course, rupteur à 8000 | 172,1 Nm à 5650 | 129,3 kW à 8000 | 9,05 s | | |
| Déphaseur | 183,0 Nm à 3650 | 97,2 kW à 6300 | 9,37 s | 9,03 L | comme l'origine |
| Deux profils, bascule à 5200 | 184,0 Nm à 3600 | 96,8 kW à 6800 | 9,52 s | 9,00 L | 34,7 kPa, 14 %, 2,7 % |
| Déphaseur et deux profils | 190,1 Nm à 3600 | 97,3 kW à 6800 | 9,47 s | 8,99 L | 34,7 kPa, 14 %, 2,7 % |

Une came de course ne donne rien sans régime : à 6800 tr/min, elle perd 13 % de couple et 5 % de puissance ; avec un rupteur à 8000, elle gagne 2 % de puissance et déplace le pic de couple de 850 tr/min. C'est le sens connu (une came « route rapide » déplace le pic de 500 à 1000 tr/min et coûte du bas, d'après les catalogues de préparateurs, de mémoire), sans y avoir été calé. **Aucune courbe publiée d'un même moteur, came d'origine contre came de course, n'a pu être recoupée** : les chiffres ci-dessus sont ceux du calcul.

**Gaz résiduels et ralenti.** La fraction de gaz résiduels vient de la corrélation de Fox, Cheng et Heywood (SAE 931025, de mémoire) : x = 1,266·(OF/N)·(p_i/p_e)^−0,87·√|p_e − p_i| + 0,632·(φ/ε)·(p_i/p_e)^−0,74, pressions en kPa, avec le facteur de croisement OF = (1,45/B)(107 + 7,8Δθ + Δθ²)(L·ΣD/B²), en mm et en degrés à 1 mm, ΣD la somme des diamètres des soupapes d'admission (lecture supposée pour quatre soupapes). La pression au ralenti se résout : le cycle calculé, à la moitié de sa chaleur (l'avance est retardée pour garder une réserve de couple, supposé), doit fournir les frottements du moteur et 0,3 bar d'accessoires. La came d'origine tient 39 kPa, soit 18 inHg de dépression (de 17 à 21 en atelier, de mémoire) ; la came de course 49 kPa, 15 inHg, quand les ateliers citent de 8 à 12 inHg pour les cames les plus pointues : **le sens est juste, l'écart plus faible qu'en réel**.

**La dispersion des combustions.** Les gaz brûlés ralentissent la flamme laminaire : S_L = S_L0·(1 − 2,06·x^0,77) (Metghalchi et Keck, 1982). La dispersion de la pression moyenne indiquée suit son inverse : COV = 1,04 %·(S_L0/S_L)^1,62. Les deux constantes sont calées sur deux ordres de grandeur, 3 % à un ralenti d'origine et 10 % (la limite de conduite) vers 27 % de gaz brûlés (Heywood, chapitre 9, de mémoire) ; au-delà, des ratés. Un diesel s'enflamme de lui-même : rien de cela ne s'y applique.

**Le son.** La came change le calage des bouffées (les `evo`… du son, ceux d'origine tant que la came l'est), la section qu'elle découvre dans ses 60 premiers degrés (`ExhaustGas::setTiming` ; la durée de la bouffée en sort, par le calcul de « La bouffée »), et la pression à l'ouverture, lue dans le cycle calculé régime par régime. Le ralenti galope : à chaque explosion, la pression est tirée en loi normale (somme de trois tirages uniformes) avec l'écart que la came ajoute à la dispersion d'origine, √(COV² − COV₀²), les gaz résiduels pris au remplissage du moment ; sous 5 % de la pression attendue, c'est un raté. Une explosion plus faible lance moins le vilebrequin, de l'ordre de son à-coup au ralenti, et le régulateur l'efface en 0,25 s : le régime erre. Tout cela tire de son propre générateur, et ne décale aucun tirage du reste. Rendu à l'arrêt, `hot_hatch_na` au ralenti : les crêtes des bouffées se dispersent de 25 % sur la came d'origine (la dispersion propre du son, qui n'est pas une mesure), et d'autant sur 265°/11 mm et 280°/12/106° : rien de plus. Sur 300°/13/104°, une came que personne ne laisserait tourner à 775 tr/min, elle atteint 55 % : une explosion sur deux ou trois manque, et le régime erre de ± 6 ms par intervalle au lieu de ± 2,7.

**Le calage variable.** Le déphaseur d'admission a ± 20° de vilebrequin autour du calage de base (40° en tout, de l'ordre d'un VVT-i, de mémoire). Son meilleur calage à pleine charge sort du même cycle : trois calages, puis le sommet de la parabole qui passe par eux. Il avance l'admission en bas (de + 16 à + 20° sous 4000 tr/min) et la retarde en haut (− 9° à 7000, − 18° à 8000). Pied levé et au ralenti, il reste en butée retard, le moins de croisement possible ; il tourne à 150°/s (supposé). Une came à deux profils encadre le profil réglé : 25° et 15 % de levée de moins pour le doux, autant de plus pour le pointu (supposé, de l'ordre d'un VTEC). La bascule a lieu là où leurs courbes de couple se croisent, calculé, avec ± 2 % d'hystérésis, et seulement au-dessus de 60 % de remplissage (supposé). Le couple de la fiche est le meilleur des deux ; dans la bande d'hystérésis, les deux diffèrent de moins de 1 %, et le modèle de conduite ne le compte pas. À la bascule, chaque cylindre verrouille son culbuteur à sa prochaine fermeture d'admission, revenu sur le cercle de base : un tic à 4,5 kHz, de la moitié de l'énergie du tic du siège (une goupille de 5 g à 1 m/s contre une soupape de 40 g à 0,5 m/s, supposés), à son propre générateur.

**Fermer l'admission à part : les cycles d'Atkinson et de Miller** (`intakeClosingDeg`, `--intake-closing`, −110 à +80°). La came d'origine a la même durée des deux côtés : l'allonger pour fermer l'admission plus tard ouvrait aussi l'échappement plus tôt, et perdait à la détente ce qu'elle gagnait à la compression. Ce réglage ne touche que l'admission (`shiftedIntakeClosing`). Il n'y a pas de « moteur Atkinson » dans le modèle : le nom se lit sur le réglage, et le site pose d'un bouton la fermeture, le taux et la pression qui le font (`web/src/lib/cycles.ts`).

- **Plus tard, came fixe :** l'ouverture ne bouge pas, la came tient la soupape plus longtemps. **Plus tard, avec un déphaseur :** la came tourne d'autant, l'admission ouvre donc aussi plus tard et le croisement devient négatif (l'EPA lit de −35 à −10° sur les vrais, sauf à pleine charge). Ce calage tardif devient la butée retard, et la course va jusqu'à 20° au-delà de la came d'origine ; cinq calages y sont calculés au lieu de trois. **Plus tôt :** une came plus courte, qui lève moins dans le rapport des durées. C'est la vitesse de levée qui borne un bossage sur un poussoir ; les ressorts sont supposés dimensionnés pour cette came, et l'affolement ne la voit pas.
- **Le rapport d'Atkinson** est la détente effective sur la compression effective, à 1 mm de levée (`atkinsonRatio`, la définition de l'EPA) : 1,0 sur la came d'origine, 1,54 à +45°, 1,97 à +60°.
- **La consommation** voit maintenant ce que chaque gramme d'air donne : la pression moyenne du cycle calculé sur le remplissage, face à la came d'origine, multiplie le rendement. Le papillon n'étrangle que ce que la came laisse entrer. Avec un déphaseur, le calculateur prend à chaque charge le calage le plus sobre parmi ceux qui laissent entrer assez d'air (`ConsumptionModel::chooseCam`), et `DrivingModel` y mène la palette : c'est ce calage que le son entend. Au ralenti et pied levé, cela redonne la butée retard, ou presque.
- **Le cliquetis** part de cette fermeture, au calage de pleine charge du déphaseur s'il y en a un.

| Le même 1,8 L (80,5 mm, 6400 tr/min) | Couple maximal | Compression, détente effectives | Meilleur point | 2000 tr/min, 4 bar |
|---|---|---|---|---|
| Otto, 10:1 | 148,6 Nm | 8,8 et 8,8 | 247 g/kWh | 314 g/kWh |
| Otto, 13:1 | 155,8 Nm | 11,4 et 11,4 | 236 g/kWh | 304 g/kWh |
| Atkinson, 13:1, +45°, came fixe | 121,3 Nm | 7,4 et 11,4 | 267 g/kWh | 300 g/kWh |
| Atkinson, 13:1, +60°, déphaseur | 164,4 Nm | 5,8 et 11,4 | 231 g/kWh | 302 g/kWh |

**Face aux moteurs publiés, sans réglage.** Toyota a fait ce 1,8 L dans les deux cycles : 173 Nm à 10:1 en Otto, 142 Nm à 13:1 en Atkinson, soit 0,82 ; le modèle donne 0,82 ici, 0,81 dans le test (alésage de 81 mm). Un même moteur passé de 10,5 à 13:1 avec une fermeture tardive tombe de 250 à 234,5 g/kWh au meilleur point, soit −6,2 % (SAE 2016-01-0680, résumé) ; le modèle, de 245 à 232, soit −5,6 %. L'EPA mesure sur un 2,5 L à 13:1 une compression effective de 7:1 à charge partielle et de plus de 11:1 à pleine charge (SAE 2019-01-0249) : 7,4 et 11,4 ici, à +45°. **Le niveau absolu, lui, est plus haut que les meilleurs :** ce 2,5 L atteint 39,8 % de rendement, le modèle 36,3 % ; ses frottements sont ceux d'un moteur ordinaire, et il n'a ni recirculation refroidie, ni combustion accélérée par un fort tourbillon.

**Ce que le cycle seul rapporte est petit.** À taux égal, la fermeture tardive gagne de 1 à 1,5 % à charge moyenne : le papillon étrangle moins, mais il étrangle encore. Le reste vient du taux plus haut qu'elle autorise. Sur `hot_hatch_na`, le cycle WLTC passe de 9,06 à 8,81 L avec 13:1, et à 8,77 avec 13:1, +60° et un déphaseur ; avec une came fixe à +45°, à 8,96 seulement, parce que le moteur, moins fort, passe plus de temps à pleine charge et s'y enrichit. Un hybride y échappe par son moteur électrique, qui n'est pas modélisé.

**Miller : les deux écoles.** Un 1,5 L turbo à 10,5:1 et 0,9 bar, puis à 12,5:1 et 1,3 bar. La marge au cliquetis est lue à 2500 tr/min, à pleine charge :

| | Couple à 1500, 3500 et 5500 tr/min | Puissance | Marge | Meilleur point |
|---|---|---|---|---|
| Otto, 10,5:1, 0,9 bar | 193, 220, 188 Nm | 108 kW | +1,2° | 238,5 g/kWh |
| 12,5:1, 1,3 bar, came d'origine | 238, 272, 232 Nm | 134 kW | −4,7° | 228,5 g/kWh |
| 12,5:1, 1,3 bar, fermeture +30° | 101, 220, 215 Nm | 129 kW | +7,4° | 234,5 g/kWh |
| 12,5:1, 1,3 bar, fermeture −100° | 224, 166, 71 Nm | 62 kW | +1,9° | 228,9 g/kWh |

Fermer tard renvoie de l'air et laisse un moteur creux en bas ; fermer très tôt garde le bas et étouffe le haut. Le second est le choix du 1.5 TSI evo de Volkswagen (12,5:1, 96 kW), et **le modèle y perd trop de puissance** : sa came d'origine est longue pour un petit turbo, et son déphaseur n'a que 20° pour rouvrir le haut. Une fermeture avancée de 50 à 70° n'est pas un cycle de Miller : elle ferme près du point mort bas, remplit mieux à bas régime et cliquette davantage.

**Ce que la came expose aux autres sujets**, en fonctions pures de `cam.hpp` : `intakeClosingAbdcDeg`, `effectiveCompressionRatio`, `valveOverlapDeg`, `overlapFactor` et `residualGasFraction` (qui reçoivent les pressions en paramètres), `combustionCov`, `camDurationAtLiftDeg`, `camProfileOf` (levée et durée effectives), `camNoseDecelerationMs2`. Elle lit le régime d'affolement des soupapes en paramètre de `camSwitchRpm` : un second profil qui ne servirait qu'au-delà ne bascule pas. Elle lit aussi `compressionRatio`.

**L'air du jour** (finitions). Le cycle respire l'air du jour (atmosphère) : pression et température au plénum, vitesse du son de l'amortissement du conduit, et une perte de la ligne qui suit ρv², donc la pression où le gaz débouche. Le conduit, accordé dans l'air de référence, garde sa longueur. En altitude seule, toutes les pressions changent ensemble, et un écoulement compressible à même température n'en dépend pas : sur le 2 L à deux profils, la bascule reste à 5178 tr/min à 3000 m. La chaleur déplace l'accord comme la vitesse du son, en √T, et la bascule un peu plus : 4963 tr/min par −20 °C, 5555 par 45 °C (√T donnerait −7 % et +4 % ; le croisement de deux courbes se déplace plus ou moins que chacune). Dans l'air de référence, rien ne change au bit près.

**Ce qui n'est pas modélisé.** Le tube primaire n'est pas accordé à la came : le balayage par l'onde d'échappement reste celui d'un tube amorti. Le cycle n'a qu'un γ et pas de transfert de chaleur. La consommation lit le travail tiré de l'air au meilleur calage de chaque profil, sans les gaz résiduels en plus qu'une came de course garde à charge partielle. Le gaz à l'écran et le dessin suivent le profil de base, sans le déphaseur ni la bascule en direct, et le gaz ne suit pas la levée. L'affolement n'a ici aucune conséquence : il appartient aux culbuteurs. **Rien n'a été écouté** : à faire, `revforge-render --out ralenti.wav --preset hot_hatch_na --scenario idle --seconds 8 --cam-duration 300 --cam-lift 13 --lsa 104`, la même chose sans les options de came, et `--vvt two_step --scenario launch --listener bay` pour la bascule.

## Les culbuteurs et l'affolement

`Camshaft::Ohv` ne se fait plus passer pour un simple arbre : un seul arbre dans le bloc pour tout le moteur, des poussoirs hydrauliques, des tiges, des culbuteurs de rapport 1,6 et deux soupapes en ligne sous une culasse en coin. L'affolement des soupapes, lui, vaut pour toutes les distributions. Tout est dans `core/src/valve_float.cpp` (fonctions pures) et `core/src/valvetrain_sound.cpp` (les deux bruits, chacun à son générateur). `revforge-render --valves 1` imprime la distribution d'un réglage.

**Les pièces, ramenées à la soupape.** Ce que voit le ressort est la masse équivalente m = m_soupape + m_coupelle + m_ressort/3 + m_godet + I_culbuteur/L² + (m_poussoir + m_tige)/R², R étant le rapport du culbuteur : ce qui est côté came bouge R fois moins vite. Une soupape pèse comme une tête pleine de 6,5 mm d'épaisseur équivalente (44 g à 33 mm, 103 g à 50,8 mm, l'ordre de vraies soupapes, de mémoire) ; coupelle 18 %, ressort 90 % (un tiers suit), godet 70 %, culbuteur de simple arbre 80 %, culbuteur embouti 60 %, poussoir 85 % de la soupape (supposés d'après des pièces courantes). Un bras pivotant entre ses bouts donne I/L² = m (R² − R + 1)/(3R²). La tige fait 2,1 fois la course (183 mm sur un Small Block, 188 sur un LS), un tube de 0,155 fois la tête (6 mm au moins) alésé à 60 %. Les raideurs s'ajoutent en série, vues de la soupape : queue E·A/L, came et godet 30 kN/mm, bras de culbuteur 12 kN/mm, colonne d'huile du poussoir 40 kN/mm et tige E·A/L, ces deux dernières multipliées par R² (ordres de grandeur supposés). D'où f_n = √(k/m)/2π :

| 2 L, 86 × 86 | Masse ramenée | Fréquence propre | Ressort posé, ouvert |
|---|---:|---:|---:|
| Double arbre | 94 g | 2,2 kHz | 231 N, 579 N |
| Simple arbre | 117 g | 1,15 kHz | 287 N, 717 N |
| Culbuteurs | 147 g | 800 Hz | 361 N, 903 N |
| LS1, 99 × 92, 6000 tr/min | 203 g | 716 Hz | 489 N, 1222 N (110 et 275 lb) |
| Small Block 350, 101,6 × 88,4, 5500 tr/min | 215 g | 708 Hz | 445 N, 1113 N (100 et 250 lb) |

Les ressorts publiés (de mémoire) : 80 et 200 lb sur un Small Block de série, 76 à 85 et 220 à 240 lb sur un LS1, 105 et 280 lb sur un LS6. Le modèle est 20 à 25 % au-dessus du Small Block, entre les deux LS. Les fréquences propres publiées sont de 2 à 3 kHz pour une attaque directe et de 500 à 900 Hz pour des culbuteurs.

**La décélération au nez.** La loi de levée accélère en demi-sinus sur chaque flanc, puis décélère en demi-sinus sur les 60 % du milieu de l'ouverture (supposé : une came de route décélère sur la moitié aux deux tiers de son ouverture, moins fort qu'elle n'accélère). La levée vaut L = v_max·T·s avec s = (1 − f)/4 + f/π, f = 0,6, et la décélération au nez a = π·v_max/(f·T), soit a = π·L·ω²/(f·s·D²) ≈ 18·L·ω²/D², D étant la durée en radians de vilebrequin. Elle suit le carré du régime. La came d'origine lève 0,12 fois l'alésage (`valvetrain.cpp`) sur 240° (le son, `kEvo` à `kEvc`) : 613 g au nez à 7200 tr/min sur 86 mm d'alésage, l'ordre des cames de route.

**Le ressort d'origine.** Le constructeur le dimensionne en cinématique pour la came d'origine : à pleine levée, F = 1,25·m·a(zone rouge), et la force posée vaut 2,5 fois moins (80 et 200 lb, 105 et 280 lb). La souplesse de la chaîne n'y est pas : c'est elle qui sépare les distributions. Une zone rouge plus haute, c'est un ressort plus fort : le préréglage décrit le moteur tel que son constructeur l'a fait tourner.

**Le régime d'affolement.** La soupape quitte la came quand l'inertie, amplifiée par la chaîne, dépasse le ressort au nez. Au premier ordre, la décélération vue de la soupape vaut a/(1 − (f_d/f_n)²), f_d = 1/(2·f·T) étant la fréquence du demi-sinus de décélération. D'où m·α·N²/(1 − β·N²) = F, soit N² = F/(m·α + β·F), avec a = α·N² et (f_d/f_n)² = β·N². Avec le ressort d'origine, N_f = N_r·√(1,25/(1 + 1,25·β·N_r²)) : la marge du constructeur, moins ce que la chaîne lui prend. `valveFloatRpm(const EngineConfig&)` la donne ; le rupteur et la came la liront.

| Préréglage, ressorts d'origine | Zone rouge | Affolement | Marge |
|---|---:|---:|---:|
| `city_14` | 6200 | 6921 | +11,6 % |
| `four_cyl_sport` | 7200 | 8027 | +11,5 % |
| `three_cyl_turbo` | 6000 | 6698 | +11,6 % |
| `hot_hatch_turbo` | 6500 | 7252 | +11,6 % |
| `hot_hatch_na` | 7300 | 8140 | +11,5 % |
| `five_cyl_turbo` | 7000 | 7807 | +11,5 % |
| `inline_six` | 8000 | 8913 | +11,4 % |
| `v6_gt` | 6500 | 7251 | +11,5 % |
| `flat_six` | 7800 | 8682 | +11,3 % |
| `boxer_four_turbo` | 6800 | 7578 | +11,4 % |
| `v8_cross_plane` | 6000 | 6692 | +11,5 % |
| `v10_open` | 8500 | 9467 | +11,4 % |
| `v12` | 8900 | 9901 | +11,2 % |
| `diesel_four` | 4500 | 5026 | +11,7 % |
| `retro_coupe` (simple arbre) | 6400 | 7099 | +10,9 % |
| `v8_supercharged` | 6400 | 7133 | +11,5 % |
| `carb_twin_cam` | 6400 | 7140 | +11,6 % |
| `twin_rotor_13`, `electric` | — | sans soupapes | — |

Tous restent de 11 à 12 % au-dessus de leur zone rouge, où le rupteur coupe : rien ne change au défaut, et les 29 empreintes sont restées. C'est l'ordre des affolements connus, de 5 à 15 % au-dessus du rupteur ; le LS1 en sort à 6584 tr/min pour 6000, ses ressorts d'origine étant donnés bons jusqu'à 6300 à 6500 environ. Sur des culbuteurs, la chaîne prend 1 à 2 points de plus de la marge (de +7,9 à +10,9 % sur ces mêmes moteurs) : ils peuvent tourner haut, mais au prix de ressorts bien plus forts, qui frottent.

Une came plus pointue avec ses ressorts d'origine abaisse l'affolement : sur `hot_hatch_na`, 12,5 mm de levée sur 200° le font tomber à 6490 tr/min, sous la zone rouge ; des ressorts raides le remontent à 7394. La came réglable lit ces nombres par `camLobeOf` (`camLiftMm`, `camDurationDeg`, 0 d'origine) ; le ressort, lui, reste celui de la came d'origine.

**Des ressorts raides.** 30 % de force en plus, posés comme ouverts (de 24 à 50 % sur les ressorts de préparation courants) : l'affolement monte d'environ √1,3, de 13 à 14 %. Le frottement came-poussoir suit la charge, donc 30 % de plus sur lui : +0,03 bar à 6000 tr/min sur un 2 L de 86 mm de course, de 1 à 4 % du frottement total, plus au ralenti où la came pèse le plus. Comme le reste du frottement de distribution, il est pris au couple au frein dans `breathing` (rapporté à 12 bar de pression moyenne indiquée, comme `sohcBreathingRatio`) et ajouté à `frictionTorqueNm`, que lisent la conduite et la consommation.

**Au-delà de l'affolement.** La force demandée dépasse le ressort d'un rapport ρ = (N/N_f)²·(1 − β·N_f²)/(1 − β·N²). La soupape ne décélère plus qu'à 1/ρ de ce que veut la came : elle reste en l'air ρ fois plus longtemps, et l'admission ferme en retard de Δθ = f·D·(ρ − 1), borné par le flanc de fermeture ((1 − f)·D/2, 48° d'origine). Le piston remonte pendant ce temps et repousse la charge : le cylindre en garde V(fermeture + Δθ)/V(fermeture), bielle de 1,6 course et taux d'origine. La soupape retombe à v_flanc·(1 − 1/ρ), v_flanc = L·ω/(s·D), au lieu de la vitesse de la rampe de fermeture (0,013 mm par degré, supposé), et rebondit : chaque rebond garde e = 0,5 de la vitesse (supposé) et dure 2·e·m·v/F₀. Le rebond est chaotique : chaque cycle garde sa charge à ± la perte moyenne près. Sur `hot_hatch_na`, à 10 % au-delà : 30° de retard, 79 % de la charge gardée, une arrivée à 1,3 m/s pour 0,7 m/s sur la rampe. La courbe de couple plonge (`valveFloatShare`, exactement 1 en dessous), et le son suit.

**Le frottement et l'inertie des culbuteurs.** Le frottement came-poussoir d'un double arbre suit Patton, Nitschke et Heywood (C = 133, voir « Le simple arbre ») ; le simple arbre en a 50 %. Le ressort étant dimensionné sur la masse ramenée, et la came le voyant multiplié par le rapport, les culbuteurs en ont (m·R)_culbuteurs/(m·R)_simple arbre fois plus que le simple arbre : 2,2 fois le double arbre sur le 2 L, 0,144 bar à la zone rouge contre 0,067 et 0,100. C'est de 3 à 10 % du frottement total, le plus au ralenti. Un seul arbre dans le bloc pour tout le moteur, au lieu de deux par rangée : de −0,1 à −0,3 % d'inertie. Les poussoirs et les tiges vont et viennent : leur énergie, ramenée au vilebrequin, pèse moins de 10⁻⁵ kg·m², négligée.

**Le remplissage des culbuteurs.** Deux soupapes en ligne, le long du vilebrequin, sont bornées par le même bord et le même pont que deux soupapes en travers : la même section que le simple arbre, donc le même décrochage en haut, le même accord plus bas, la même bouffée allongée. Ce qui distingue vraiment une culasse à culbuteurs n'est pas modélisé : le pincement des conduits par les tiges, la paroi qui masque des soupapes en ligne, la culasse hémisphérique d'un Hemi.

| Moteur | Distribution | Couple maximal | Puissance maximale | 0 à 100 km/h | WLTC | Affolement |
|---|---|---|---|---|---|---|
| 2 L, 86 × 86, 6500 tr/min, compacte de 1200 kg | double | 168,5 Nm à 3900 | 89,9 kW à 5950 | 9,95 s | 8,40 L | 7251 |
| | simple | 166,9 Nm à 3050 | 79,7 kW à 5700 | 10,38 s | 8,48 L | 7205 |
| | culbuteurs | 166,2 Nm à 3050 | 79,5 kW à 5700 | 10,40 s | 8,58 L | 7140 |
| | culbuteurs, ressorts raides | 165,6 Nm à 3100 | 79,2 kW à 5700 | 10,44 s | 8,69 L | 8099 |
| `hot_hatch_na` | double | 194,1 Nm à 4500 | 117,8 kW à 6750 | 8,72 s | 9,07 L | 8140 |
| | culbuteurs | 188,2 Nm à 3400 | 95,8 kW à 6100 | 9,44 s | 9,16 L | 7985 |
| | culbuteurs, ressorts raides | 187,5 Nm à 3400 | 95,5 kW à 6100 | 9,46 s | 9,25 L | 9047 |
| `v8_cross_plane` | double | 428,9 Nm à 3700 | 214,0 kW à 5550 | 6,95 s | 13,90 L | 6692 |
| | simple | 424,0 Nm à 3000 | 194,5 kW à 5400 | 6,78 s | 14,13 L | 6646 |
| | culbuteurs | 422,3 Nm à 3000 | 193,8 kW à 5400 | 6,78 s | 14,35 L | 6592 |
| | culbuteurs, ressorts raides | 420,7 Nm à 3000 | 193,1 kW à 5400 | 6,78 s | 14,56 L | 7478 |

Face au simple arbre, les culbuteurs ne perdent que leur frottement : −0,4 % de couple, +1 à +1,6 % au WLTC. Face au double arbre, c'est surtout la section de deux soupapes qui coûte. Un vrai couple : la Corvette de 1992, LT1 à culbuteurs (101,6 × 88,4, rupteur vers 5700), 224 kW à 5000 et 461 Nm à 3600 ; la ZR-1, LT5 à double arbre (99 × 93, 7000), 280 kW à 5800 puis 302 kW (chiffres de mémoire). Le modèle donne 208 kW à 5200 et 472 Nm à 2850 au premier, 315 kW à 6450 et 542 Nm à 4350 au second : un écart de 1,52 au lieu de 1,25 à 1,35. Le sens est juste, l'écart trop grand : la zone rouge plus haute du LT5 pousse aussi sa pression moyenne (`naturalBmep`), et le LT1 avait ses propres conduits et sa propre came. Rien n'a été ajusté pour coller à ces chiffres. Deux autres moteurs à tiges, réglés comme eux (de mémoire) : le Ford Windsor 302 HO (101,6 × 76,2), 168 kW à 4200 et 407 Nm à 3200, que le modèle donne à 173 kW à 5300 et 386 Nm à 2850 (zone rouge de 5800 supposée), soupapes affolées à 6376 tr/min ; le BMC série A de 1275 cm³ de la Mini Cooper S (70,6 × 81,3), 57 kW à 5800 et 107 Nm à 3000, que le modèle donne à 51 kW à 5700 et 106 Nm à 3100 (zone rouge de 6500), 97 g en mouvement à chaque soupape, une chaîne à 964 Hz, soupapes affolées à 7179 tr/min.

**Le son des poussoirs.** À chaque ouverture, le corps du poussoir, poussé par la came sur sa rampe, rattrape la course de fuite du plongeur et frappe tout ce qui est au-dessus : la tige, le culbuteur et la soupape, vus du poussoir multipliés par R². L'impulsion vaut μ·v, μ étant la masse réduite des deux côtés et v la vitesse de la rampe divisée par le rapport. Rapportée à celle du culbuteur d'un simple arbre qui rattrape son jeu sur la queue (`kRockerShare`, le seul niveau supposé de cette chaîne), elle donne 1,79 fois plus sur le V8 : +5 dB. Le choc fait sonner la tige en flexion, à son deuxième mode d'une poutre appuyée, 4·(π/2L²)·√(EI/ρA) : 2,1 kHz sur le V8, 1,9 à 2,9 kHz sur les moteurs publiés. Il rayonne par le couvre-culasse, comme le culbuteur, et à son propre générateur. Mesuré face au simple arbre au ralenti (800 tr/min) : relief de la bande du choc en fenêtres de 1 ms +1,7 dB sous le capot, +0,01 dB dehors, et la bande 8-16 kHz face à 500-2000 Hz ne bouge pas dehors (−67,29 dB contre −67,29). Le choc ne passe donc pas devant l'échappement. Un rattrapage mécanique (poussoirs à jeu) frapperait plus fort ; le modèle suppose des poussoirs hydrauliques, dont le film d'huile n'est pas modélisé autrement.

**Le son de l'affolement.** Moins de charge, ce sont des bouffées plus faibles ; un rebond chaotique, des cycles inégaux ; une soupape qui retombe vite, un siège qui claque. Le claquement suit la vitesse d'arrivée (impulsion m·v), rapportée au tic d'origine du siège, calé au ralenti où la soupape se pose à la vitesse de la rampe à ce régime, et à son propre générateur ; il finit ses rebonds quand le régime retombe. Mesuré sur `hot_hatch_na`, face au même moteur dont les soupapes ne s'affoleraient jamais : à 15 % au-delà (9361 tr/min), −2,1 dB(A) dehors et un écart d'énergie d'un cycle à l'autre de 0,27 au lieu de 0,10 ; à 25 % au-delà, +1,1 dB sous le capot entre 6 et 12 kHz. Sous l'affolement, le son est identique au bit près (test). En conduite, le rupteur arrête le moteur avant l'affolement d'origine : il ne s'entend qu'avec une came plus pointue, ou un rétrogradage qui fait passer le moteur au-delà.

**Ce que lisent et exposent les autres sujets.** Exposés : `valveFloatRpm(const EngineConfig&)` (0 sans soupapes), et pour un réglage donné `valvetrainParts`, `valveSpringOf`, `noseDecelerationMs2`, `valvetrainProfileOf`, `floatOverload`, `floatTrappedShare`, `valveFloatShare`. Lus comme paramètres : `camLiftMm` et `camDurationDeg` (`camLobeOf`, 0 d'origine), dont la fermeture de l'admission se déduit à cheval sur l'axe de came (50° après le point mort bas d'origine) ; `compressionRatio` (0 : la règle du démarreur). Un rotatif et un deux-temps n'ont pas de soupapes (`hasValves`) : rien de tout cela ne s'y applique.

**Ce qui est supposé, et ce qui manque.** Une chaîne à un degré de liberté, amplifiée au premier ordre : ni rebond de la tige, ni pompage du poussoir hydraulique quand la soupape s'affole (il la tiendrait ouverte), ni flexion de l'arbre. La marge de 1,25, la loi de levée, les parts des pièces et les raideurs sont supposées, chiffrées depuis quelques pièces connues de mémoire. La soupape d'échappement, plus légère, n'est pas calculée à part : celle d'admission s'affole la première. Les gaz résiduels d'un échappement qui ferme tard ne sont pas comptés. La vue dessine toujours une culasse en coin, soupapes en ligne.

**À l'écran.** `engineLayout` déduit l'arbre dans le bloc de l'architecture : au fond du V, au-dessus des contrepoids, ou sur le flanc d'admission d'un moteur en ligne (`blockCamPosition`). Les culbuteurs reprennent le levier du simple arbre, retourné : la queue penche vers l'échappement, la tige monte côté admission, et l'axe du poussoir vise le patin à mi-levée. Le poussoir monte de la levée divisée par le rapport (`lifterTop`), le patin suit l'angle exact du culbuteur (`rockerPad`), et la tige va de l'un à l'autre : sa longueur varie de moins de 3 % de l'alésage sur un tour (`culbuteurs.spec.ts`). Le gaz à l'écran garde la section de deux soupapes (`twoValves`, `valves.ts`). Le volet de la distribution affiche le régime d'affolement, la masse ramenée et les ressorts que calcule le C++ (`rf_valve_sheet`).

**Écoute à faire.** Le tic des poussoirs : `revforge-render --out ralenti_culbuteurs.wav --preset v8_cross_plane --cam ohv --scenario steady --rpm 800 --listener bay`, face à `--cam sohc` et `--cam dohc`, puis dehors (`--listener outside`). L'affolement : `revforge-render --out affolement.wav --preset hot_hatch_na --cam-lift 12.5 --cam-duration 200 --scenario lap`, face à `--springs stiff`, et `--scenario steady --rpm 9000 --listener bay` face à 7500.

## La régulation de pression

Trois façons de tenir la pression d'un turbo (`boostControl`, `--boost-control`), dans `core/src/boost_control.cpp`. `TurboCharger` ne reçoit qu'une entrée de plus, `TurboInput::gateDemand` : négative, c'est le ressort, et rien ne change au bit près. Sur un compresseur mécanique, le réglage n'a pas de sens : il n'a pas de wastegate, sa pression suit le vilebrequin. Il y est ignoré au bit près, et le volet ne le propose que sur un turbo.

### Le ressort (`spring`), le modèle d'origine

Une membrane, poussée par la pression de charge au-dessus de l'air ambiant, ouvre la wastegate contre un ressort. Dans `TurboCharger::step` :

  g* = clamp((p + τa·dp/dt − p₀ − (1 − 0,2·b)·Δp) / (b·Δp), 0, 1),  puis  dg/dt = (g* − g)/τg

avec Δp la pression du préréglage, b = 0,12 la bande du ressort (sa raideur rapportée à la membrane), τa = 0,12 s une anticipation, τg = 0,05 s l'inertie de la tige. La précharge ouvre à 97,6 % de Δp, la wastegate est grande ouverte 12 % plus haut. `springGateDemand` refait ce calcul en fonction pure, vérifiée au bit près face au pas du turbo.

**Dérive en haut (« creep »).** À l'équilibre, p − p₀ = Δp·(0,976 + 0,12·g) : plus le moteur tourne, plus il y a de gaz à jeter, plus la wastegate doit s'ouvrir, et plus la membrane doit voir de pression. Plein gaz à régime tenu, écart à Δp :

| | 2500 tr/min | 3500 | 4500 | 5500 | 6500 |
|---|---:|---:|---:|---:|---:|
| `hot_hatch_turbo` (1,3 bar) | −0,9 % | +0,7 % | +1,5 % | +2,0 % | +2,1 % |
| `three_cyl_turbo` (1,2 bar) | +0,7 % | +2,2 % | +3,0 % | +3,3 % | +3,4 % (6000) |
| `five_cyl_turbo` (1,5 bar) | −1,3 % | +0,4 % | +1,3 % | +1,8 % | +2,1 % (7000) |
| `diesel_four` (1,8 bar) | −1,4 % | −0,7 % | −0,5 % (4500) | | |

L'autre dérive, celle d'une wastegate trop petite qui sature, n'existe pas sur les préréglages : elle ne s'ouvre jamais à plus de 0,49 (`wastegateK` vaut deux fois la turbine).

**Dépassements.** Il n'y en a presque pas : moins de 0,1 % sur un coup de gaz à régime tenu, grâce à l'anticipation de 0,12 s, qu'une membrane purement pneumatique n'a pas. Chiffré sans elle (copie de `turbo.cpp` hors du dépôt) : 2 à 19 % de dépassement, puis une oscillation qui ne s'éteint pas en 8 s, l'arbre et la soupape se renvoyant la balle. Retirer l'anticipation au défaut pour obtenir ce dépassement changerait toutes les empreintes turbo, et laisserait la pression osciller : le ressort reste tel quel.

### L'électronique (`electronic`)

C'est la chaîne d'un calculateur : capteur de pression absolue, tâche de régulation, électrovanne découpée, membrane. Comme sur les wastegates à dépression (BMW N54 et N55, de mémoire), la membrane est ouverte au repos par son ressort et fermée par le vide que règle l'électrovanne : une panne ouvre la wastegate.

- **La cible.** Une pression *absolue* : p_c = p_réf + Δp, p_réf = 101 325 Pa, l'atmosphère de la calibration. Elle baisse avec le régime là où le compresseur dépasserait la vitesse que ses roues supportent : `turboSteady` donne, à chaque régime, le rapport de pression où la limite de 520 m/s mord, et la cible y est ramenée (r_max·p_ambiant). Sur les préréglages, au niveau de la mer, cette limite ne mord pas : la cible est plate.
- **L'électrovanne.** 25 Hz, 5 ms pour s'ouvrir, 3 ms pour se fermer (ordres de grandeur supposés). Le rapport cyclique est pris au début de chaque période. Rapport effectif : 0 si l'impulsion est plus courte que l'ouverture (rapport < 12,5 %), 1 si la pause est plus courte que la fermeture (> 92,5 %), sinon D + (t_f − t_o)·f. Le vide de la membrane suit en 40 ms (son tuyau, supposé), l'ouverture vaut 1 − vide, puis la même inertie de 50 ms que le ressort.
- **Le PID.** Tâche de 10 ms, forme idéale : u = u_ff + Kc·e + I + D, borné à [0, 1]. La dérivée porte sur la mesure, pas sur l'écart (pas de coup quand la cible saute), filtrée à τD/10. La précommande u_ff est le rapport cyclique qui tient l'ouverture d'équilibre de `turboSteady` à ce régime, interpolée entre la cible et la mi-pression, en rapport de pression.
- **L'anti-emballement.** Intégration conditionnelle (Åström et Hägglund, *Advanced PID Control*, 2006) : l'intégrale s'arrête quand l'électrovanne est en butée et que l'écart l'y pousse, et quand la pression rejoint d'elle-même la cible avant τI (|dp/dt|·τI > |e|). Bien sous la cible, quand la précommande et l'action proportionnelle saturent seules, la boucle est ouverte : l'intégrale repart de zéro, comme un calculateur qui sort de régulation. Sans cela, après des montées en mi-pédale, la reprise en quatrième gardait l'intégrale d'avant : crête de +27 % au lieu de +8 % sur `three_cyl_turbo`.

**Le réglage des gains : un banc, puis SIMC.** À la configuration, un `TurboCharger` est tenu plein gaz à 40, 55, 70 et 88 % du régime maximal, wastegate fixée à son ouverture d'équilibre, puis on la ferme d'un point. La réponse de la pression donne un modèle du premier ordre à retard, δp = K·e^(−θs)/(τs + 1)·δu, par la méthode des deux points de Smith (28,3 % et 63,2 % : τ = 1,5·(t₆₃ − t₂₈), θ = t₆₃ − τ) ; la valeur finale est prolongée par le Δ² d'Aitken. Le retard effectif ajoute une demi-période de tâche et de découpage. La règle SIMC de Skogestad (*Journal of Process Control* 13, 2003) avec τc = θ donne Kc = τ/(2Kθ), τI = min(τ, 8θ), et τD = 40 ms compense le tuyau de la membrane. Les gains sont interpolés en régime, comme les tables d'un calculateur. Mesuré par le test, sur la boucle linéarisée complète (retards, tuyau, dérivée filtrée) :

| | K (bar par ouverture) | τ | θ | Kc (par bar) | τI | Marge de phase | Marge de gain |
|---|---:|---:|---:|---:|---:|---:|---:|
| `hot_hatch_turbo`, 2600 tr/min | 20,2 | 1,08 s | 0,076 s | 0,28 | 0,84 s | 57° | 3,0 |
| `hot_hatch_turbo`, 5720 tr/min | 7,6 | 0,65 s | 0,098 s | 0,37 | 0,69 s | 61° | > 100 |
| `five_cyl_turbo`, 2800 tr/min | 31,1 | 1,27 s | 0,071 s | 0,22 | 0,81 s | 55° | 3,0 |
| `diesel_four`, 3150 tr/min | 14,6 | 0,68 s | 0,10 s | 0,20 | 0,72 s | 61° | > 100 |

Le gain du banc retrouve, à 25 % près, celui que donnent deux équilibres voisins de `turboSteady`.

**Face au ressort**, coup de gaz plein pied après 8 s à mi-charge, régime tenu (`tests/boost_control_test.cpp`) :

| | Erreur établie | 90 % de la pression | Dépassement |
|---|---|---|---|
| Ressort, `hot_hatch_turbo` 3500 / 5980 tr/min | +0,8 % / +2,1 % | 0,68 s / 0,51 s | < 0,1 % |
| Électronique, idem | −0,03 % / −0,007 % | 0,62 s / 0,45 s | 3,9 % / 1,9 % |
| Ressort, `three_cyl_turbo` 3300 / 5520 tr/min | +2,0 % / +3,3 % | 0,48 s / 0,43 s | < 0,1 % |
| Électronique, idem | −0,01 % / −0,002 % | 0,40 s / 0,34 s | 2,7 % / 5,3 % |

Plus de dérive, une montée de 6 à 21 % plus courte (l'électrovanne tient la wastegate fermée jusqu'au bout, là où le ressort commence à s'ouvrir à 97,6 %), mais un dépassement : 1 à 6 % au-dessus de 3000 tr/min, 9 % à 2500 tr/min. En voiture, en quatrième depuis 1800 tr/min (`--scenario turbo`), le régime montant : +5,9 % en crête sur `hot_hatch_turbo`, +8,4 % sur `three_cyl_turbo`, face à +1,8 et +2,5 % pour le ressort, qui sont sa dérive. Sans anti-emballement : +137 % à 2500 tr/min, +102 % à 3500, et encore 1 à 3 % trop haut au bout de 12 s.

**Les zones mortes.** Quand la wastegate n'a presque rien à jeter, en bas du régime où la cible devient atteignable, l'ouverture voulue tombe entre 0 et 12,5 %, que l'électrovanne ne sait pas tenir : elle alterne entre les deux bouts, et la pression oscille de ±2 % vers 2,7 Hz (`five_cyl_turbo` et `diesel_four` vers 2500 tr/min). C'est la limite d'une électrovanne découpée ; une fréquence plus basse ou une électrovanne plus rapide la réduit.

**L'altitude.** La membrane du ressort respire l'air ambiant : elle tient Δp au-dessus de lui, donc moins de pression absolue, moins d'air, en altitude. Le calculateur vise une pression absolue : à 2000 m (79 495 Pa en atmosphère standard), il demande 0,218 bar de plus au-dessus de l'air ambiant, donc un rapport de pression plus grand, un arbre plus rapide, plus de retard, jusqu'à la limite des roues, qui est un rapport de pression et fait baisser la cible absolue. La pression ambiante est un paramètre (`BoostControlInput::ambientPa`, `boostTargetPa`), à 101 325 Pa tant que l'atmosphère n'est pas branchée ; `turboSteady` et le turbo, eux, gardent encore leur atmosphère fixe.

### Selon le rapport (`by_gear`)

La même régulation, avec une cible bornée sur chaque rapport par le couple qu'il peut passer, tiré de la voiture et non d'une table :

- la force que passent les pneus moteurs, report de charge compris (l'accélération qu'elle donne charge l'arrière) : F = μ·m·g·f/(1 + μ·h/L) en traction, μ·m·g·(1 − f)/(1 − μ·h/L) en propulsion, μ·m·g en intégrale, avec μ = 1,05 (celui de `DrivingModel`), f la part du poids sur l'avant, h la hauteur du centre de gravité, L l'empattement ;
- le couple au vilebrequin qui la donne, C = F·r/(i·η), borné par le couple admissible de la boîte ;
- la pression qui donne ce couple, en inversant `fullLoadTorqueNm` par dichotomie : le modèle de remplissage, à l'envers, comme un calculateur à structure de couple.

Le rapport engagé se lit dans `DrivingModel` ; au point mort, la première. Sur `three_cyl_turbo` (traction, 1150 kg), la première passe 137 Nm, face à 192 Nm au moteur : la cible y tombe de 2,21 à 1,46-1,71 bar absolus selon le régime, la deuxième (260 Nm) n'est pas bornée. Au départ arrêté, le glissement maximal en première passe de 5,6 à 1,9 m/s. Avec l'ancien pneu, sans sommet, le 0-100 km/h passait pourtant de 10,03 à 10,22 s : plus de glissement y donnait toujours un peu plus de force. Avec le pneu à sommet des finitions, pied au plancher, il passe de 10,48 s (ressort) à 10,19 s : plafonner le couple tient le pneu près de son sommet. La fiche, elle, mesure un essayeur qui dose déjà la pédale : 10,04 s au ressort, 10,19 s selon le rapport. Sur les intégrales (`hot_hatch_turbo`, 388 Nm en première pour 357 Nm), rien ne change.

**Ce qui ne change pas.** La fiche (`torqueCurveNm`) reste celle du ressort : au niveau de la mer, l'électronique tient exactement l'équilibre de `turboSteady`, et la boîte reste dessinée pour ce moteur. La consommation au WLTC ne bouge pas : 8,90 L/100 km dans les deux cas sur `hot_hatch_turbo`, 6,34 et 6,32 sur `three_cyl_turbo` selon le rapport.

**Télémétrie.** `rf_boost_target` et `rf_boost_charge` (bar absolus), `rf_boost_duty` (−1 sur un ressort). Le graphique de la pression du turbo montre la cible à côté de la pression réelle, et la jauge du collecteur le rapport cyclique de l'électrovanne. `--trace` écrit `target_abs_bar`, `charge_abs_bar` et `duty`.

**Ce qui est supposé, et ce qui manque.** Les temps de l'électrovanne et du tuyau sont des ordres de grandeur, pas des mesures. Le découpage est moyenné : l'ondulation à 25 Hz de la membrane n'est pas calculée, ni le claquement de l'électrovanne. Pas de cible à charge partielle : le papillon garde son rôle, et la pression monte avant lui comme avec le ressort. Pas de marge au pompage dans la cible. Un diesel garde ici une wastegate ; la géométrie variable est un autre réglage. Écoute à faire : `--scenario turbo` et `--scenario launch`, avec et sans `--boost-control electronic`.

### Deux turbos : une électrovanne, étalonnée sur leur banc

Sur deux turbos en parallèle ou en séquence, et sur des aubes, la régulation électronique (et selon le rapport) ne donnait que sa cible à
la loi des soupapes du biturbo : son PID, identifié sur le banc d'un turbo seul, dépassait de 0,49 bar en séquentiel, et l'étagement
battait. Une seule électrovanne commande maintenant les deux soupapes (ou les aubes) à la fois, comme sur un N54 ou un 2JZ-GTE, et tout
est étalonné sur ce montage par la même méthode qu'un turbo seul : le banc à quatre régimes (`identifyTwinBoostPlant`, la méthode des deux
points de Smith, factorisée avec `identifyBoostPlant`), les gains SIMC (`simcPid`), la précommande tirée de l'équilibre du montage
(`twinSteadyGate` : le primaire seul avant la bascule, chaque moitié après ; la course des aubes en part de leur plage). Les roues sont
protégées par chaque arbre (`TwinTurbo::step`), pas par la cible. Pendant l'étagement d'un séquentiel, vanne d'échappement du second ouverte
et clapet encore fermé, le calculateur, qui commande lui-même les vannes, garde son intégrale à zéro : elle avait appris un seul turbo.
Tenir aussi sa commande creusait le creux jusqu'à faire retomber l'étagement sur un turbo ; fermer les soupapes, lui, donnait 0,45 bar de
dépassement. Un twincharger garde son volet, qui règle sa pression, et ne lit que la cible.

| V6 de 3 L à 1 bar, reprise en troisième | Depuis 2000 tr/min : 90 % de la pression | Dépassement | Depuis 3000 tr/min | Dépassement |
|---|---|---|---|---|
| Un turbo, ressort | 1,77 s | +0,016 bar (dérive) | 1,01 s | +0,019 bar |
| Un turbo, électronique | 1,75 s | +0,058 bar | 0,97 s | +0,049 bar |
| Parallèle, loi des soupapes | 1,43 s | +0,018 bar (dérive) | 0,83 s | +0,021 bar |
| Parallèle, électronique | 1,41 s | +0,110 bar | 0,78 s | +0,057 bar |
| Séquentiel, loi des soupapes | 0,70 s | +0,242 bar | 0,51 s | +0,225 bar |
| Séquentiel, électronique | 0,72 s | +0,155 bar | 0,56 s | +0,149 bar |

Plus de dérive en haut (écart final sous 0,005 bar), un dépassement d'un tiers plus faible à l'étagement, pas d'étagement qui retombe ;
le parallèle dépasse plus qu'un turbo seul, ses arbres plus légers montant plus vite que l'électrovanne et son tuyau ne suivent (les
pointes de pression à l'enfoncement d'un N54 sont connues, de cet ordre : de mémoire, sans source relue). Marges de phase de 60 à 61°
sur les huit bancs. Le creux de l'étagement est plus profond qu'avec la loi des soupapes (jusqu'à 0,49 bar sous la cible pendant 0,3 s,
contre 0,05) : c'est le prix d'un PID réglé pour la robustesse, plus lent qu'une loi à anticipation. Test : « deux turbos : une
électrovanne pour les deux soupapes », contre-éprouvé en étalonnant sur un turbo seul (0,54 bar) et sans l'intégrale tenue (0,37 bar).

### En altitude, la fiche

La fiche d'une régulation électronique restait un équilibre en pression relative, celle du ressort. `fullLoadTurboSteady` donne
maintenant l'équilibre de pleine charge à la cible de la régulation : relative au ressort, absolue sous calculateur (la pression de la
calibration, dans l'air de référence). La fiche, la pression d'équilibre (`steadyBoost`), le filtre et la carte du cliquetis le lisent.
Dans l'air de référence, ou sur un ressort, rien ne change au bit près. Là où les roues atteignent leur vitesse limite, l'équilibre
(`turboSteady`) gardait la soupape fermée et envoyait tout le gaz à la turbine : 5 bar avant elle, 34 à 41 Nm de contre-pression, quand la
conduite ouvre la soupape pour tenir les roues (3,4 bar). Il l'ouvre désormais juste assez pour les y tenir.

| 2.0 turbo, fiche | Ressort | Électronique |
|---|---|---|
| Niveau de la mer | 357,0 Nm, 194,4 kW | identique |
| 1500 m | 327,1 Nm, 175,5 kW | 333,1 Nm, 189,0 kW |
| 3000 m | 301,1 Nm, 157,8 kW | 312,6 Nm, 157,8 kW |
| 4500 m | 278,5 Nm, 125,1 kW | 295,4 Nm, 125,1 kW |

En haut du compte-tours, les roues bornent les deux : même puissance maximale. Un reste : à 6500 tr/min et 3000 m, la fiche électronique
retombe encore à 196 Nm, quand la conduite en tient 228.

## Deux turbos, twincharger et géométrie variable

`turboLayout` (`single`, `twin_parallel`, `twin_sequential`, `twincharger`) et `variableGeometry` choisissent le montage. Le turbo simple à soupape reste `TurboCharger`, au bit près : `TwinTurbo` (`core/src/twin_turbo.cpp`) ne s'exécute que pour les autres montages, et pour un turbo simple à aubes (`usesTwinTurbo`). Il reprend les lois de `turbo.cpp` (compresseur de Moore et Greitzer, turbine de Stodola, paliers, ventilation, échangeur, soupape de décharge) par un renvoi, `turbo_laws.hpp`, et celles du compresseur mécanique par `supercharger_laws.hpp` : rien n'est recopié.

### Chaque arbre, un volume commun

Chaque arbre intègre son propre bilan de puissance, comme le turbo simple :

    J_i · ω_i · dω_i/dt = P_turbine,i − P_compresseur,i − P_paliers,i

Chaque compresseur souffle par son conduit, avec l'inertie de sa colonne d'air (`ductInertance`), dans un même volume avant le papillon :

    dp_charge/dt = R·T / V_charge · (Σ ṁ_compresseur,i − ṁ_moteur − ṁ_décharge)

C'est ce volume commun qui couple les deux arbres : le plus lent débite moins, et peut pomper. Le filtre et l'échangeur sont communs, leurs pertes suivent le débit total ; la soupape de décharge aussi.

### En parallèle

Chaque turbo est celui d'une moitié de moteur (`turboSpecFor` sur la moitié de la cylindrée) : la moitié du débit nominal. À même pression et même vitesse de bout de pale, le débit suit D², donc la roue est √2 plus petite, et l'arbre tourne √2 plus vite.

**L'inertie en D⁵.** À géométrie semblable, la masse va comme D³ et le carré du rayon de giration comme D² : J ∝ D⁵, la loi qu'utilisent déjà les tailles de `turbo.cpp`. Chaque arbre a donc 2^(−5/2) = 0,177 de l'inertie du turbo simple. Le temps de lancement va comme J·ω²/P, soit D^(n−4) pour J ∝ Dⁿ : avec n = 5, deux petits turbos se lancent en 0,71 fois le temps d'un grand ; avec n = 3, ils seraient 1,41 fois plus lents, ce que contredit toute l'expérience des biturbos. Il faut n > 4 ; un petit rotor réel est un peu plus lourd que la similitude ne le dit (arbre, écrou, paliers), donc entre 4 et 5. On garde 5.

Deux chemins d'air, chacun avec son compresseur et son tube chaud : le volume avant le papillon est celui de deux moitiés, 3 L + 2,5·V au lieu de 1,5 L + 2,5·V. C'est 1,5 L de plus à remplir, qui reprend une part du gain.

**Deux vitesses d'arbre.** Chaque turbine reçoit sa rangée ; un moteur en ligne est coupé en avant et arrière. Le gaz perd de sa chaleur le long du collecteur, en exp(−k·L) de son écart à l'air, avec k = 0,27 /m (de l'ordre de 15 % sur 0,6 m entre la soupape et la turbine, supposé). Une rangée aux collecteurs plus longs envoie donc un gaz un peu moins chaud à sa turbine : sur un V6, 110 495 et 110 090 tr/min une seconde après le coup de gaz à 2500 tr/min. Ces 0,4 % suffisent à faire battre les deux sifflements.

Six en ligne de 3 L, 1 bar :

| | turbo simple | deux en parallèle |
|---|---|---|
| roue | 60,7 mm | 42,9 mm chacune |
| inertie | 8,39·10⁻⁵ kg·m² | 1,48·10⁻⁵ kg·m² chacune |
| 90 % de la pression, `--scenario turbo` | 2,55 s | 2,07 s (−19 %) |
| 90 % de la pression à 2500 tr/min tenus | 1,62 s | 1,19 s (−27 %) |
| pression établie, couple | — | à 3 % près |

Sur un petit moteur, deux demi-turbos butent sur la plus petite roue fabriquée (`kSmallestWheel`, 34 mm) : sur le diesel de 2 L, ils perdent l'avantage de l'inertie et gardent le volume des deux chemins, et la pression arrive plus tard (3,9 s contre 2,6 s). C'est bien pourquoi les petits diesels ont choisi le séquentiel ou la géométrie variable.

### En séquence

Deux turbos identiques, comme sur le Toyota 2JZ-GTE, la Porsche 959 (deux KKK) et le Mazda 13B-REW (deux Hitachi). Trois étapes :

- **0, le primaire seul.** Les deux collecteurs sont reliés ; la vanne d'échappement du secondaire, en aval de sa turbine, est fermée : tout le gaz passe par le primaire, petit turbo sur un gros moteur, qui se lance très vite.
- **1, le pré-lancement.** Une petite vanne laisse passer un peu de gaz vers la turbine du secondaire (16 % de la section, le rapport d'une vanne de 20 mm à une de 50 mm, supposé), sa soupape fermée. Son compresseur souffle dans un petit volume (0,3 L pour 2 L, supposé), rendu à son entrée par une vanne de retour.
- **2, les deux.** La vanne d'échappement s'ouvre en 0,12 s (actionneur à dépression, supposé) : le gaz se partage entre les deux turbines selon leur section, par la loi de l'ellipse à pression commune. La vanne de retour se ferme, et le clapet d'admission s'ouvre de lui-même quand le secondaire pousse plus fort que la charge.

La bascule suit le débit d'air du moteur, en part du débit nominal d'un turbo : pré-lancement à 1,25, ouverture à 1,42, retour au primaire sous 1,10, quand le primaire approche de son blocage. Le seuil est calé sur le 2JZ-GTE (vanne d'échappement du second turbo vers 3800 tr/min, d'après les relevés publiés de l'Aristo), puis vérifié sans retouche sur les deux autres :

| | publié | modèle, plein gaz en deuxième |
|---|---|---|
| 2JZ-GTE (2997 cm³, 0,8 bar) | vers 3800 tr/min | 3670 tr/min, pré-lancement à 3230 |
| Porsche 959 (2849 cm³, 1 bar) | vers 4000 tr/min | 4030 tr/min |
| Mazda 13B-REW (2 × 654 cm³, 0,7 bar) | 4000 à 4500 tr/min | 4340 tr/min |

Le creux de pression n'est pas écrit : il découle de la bascule. Le primaire perd la moitié de son gaz d'un coup, alors que le secondaire n'est qu'aux trois quarts de sa vitesse : sur le 2JZ, la pression passe de 1,02 à 0,91 de la pression demandée. À 2500 tr/min tenus, 90 % de la pression arrivent en 0,51 s, contre 1,19 s en parallèle.

### Le twincharger

Comme sur le 1.4 TSI de VW (1390 cm³, 125 kW, 240 Nm dès 1750 tr/min ; programme d'autoformation 359) : un Roots Eaton en amont du turbo, entraîné par la courroie à travers un embrayage électromagnétique, et un volet qui le court-circuite. Air → filtre → compresseur ou volet → volume entre les étages → turbo → échangeur → papillon. Ce volume, relié à l'entrée par le volet grand ouvert, est avancé implicitement : explicite, le pas de 1 ms oscillait.

- **L'embrayage.** VW le tient fermé sous charge jusqu'à 2400 tr/min, seulement au besoin jusqu'à 3500 tr/min, et ouvert au-delà. Ici, `turboAloneRpm` est le régime où le turbo seul tient la pression demandée à l'équilibre ; en dessous, l'embrayage se ferme dès qu'on la demande ; au-dessus, seulement s'il manque plus de 10 % de pression ; il s'ouvre quand le volet n'a plus rien retenu depuis 0,5 s, et toujours au-delà de `clutchOffRpm`, dans le même rapport que chez VW (3500/2400). Hystérésis de 10 %.
- **Le compresseur** est dimensionné pour tenir seul la pression demandée à 40 % du régime de coupure, comme `superchargerSpecFor`, et son rapport amène ses rotors à 16 000 tr/min (un Roots Eaton) au régime de coupure. L'inertie des rotors va comme V^(5/3) (4·10⁻⁴ kg·m² pour 0,5 L par tour, supposé) ; l'embrayage transmet 1,5 fois leur couple au point de dimensionnement (supposé). Pendant qu'il glisse, le vilebrequin paie ce couple multiplié par le rapport.
- **Le volet** rend à l'entrée ce qui dépasse la pression demandée ; tant que le compresseur est embrayé, la soupape du turbo reste fermée (sauf 10 % de trop) pour le lancer.

Sur le 1.4 : le turbo tient seul dès 2000 tr/min, coupure à 2920 tr/min, rapport 5,5, 0,51 L par tour (VW : coupure vers 3500 tr/min selon Autozine, 3000 selon Top Gear ; le turbo du modèle, dimensionné par `turboSpecFor`, est un peu plus prompt que celui de VW). À 1600 tr/min tenus, 90 % de la pression en 0,41 s ; le turbo seul ne les atteint jamais. L'équilibre de la fiche multiplie les rapports des deux étages, en gardant au turbo celui qu'il aurait seul : une approximation, l'air plus dense lui donnant en vrai un peu plus de gaz.

### La géométrie variable

Des aubes devant la turbine changent sa section : K_eff = K·v, sans soupape de décharge. La plus grande ouverture est celle qui tient la pression demandée au régime maximal, plus 15 % (supposé) ; la course va de 1 à 4 en section (ordre de grandeur des turbines à aubes récentes, supposé). Le rendement est meilleur vers 60 % de la course :

    η(v) = η₀ · (1 − 0,4 · (x − 0,6)²),   x = (v − v_min) / (v_max − v_min)

soit 14 % de moins aubes fermées, 6 % grandes ouvertes (supposé, sur la forme des cartes publiées). Les aubes suivent la même loi que la soupape du turbo simple, avec son anticipation, et un actionneur de 0,08 s.

| | aubes fermées, en part de la turbine fixe | 90 % de la pression |
|---|---|---|
| diesel de 2 L, 2000 tr/min | 0,53 | 1,21 s contre 2,10 s (−42 %) |
| six en ligne essence, 2500 tr/min | 0,95 | 2,21 s contre 1,62 s |

Sur le diesel, la pression d'équilibre à 1500 tr/min passe de 0,36 à 0,80. Sur l'essence, les gaz plus chauds et le débit plus étendu demandent une ouverture maximale bien plus grande : fermées, les aubes ne sont pas plus petites que la petite turbine fixe à soupape, et moins efficaces. Elles ne gagnent qu'en haut, par une contre-pression plus faible. C'est ce que dit leur rareté sur l'essence : la Porsche 911 Turbo (997, 2006) a été la première essence de série à turbines à aubes (BorgWarner), avec des matériaux tenant des gaz de l'ordre de 1000 °C. La géométrie variable ne se voit pas dans le gaz à l'écran, dont la turbine reste fixe.

### Le son

Le second arbre a son sifflement, à 2 et 1 fois sa vitesse, avec ses filtres et son propre générateur (`setTurboB`) : le premier n'en est pas décalé, et rien ne s'exécute sans lui. Deux petits compresseurs font ensemble le bruit d'un grand : chaque sifflement est multiplié par √(ṁ_turbo / ṁ_turbo simple) (`TurboDrive::levelShare`, exactement 1 pour un turbo simple). Le compresseur d'un twincharger passe par `SuperchargerSound`, à la vitesse réelle de ses rotors, muet débrayé. **L'écoute reste à faire** : `revforge-render --out biturbo.wav --cylinders 6 --layout v --cc 3000 --bore 86 --redline 6800 --aspiration turbo --boost 1 --exhaust sport --turbo-layout twin_parallel --scenario turbo`, puis `twin_sequential`, `--preset hot_hatch_turbo --turbo-layout twincharger --scenario launch`, `--preset diesel_four --vgt 1 --scenario turbo`.

### Le gaz à l'écran

Avec deux turbos, `GasNetwork` a deux collecteurs (un moteur en ligne coupé en avant et arrière), une turbine au bout de chacun, des tubes qui se rejoignent avant la ligne, et deux chemins d'air de la boîte à air au plénum, chacun avec son compresseur et son papillon. Leur volume total est celui du C++. Le rapport du second compresseur suit le carré du rapport des vitesses d'arbre (même roue, hauteur en U²). En séquentiel, un tube relie les deux collecteurs, la turbine du secondaire est réglée par sa vanne, et son chemin d'air reste clos tant que son clapet l'est. Le turbo simple garde son chemin de calcul.

### Ce qui n'est pas modélisé

- L'anti-lag et le tube déporté, seulement sur un turbo simple : le volet les cache sur les autres montages.
- L'énergie des bouffées est la même par turbine (`kPulsePa`) : l'avantage des collecteurs séparés aux bouffées mieux espacées n'est pas compté, sauf avec des turbines à double entrée.
- Un turbo simple sur un V reste dessiné un par rangée dans les vues (choix antérieur).

### Ce qui vient d'ailleurs

- La pression demandée et l'ouverture de la soupape sont des paramètres (`TwinTurboInput::targetBar`, `wastegate`) : négatifs, ce sont ceux d'aujourd'hui (le ressort). La régulation les donnera.
- L'air du jour (finitions) : chaque arbre aspire celui de la référence de `turboSpecOf` (`ambientPa`, `ambientK`), la ligne y débouche, et la soupape à ressort tient une pression relative, comme le turbo simple ; la cible de la régulation s'y compare. Le dimensionnement reste dans l'air de référence (`turbo_laws::constants()`). À 5000 tr/min et 3000 m : l'arbre d'un parallèle passe de 174 600 à 202 600 tr/min, pour 1,70 bar absolus (2,01 au niveau de la mer) ; le séquentiel, qui reste sur son primaire, plafonne à 1,18 bar, sa roue à sa vitesse limite (231 200 tr/min) ; le twincharger tient 2,20 bar à l'équilibre, mais 1,32 bar relatifs au lieu de 1,50 dans le modèle à pas fixes, où le turbo seul traverse encore la perte du volet que l'équilibre ignore. Dans l'air de référence, au bit près.
- Les rangées et la longueur des collecteurs viennent de `EngineConfig::toProfile` (`bank`, `headerM`).
- `DrivingModel::turboState()` et `turboStateB()` exposent chaque arbre, avec la pression et la température de charge communes ; `twinTurboSteady` l'équilibre.

## L'air de charge

`core/src/charge_air.cpp` : l'échangeur (air-air, air-eau, aucun), l'injection d'eau et le protoxyde d'azote, en fonctions pures. Ce qui évolue en roulant (la boucle d'eau, la bouteille) est l'état `ChargeAir`, qu'avance `DrivingModel` à chaque pas de 1 ms, par `revforge::portable`. Au défaut (air-air, sans eau, sans protoxyde), `chargeAirActive` est faux et rien de l'état `ChargeAir` ne s'exécute ; l'air-air, lui, est depuis les finitions le faisceau ε-NTU, que tiennent le turbo, le biturbo et le compresseur eux-mêmes (`AirCoolerCore`). Sur un diesel, l'eau et le protoxyde restent sans effet (le réglage n'apparaît que sur un moteur à étincelle) ; sur un atmosphérique, l'échangeur n'existe pas.

**Le principe, partout le même.** Le couple de base (`fullLoadTorqueNm`) suppose l'échangeur d'origine, la loi `ε = 0,86 − 0,14·ṁ/ṁ_nom` sur laquelle a été calé `kBoostEfficiency`. Ce qui change la charge change la masse d'air admise à pression égale : `C = ((C₀ + f)·T_réf/T·part_air − f)`, où `f` est le frottement, qui ne suit pas la densité. Sur la fiche, `torqueCurveNm` l'applique à l'équilibre, à 100 km/h ; en conduite, `DrivingModel` multiplie le couple indiqué par le même rapport, lu dans l'état du moment. La boîte et l'embrayage restent ceux du moteur d'origine (`chargeAirStock`), comme pour le filtre : un échangeur ne redessine pas une boîte, et un embrayage ne se renforce pas pour du protoxyde.

### L'échangeur

- **Air-air par ε-NTU, avec l'air de route : l'échangeur de série** (finitions). Il remplace, sur le turbo, le biturbo et le compresseur, la loi d'origine (`ε = 0,86 − 0,14·ṁ/ṁ_nom` et une masse de 1,5 s, l'air extérieur de l'autre côté, quelle que soit la vitesse). Le faisceau est découpé en quatre tranches le long du trajet de la charge (`kCoolerSlices`) ; dans chacune, la charge et l'air de route échangent avec une paroi à une seule température, chacun par `ε = 1 − e^−NTU`, et l'air de route ne traverse qu'une tranche : un échangeur à courants croisés en différences finies. À l'équilibre, chaque tranche retire la même part `e = ε_c·ε_r·(C_r/N)/(ε_c·C_c + ε_r·C_r/N)` de l'écart à l'air, et l'échangeur `1 − (1 − e)^N` (`airToAirOutletK`). `hA_charge ∝ ṁ^0,8` (Dittus-Boelter), `hA_route ∝ ṁ_route^0,5` (ailettes à persiennes, régime laminaire), `ṁ_route = ρ·A·(0,3·v + 1 m/s)` (une calandre ne laisse passer qu'une part de la vitesse ; le ventilateur, à l'arrêt ; deux valeurs supposées). Face de 0,85 m² par kg/s (600 × 300 mm pour un 2 L), deux côtés de même conductance, calée pour rendre l'origine au nominal à 100 km/h. **La masse du faisceau** : 4 kg d'aluminium pour 0,21 kg/s (supposé : un faisceau de série de cette face pèse 3 à 5 kg, réservoirs à part), à 900 J/(kg·K), répartis entre les tranches : `C_paroi·dT_paroi/dt = ε_c·C_c·(T_entrée − T_paroi) − ε_r·(C_r/N)·(T_paroi − T_air)` (`AirCoolerCore`, `revforge::portable`, à chaque pas de 1 ms). À débit nul, l'air qui dort dans le faisceau est à la dernière paroi ; à l'arrêt, le ventilateur seul le refroidit, en une trentaine de secondes de constante de temps.

  **La fiche se mesure au banc**, devant une soufflerie qui donne au faisceau l'air de 100 km/h (`kChargeReferenceSpeedMs`, `benchCoolerOutletK`) : l'équilibre du turbo, du biturbo et du compresseur, donc leurs courbes, voient ce faisceau, et un compresseur volumétrique est dimensionné avec lui. Sur un banc à rouleaux, le ventilateur suit la vitesse des rouleaux, à ±6,5 mi/h près au-delà de 30 mi/h, et peut plafonner à 70 mi/h, 113 km/h (40 CFR 1066.105(c)(2), lu) : 100 km/h est sous ce plafond. Pour la puissance nette au banc moteur, le règlement ONU n° 85 et SAE J1349 demandent un refroidissement de la charge qui rende celui du véhicule (vu cité), sans fixer de vitesse. Le couple de base d'un turbo reste calé sur la loi d'origine : la fiche le corrige de `T_origine/T` à pression égale (`turboCoolerTorqueShare`), exactement 1 au débit nominal ; en conduite, `DrivingModel::airCoolerShare` fait de même avec la charge du moment, faisceau et vitesse compris. Un compresseur lisait déjà la température de son échangeur (`superchargerAirShare`) : en conduite, il ne reçoit que l'écart au banc.

  À la puissance maximale, à l'équilibre et à pression égale, face à l'origine :

| Préréglage | Origine | 0 km/h | 50 km/h | 100 km/h | 150 km/h |
|---|---|---|---|---|---|
| three_cyl_turbo | 52,4 °C | 91,0 °C, −10,6 % | 60,5 °C, −2,4 % | 52,1 °C, +0,1 % | 47,8 °C, +1,4 % |
| hot_hatch_turbo | 53,5 °C | 93,5 °C, −10,9 % | 61,9 °C, −2,5 % | 53,3 °C, +0,1 % | 48,8 °C, +1,4 % |
| five_cyl_turbo | 56,7 °C | 100,6 °C, −11,7 % | 65,9 °C, −2,7 % | 56,5 °C, +0,1 % | 51,6 °C, +1,6 % |
| boxer_four_turbo | 51,8 °C | 89,8 °C, −10,5 % | 59,8 °C, −2,4 % | 51,6 °C, +0,1 % | 47,4 °C, +1,4 % |
| diesel_four | 61,2 °C | 110,3 °C, −12,8 % | 71,4 °C, −3,0 % | 60,8 °C, +0,1 % | 55,4 °C, +1,8 % |
| v8_supercharged | 39,9 °C | 63,8 °C, −7,1 % | 44,9 °C, −1,6 % | 39,8 °C, +0,1 % | 37,1 °C, +0,9 % |

  Ces écarts sont ceux de l'équilibre. Un départ arrêté ne dure que quelques secondes, et le faisceau froid boit la chaleur : la charge reste vers 21 °C la première seconde et demie, et le 0 à 100 km/h gagne (table). Au banc, à bas régime, le faisceau rend plus que l'ancienne loi, plafonnée à 0,86 : quelques pour cent de couple en bas, rien en haut.

  | Préréglage | Fiche avant → après | 0-100 km/h (ancien pneu, avant la fusion) |
  |---|---|---|
  | three_cyl_turbo | 192,3 → 195,9 Nm ; 94,6 → 94,7 kW | 10,05 → 9,84 s |
  | hot_hatch_turbo | 357,0 → 363,9 Nm ; 194,4 → 194,6 kW | 6,86 → 6,60 s |
  | five_cyl_turbo | 505,9 → 516,8 Nm ; 296,9 → 297,2 kW | 5,29 → 5,12 s |
  | boxer_four_turbo | 444,2 → 452,5 Nm ; 253,1 → 253,3 kW | 5,45 → 5,26 s |
  | diesel_four | 315,1 → 319,8 Nm ; 113,5 → 113,7 kW | 12,94 → 12,55 s |
  | v8_supercharged | 767,3 → 772,6 Nm ; 393,6 → 393,6 kW | 6,99 → 6,95 s |
  | w12_continental | 778,0 → 777,9 Nm ; 405,9 → 405,8 kW | 5,38 → 5,28 s |
  | w16_hypercar | 1306,0 → 1305,5 Nm ; 670,8 → 670,9 kW | 3,61 → 3,60 s |

  **L'échauffement à l'arrêt (« heat soak »).** Vingt secondes après un premier départ arrêté jusqu'à 100 km/h et un freinage, le faisceau a gardé de sa chaleur : à 1,5 s du départ suivant, la charge est à 24,6 °C au lieu de 21,0 sur `hot_hatch_turbo` (−1,2 % de couple à pression égale, 0 à 100 km/h en 6,88 s au lieu de 6,82), à 31,0 au lieu de 21,4 °C sur `diesel_four` (−3,1 %, 12,83 s au lieu de 12,57), à 24,9 au lieu de 22,9 °C sur `v8_supercharged` (−0,7 %, 6,62 s au lieu de 6,57), antipatinage sport. Le faisceau garde la chaleur que le compresseur lui a portée : sa sortie dépasse l'air de 81 K en moyenne pendant le premier départ du turbo, de 122 K sur le diesel, de 53 K seulement sur le Roots du V8, qui comprime moins. L'essai attend donc un échauffement à proportion, 2,0/81,2 de cet excès, la part posée sur le turbo. Le compartiment moteur ne chauffe pas l'air-air, posé à l'avant dans l'air extérieur ; la chaleur des conduits et du collecteur, qui fait l'essentiel d'un échauffement réel, n'est pas modélisée.
- **Air-eau.** Une brique refroidie par une boucle d'eau glycolée, sa pompe électrique et son radiateur basse température à la calandre :

  ```
  C_boucle·dT_eau/dt = ε_b·ṁ·cp·(T2 − T_eau) − K_rad(v)·(T_eau − T_air) + G·(T_compartiment(v) − T_eau)
  T3 = T2 − ε_b·(T2 − T_eau)
  ```

  La brique : ε-NTU, côté eau quatre fois le côté air (supposé), 85 % au nominal (supposé). La pompe : 2 kg de liquide par kg d'air au nominal (24 L/min pour un 2 L) ; à 1 kg/kg, le liquide s'échauffait de plus de 20 K dans la brique, et aucun radiateur de cette taille ne pouvait rendre le point d'origine. Le radiateur : 0,7 m² par kg/s, ε-NTU face à l'air de route, sa conductance calée pour que l'équilibre au nominal, à 100 km/h, rende l'air-air d'origine : c'est le même échangeur, autrement refroidi. La boucle : 3 L de liquide et 3,5 kg d'aluminium pour 0,21 kg/s, soit 68 kJ/K par kg/s. Le compartiment : à l'arrêt, l'air y est à mi-chemin entre l'air extérieur et l'eau du moteur (55 °C par 20 °C, moteur chaud), deux fois moins en roulant à 36 km/h ; il rend 70 W/K par kg/s à la boucle. Toutes ces tailles sont supposées, dans l'ordre des montages de série.

  `--scenario soak` (hot_hatch_turbo, une minute à l'arrêt, puis trois départs arrêtés de 8 s, 20 s d'arrêt entre eux) :

  | | Arrêt (60 s) | Fin du départ 1 | 2 | 3 | Eau au départ 1/2/3 |
  |---|---|---|---|---|---|
  | Air-air, intégration | 19,9 °C | 48,6 °C | 48,6 °C | 48,7 °C | — |
  | Air-air ε-NTU | 19,9 °C | 41,2 °C | 42,9 °C | 43,1 °C | — |
  | Air-eau | 21,3 °C | 43,9 °C | 45,6 °C | 46,2 °C | 21,3/24,9/26,2 °C |

  La masse de la boucle fait le premier départ plus frais que l'ancien air-air ; le faisceau ε-NTU, refroidi par l'air de route dès que la voiture roule et froid au départ, fait mieux encore. La boucle garde ensuite ce qu'elle a pris, et le radiateur, sans vitesse, ne le rend qu'en 90 s environ. À l'arrêt seul, la boucle ne prend que 1,4 K en une minute (3 K à l'équilibre) : ce qu'on lit d'un capteur dans un collecteur chaud, à très faible débit, vient surtout du collecteur, qui n'est pas modélisé, pour aucun échangeur. Ordre de grandeur publié : un échangeur air-air à l'avant tient la charge à environ 15 K au-dessus de l'air à pleine puissance (Behr, brevet US 7 779 791 B2), 20 à 30 K selon d'autres brevets du même fabricant ; ici, 21,2 K à la fin d'un départ (28,6 avec l'ancienne loi) et 33,3 K à l'équilibre à la puissance maximale, à 100 km/h.
- **Aucun.** La sortie du compresseur va droit au papillon : `T3 = T2`. Le chemin de l'air (`ChargePath`, recopié par `fluidGas.ts`) : tube chaud 0,45 m, faisceau 0,45 m de quatre fois la section, tube froid 0,5 m pour l'air-air d'un turbo ; brique de 0,25 m et tube froid de 0,2 m pour l'air-eau ; un seul tube de 0,8 m sans échangeur. Le volume suit : 6,5, 3,9 et 1,9 L sur un 2 L. La perte suit `ρv²` : Darcy (`f = 0,02`) et 0,3 par coude ; le faisceau porte environ 80 % des 0,12 bar d'origine, une brique la moitié (supposé). Le retard ne gagne presque rien : 90 % de la pression à 3000 tr/min en 0,85, 0,80 et 0,76 s, car l'inertie de l'arbre domine. Le turbo et le compresseur restent ceux de l'échangeur d'origine.

| | Couple max | Puissance | 0-100 km/h | Charge à la puissance max. |
|---|---|---|---|---|
| hot_hatch_turbo, air-air ε-NTU | 364 Nm à 2850 | 194,6 kW | 6,60 s | 53,3 °C |
| air-eau | 363 Nm à 2850 | 195,0 kW | 6,63 s | 52,6 °C |
| aucun | 258 Nm à 4850 | 144,4 kW | 8,20 s | 131,7 °C |
| injection d'eau | 383 Nm à 2850 | 209,6 kW | 6,39 s | 27,7 °C |
| protoxyde 75 kW | 603 Nm à 3000 | 271,6 kW | 5,47 s | 18,1 °C |
| v8_supercharged, air-air ε-NTU | 773 Nm à 3550 | 393,6 kW | 6,95 s | 39,8 °C |
| air-eau | 771 Nm à 3600 | 393,5 kW | 6,97 s | 39,8 °C |
| aucun | 634 Nm à 3950 | 338,3 kW | 7,18 s | 87,2 °C |
| hot_hatch_na | 194 Nm à 4500 | 117,8 kW | 8,68 s | 19,9 °C |
| injection d'eau | 203 Nm à 4550 | 123,7 kW | 8,38 s | 6,4 °C |
| protoxyde 75 kW | 417 Nm à 3000 | 192,3 kW | 7,18 s | −27,5 °C |

Sans échangeur, le moteur perd 23 % de puissance par la seule densité : la détonation, qu'un calculateur éviterait en retirant de l'avance, n'est pas dans ce calcul (voir ce que lit le cliquetis, plus bas).

### L'injection d'eau

De l'eau, à 30 % de la masse d'essence (supposé ; selon la presse, la M4 GTS de BMW demande de refaire ses 5 L d'eau à chaque plein sur circuit, où l'injection ne marche qu'à pleine charge), pulvérisée dans le collecteur à partir de 80 % de remplissage, toute au-delà de 95 %. Elle s'évapore jusqu'à saturer l'air, ou jusqu'à la dernière goutte :

```
cp_air·(T_entrée − T) = x_eau·c_eau·(T − T_réservoir) + x_vap·h_fg(T),   x_vap = min(x_eau, 0,622·p_s(T)/(p − p_s(T)))
ln(p_s/p₀) = (a/R_v)·(1/T₀ − 1/T) − (b/R_v)·ln(T/T₀),   h_fg = a − b·T
```

Clausius-Clapeyron intégrée avec une chaleur latente linéaire (Kirchhoff) : `a = 3,1615 MJ/kg`, `b = 2386 J/(kg·K)`, depuis l'ébullition à 1 atm ; à 1 % près des tables à 20 et 60 °C. La température se trouve par dichotomie. L'air admis est `(p − p_vap)/p·T_entrée/T` de l'air sec : plus froid, mais la vapeur prend sa place. De l'air sec à 20 °C descend à 6,4 °C, sa température de saturation adiabatique (6 à 7 °C sur un diagramme psychrométrique) : +4,5 % de couple sur hot_hatch_na. Sur un turbo, l'air chaud de l'échangeur porte bien plus d'eau : 53,6 → 27,8 °C, +7 % d'air. Ce qui reste liquide est exposé (`liquidWaterPerAir`) : il s'évaporera pendant la compression, ce qui regarde le cliquetis. L'air extérieur est supposé sec ; il n'y a pas de réservoir qui se vide.

### Le protoxyde d'azote

- **Le protoxyde saturé** : corrélations ESDU 91022 (pression, masses volumiques du liquide et de la vapeur, enthalpies), de 183 à 309 K. 50,5 bar, 786 et 158 kg/m³, 169 kJ/kg à 20 °C ; 31,3 bar à 0 °C (NIST : 3,12 MPa).
- **La combustion.** `2 N₂O → 2 N₂ + O₂` : 36,4 % d'oxygène en masse, contre 23,1 % dans l'air, et 82,05 kJ/mol libérés, soit 1,86 MJ/kg, dans la flamme. L'oxygène brûle `O₂/(14,7·0,2314) = 0,107` kg d'essence par kg de protoxyde ; `P_ind = η·(m_essence·PCI + ṁ_N₂O·Δh)`, `η = 0,39` (entre les 0,375 et 0,405 de `consumption.cpp`), soit 2,52 MJ indiqués par kg. Un kit de 75 kW débite 29,8 g/s, 0,30 kg en 10 s pour 100 ch : la règle des préparateurs dit 0,8 lb, 0,36 kg.
- **Les gicleurs.** Celui d'essence est à pression régulée : 1 kg pour 6 de protoxyde au point de calcul (recommandation courante, plus riche que les 9,4 de la stœchiométrie), et il ne suit pas la bouteille ; le mélange s'enrichit à mesure qu'elle se vide. Tout son débit se paie à la consommation, brûlé ou non. Celui de protoxyde passe du liquide (`ṁ = Cd·A·√(2ρ_l·Δp)`), dimensionné bouteille pleine à l'air ambiant et collecteur à pleine charge ; de la vapeur seule, un col sonique (`ṁ = Cd·A·0,667·√(ρp)`, γ = 1,3).
- **La bouteille.** 10 lb (4,536 kg), au taux de remplissage réglementaire de 0,68 kg par litre (6,67 L), 6,8 kg d'aluminium (supposé). Le liquide parti laisse un volume que du liquide doit vaporiser pour le remplir : `ṁ_vap = ṁ·ρ_v/(ρ_l − ρ_v)`, et `C·dT/dt = −ṁ_vap·h_fg + hA·(T_air − T)` (liquide à 2,5 kJ/(kg·K), paroi à 2 W/K, supposés). Pour 75 kW : −0,8 bar en 10 s ; plus de liquide après 133 s, la bouteille à 8,8 °C ; 5 s plus tard, la vapeur seule donne 4,5 g/s, 85 % de moins. Les forums parlent de 80 à 120 s à 100 ch pour cette bouteille, Holley de 7 à 10 quarts de mile pour un kit de 125 ch. Mais la bouteille est ici un seul bloc à l'équilibre : la pression qui baisse nettement dès le troisième passage, que rapportent les préparateurs, vient d'un liquide qui se stratifie, et n'y est pas. Elle se remplit à chaque changement de moteur, ou par le bouton de la jauge.
- **L'activation.** Contacteur de plein gaz (pédale à 95 %), fenêtre de régime de max(3000, 0,4·régime maximal) à 97 % du régime maximal (les fabricants déconseillent d'ouvrir sous 3000 tr/min), combustion en marche. Un débit constant donne une puissance constante, donc un couple en `1/ω` : 417 Nm à 3000 tr/min sur un 2 L qui en fait 194. L'embrayage reste celui d'origine, à 1,6 fois le couple d'origine : il peut patiner.
- **La charge.** Le liquide se vaporise à la température de la bouteille, puis la vapeur et l'essence prennent celle du mélange : `ṁ_air·cp·(T3 − T) = ṁ_N₂O·[h_fg(T_b) + c_v·(T − T_b)] + ṁ_ess·[L + c_ess·(T − T_b)]`, avec la chaleur de vaporisation de l'essence lue en paramètre. À pression égale, le cylindre se partage entre les moles : le protoxyde et l'essence prennent la place de l'air, et le froid lui en rend. Sur hot_hatch_na à 6750 tr/min, −27,5 °C, et l'air admis reste à 100 % : les deux effets s'annulent, et le kit donne sa puissance (+74,5 kW). Les préparateurs annoncent 60 à 75 °F (33 à 42 K) de moins à l'admission ; ici 47 K, pour un kit de 75 kW sur un 2 L, gros pour ce moteur. L'écart au gaz parfait de la vapeur (de l'ordre de 60 kJ/kg) est ignoré : le refroidissement est plutôt sous-estimé.
- **Le son.** `EngineSound::setCharge` ajoute à la pression d'ouverture de l'échappement ce que la charge ajoute au couple, avec le rapport de `boostFill` (0,4 pour 0,9 de couple). Sur `--scenario launch`, hot_hatch_na et 100 kW : 86,9 → 88,9 dB(A) LAeq, la voiture allant aussi plus vite. **Aucune écoute n'a été faite.**

### Ce qui se lit, ce qui s'expose

Lu en paramètres, aux valeurs de référence tant que les sujets concernés ne sont pas branchés : `ChargeConditions` (`ambientK`, `ambientPa` de l'atmosphère, `engineCoolantK` de la thermique) et `ChargeFuel` (`latentJPerKg`, `stoichiometricAfr`, `lowerHeatingJPerKg` de la combustion, `fullLoadLambda` du calculateur). Exposé pour le cliquetis : `ManifoldCharge` (pression et température au collecteur, eau injectée et encore liquide, protoxyde, oxygène du comburant, part d'air), par `DrivingModel::manifoldCharge()` en roulant et `steadyManifoldCharge(p, rpm)` sur la fiche ; et les fonctions pures `mixCharge`, `waterSpray`, `waterSaturationPa`, `nitrousSaturation`, `chargeCoolerSteadyK`. L'air-air de série (finitions) : `airToAirCoolerFor`, `airToAirOutletK`, `benchCoolerOutletK`, `AirCoolerCore` (tenu par `TurboCharger`, `Supercharger` et `TwinTurbo`, qui reçoivent la vitesse par `coolingAirMs`), `turboCoolerTorqueShare`, `turboCoolerOutletK`, `superchargerCoolerOutletK`, et `DrivingModel::airCoolerShare` en roulant. Sur le site : `rf_charge_c`, `rf_charge_water_c`, `rf_water_gps`, `rf_nitrous_bar`, `rf_nitrous_kg`, `rf_nitrous_flow`, `rf_nitrous_refill`, `rf_nitrous_activation_rpm` ; la jauge de la bouteille et la charge sous celle du collecteur. Tests : `tests/charge_air_test.cpp`, `web/tests/air-de-charge.spec.ts` ; empreintes `golden_charge_*`.

## Le deux-temps

`EngineCycle::TwoStroke` : une explosion par tour et par cylindre, des lumières dans la chemise au lieu des soupapes, et un carter étanche qui aspire puis refoule le mélange frais. `core/src/two_stroke.cpp`, recopié pour le dessin et le gaz dans `web/src/lib/twoStroke.ts`. Le quatre-temps ne passe par rien de cette section : les 29 empreintes d'avant n'ont pas bougé. `isTwoStroke(config)` existe en C++ et sur le site ; un rotatif garde son propre cycle.

**Le cycle : la seule grandeur qui change les comptes.** Comme le rotatif, le deux-temps passe par `sweptCcPerTwoTurns` (deux fois la cylindrée) et `firingsPerTwoTurns` (deux fois les cylindres) : couple (`bmepToNm`, p·V/2π), débit d'air, carburateur, consommation et ondulation du couple en découlent. Dans le son, `firing` reste un cycle de deux tours, avec deux explosions par cylindre à 360° l'une de l'autre : l'explosion i et i + N sont celles du même cylindre.

**Les lumières, par leur hauteur.** La course du piston suit la bielle et la manivelle, x/S = ½(1 − cos θ) + λ(1 − √(1 − sin²θ/4λ²)), avec une bielle de deux courses (λ = l/S = 2, supposé). Une lumière de hauteur h s'ouvre quand x/S = 1 − h, et se ferme symétriquement après le point mort bas ; l'admission dans le carter, découverte par la jupe, s'ouvre quand il reste `inletTravel` de course avant le point mort haut. Les hauteurs croissent avec le régime maximal, qui demande la même section de passage en moins de temps (la « surface-temps » de Blair) : de 0,28 à 0,42 de la course à l'échappement, de 0,17 à 0,24 au transfert, entre 4500 et 9500 tr/min (bornes supposées, ordre de grandeur d'un moteur de tourisme et d'un moteur de course). Sur le préréglage (5000 tr/min) : échappement de 107° à 253°, soit 146° ; transfert de 124° à 236°, soit 112° ; admission 68,5° de part et d'autre du point mort haut. Les largeurs : 0,62 de l'alésage à l'échappement (la limite d'une fenêtre que le segment franchit sans s'y accrocher), 0,95 pour les transferts réunis, 0,6 à l'admission (supposées). Le taux réel, compté depuis la fermeture de l'échappement, vaut 1 + (1 − h)(ε − 1) : 5,6 pour un taux géométrique de 7,5 (Saab 96 : 7,3 ; Trabant 601 : 7,8).

**Le cycle intégré.** `twoStrokeCycle` intègre un cylindre à pas fixe de 40 µs sur quelques tours, sans constante de remplissage : un carter à zéro dimension (taux de 1,35, supposé), sa colonne d'admission avec son inertie (30 cm, la lumière, la pipe et le carburateur), les transferts et la lumière d'échappement en écoulement compressible (coefficients de débit 0,65 et 0,7, supposés), le cylindre en masse, énergie et part d'air frais, l'explosion au point mort haut (la chaleur de l'air frais enfermé, 3,0 MJ/kg dont 66 % restent au gaz, comme à l'écran). À la lumière, la ligne : chaque tronçon de section constante est un retard aller et un retard retour, et à chaque changement de section l'onde se partage, r = (A₁ − A₂)/(A₁ + A₂) (Kelly et Lochbaum) ; la bouche la renvoie changée de signe (−0,95). La pression à la lumière, p = p₀ + 2p⁻ + (c/A)·ṁ, et le débit, qui dépend d'elle, se résolvent ensemble à chaque pas (fausse position). La ligne est celle du son (`lineStretches`), avec des pertes de couche limite et de frottement turbulent (0,05 Np/m) au lieu de celles, plus larges, de la réponse sonore. Le moteur garde une table de 16 régimes, du dixième du régime maximal à 1,2 fois, calculée une fois (de 13 à 30 ms) et gardée en mémoire pour quatre moteurs.

**Le balayage.** Benson et Brandham (1969, vu cité) : une part x du cylindre chassée en déplacement parfait, le reste en mélange parfait, et une part y du débit qui file droit à l'échappement. En volume et à une seule température, SE = (1 − y)Λ tant que (1 − y)Λ ≤ x, puis SE = 1 − (1 − x)·exp(x − (1 − y)Λ). Le cylindre intégré n'ayant qu'une température, la phase de déplacement se compte sur le gaz brûlé chassé (une part x de celui du cylindre à l'ouverture du transfert), et non sur l'air entré, froid et dense. x = 0,5, comme le recommande une étude SAE de 1991 (911249, vu cité) ; y = 0,12, supposé. Ce qui sort en dernier est le plus près de la lumière : quand l'onde de retour repousse du gaz dans le cylindre, c'est d'abord celui-là, avec l'air frais qu'il contient (mémoire degré par degré).

| Saab 96, 3 cyl. 841 cm³ | 1600 tr/min | 3067 | 3800 | 4533 | 5267 |
|---|---:|---:|---:|---:|---:|
| Rapport de débit, ligne d'origine | 0,47 | 0,84 | 0,74 | 0,58 | 0,49 |
| Piégeage | 0,67 | 0,53 | 0,56 | 0,60 | 0,66 |
| Pureté enfermée | 0,75 | 0,78 | 0,75 | 0,71 | 0,68 |
| Remplissage (air frais / ρV) | 0,33 | 0,44 | 0,42 | 0,35 | 0,35 |
| Rapport de débit, chambre de détente | 0,54 | 0,94 | 0,91 | 0,82 | 0,73 |
| Remplissage, chambre de détente | 0,38 | 0,48 | 0,46 | 0,45 | 0,40 |

Ces rendements tombent dans les plages publiées pour un balayage en boucle (rapport de débit de 0,5 à 0,9, piégeage de 0,5 à 0,8 : Heywood, chapitre 6 ; Blair), le piégeage en bas de la fourchette.

**Du remplissage au couple.** Pression moyenne indiquée = η × remplissage × ρ × PCI / (A/F)ₛ, avec ρ = 1,2 kg/m³, 42,9 MJ/kg et 14,7 (le mélange riche ne brûle pas plus que l'air ne le permet). η vaut le rendement indiqué du quatre-temps atmosphérique (0,405, celui de la consommation) multiplié par le rapport des cycles d'Otto à γ = 1,3 : 5,6 face à 10,5, soit 0,80. Les frottements d'un tour sont ceux d'un quatre-temps de même cylindrée moins la distribution, un quart (supposé ; 20 à 30 % chez Heywood) ; le frein moteur, celui du seul carter qui pompe contre le papillon, la moitié (supposé). Le volant se dimensionne sur la cylindrée, pas sur le volume balayé : deux fois plus d'explosions, deux fois moins fortes. Sur un carburateur, la perte au col retire de la densité à l'air qui entre dans le carter, et son pompage.

**À charge partielle et au ralenti : les ratés.** Le papillon ne laisse passer qu'une part `fill` du débit de pleine charge ; le balayage suit le rapport des deux modèles de Benson et Brandham, ce qui garde le calcul de pleine charge à pleine charge. À faible débit, la charge enfermée est surtout du gaz brûlé : sous une pureté de 0,30, avec une dispersion triangulaire de ± 0,12 d'un cycle à l'autre (supposées), l'étincelle n'allume plus. Après un raté, le cylindre garde son mélange et le balayage suivant le complète, π' = 1 − (1 − SE)(1 − π) : le tour suivant part. C'est le « quatre-temps » des deux-temps à faible charge, et au ralenti une explosion tous les deux ou trois tours, le « ring-ding ». `twoStrokeFiring` en donne la moyenne par la chaîne de Markov des ratés successifs ; `DrivingModel` multiplie le couple par ce que l'air frais donne vraiment (`twoStrokePartLoad`), et la régulation de ralenti ouvre d'autant plus.

| Pureté de balayage | 0,75 (pleine charge) | 0,40 | 0,27 | 0,15 (ralenti) |
|---|---:|---:|---:|---:|
| Tours qui allument | 100 % | 100 % | 58 % | 36 % |

**La consommation.** L'essence arrive avec l'air (carburateur, injection indirecte) : ce qui file droit à l'échappement et ce qui repart après un raté sont perdus, carburant = brûlé / (piégeage × part qui brûle). Injectée dans le cylindre (`Direct`), elle arrive après la fermeture de la lumière : seuls les ratés coûtent. L'huile est mélangée à l'essence à 1 pour 50 en volume (Trabant 601), et part avec elle : sans mélange qui passe, pas d'huile. Le CO₂ compte tout le carburant, y compris l'imbrûlé, qui serait en réalité des hydrocarbures : il est surestimé.

**Le son.** C'est le calcul de tous les moteurs (« La bouffée »), des lumières à la place des soupapes. Le piston découvre une lumière aux coins arrondis, de 0,4 fois sa hauteur (supposé) : doucement, puis franchement ; sa hauteur et sa largeur sont celles du cycle. Pendant le transfert, l'air qui entre, réchauffé dans le carter (335 K), prend la place d'autant de gaz brûlé et le pousse vers l'échappement, au lieu du piston qui chasse sa cylindrée sur 240°. Les deux explosions d'un cylindre partagent son tube ; avec une chambre de détente, chaque tube entre dans la sienne. La pression à l'ouverture vient du cycle intégré : ce que la combustion y ajoute, rapporté à un quatre-temps à l'ouverture de sa soupape, 0,54 (2,1 bar contre 3,9). Aucune soupape ne retombe ; pas de culbuteur ; le souffle mécanique perd la distribution (−1,5 dB). Bloc à −2 dB (pression maximale de 35 à 45 bar au lieu de 70, −5 dB, mais deux fois plus d'explosions, +3 dB, supposé), plancher du ralenti à −3 dB comme sur le rotatif. Les ratés tirent de leur propre générateur : la suite du moteur ne bouge pas. Chaque cylindre garde la pureté de sa charge ; un raté ouvre la lumière sur un air qui n'a que sa propre pression, et ne frappe le bloc qu'au quart.

Mesuré à régime tenu, préréglage, dehors : 65 % de ratés à 830 tr/min et 0,15 de charge, 44 % à 0,3, aucun à 0,5. Sur le spectrogramme du ralenti, en fenêtres de 40 ms, la cadence (41,5 Hz) s'accompagne de raies entre les siennes, absentes à 0,6 de charge ; la ligne d'origine de la carrosserie des années 80 a une bosse vers 83 Hz, qui domine le ralenti des deux cycles. À 3000 tr/min pleine charge, les raies tombent à 150, 300 et 450 Hz, une octave au-dessus du même moteur en quatre temps (75 Hz). Dehors, à 3000 tr/min et pleine charge : 75,6 dB(A), 66,4 en quatre temps, 80,3 avec la chambre de détente. **L'écoute reste à faire.**

**La chambre de détente (`Exhaust::Expansion`).** Sa géométrie, par cylindre : un collecteur 1,1 fois le diamètre équivalent de la lumière, un diffuseur jusqu'à 2,75 fois lui (Blair : de 2,5 à 3,25), un ventre, un cône de retour jusqu'à une pointe de 0,6 fois le collecteur (Jennings : de 0,58 à 0,62) et longue de 12 fois son diamètre, puis un petit silencieux garni de dix fois sa section et une sortie (supposés : il faut un silencieux à une voiture). L'accord vient de la vitesse du son du gaz chaud, c = √(γRT) = 501 m/s à 650 K (supposé ; Jennings compte 1700 ft/s, 518 m/s) : la bouffée culmine à l'ouverture du transfert, et le milieu du cône de retour doit la renvoyer quand la lumière d'échappement est encore à moitié ouverte, 2L = c × trajet / 6N, au régime de puissance nominale (0,88 fois le maximum). La règle de Jennings, qui renvoie l'onde à la fermeture même, donnait dans le cycle intégré un sommet 25 % sous le régime visé : la lumière presque fermée ne laisse rien repousser. Les parts de longueur (collecteur 0,27, diffuseur 0,38, ventre 0,17, cône 0,36, ce dernier compté pour moitié) sont supposées. Le diffuseur renvoie une dépression pendant le balayage, qui fait entrer plus d'air dans le carter ; le cône de retour, une surpression qui repousse le mélange frais avant la fermeture. Sur le préréglage : 0,27 m de collecteur, 0,39 de diffuseur, 0,17 de ventre, 0,37 de cône, 38, 104 et 23 mm de diamètres.

La réponse sonore se calcule depuis cette géométrie par les mêmes matrices de transfert que les autres lignes (`ExhaustLine::computeExpansion`), les cônes par huit et six marches ; N chambres en parallèle ne font qu'un tube de N fois leur section, mêmes longueurs, donc même accord. Sur un quatre-temps (la CLI seule le permet), la chambre s'accorde sur la soupape, de 20° après l'ouverture à 30° avant la fermeture, et respire comme une ligne sport : les soupapes ferment le cylindre avant que l'onde n'y repousse rien. Les détonations y sortent autant qu'une ligne sport (`POP_JOULES`, ligne du turbo).

| Préréglage (Saab 96 en 3 cyl. 841 cm³, 813 kg) | Couple | Puissance | 0 à 100 km/h | 90 km/h | WLTC | Huile, 90 km/h |
|---|---|---|---|---|---|---|
| Ligne d'origine | 55,5 Nm à 2900 | 20,1 kW à 3800 | 33,1 s | 7,73 L/100 | 11,77 L/100 (22,9 km sur 23,3) | 1,5 L/1000 km |
| Chambre de détente | 60,9 Nm à 3050 | 26,1 kW à 4900 | 26,2 s | 7,93 L/100 | 12,14 L/100 | 1,6 L/1000 km |
| Injection dans le cylindre | 60,3 Nm à 3050 | 22,2 kW à 3800 | 28,5 s | 4,66 L/100 | 6,25 L/100 | 0,9 L/1000 km |
| Même moteur en quatre temps | 62,9 Nm à 2600 | 24,5 kW à 4550 | 25,9 s | 4,94 L/100 | 6,25 L/100 | 34 mL/1000 km |
| Saab 96, 1960-1966 (musée Saab, lu) | 79 Nm à 3000 | 38 ch (28 kW) à 4250 | 0 à 97 km/h en 25,6 s | 32,3 mpg en essai | | |

Le modèle lit 28 à 30 % sous la Saab en couple et en puissance, et sous le même moteur en quatre temps, quand de vrais deux-temps de l'époque faisaient mieux par litre. Le piégeage calculé au couple maximal (0,53) est en bas de la plage d'un balayage en boucle ; le taux réel de 5,6, le court-circuit de 0,12 et les largeurs de lumières sont supposés ; rien n'a été réglé pour coller à la Saab. Le meilleur point de la carte (492 g/kWh, à faible régime, 267 en quatre temps) et la consommation à 90 km/h (7,7 L/100, contre 32,3 mpg, soit 7,3 L/100 en gallons américains ou 8,7 en gallons impériaux, la source ne le dit pas) disent la perte par court-circuit : injectée dans le cylindre, la même essence fait 40 % de chemin en plus, de l'ordre de ce qu'annonçaient les deux-temps à injection directe (Orbital, de mémoire). Au WLTC, le préréglage ne suit pas la fin du cycle (22,9 km sur 23,3) : 20 kW ne tiennent pas 131 km/h. Ralenti : 1,0 L/h.

**Les clapets (`reedValves`).** L'admission par la jupe reste ouverte aussi longtemps après le point mort haut qu'avant : à bas régime, le carter recrache par le carburateur une part de ce qu'il a pris. Une boîte à clapets la remplace par des lamelles qui s'ouvrent quand le carter aspire et se referment quand il pousse. Elle laisse la jupe libre pour des transferts de plus (1,4 alésage de large au lieu de 0,95), et le carter peut serrer davantage (1,5 au lieu de 1,35). Les lamelles se lèvent de 2 à 9 kPa de dépression, avec 0,4 ms de retard, et fuient de 2 % une fois fermées. Tous ces chiffres sont supposés, dans les plages courantes : aucune mesure trouvée sur un 50. Sur `scooter_50` : 4,1 Nm et 2,8 kW, contre 3,6 Nm et 2,5 kW sans clapets (`--reed 0`). Absents par défaut, ils ne changent rien au bit près. Le gaz à l'écran a les mêmes lamelles, et la vue du moteur les montre bouger.

**Le froid.** Le vilebrequin tourne sur des roulements, et il n'y a pas d'huile au fond du carter : le froid n'épaissit que le film des jupes, à la température du métal, qui chauffe bien plus vite qu'un bain d'huile. Avant ce correctif, un deux-temps froid traînait les paliers lisses et l'huile d'une voiture : gaz en grand après une nuit à 20 °C, le scooter n'était qu'à 48 km/h au bout de 30 s, contre 55 maintenant. Trois empreintes du tricylindre en changent ; entre les deux rendus, le niveau ne bouge que de 0,1 dB et les octaves de 0,43 dB au plus.

**Les cas à part.**
- **Le deux-temps diesel** (Detroit Diesel, à balayage en équicourant par soufflante Roots et soupapes d'échappement) n'est pas simulé : son balayage ne passe pas par un carter, ni ses lumières par le seul piston. `coherentTwoStroke` (C++, CLI et WASM) et `coherentConfig` (site) ramènent un deux-temps diesel à l'essence, comme un rotatif.
- **Le deux-temps suralimenté** : sous un turbo seul, rien ne balaierait le cylindre au démarrage, la turbine n'ayant encore aucune énergie (les diesels de locomotive EMD entraînent leur turbo par engrenages pour cela). Un compresseur qui pousse le carter changerait tout le calcul du balayage, sans source pour le caler. Les deux reviennent donc à l'atmosphérique, avec un texte dans le volet.
- **Au plus six cylindres** : chacun allume deux fois en deux tours, et le son compte au plus 12 explosions par cycle. Un vilebrequin à plat croisé n'a pas de sens ici : il revient au V.
- La came, le calage variable, les culbuteurs et les ressorts n'ont pas de sens : le socle cache déjà la distribution, et `valvetrain()` rend le double arbre d'origine, qui ne passe par aucun calcul de soupape.

**À l'écran.** Le gaz (`GasNetwork`) calcule chaque cylindre et son carter, un volume à zéro dimension qui suit le piston, avec les trois lumières découvertes par lui et les mêmes coefficients que le cycle C++ : on y voit le carter monter au-dessus de l'atmosphère piston en bas, le mélange passer par les transferts, et du mélange frais filer jusqu'à la sortie. La chambre de détente y est accordée sur le moteur (`expansionSections`), ses cônes en quelques marches de 3 cellules au moins ; `EXHAUST_LINES.expansion` n'est que celle du préréglage, pour le dessin. La vue du gaz trace ses cônes en pente. La fumée bleue est le traceur des suies du diesel, teinté de bleu : d'autant plus épaisse que le gaz qui sort est frais (l'huile ne brûle qu'à moitié dans la charge enfermée, supposé). La voiture dessine la chambre à ses vraies dimensions sous le plancher.

**Ce qui reste simplifié.** À l'admission, la jupe du piston ou des clapets, pas de disque rotatif. Pas de ralenti en roue libre (les Saab deux-temps en avaient une, pour que l'huile arrive pied levé). L'huile ne lubrifie rien dans le calcul : sans mélange, rien ne grippe. Les bouffées des autres cylindres ne passent pas dans la ligne du cycle intégré : chacun n'a que sa part de la ligne commune. L'onde est linéaire : la vitesse des grandes amplitudes n'y est pas. La pureté minimale et sa dispersion sont supposées, et l'écoute dira si le ring-ding en sort. Sources lues : fiche du musée Saab (saabmuseum.com, Saab 96 1960-1966), fiche de la Westsächsische Hochschule Zwickau (Trabant P 601 : 594 cm³, 72 × 73, 26 ch à 4240 tr/min, 7 L/100 km, 620 kg), Wikipédia anglaise (Trabant 601 : 54 Nm à 3000 tr/min, taux de 7,8, mélange 1:50). De mémoire ou vu cité : Benson et Brandham (1969), Blair (*Design and Simulation of Two-Stroke Engines*, 1996), Jennings (*Two-Stroke Tuner's Handbook*), Heywood (1988), l'étude SAE 911249.

## Quand les réglages se rencontrent (2)

Les douze sujets du moteur réunis : architectures, atmosphère, thermique, combustion, calculateur, injection, came, culbuteurs, régulation de pression, biturbo, air de charge, deux-temps. Ici, ce qui n'existe que réuni. Au défaut, rien ne change : les 29 empreintes d'origine et les préréglages restent au bit près (la Cadillac mise à part, voir plus bas). Huit empreintes de sujets changent, chacune expliquée dans `CMakeLists.txt` (à l'intégration ; les finitions en changent ensuite 62 sur 76, voir l'en-tête des empreintes). Les tests sont dans `tests/jonctions_test.cpp` (huit cas de plus, chacun contre-éprouvé en retirant ce qu'il protège) et `web/tests/jonctions.spec.ts`.

### Ce qui est branché

**L'air du jour.** Le radiateur est dimensionné dans l'air de référence, et traversé par celui du jour (`ThermalSpec::airPressureRatio`). Une wastegate à ressort tient une pression relative, le calculateur une pression absolue, plafonnée par la vitesse des roues en rapport de pression (`boostTargetPa`, `BoostControlInput::ambientPa`) : à 3000 m, le ressort vise 2,0 bar absolus, l'électronique 2,31 jusqu'à 4100 tr/min, puis 2,03 à 5900, l'arbre à sa vitesse limite. L'échangeur air-air refroidit vers l'air du jour (le faisceau ε-NTU, `AirCoolerCore`). Le cycle de la came et les arbres du biturbo le lisent aussi (finitions). La carte du cliquetis lit la pression d'un atmosphérique ; la température lui arrive déjà par l'air d'admission. Tout ce qui se dimensionne une fois (turbo, compresseur, boîte, embrayage, carte de passage, étalonnage de la pression) l'est dans l'air de référence (`withReferenceAir`).

**La carte du cliquetis** se construit dès que change ce qu'elle lit (`knockConditionsStock`), plus seulement la combustion : l'air, la came (la fermeture de l'admission), l'injection directe (ce que sa vaporisation refroidit de plus qu'une injection indirecte), l'avance du calculateur et l'air de charge (la charge au collecteur). Un jour à 45 °C la rapproche de sa limite ; la carte d'origine, réglée dans l'air de référence, ne bouge pas. Finitions : elle est tabulée à 90 et à 20 °C d'eau, et le modèle de conduite y lit l'eau du réseau thermique.

**L'avance du calculateur.** Sur un quatre-temps à étincelle, la part de couple que change le décalage d'avance vient de la carte du cliquetis seule (`ecuAdvanceInKnockMap`) : elle part de la carte d'origine réelle, en retard sur le meilleur couple là où le cliquetis la borne, là où le calculateur supposait le meilleur couple. Finitions : le cycle de cette carte rendait son meilleur travail environ 9° plus tôt que son critère de meilleur couple, et le calculateur coûtait l'écart par une parabole de 68° : +6° gagnaient 1,6 %. Un seul modèle dit maintenant les deux, le cycle avec ses pertes aux parois (voir « Le meilleur couple, et ce que coûte un écart ») ; le calculateur prend la corrélation publiée qu'il retrouve (Ayala, Gerty et Heywood). Au-dessus de 3500 tr/min, la carte d'origine est au meilleur couple : ±6° y coûtent 1,5 % de puissance (2.0 atmosphérique : 194,1 → 191,4 Nm à +6°, 191,5 à −6° ; 117,8 → 116,0 et 116,1 kW). Plus bas, elle est bornée par le cliquetis : la marge tombe à −4,0° à +6° (−2,3° en SP98), et le capteur reprend de l'avance en reprise. Le carburant suit l'air, et ne compte plus l'avance une seconde fois au rendement. Ce que le capteur retire, `ecuAdvanceDeg` le lit. La fiche (`rf_knock_margin_deg`, `--knock`) lit cette même carte.

**La thermique.** Finitions : le réseau agit toujours, parti chaud ou froid, par l'écart à 90 °C d'eau et 100 °C d'huile. L'eau fait le film de l'injection indirecte et du carburateur, l'enrichissement du calculateur (une seule loi, `coldEnrichment`), la carte du cliquetis et la paroi qui réchauffe l'air piégé (`trappedAirK`, l'eau et non plus le métal) ; l'huile, les frottements. Tant que l'eau est sous 70 °C, le ralenti accéléré garde l'autorité du démarrage (0,8 du remplissage, contre 0,45 moteur chaud) : limité comme moteur chaud, il ne tenait pas l'huile froide de la Cadillac peu comprimée. Parti chaud, la consommation reste à moins de 0,5 % de celle du moteur tenu à la référence.

**La vaporisation** n'est comptée qu'une fois : le carburant choisi en donne la chaleur latente (`fuelPropertiesOf`), l'alimentation la part prise à l'air (`mixtureAirShare` : 0,5 au carburateur, 0,2 en injection indirecte ; l'injection directe a son calcul de gouttes). La combustion, l'injection directe (`injectedFuelOf`), l'air de charge et la carte du cliquetis lisent les mêmes chiffres. Avant, la combustion prenait 0,15 pour toute alimentation, et l'injection 305 kJ/kg pour toute essence, éthanol compris.

**Le biturbo.** Une turbine par culasse : un W en compte deux (`architectureOf`). L'échangeur commun est le faisceau ε-NTU, et les arbres aspirent l'air du jour (finitions). La régulation électronique et selon le rapport pilotent les deux soupapes (ou les aubes) par une seule électrovanne, étalonnée sur le banc des deux turbos (voir « Deux turbos : une électrovanne » dans « La régulation de pression ») ; un twincharger ne lit que la cible. Selon le rapport, la cible du W12 baisse en première de 0,29 bar, et ses deux arbres la suivent.

**Le deux-temps.** Le taux réglé est son taux géométrique (7,5 d'origine) : il change le taux réel que laisse la lumière d'échappement, et la combustion ne le compte pas une seconde fois (`compressionEfficiencyShare` vaut 1). La carte du cliquetis comprime depuis la fermeture de la lumière. À 9:1, le couple gagne plus de 3 %. Au plus six cylindres, et ni VR, ni W, ni vilebrequin croisé : ils reviennent au V.

**La came et les culbuteurs.** L'affolement lit le profil de la came (levée et durée, celles de la bascule sur deux profils). Le rupteur reste réglé sur l'affolement de la came d'origine : une came pointue s'affole avant lui. Aucun préréglage n'est touché : leur came d'origine s'affole au moins 9 % au-delà de leur zone rouge. La bascule d'un calage à deux profils lit l'affolement.

**L'air de charge** lit le carburant choisi et la richesse du calculateur.

### Les doubles comptes

- **Vaporisation** : une seule fonction, ci-dessus. L'injection d'eau s'ajoute à part : c'est de l'eau.
- **Filtre à particules** : `kDieselFilter`, dans la ligne d'échappement, était la turbine d'un diesel et la masse de sa ligne, pas un filtre : il reste. Le filtre calculé (`ParticulateFilter`) ajoute sa résistance (`filterResistance`) : 61,2 → 61,0 dB(A) sur le diesel à 2500 tr/min.
- **Air piégé** : la paroi (atmosphère) réchauffe l'air qui sort de l'échangeur (air de charge), une fois : `trappedAirK` lit la charge au collecteur, déjà refroidie.
- **Rendement** : le taux (combustion), l'avance et la richesse (calculateur), le gain de remplissage de l'injection directe et la came se multiplient, chacun d'un effet distinct. L'avance ne passe plus par le calculateur (ci-dessus) ; sur un deux-temps, le taux n'est compté que par son cycle. Le pompage n'est compté qu'une fois, dans les frottements (`pumpingTorqueNm`), plus la contre-pression du filtre ; la came compare des pressions moyennes indiquées dans le même air, et la recirculation n'agit qu'à charge partielle.

### Ce qui n'est pas branché, et pourquoi

- La chaleur du compartiment que lit l'air de charge (la boucle d'eau) reste celle d'un moteur chaud.
- La carte du cliquetis d'un moteur d'origine n'est pas calculée : la surchauffe ne le fait pas cliqueter (« La thermique »).
- La chaleur du gaz lit l'avance par la corrélation du calculateur, que le cycle de la carte du cliquetis retrouve à un point près ; la fiche du carburant prend la part de la carte à pleine charge, à toute charge.
- La volatilité du carburant dans le film d'une injection indirecte reste celle de l'essence.

### Les rencontres, en chiffres

Remesurées sur le code fusionné des finitions (pneu à sommet, réseau thermique moteur chaud, air-air ε-NTU, cycle de Woschni), sauf les lignes marquées, qui gardent la mesure de la branche de leur sujet. Fiche : `revforge-render --out none --scenario idle --seconds 1 --fuel 1` ; marge au cliquetis : la plus faible du tableau de `--knock 1`.

| Rencontre | Mesure |
|---|---|
| E85 et injection directe, 2.0 turbo à 11:1 | SP95 : 358 Nm, 194 kW, marge −4,4° ; E85 : 403 Nm, +3,2° ; SP95 directe : 389 Nm, −2,2° ; E85 directe : 463 Nm, 252 kW, +12,1°. La directe gagne 2,2° en SP95 et 8,9° en E85 : trois fois plus de chaleur latente, une fois et demie plus de carburant. À l'intégration, avant le cycle de Woschni : −6,4°, +2,9°, −4,0° et +12,7°. |
| Départ à froid en altitude (citadine, WLTC) | Au niveau de la mer, 6,76 → 6,90 L/100 (+2,1 %) ; à 2500 m et −10 °C, 6,17 → 6,52 (+5,7 %). |
| Thermique et cliquetis (citadine à 13:1, plein gaz en quatrième ; thermique et air seule) | Le capteur retire 7,1° moteur chaud, 4,7° juste après un départ à froid (eau vers 25 °C). La carte d'origine commencerait à cliqueter entre 94 et 100 °C d'eau, à pleine charge. |
| Air-air et vitesse (2.0 turbo, puissance maximale) | À l'équilibre (thermique et air seule) : −10,9 % de couple à l'arrêt, −2,5 % à 50 km/h, +0,1 % à 100, +1,4 % à 150. Départ arrêté, faisceau froid : 0 à 100 km/h en 6,57 s, contre 6,82 avec l'ancienne loi sur la conduite seule ; 20 s après un premier départ, la charge a 3,6 K de plus à 1,5 s. |
| Came et air du jour (2.0 à deux profils ; thermique et air seule) | La bascule passe de 5178 tr/min à 5555 par 45 °C et à 4963 par −20 °C ; à 3000 m, elle ne bouge pas. |
| Came pointue et ressorts d'origine (2.0, zone rouge 7300) | Affolement à 8140 tr/min d'origine ; 12,5 mm sur 200° : 6490 (−11 %), sous le rupteur ; ressorts durs : 7394 (+1,3 %) ; deux profils : 8752. Rien des finitions n'y touche. |
| Biturbo séquentiel et électronique (V6 3 L, 1 bar, reprise en troisième depuis 2000, puis 3000 tr/min) | 90 % de la pression en 1,43 et 0,78 s en parallèle, 0,69 et 0,52 s en séquentiel ; avec l'électrovanne étalonnée sur les deux turbos, le séquentiel dépasse de 0,12 et 0,15 bar à l'étagement (0,23 et 0,22 avec la loi des soupapes), le parallèle de 0,07 et 0,06 bar. Sur la branche de la régulation : 0,155 bar en séquentiel, 0,11 en parallèle ; 0,49 avec le PID d'un turbo seul. Un turbo seul (1,75 s) et le twincharger (0,43 s) n'ont pas été remesurés. |
| W16 en biturbo parallèle | Même équilibre (1306 Nm, contre 1321 sur un turbo) ; 0 à 100 km/h en 4,11 s contre 4,03 sur un turbo (4,33 et 4,18 avant la règle du patinage) : ses quatre roues dépassent le sommet du pneu, et l'essayeur de la fiche tient ce sommet dans les deux cas (3,61 contre 3,82 s à l'intégration, avec l'ancien pneu). |
| Deux-temps en altitude | 56,5 Nm et 20,2 kW au niveau de la mer ; à 2000 m, 43,1 Nm (−24 %, quand l'air ne perd que 22 %) et 15,3 kW : 100 km/h n'est plus atteint ; 7,72 → 7,14 L/100 à 90 km/h. |
| Protoxyde et came de course (2.0, 75 kW) | 194 → 417 Nm, 118 → 192 kW ; came de 280° seule : 173 Nm, 116 kW ; les deux : 375 Nm, 189 kW. |
| Launch control et twincharger (2.0 turbo, sans antipatinage) | 0 à 100 km/h : 6,57 s ; launch à 4500 : 6,86 ; twincharger : 6,03 ; les deux : 6,82. Au lâcher, le faisceau encore froid laisse assez de couple pour que les quatre roues patinent (κ = 2) : la première s'épuise à 30 km/h, et le launch faisait perdre du temps. La boîte n'y monte plus la deuxième qu'une fois les roues reprises : launch 6,15, les deux 6,15. Avec l'antipatinage sport : 6,57 et 6,21 s. À l'intégration, avec l'ancien pneu : 6,86, 6,13, 6,35 et 6,15. |
| Altitude et régulation (2.0 turbo, 3000 m) | Fiche : 364 → 309 Nm au ressort, 328 Nm en électronique, qui vise la pression absolue ; 0 à 100 km/h en 8,34 s au ressort, 8,24 en électronique. |

### Le reste

- **Cadillac** : son taux publié (5,35) sortait de la plage ; elle descend à 4:1, et le préréglage le prend. 456 Nm et 138 kW, contre 367 à 432 Nm et 123 à 138 kW publiés (578 Nm et 179 kW à 10,5). Partie à froid, elle tenait son ralenti par 5 °C, pas par 0 °C ; depuis les finitions, elle le tient par −30 °C (« Le démarrage à froid »).
- **`decideShift`**, changé par le deux-temps : les empreintes des trajets, du launch control, du passage à fond et de `by_gear` restent au bit près.
- **Biturbo et anti-lag** : le C++ ignore l'anti-lag et le tube sur deux turbos, un twincharger ou des aubes ; `coherentConfig` les ramène au défaut, et le volet le dit, avec la cible seule de la régulation.
- **La fusion des finitions** a fait se rencontrer le pneu, le réseau thermique moteur chaud, l'air-air ε-NTU et le cycle de Woschni. Corrigé dans le modèle : le collecteur plein au départ ne vaut qu'après un départ à froid (le réseau agit aussi moteur chaud) ; `turboSteady` ouvre la soupape quand ce sont les roues qui limitent, même si la dichotomie s'arrête au-delà de leur limite (5 bar avant la turbine à 3000 m, sinon) ; le banc d'étalonnage de la régulation attend que la pression soit établie, faisceau stabilisé (à 2600 tr/min, il lisait le double de la pente d'équilibre) ; le dimensionnement d'un compresseur est gardé d'un pas à l'autre (dix fois plus lent sinon). Quatre essais contredits par la rencontre ont changé de conditions, à seuils inchangés : le passage des rapports d'un essai du cliquetis se lit à la vitesse de la voiture (les roues patinaient au départ, le moteur calait en deuxième) ; le maintien du rapport en virage se mesure moteur tenu à sa référence chaude (l'huile à 112 °C près du régime maximal faisait jouer la protection du régime) ; le launch control et l'échauffement à l'arrêt se mesurent antipatinage sport. Trois autres échecs se sont expliqués avant la vérification complète. L'anti-lag par injection d'air (`anti_lag_test`) tenait 0,98 de la pression pied levé, et le moteur ne freinait plus (+1,6 Nm) : le faisceau ε-NTU, plus efficace que l'ancienne loi au tiers de son débit, rend la charge 3,7 % plus dense, assez pour que compresseur, flamme et turbine tiennent la pression jusqu'à l'ouverture de la soupape de turbine. Il lui manquait la limite de pression des calculateurs (voir « L'anti-lag ») ; contre-épreuve : sans elle, l'essai échoue. L'échauffement à l'arrêt attendait 2 K sur tout moteur, et le V8 à compresseur en gardait 1,99 : le faisceau garde la chaleur que le compresseur lui porte, et le Roots ne comprime qu'à 53 K au-dessus de l'air, contre 81 K pour le turbo où les 2 K ont été posés. L'attente suit maintenant cette chaleur, à la même part (1,30 K pour le V8) ; contre-épreuve : un faisceau cent fois plus léger fait échouer les trois moteurs. Sur le site, « le mode choisi change le régime où la boîte passe » (`modes.spec.ts`) se mesure sur la citadine : à mi-pédale en première, la compacte de 115 kW demande 5,85 kN à son essieu avant pour 6,3 kN d'adhérence, report de charge compris ; elle passe le sommet du pneu au serrage de l'embrayage, ne garde que 0,76 de l'adhérence en patinant, et la boîte attend alors la vitesse avant de monter, quel que soit le mode. C'est le pneu, pas le robot ; contre-épreuve : sur la compacte, l'éco passe à 3780 tr/min et le normal à 3611.
- **À l'écran**, la ligne du cliquetis (`Dynamics`) s'affiche dès que la carte se construit, avec les mêmes conditions que `knockConditionsStock`.

L'écoute reste à faire : le cliquetis d'une avance de +6° (`--preset hot_hatch_na --advance 6 --scenario turbo`), l'E85 en injection directe (`--preset hot_hatch_turbo --compression 11 --grade e85 --fuel-system direct --scenario turbo`), la Cadillac à son taux (`--preset v16_cadillac --scenario lap`) et le départ à froid en altitude (`--preset city_14 --start cold --altitude 2500 --ambient -10 --scenario start`).

## La moto et la monoplace

Deux engins que le modèle ne savait pas faire : une sportive d'un litre qui prend 14 000 tr/min, et une Formule 1. Aucun morceau du simulateur n'est écrit pour elles. Elles ont demandé quatre réglages de moteur, une loi de frottement étendue et deux carrosseries à ciel ouvert, tous ouverts à n'importe quel moteur ; les cinq préréglages (`bike_four`, `bike_crossplane`, `bike_supercharged`, `formula_v6`, `formula_v10`) ne font que les ajuster. Au défaut, rien ne s'exécute : les empreintes des voitures n'ont pas bougé d'un bit.

### Les réglages du moteur

- **Les manetons croisés** (`crossPins`, `--cross-pins`). Un quatre cylindres en ligne a ses manetons dans un plan : les pistons du milieu montent quand les autres descendent, et il allume tous les 180°. Croisés à 90°, l'ordre est 1-3-2-4 et les intervalles sont 270, 180, 90 et 180° ; sur un deux cylindres, 270 et 450°. L'architecture le dit (`crossInline`, `architecture.cpp`), et le son vient de cette table, comme pour un VR ou un W. Ce qu'on entend : à 6000 tr/min, les ordres 0,5 à 1,5 passent de 20 dB sous l'ordre 2 à 12 dB au-dessus.
- **Le ralenti** (`idleRpm`, `--idle`, de 500 à 5000 tr/min ; 0, celui de la cylindrée). Une came longue et un volant léger ne tiennent pas 900 tr/min. Le convertisseur, si on en monte un, cale au moins au double.
- **La masse en rotation** (`flywheelPercent`, `--flywheel-mass`, de 15 à 200 %). Volant, embrayage et vilebrequin, face à un moteur de voiture de cette cylindrée. À 30 %, la moto passe du ralenti à 9000 tr/min en 0,33 s au point mort, contre 0,66 à 100 %.
- **Le rappel pneumatique** (`valveSprings: pneumatic`). Un vérin d'azote à la place des spires : un cinquième de la masse mobile du ressort et de sa coupelle (supposé). Dimensionné avec la même marge qu'un ressort d'acier, il tient le même régime en poussant moins fort, et la came frotte d'autant moins. Le modèle ne sait pas qu'un ressort d'acier entre en résonance vers 19 000 tr/min : il n'interdit donc pas ce qu'aucun constructeur ne ferait.
- **Le turbo électrique** (`electricTurboKw`, `--electric-turbo`, sur un turbo simple). Un moteur sur l'arbre, dans le même bilan de puissance que la turbine et le compresseur. Gaz ouverts, il pousse tant que la pression manque ; pied levé, moteur haut, il tient l'arbre à 62 % de sa vitesse nominale (supposé). Sur le V6, 80 % de la pression revient en 0,35 s avec 60 kW, en 0,99 s sans.

### Les frottements au-delà de 9500 tr/min

La loi de frottement est calée sur des moteurs de route, où la course et le régime vont ensemble. Un moteur ne dépasse 9500 tr/min qu'avec une course courte, et ce sont alors les segments, la jupe et la tête de bielle qui frottent : la vitesse du piston compte, plus le régime. `frictionKrpm` passe de l'un à l'autre entre 9500 et 12 000 tr/min de zone rouge, face à une course de 86 mm. À 19 000 tr/min, la loi d'origine donnait au V10 14 bar de frottements, plus que les 11,8 bar de sa pression moyenne effective ; il en a 4,4. Aucun moteur sous 9500 tr/min n'est touché.

L'avance demandée grandit aussi avec le régime : la carte du cliquetis allait jusqu'à 50°, elle va jusqu'à 65°, car le V10 en demande une soixantaine à son rupteur.

### À ciel ouvert

`Body::Motorcycle` et `Body::Formula` ont un `OpenBody` : la tête du pilote, la sortie, la prise d'air et le moteur sont là où l'engin les a, depuis l'essieu arrière. Pas d'habitacle, pas de capot : la place du pilote est un endroit à l'air libre, l'isolation et les vitres n'y changent rien, et le moteur rayonne à nu. Le moteur n'a qu'une place, et la roue motrice est à l'arrière.

| | Moto | Monoplace |
|---|---|---|
| Cx·S | 0,33 m² (pilote couché) | 1,56 m² |
| Appui (−Cz·S) | 0 | 4,88 m², 45 % devant |
| Empattement, longueur | 1,42 m, 2,07 m | 3,60 m, 5,50 m |
| Centre de gravité | 0,62 m, pilote compris | 0,30 m |
| Pneus | sport (17 pouces) | slicks (1,60 fois l'adhérence du pneu d'origine) |

Ce sont des ordres de grandeur, pas les mesures d'un modèle précis. La traînée, l'appui et sa répartition sont ceux du simulateur de temps au tour de l'université technique de Munich (TUMFTM/laptime-simulation, `F1_Shanghai.ini`, lu), et la forme du pneu de la monoplace aussi (`TyreShape::Racing`) : il perd moins d'adhérence sous la charge qu'un pneu de route, et l'arrière, plus large, tient 18 % de plus que l'avant.

**Le cabrage.** Sur une moto, la roue avant quitte le sol avant que la roue arrière ne patine : F = m·g·(part avant)·empattement/hauteur, soit 11,2 m/s² ici. Au-delà, le modèle à une dimension n'a rien à montrer d'utile ; c'est le pilote qui dose (la brique véhicule, elle, cabre pour de bon : « La moto qui roule »). `riderThrottle` retient la pédale à 95 % de cette limite, et l'embrayage au départ aussi. C'est ce qui borne le 0 à 100 km/h des trois motos, pas la puissance.

**L'appui.** Il grandit avec le carré de la vitesse et charge les roues motrices : il égale le poids de la monoplace vers 185 km/h. Sur une voiture, il est nul, comme avant.

**Le départ d'un moteur de course.** L'embrayage patinait jusqu'à 25 km/h ; à 19 000 tr/min et avec une première longue, le serrer là vidait le volant dans les roues. Au-dessus de 9500 tr/min de zone rouge, il patine jusqu'à ce que la première rattrape le moteur.

**L'anticalage.** Un moteur de course ne tire presque rien sous son ralenti : freiné à fond, le V10 s'éteignait. Sous 70 % du ralenti, une boîte pilotée débraye maintenant en entier, et les gaz s'ouvrent autant qu'au démarrage. La règle vaut pour tous les moteurs ; aucune empreinte existante n'a changé.

### Face aux vrais

Puissance et 0 à 100 km/h mesurés par la fiche. Les chiffres publiés sont ceux d'engins comparables : un ordre de grandeur, jamais une cible. Ceux des Formule 1 et la came des motos ont été lus, les autres sont de mémoire.

| Préréglage | Couple | Puissance | 0 à 100 km/h | Publié (engin comparable) |
|---|---|---|---|---|
| `bike_four` | 127 N·m à 9600 tr/min | 143 kW à 12 100 | 3,29 s | 131 kW à 12 000, 3,0 à 3,2 s |
| `bike_crossplane` | 127 N·m à 10 200 | 151 kW à 12 850 | 3,29 s | 147 kW à 13 500 |
| `bike_supercharged` | 146 N·m à 11 950 | 183 kW à 12 000 | 3,53 s | 170 kW à 11 500, 2,9 à 3 s |
| `formula_v6` | 463 N·m à 4150 | 459 kW à 10 600 | 3,31 s | 575 kW à 11 400 (TU München), 2,6 s |
| `formula_v10` | 362 N·m à 16 950 | 685 kW à 18 400 | 3,19 s | environ 700 kW à 18 700 (Honda RA005E, 2005) |

- **Le V6 est borné par son essence, comme les vrais.** À 100 kg/h, sa puissance ne dépend plus que de ce qu'il tire de chaque gramme : mélange pauvre (λ 1,4), préchambre passive, 13:1. Il en tire 38,5 %, quand les 575 kW publiés en demandent 48 : il lui manque 20 % de puissance. Le règlement permet 18:1, que ces moteurs approchent ; à 14:1, celui-ci cliquette déjà. Il n'a pas non plus le moteur électrique de 120 kW que les vrais ont sur le vilebrequin. Avant cette limite, il donnait 730 kW, beaucoup trop.
- **Le V10 est à 2 % près.** Il lui manquait un cinquième de sa puissance, pour trois raisons : ses cornets étaient coupés trop courts, son filtre respirait l'air chaud d'un capot qu'il n'a pas, et ses parois prenaient à ses gaz autant de chaleur que sur un moteur lent (« Le taux de compression »). Sa came est maintenant celle d'un vrai (316° et 13,5 mm, 13:1 : Honda RA005E, *Grand Prix Engines*, note 121, lue). Rien d'autre n'est réglé pour lui.
- **Les motos ont la came d'une vraie** (244° à 1 mm, 8,9 mm : Honda CBR1000RR 2004, fiche du constructeur, lue), et donnent 2 à 9 % de trop. Leur avance est en retrait de 4 à 5° sur la carte d'origine, qui ferait cliqueter leur taux de 12 à 13:1 à bas régime.
- **La moto à compresseur part plus lentement** que ses 3 s publiées : elle est plus lourde, sa première est plus longue, et sa puissance vient haut.

### Le son, face à des enregistrements

Trois motos et une Formule 1 V6 hybride d'une banque de sons, mesurées et jamais copiées. L'écart est la moyenne des différences de niveau, par octave puis par ordre du vilebrequin, à régime égal.

| Préréglage | Écart par octave | Écart par ordre |
|---|---|---|
| `bike_four` | 4,0 dB | 6,5 dB |
| `bike_crossplane` | 9,2 dB | 6,4 dB |
| `bike_supercharged` | 2,6 dB | 6,0 dB |
| `formula_v6` | 7,2 dB | 8,0 dB |
| `formula_v10` | — | — |

L'enregistrement de la moto à manetons croisés est coupé au-dessus de 2 kHz, d'où son écart par octave. Le V10 n'a été comparé à rien, faute d'enregistrement. **Rien de tout cela ne remplace l'écoute.**

### Ce qui manque

- Le modèle à une dimension du site et de la ligne de commande ne penche ni ne cabre : c'est la brique véhicule qui le fait (« La moto qui roule »).
- Une Formule 1 ne démarre pas froide : on fait circuler de l'eau chaude dans son bloc avant de la lancer. Les essais ne la démarrent donc qu'à 20 °C.
- La chaîne ne fait pas de bruit, et l'embrayage à sec non plus. La boîte est dimensionnée comme celle d'une voiture, et siffle selon ces dents-là.

## La moto qui roule

La brique véhicule (« La dynamique du véhicule ») sait aussi porter une moto et une monoplace. La monoplace est une voiture : quatre roues, d'autres valeurs. La moto a demandé un modèle à elle, dans `core/src/motorcycle.cpp`, sous la même interface : la caisse de l'hôte à six degrés de liberté, les mêmes sous-pas de 1 ms, le même pneu TMeasy, le même groupe motopropulseur. Une voiture n'en exécute pas une ligne.

**Rien ne la tient debout.** Il n'y a ni rappel de roulis, ni angle décidé d'avance. Un pilote est assis dessus, et il n'a que ce qu'un vrai pilote a : le guidon, son buste (45 kg), un pied à terre au pas, les gaz et les freins. S'il ne faisait rien, elle tomberait.

### La machine

- **La fourche** est inclinée de 24° et pivote ; son déport donne 10 cm de chasse. Le guidon a son inertie, son amortisseur et sa butée. La route le tourne par la chasse, les roues par leur effet gyroscopique.
- **Les pneus sont ronds** : leur rayon de couronne (60 mm devant, 92 derrière) déplace le contact quand elle penche. Ils tournent surtout par leur carrossage (0,95 par radian et par newton), et ne dérivent que de quelques degrés.
- **Les deux suspensions** sont celles de la brique, sans barre ni centre de roulis. Le bras oscillant a tout son anti-cabrage (100 %), et la fourche plonge librement.
- **Les deux roues sont les contacts avant gauche et arrière gauche** de l'interface ; les roues droites les suivent, sans charge. Un hôte lance donc les mêmes quatre rayons, et deux ne lui servent pas.

Les valeurs sont celles d'une sportive d'un litre, **de mémoire** : *Motorcycle Dynamics* (Cossalter) et l'article de Sharp, Evangelou et Limebeer (2004) n'ont pas pu être relus. Deux chiffres viennent d'une source lue : le couple au guidon d'un pilote professionnel sur simulateur, de −80 à +60 N·m (BMD 2016, Soton 411611), et une décélération moyenne de 0,80 à 0,86 g au frein avant, à la limite du passage par-dessus le guidon (SAE 2019-01-0426).

### Le pilote

La commande n'est pas un angle de guidon, mais **une inclinaison** (`steeringWheelRad`, positive à gauche) ; les aides du stick et des touches la donnent, jusqu'à ce que l'adhérence et le repose-pied (56°) permettent.

- **Pour partir à gauche, il pousse à gauche**, donc braque un instant à droite : le contact passe sous la moto du mauvais côté, et elle se couche. D'un bord à l'autre (45° à −40°), il lui faut 1,5 s à 100 km/h.
- **En virage**, l'inclinaison est celle de l'équilibre, tan φ = v²/(g·R), corrigée des pneus ronds et de son buste, qu'il décale vers l'intérieur.
- **Au pas**, il tourne le guidon à l'angle du virage ; sous 3,8 m/s, il pose un pied, et porte la moto de sa jambe. Penché trop pour son allure, il remet un filet de gaz et lâche le frein.
- **En marche arrière**, il pousse des pieds.

### Cabrer, et l'inverse

Rien n'est écrit pour cabrer : quand la poussée passe au-dessus du centre de gravité avec plus de moment que le poids, la roue avant monte. L'aide `REVFORGE_AID_STABILITY` ferme les gaz pour qu'elle reste basse, et retient de même l'arrière au freinage. Coupée, une ouverture en grand passe par-dessus, et un freinage à fond aussi.

`revforge_vehicle_set_rider_shift` déplace son poids. **En arrière**, gaz ouverts, l'aide laisse la roue avant monter à environ 30° et l'y tient : 17° au départ arrêté, où la roue ne tourne pas encore assez vite pour tenir la moto d'aplomb, et 34° en partant de 40 km/h. Pour cela, la boîte automatique descend jusqu'au rapport qui pousse le plus (`setEager`) : il cabre ainsi depuis 90 km/h. Tant qu'il n'a pas l'inclinaison qu'il veut, il laisse un quart de son poids à la roue avant : une roue qui rase la route ne tourne rien. En l'air, il s'équilibre avec son buste et le gyroscope de la roue avant. **En avant**, il garde la roue au sol, et laisse l'arrière se lever au freinage.

### Tomber

Au-delà de 68° sur le côté, de 80° en arrière ou de 62° en avant, ou sur un choc qui change sa vitesse de 5 m/s en un pas, il est par terre (`REVFORGE_RIDER_FALLEN`) : le pilote lâche tout, jusqu'à ce que l'hôte la repose par `revforge_vehicle_place`.

Un joueur au clavier appuie à fond et lâche d'un coup. La poignée et le levier de frein ont donc la lenteur d'une main, d'autant plus qu'elle est penchée ; penchée, le frein ne prend que ce que l'adhérence laisse ; et la roue arrière garde un peu de sa charge au freinage, sauf s'il a le poids en avant. Gaz lâchés, si le frein moteur ferait glisser la roue arrière, l'embrayage à glissement lâche un peu, et le calculateur garde le moteur au régime de la roue. Poids en arrière et gaz en grand, moteur trop bas, il donne un coup d'embrayage : la roue avant est à 20° en une seconde environ, même à 27 km/h. Sans cela, elle tombait toutes les 22 s sous des touches prises au hasard.

### Ce qu'on mesure

| Essai | Mesuré | Repère |
|---|---|---|
| 0 à 100 km/h, `bike_four`, `bike_crossplane`, `bike_supercharged` | 3,33, 3,33, 3,57 s | 3,29, 3,29, 3,53 s par la fiche |
| Accélération la plus forte | 9,8 m/s² | 11,2 m/s², où la roue avant quitte le sol |
| 100 à 0 km/h, aides en marche | 42 m, 0,97 g une fois le frein serré | 0,80 à 0,86 g en moyenne au frein avant (SAE) |
| 200 à 0 km/h | 145 m | — |
| Équilibre | droite et penchée, de 8 à 300 km/h, hôte à 60 et à 120 pas par seconde | — |
| Clavier au hasard (gaz, frein, direction), 8 h simulées sur sol plan ou en pente | aucune chute | — |
| Le même, sur une route très bosselée, 4 h | 2 chutes | — |
| Clavier au hasard, touches de poids comprises, sur sol plan, en pente ou bosselé, 5 h | 42 chutes, une toutes les 7 min (31 sur les mêmes trajets avec les cames et le pneu d'avant) | — |
| Tourner à fond, gaz en grand, à l'instant où la roue avant se lève (1 296 essais de 20 à 100 km/h) | touches : aucune chute ; stick : 2 ; sans aide de direction, la commande à fond d'un coup : 8 | — |
| Un vibreur de 3 à 5 cm pris penché jusqu'à la limite, de 80 à 200 km/h | aucune chute sur 216 passages | — |
| `formula_v6`, 290 à 0 km/h | 101 m | — |
| `formula_v10`, 290 à 0 km/h | 91 m | — |
| `formula_v6`, `formula_v10` : grande courbe, à 220 et 215 km/h | 3,6 et 4,2 g | 4,5 à 6 g de 250 à 290 km/h |
| `formula_v6`, `formula_v10` : cercle de 45,72 m (`--scenario skidpad --seconds 240`) | 2,3 et 2,6 g | — |

Ces essais ne disent pas ce qu'on sent en la conduisant : seul un essai au clavier ou à la manette en juge.

### Le scooter

Le même modèle, avec d'autres cotes (`Body::Scooter`, préréglage `scooter_50`) : 1,16 m d'empattement, des roues de 10 pouces, 150 kg pilote compris, le moteur et la boîte sur le bras oscillant, 26,5° de chasse et 8 cm au sol. Le pilote est assis droit, les pieds sur un marchepied qui touche à 40° d'inclinaison ; il se décale à peine, et ses gestes au guidon sont plus légers. Deux tambours, sans antiblocage.

| | Mesuré | Publié |
|---|---|---|
| Couple, puissance | 4,1 Nm à 5500 tr/min, 2,8 kW à 7250 | 6,6 Nm à 6500 (Yamaha YV50H), 5,1 kW à 7000 (le même scooter, fiche d'un essayeur) ; 3,5 kW (Łatas et Kot, un autre 49 cm³) |
| Régime tenu de 22 à 50 km/h, gaz en grand | 6800 à 7150 tr/min | — |
| Vitesse de pointe | 58,9 km/h à 7520 tr/min | — |
| 0 à 40 km/h | 8,4 s, 8,5 s chez un hôte | — |
| 30 km/h tenus | 2,11 L/100 km | 1,67 L/100 km (Yamaha, 60 km/L) |
| Freinage | 0,63 à 0,70 g | — |

**Il lui manque de la puissance** : 20 % de moins que le moteur de Łatas et Kot, 45 % de moins que le Yamaha, un des plus poussés de son époque. C'est l'écart déjà lu sur le tricylindre (« Le deux-temps »), et rien n'a été réglé pour le cacher. Supposés aussi : les ressorts et les amortisseurs, l'inertie des roues, la traînée (0,55 m²), le poids du pilote. Le vrai est refroidi par air : le modèle lui prête son circuit d'eau. Par −30 °C, il prend, puis cale. Pas de kick.

### Ce qui manque

- **La Formule 1 tourne encore un peu moins fort qu'une vraie** : volant monté à fond, 3,9 g vers 245 km/h pour le V6 et 5,4 g vers 255 km/h pour le V10, plus léger. Elle en restait à 2,5 g : son appui était trop faible, son pneu perdait trop sous la charge, et surtout l'ESP ignorait les ailerons et freinait la roue avant extérieure dans chaque grande courbe. L'avant lâche avant l'arrière.
- À 300 km/h et 45° d'inclinaison, la moto ondule légèrement. Un freinage à fond, penchée, sur la glace la fait tomber.
- Un vibreur ne la couche plus : le pneu enveloppe ce qui est plus court que son empreinte (`envelopedRelief`, la même longueur que pour les sons du châssis). Restent les chutes sur une bordure de 7 cm prise à la limite (une sur quinze environ), sur l'herbe au-delà du vibreur, penchée, et le scooter, dont les petites roues ne passent pas un vibreur à 35° d'inclinaison (une chute sur quatre). Le pilote ne se lève pas sur ses repose-pieds.
- Les gains du pilote ont été cherchés pour qu'il tienne, pas relevés sur quelqu'un. La vitesse de ses mains, les marges qu'il garde et son buste d'un seul bloc sont supposés.
- Ni passager, ni souplesse du cadre, ni échauffement des pneus.
- Les essais `skidpad`, `step-steer`, `brake` et `slalom` de la ligne de commande refusent une moto, qui n'a pas de volant à braquer.

## Le pneu, l'antipatinage et le départ

Le pneu a maintenant un sommet d'adhérence, au-delà duquel il perd de la force : l'antipatinage, le launch control, la cible selon le rapport et la logique de passage en tirent leur sens. Les 0 à 100 km/h cités plus haut dans ce document ont été mesurés avec l'ancien pneu, sans sommet ; le tableau de cette section fait foi. Ses chiffres, et ceux qui suivent, sont remesurés sur le code fusionné des trois finitions (le réseau thermique moteur chaud, l'air-air ε-NTU de série et le cycle de Woschni s'y ajoutent au pneu), sauf mention contraire. Code : `core/src/tyre.cpp`, `DrivingModel::integrate` ; tests : `tests/tyre_test.cpp`, `tests/cold_start_test.cpp`.

### La loi du pneu

La « formule magique » de Pacejka, en glissement longitudinal pur :

```
F = D·sin(C·atan(φ)),   φ = B·κ − E·(B·κ − atan(B·κ)),   D = μ·N,   B·C·D = K
κ = (ωr − v) / max(v, 1 m/s)        (norme SAE J670)
```

N est la charge de l'essieu moteur, report de charge compris, comme avant. κ est pris entre −1 et 1. Les quatre coefficients sont ceux d'**un seul pneu, d'un seul ajustement** : l'exemple MF 6.1 de TNO, un 205/60R15 à sa charge nominale de 4 kN (`sample.tir` d'ExternData, licence BSD, lu ; son commentaire dit « 225/50R17 », mais ses dimensions disent 205/60R15, et le même jeu circule sous le nom `TASS_car205_60R15.tir`). C'est aussi la forme du pneu des années 80 de la brique véhicule, dont les autres carrosseries ont d'autres formes (« La dynamique du véhicule ») :

| | Valeur | Dans le fichier | Avant |
|---|---|---|---|
| Sommet μ = D/N | 1,0422 (`kTyreGrip`) | PDX1 | 1,05 |
| Raideur K/N | 21,687 | PKX1 | 21,5 |
| Forme C | 1,579 | PCX1 | 1,5 |
| Courbure E | 0,111 | PEX1 (PEX4, 0,0017, négligé) | −0,45 |
| Domaine, \|κ\| | 1 (`kTyreSlipRange`) | KPUMIN, KPUMAX | sans borne |
| Vitesse basse | 1 m/s (`kTyreLowSpeedMs`) | VXLOW | 1 m/s, supposé |
| D'où B = K/(C·μ) | 13,18 | calculé | 13,65 |
| Sommet κ* | 12,2 % | calculé | 11,0 % |
| 90 % du sommet | 6,6 % | calculé | 6,3 % (écrit 6,5 ici) |
| Glissement franc, \|κ\| ≥ 1 | 71,3 % du sommet, 0,743·N | calculé | 76 % à κ = 1, 71 % roue lancée dans le vide |

Toutes les fonctions passent par `revforge::portable` (une arc tangente portable s'ajoute à `portable_math.hpp`, à 2·10⁻¹⁶ de celle de la bibliothèque) : le pneu revient à chaque pas.

**La gomme** (`tyre`, `--tyre`) relève toute la courbe, sans toucher à la raideur ni à la forme (`tyreGradeGrip`) : tourisme 1, été 1,12 (rapport des décélérations d'une même voiture selon ses pneus, sport auto et ADAC),
sport 1,18, semi-slick 1,30 (tirés du skidpad de coupés et de supercars, Car and Driver), les λ_μ de la brique véhicule. Le pneu de dragster homologué pour la route vaut 1,70 : **supposé** pour un enrobé ordinaire, car les
chiffres publiés (1,8 g de pointe annoncé par Dodge pour la Demon) viennent d'une piste préparée. Du tourisme au dragster, le 0 à 100 de la GTI atmosphérique passe de 9,04 à 7,86 s, celui du V8 de 6,78 à 5,89 s. Au défaut,
rien ne change au bit près.

**Ce que disent les ajustements publiés.** Le jeu d'avant tirait B, C et E de trois caractéristiques d'origines diverses : K/N de mémoire, un sommet « entre 8 et 12 % » demandé, un glissement franc lu chez Bosch. Vérifié à la source, en calculant chaque jeu à 4 kN (5 kN pour Weber) par la formule, sans ses décalages :

| Jeu | K/N | μ | C | E | κ* | F(κ = 1)/sommet | Lecture |
|---|---|---|---|---|---|---|---|
| **TNO 205/60R15** (retenu) | 21,7 | 1,04 | 1,579 | **+0,11** | 12,2 % | 0,71 | lu |
| Pacejka, *Tyre and Vehicle Dynamics*, 2002, 205/60R15 | 21,5 | 1,21 | 1,685 | +0,34 | 14,5 % | 0,66 | vu cité (x-engineer.org) |
| Adams, `pac2002_235_60R16.tir` | 21,4 | 1,20 | 1,641 | +0,42 | 15,7 % | 0,72 | lu (Chrono, TAD Sim) |
| 185/80R14, « Dry » (Chrono, `mf_185_80R14.tir`) | 19,9 | 1,09 | 1,559 | +0,28 | 15,2 % | 0,76 | lu |
| Bakker, Nyborg et Pacejka, SAE 870421 | 30,6 | 1,06 | 1,69 | +0,62 | 10,5 % | 0,65 | lu chez Wong, tableau 1.6 |
| IIT Madras, 245/60R16, « Asphalt » (MathWorks) | 28,0 | 1,17 | 1,575 | **−0,18** | 9,6 % | 0,69 | lu |
| Continental UC6 225/50R18, « Dry » (TAD Sim, MF-Tool, 2020) | 29,4 | 1,31 | 1,420 | **−2,05** | 8,0 % | 0,81 | lu |
| Hankook 205/65R15 (Cabrera et al., *Sensors* 18(3):896, 2018, tableau 2) | 38,5 | 1,10 | 1,397 | **−0,46** (−0,88 en traction, par PEX4) | 7,1 % (6,3) | 0,83 | lu |
| Été 225/55R16 au banc, 5 kN, 80 km/h (Weber, thèse, TU Darmstadt, 2005, tableau 2.2) | 30,2 | 1,13 | | | | 0,80 ; 0,69 à 0,94 dans la littérature qu'il relève | lu |
| Burckhardt, asphalte sec | 30,2 | 1,17 | | | 17 % (au frein) | 0,65 | de mémoire |
| Wong, tableau 1.2, bitume et béton secs | | 0,8 à 0,9 | | | | 0,83 à 0,94 (0,75) | lu |
| Rill, 4 kN | 30 | 1,10 | | | 11 % | 0,97 | lu (l'étude) |
| *Revforge, avant* | 21,5 | 1,05 | 1,5 | −0,45 | 11,0 % | 0,76 | |

- **K/N = 21,5 et μ = 1,05 étaient justes** : ceux de TNO et de Pacejka pour un 205/60R15, à 1 % près.
- **« E = −0,45 n'a aucun appui, tous les ajustements ont E > 0 »** (l'étude, § 2) **était trop fort.** Trois pneus de tourisme ajustés en F_x ont E < 0 (Hankook, IIT Madras, Continental), et un pneu militaire mesuré par Calspan (335/65R22.5, Chrono, E = −4,5 à sa charge nominale de 30 kN). Ce que rien n'appuyait est l'assemblage : E avait été résolu pour placer le sommet à 11 %, alors qu'à K/N ≈ 21 tous les ajustements lus le placent de 12 à 16 % ; un sommet à 11 % et moins va avec K/N de 27 à 38. Le signe de E, seul, ne dit rien.
- **La citation de Bosch était mal lue.** Le tableau du *Kraftfahrtechnisches Taschenbuch* donne des coefficients d'adhérence μ_HF (donc au sommet), par état de la route : 0,85 est la route sèche, 0,65 la route mouillée (0,2 mm d'eau), pneu neuf à 50 km/h. Les colonnes (sèche, mouillée à 0,2 mm, forte pluie, flaques, verglas) sont celles du tableau repris par K. Reif, *Brakes, Brake Control and Driver Assistance Systems*, Springer, 2014 ; les valeurs (0,85/1, 0,8/0,95, 0,75/0,9 puis 0,65/0,5, 0,6/0,2, 0,55/0,2, neuf/usé à 50, 90 et 130 km/h) par l'extrait de *Fahrstabilisierungssysteme und Fahrerassistenzsysteme* qu'un moteur de recherche en a gardé, la page étant retirée (vu cité par deux extraits, pas lu dans le livre). Ce n'est pas un rapport bloqué/sommet.
- **Le 0,76 qu'on en tirait se défendait quand même** : les mesures vont de 0,65 à 0,97. C = 1,5 n'était pas faux, il n'était celui d'aucun pneu. Prendre le pneu entier d'un fichier, plutôt qu'assembler, est le choix fait ici, et celui de la brique ; 0,71 est dans le bas de la fourchette, et le 0 à 100 sans antipatinage des propulsions en dépend.

**Le domaine.** L'ajustement vaut pour \|κ\| ≤ 1 (KPUMIN, KPUMAX du fichier). Une roue qui patine au départ va à κ = 10 et plus : la formule y descendrait à 62 % du sommet, qu'aucune mesure ne dit, et à ces vitesses le contact ne glisse pas plus vite (5 à 25 m/s) qu'à κ = 1 à la vitesse de l'essai (16,7 m/s). La force reste donc celle du bord, comme le font MFeval (`Solver.m` sature κ à KPUMIN et KPUMAX) et Chrono (κ borné à ±1), et comme TMeasy garde son glissement franc dès s_x = 0,5, soit κ = 1. Le même pneu livré par TASS étend son domaine à 1,5, où la formule donne 68 % : s'arrêter à 1 est un choix, celui du fichier retenu, de Chrono et de la brique. Sans borne, une roue qui patine franchement perdrait encore 12 % de force.

**Le même pneu que la brique.** TMeasy a la forme du même exemple, à la même charge : raideur, sommet, glissement du sommet et glissement franc coïncident (0,1 %, 0,2 %, 1,5 %, 0,4 %). Les deux équations diffèrent entre ces points : en traction, 8,8 % au pire (κ = 0,04, TMeasy plus rond à la montée), 0,4 % à partir de κ = 1. Au freinage, 22 % vers κ = −0,33 : TMeasy, symétrique en s_x = κ/(1 + κ), y est déjà en glissement franc ; le glissement bloqué est le même (`tyre_test.cpp`).

**L'intégration.** À basse vitesse, la raideur du pneu se compte en dizaines de kN par m/s : sur un essieu de 8 kN à 1 m/s, dF/dv ≈ 170 kN·s/m, et la roue (1,6 kg·m² avec le pont) battrait d'un pas de 1 ms à l'autre (dt·r²·dF/dv/I ≈ 10). La roue est donc intégrée implicitement, la force linéarisée au pas (`TyreContact::perWheelMs`), et la caisse reçoit la même force, celle de la roue en fin de pas (`tyreForceN`). Au-delà du sommet, la pente est négative, puis nulle au-delà du domaine : rien n'y est linéarisé (`perWheelMs` n'est jamais négative, testé), et la roue s'emballe, comme une vraie. Sur un départ à fond du V8 de 7 L, le glissement change de sens 40 fois en 6000 pas (les à-coups de la transmission et le rupteur) ; sans le terme implicite, il bat à chaque pas (test).

**Supposé :** un seul pneu et une adhérence sèche unique pour toutes les voitures, à la charge nominale du fichier (4 kN par roue ; PDX2 et PKX2 feraient aller μ de 1,08 à 2 kN à 0,96 à 8 kN, et K/N de 18,2 à 23,5), les deux roues d'un essieu réunies ; la loi impaire, la même en traction qu'au freinage. Le fichier ne dit ni le banc ni le revêtement ; un banc intérieur donne un μ plus haut que la route (SAE 2026-26-0578, vu cité : 10 à 16 %). Ni glissement combiné avec un virage, ni longueur de relaxation, ni température du pneu. Le frein agit toujours sur la caisse, à μ·N au plus, comme un ABS au sommet.

### Ce que les réglages en tirent

**L'antipatinage** vise un glissement κ : le sommet en sport (12,2 %), 90 % du sommet en complet (6,6 %), qui garde √(1 − 0,9²) = 44 % de l'adhérence latérale par le cercle de Kamm (supposé). L'écart se compte en m/s, `ωr − v − κ_cible·max(v, 1 m/s)` : c'est la vitesse que l'inertie de la roue intègre, et le même retrait de couple la corrige à toute allure. Ses gains ne sont plus réglés à l'essai : ils sont placés sur la transmission du rapport engagé. Tout le couple du moteur donne au glissement une accélération `a = r·T_max·g·η/J`, J l'inertie vue de la roue (roues, primaire et moteur ramenés par le rapport) ; la boucle a ses pôles à ω = 6 rad/s (1 Hz, sous la torsion des arbres de roue, 2 à 3 Hz en première) et ζ = 0,7 (supposés) : `kp = 2ζω/a`, `ki = ω²/a`. Au départ, il agit aussi pendant que l'embrayage patine : le robot ne le serre que jusqu'au couple que le moteur annonce, ce que le calculateur retire compris (ci-dessous). Avant, il n'agissait qu'embrayage serré, et sa cible se lisait en m/s sur un pneu sans sommet : il ne pouvait que retenir le patinage.

**La boucle, revue avec le pneu de TNO.** Ses gains ne lisent pas la courbe, et n'ont pas changé. Passé le sommet, le pneu est instable : son pôle, r²·μN·|pente|/(v·J), est en 1/v. La pente la plus forte y est de 0,79 du sommet par unité de κ (0,85 avant), à κ = 0,20 (0,17). Embrayage serré, au-dessus de 25 km/h environ, la boucle tient sa cible comme avant : sur les préréglages qui l'atteignent, glissement moyen et écart type, rapportés à la cible, sont les mêmes à 0,15 près. En dessous, elle ne peut pas tenir le sommet, pas plus qu'avant : les roues passent deux fois la cible, reprennent, repassent, le temps que la voiture prenne de la vitesse. Comme le pneu tient moins de κ = 0,33 à 1, ces excursions durent plus (en sport, 669 → 796 ms sur `v8_cross_plane`, 453 → 650 sur `twin_rotor_13`, 431 → 605 sur `v6_gt`), et le sport perd de 0 à 0,24 s. Sur `v6_gt` et `v8_cross_plane`, il passe ainsi derrière le complet (0,09 et 0,05 s), qui patine moins longtemps. La cible n'a pas été déplacée pour autant.

**Le robot du départ** (la branche du démarrage de `updateClutch`) serrait l'embrayage selon le seul régime, jusqu'à 1,6 fois le couple du moteur : le volant moteur, monté au-dessus du régime de départ, se vidait dans les roues. Le pneu sans sommet absorbait ce surplus ; avec un sommet, il fait patiner, et l'antipatinage, qui n'agit que sur l'allumage, n'y pouvait rien tant que l'embrayage patinait. Tant que le moteur entraîne, le robot ne serre plus au-delà du couple annoncé, `part du calculateur × remplissage × couple de pleine charge`, plus de quoi ramener le moteur à son régime de départ en 0,3 s (`J·(ω − ω_départ)/0,3 s`, supposé) : les roues reçoivent son couple, et son élan peu à peu, plus d'un coup. Une fois les disques à 150 tr/min l'un de l'autre (supposé), pied posé, il n'y a plus d'élan à vider : il serre, et l'embrayage colle. Pied levé, il reste plafonné : sans cela, la W16 qui ralentit en côte de 16 % était entraînée par ses roues jusqu'à caler. Sans cette dernière règle, il restait à moitié ouvert jusqu'à 25 km/h, et l'éco et le normal montaient la deuxième au même régime. Le couple annoncé comptant ce que retire le calculateur, l'antipatinage agit dès le départ : sans ce plafond, le 0 à 100 en sport perdait de 0,05 à 0,5 s (`v8_supercharged` : 6,27 → 6,74 s ; mesuré sans le retour au régime de départ, comme le reste de ce paragraphe avec les coefficients d'avant), en complet jusqu'à 0,4 s ; sans antipatinage, 0,02 s au plus. Sans le retour au régime de départ, le moteur restait au régime où il s'était emballé, et l'embrayage patinait jusqu'à 25 km/h. Contre-épreuve : sans ce plafond, la W16 cale au départ en côte de 16 %, dans les quatre modes : le test « chaque trajet va au bout » échoue.

| 0-100 km/h pied au plancher | Pneu sans sommet (conduite seule) : sans / sport / complet | Pneu à sommet : sans / sport / complet |
|---|---|---|
| V8 de 7 L, propulsion, 1700 kg | 6,18 / 6,20 / 6,86 s | 6,95 / 6,49 / 6,61 s (8,63 sans la règle du patinage ; 8,54 / 6,25 / 6,48 avec les coefficients d'avant) |
| Le même, launch control à 3500 tr/min (sans ; sport) | 6,03 ; 6,05 s | 6,74 ; 6,32 s (8,47 sans la règle ; 8,37 ; 6,07 avec les coefficients d'avant) |
| `hot_hatch_turbo`, quatre roues motrices | 6,86 s partout | 6,57 s partout |

La colonne de l'ancien pneu a été mesurée sur la conduite seule, avec l'antipatinage d'alors, et l'ancienne loi de l'air-air (`hot_hatch_turbo` : 6,86 s, 6,57 s avec le faisceau ε-NTU, froid au départ). Sans antipatinage, pied au plancher, la propulsion patine bien au-delà du sommet en première (κ de 1 à 10) : elle perd 0,8 s (2,5 s quand la boîte montait la deuxième en patinant). Avec, elle retrouve l'ancien chiffre à 0,3 s près : l'ancien pneu ne donnait sa pleine force qu'en patinant de plusieurs m/s. L'essayeur de la fiche (ci-dessous), sans antipatinage, n'en perd que 0,55 s : 6,73 s.

**Le launch control** ne change pas : il tient le régime, et lâche à 1 m/s. Sans antipatinage, il faisait souvent patiner plus fort et perdre du temps, la boîte montant la deuxième roues qui patinent (`hot_hatch_turbo` à 4500 tr/min : 6,86 s, contre 6,57 sans launch). Elle attend maintenant qu'elles reprennent, et le launch gagne du temps sur tous les préréglages, face au plancher sans lui (ci-dessous, « sans, launch »), sauf `three_cyl_turbo` et `v16_cadillac`, où il en coûte 0,03 et 0,04 s : `hot_hatch_turbo` en 6,15 s, `five_cyl_turbo` de 5,05 à 4,77, `boxer_four_turbo` de 5,22 à 4,91. Avec l'antipatinage, il gagne jusqu'à 0,65 s (`diesel_four`), sauf sur `three_cyl_turbo`, `flat_six`, `v10_open`, `v12` et `v8_supercharged`, où il coûte jusqu'à 0,22 s. `hot_hatch_turbo` avec l'antipatinage sport, 6,21 contre 6,57 s ; avec le passage à fond, sans antipatinage, 5,79 contre 6,23 s.

**La cible selon le rapport (`by_gear`)** plafonne le couple à ce que passent les pneus au sommet, report de charge compris (`gearTorqueCapNm`, inchangée : elle ne lit que μ, d'où 136,4 Nm en première de `three_cyl_turbo`, 137,2 avant). Elle fait gagner un peu de temps pied au plancher : `three_cyl_turbo`, 0 à 100 km/h en 9,99 s au ressort, 9,99 en électronique, 9,87 selon le rapport (9,84, 9,83 et 9,88 avec le pneu sans sommet ; 10,20, 10,20 et 9,87 quand la boîte montait en patinant). L'essayeur de la fiche, qui dose déjà la pédale, n'y gagne plus rien : 9,87, 9,90 et 9,87 s.

**La logique de passage.** Au-delà du sommet du pneu, κ > κ* (`ShiftView::slipRatio`), le régime ne dit plus la vitesse de la voiture : c'est celui de roues qui ne tiennent rien. **Aucun mode ne monte donc un rapport pendant que les roues motrices patinent**, ni sur route plate (`autoGear`, le mode normal), ni ailleurs (`decideShift`), ni pour protéger le moteur au régime maximal : le rupteur le borne, la voiture rattrape ses roues, et la montée part à ce moment-là. Le premier pneu à sommet n'avait qu'un garde-fou : ne pas monter un rapport qui retomberait sous 1,3 fois le ralenti à la vitesse de la voiture (une propulsion de 3 L, en côte, montait la deuxième à 4 km/h et calait) ; et le mode normal, sur route plate, n'avait pas celui-là. Pied au plancher, le V8 à compresseur passait alors la deuxième à 7 km/h (κ = 9), revenait en première à 15 km/h, remontait à 45 puis à 79, toujours en patinant ; `hot_hatch_na` et `inline_six` étaient en troisième avant 40 km/h, et le moteur s'y traînait. Les roues d'un hôte avaient déjà cette règle, et leur 0 à 100 est maintenant celui du modèle interne (« Les roues d'un hôte »). Tests : `tests/shift_modes_test.cpp` (sept voitures, deux boîtes, cinq modes : aucune montée au-delà du sommet, aucun retour en arrière), contre-éprouvé dans les deux branches. Supposé : une vraie boîte voit le patinage (les capteurs de l'ABS) et l'interdit à la montée ; un conducteur, lui, monte parfois exprès pour reprendre de l'adhérence, ce que les rapports à la main permettent toujours.

**La fiche** (`measurePerformance`) mesurait le 0 à 100 pied au plancher, sans antipatinage : avec un pneu à sommet, c'était chronométrer une propulsion qui fume ses pneus. Elle mesure maintenant le meilleur départ d'un essayeur, comme un essai de presse. Il pose d'abord le pied au plancher et laisse faire la boîte. Si les roues ont dépassé le sommet (κ > κ*), sans antipatinage ni launch control, il refait huit départs en passant lui-même les rapports, au régime où la boîte les passerait pied au plancher, comme elle une fois les roues reprises :
- il part pied à 40, 60, 80 ou 100 % de sa course, ce qui fixe le régime auquel le robot fait patiner l'embrayage : il choisit ainsi son régime de départ ;
- une fois l'embrayage serré, soit il passe au plancher, soit il dose la pédale sur le patinage qu'il sent. Ce dosage est la boucle de l'antipatinage, glissement en m/s vers le sommet, gains placés sur la même transmission (`DrivingModel::slipPlantGain`), mais à la bande passante d'un pilote humain : selon le modèle de McRuer, l'ensemble pilote et véhicule se comporte près de la coupure comme un intégrateur de pulsation ω_c, retardé de τ (McRuer et Jex, *A Review of Quasi-Linear Pilot Models*, 1967 : ω_c de 2 à 5 rad/s, τ de 0,1 à 0,3 s, de mémoire). Retenus : ω_c = 3 rad/s, ζ = 0,7, et ce qu'il sent date de 0,2 s (supposés).

Il garde le meilleur temps ; un départ déjà plus lent est abandonné en route, ce qui ne change rien au chiffre. Avec l'antipatinage ou le launch control réglés, la fiche les prend tels quels, pied au plancher ; une électrique, dont l'onduleur dose déjà le couple, aussi. Une voiture qui ne patine pas garde son chiffre au centième. En conduite (site, trajets, pilote automatique), rien ne change : les empreintes sont les mêmes. Sur le V8 de 7 L : 6,73 s, contre 6,95 pied au plancher (8,63 quand la boîte montait en patinant) et 6,49 avec l'antipatinage sport. Le départ choisi à 40 % gagne le plus souvent : à 30 %, trois préréglages gagneraient encore jusqu'à 0,2 s, les autres rien (mesuré avec les coefficients d'avant). La vitesse de pointe ne conduit pas (`topSpeedKmh`, à part, que lit `rf_top_speed` sans refaire le 0 à 100).

### 0-100 km/h de tous les préréglages

Mesuré par `measurePerformance` : `revforge-render --out none --preset X --scenario idle --seconds 1 --fuel 1 [--traction sport|full] [--launch RPM]`. « Fiche » est l'essayeur ci-dessus, sans antipatinage ; « Au plancher », pied au plancher sans antipatinage, la boîte laissée faire, ce que la fiche mesurait à l'origine ; « Sans sommet », ce même départ avec le pneu d'avant les finitions, sans sommet (seule la loi du pneu remise). Les colonnes suivantes sont la fiche avec ces réglages, donc pied au plancher. « a → b » : avec les coefficients d'avant (E = −0,45), puis avec ceux de TNO ; un seul chiffre, inchangé ; en gras, depuis que la boîte et l'essayeur ne montent plus un rapport pendant que les roues patinent (seules la fiche, le plancher et le launch sans antipatinage en changent). Le launch control est réglé à 60 % du régime maximal (de 2000 à 7000 tr/min, supposé). Les chiffres publiés sont ceux d'une voiture comparable (constructeur ou essais de presse, de mémoire) : un ordre de grandeur, jamais une cible ; aucun préréglage n'a été retouché.

| Préréglage | Sans sommet | Fiche | Au plancher | Sport | Complet | Sans, launch | Sport, launch | Publié (voiture comparable) |
|---|---|---|---|---|---|---|---|---|
| `city_14` (57 kW, 1100 kg, traction) | 13,28 | 13,37 → 13,45 | 13,42 → 14,20 → **13,49** | 13,40 → 13,42 | 13,52 | 13,28 → 13,99 → **13,35** | 13,27 → 13,30 | 12 à 14 s (citadines 1.4 de 55 à 70 kW) |
| `four_cyl_sport` (115 kW, 1300 kg, traction) | 9,05 | 9,20 → 9,41 → **9,31** | 9,39 → 9,57 → **9,43** | 8,91 → 8,99 | 9,24 → 9,23 | 9,24 → 9,43 → **9,30** | 8,70 → 8,80 | 8 à 9 s (compactes 2.0 de 110 à 120 kW) |
| `three_cyl_turbo` (95 kW, 1150 kg, traction) | 9,84 | 10,01 → 10,04 → **9,87** | 10,15 → 10,20 → **9,99** | 9,44 → 9,46 | 9,59 → 9,61 | 10,62 → 10,63 → **10,02** | 9,67 → 9,68 | 9,4 s (Fiesta 1.0 EcoBoost 125 ch) |
| `hot_hatch_turbo` (194 kW, 1400 kg, 4 roues) | 6,58 | 6,57 | 6,57 | 6,57 | 6,57 | 6,44 → 6,77 → **6,12** | 6,09 → 6,20 | 5,7 à 6,1 s (Golf R VI) |
| `hot_hatch_na` (118 kW, 1250 kg, traction) | 8,68 | 9,03 → 9,19 → **9,04** | 9,21 → 10,24 → **9,16** | 8,65 → 8,72 | 8,94 → 8,96 | 9,06 → 10,07 → **9,03** | 8,53 → 8,57 | ≈ 8 s (Focus ST170) |
| `five_cyl_turbo` (297 kW, 1500 kg, 4 roues) | 5,11 | 5,05 | 5,05 | 5,05 | 5,08 → 5,09 | 6,55 → 6,53 → **4,77** | 4,71 → 4,70 | 4,1 s (RS3 8V, launch) |
| `inline_six` (223 kW, 1500 kg, propulsion) | 6,45 | 6,70 → 6,95 → **6,86** | 8,53 → 8,90 → **6,97** | 6,36 → 6,46 | 6,57 → 6,70 | 8,38 → 8,77 → **6,87** | 6,18 → 6,15 | 5,2 s (M3 E46, 252 kW) |
| `iron_six_biturbo` (228 kW, 1565 kg, propulsion ; launch à 4300) | — | 6,84 | — | 6,46 | 6,92 | 7,10 | 6,48 | 4,6 à 5,6 s à 97 km/h (un coupé trois-litres séquentiel des années 1990) |
| `iron_six_warhorse` (1481 kW, 1340 kg, propulsion ; launch à 5500) | — | 6,58 | — | 6,14 | 6,37 | 6,98 | 6,35 | — |
| `v6_gt` (146 kW, 1650 kg, propulsion) | 8,29 | 8,55 | 9,61 → 9,64 → **9,01** | 8,78 → 9,00 | 8,77 → 8,91 | 9,44 → 9,48 → **8,86** | 8,58 → 8,74 | ≈ 8 s |
| `flat_six` (250 kW, 1450 kg, propulsion) | 4,81 | 5,71 → 5,63 → **5,33** | 6,12 → 6,29 → **5,90** | 5,40 → 5,50 | 5,61 → 5,68 | 6,06 → 6,24 → **5,87** | 5,35 → 5,52 | 4,8 s (911 Carrera S 997) |
| `boxer_four_turbo` (253 kW, 1450 kg, 4 roues) | 5,24 | 5,22 | 5,22 | 5,22 | 5,22 | 5,82 → 6,96 → **4,91** | 4,90 → 4,92 | ≈ 5 s (Impreza WRX STI) |
| `v8_cross_plane` (214 kW, 1700 kg, propulsion) | 6,93 | 6,90 → 6,93 → **6,79** | 9,32 → **7,43** | 6,95 → 7,14 | 7,09 | 7,44 → 7,45 → **7,24** | 6,80 → 6,94 | ≈ 5,5 s (Mustang GT 2005) |
| `v10_open` (410 kW, 1500 kg, 4 roues) | 3,48 | 3,78 → 3,79 | 4,00 → 4,10 → **3,96** | 3,68 → 3,72 | 3,87 → 3,86 | 3,95 → 4,05 → **3,89** | 3,72 → 3,84 | 3,7 s (Gallardo LP560-4) |
| `v12` (544 kW, 1650 kg, 4 roues) | 3,30 | 3,72 → 3,75 → **3,63** | 4,01 → 4,16 → **3,97** | 3,53 → 3,59 | 3,79 → 3,81 | 3,93 → 4,07 → **3,88** | 3,62 → 3,69 | 2,9 s (Aventador LP700-4) |
| `diesel_four` (114 kW, 1950 kg, traction) | 12,55 | 12,50 → **12,38** | 12,50 → 12,51 → **12,38** | 12,31 → 12,32 | 12,37 → 12,38 | 13,30 → 13,28 → **12,23** | 11,65 → 11,67 | 11 à 12,5 s (Transporter 2.0 TDI) |
| `electric` (190 kW, 1800 kg, propulsion) | 7,74 | 7,74 | 7,74 | 7,74 | 7,74 | — | — | 6,1 s (Model 3 propulsion) |
| `retro_coupe` (101 kW, 1150 kg, propulsion) | 8,72 | 8,96 → 8,97 | 9,71 → 9,76 → **9,35** | 9,07 → 9,10 | 9,32 → 9,34 | 9,61 → 9,65 → **9,26** | 8,93 → 8,94 | 8,3 s (325i E30, 125 kW) |
| `v8_supercharged` (394 kW, 1850 kg, propulsion) | 6,99 | 6,78 → 6,76 | 9,14 → 9,37 → **7,17** | 6,27 → 6,33 | 6,78 → 6,80 | 8,84 → 9,19 → **6,98** | 6,21 → 6,34 | 4,0 à 4,3 s (Camaro ZL1, CTS-V) |
| `carb_twin_cam` (90 kW, 1040 kg, propulsion) | 8,61 | 8,78 → 8,79 | 9,30 → 9,32 → **9,14** | 9,01 → 9,08 | 9,08 → 9,23 | 9,09 → 9,13 → **8,94** | 8,81 → 8,91 | ≈ 9 s (Alfa Romeo 2000 GTV) |
| `twin_rotor_13` (167 kW, 1300 kg, propulsion) | 7,11 | 7,42 → 7,75 → **7,53** | 7,67 → 8,81 → **7,65** | 7,05 → 7,27 | 7,21 → 7,34 | 7,54 → 8,68 → **7,54** | 6,81 → 6,85 | 6,4 s (RX-8 231 ch) |
| `vr6_golf` (110 kW, 1285 kg, traction) | 9,04 | 9,42 → 9,45 | 9,53 → 9,67 → **9,63** | 9,05 → 9,10 | 9,40 → 9,51 | 9,46 → 9,61 → **9,56** | 8,97 → 9,05 | 7,8 s (Golf III VR6) |
| `w12_continental` (406 kW, 2385 kg, 4 roues) | 5,28 | 5,33 | 5,33 | 5,33 | 5,33 | 5,15 → 5,16 → **5,05** | 4,86 → 4,88 | 4,8 s (Continental GT 2003) |
| `w16_hypercar` (671 kW, 1888 kg, 4 roues) | 3,60 | 4,16 → 4,33 → **4,11** | 4,19 → 4,33 → **4,11** | 3,65 → 3,67 | 3,80 → 3,83 | 4,04 → 4,17 → **3,95** | 3,47 → 3,55 | 2,5 s (Veyron 16.4) |
| `v16_cadillac` (138 kW, 2400 kg, propulsion) | 12,31 | 12,20 → 12,40 | 12,82 → 12,90 → **12,60** | 12,42 → 12,48 | 12,55 → 12,57 | 15,17 → 15,14 → **12,64** | 12,42 → 12,34 | — |
| `two_stroke_triple` (20 kW, 813 kg, traction) | 32,80 | 32,76 → 33,07 | 32,76 → 33,07 | 32,76 → 33,07 | 32,76 → 33,07 | 32,53 → 32,74 | 32,53 → 32,74 | 25,6 s à 97 km/h (Saab 96, 28 kW) |
| `bike_four` (143 kW, 278 kg avec le pilote, arrière) | — | 3,29 | 3,29 | 3,29 | 3,29 | 4,35 | 4,56 | 3,0 à 3,2 s (sportives d'un litre, de mémoire) |
| `bike_crossplane` (151 kW, 276 kg, arrière) | — | 3,29 | 3,29 | 3,29 | 3,29 | 4,41 | 4,58 | — |
| `bike_supercharged` (183 kW, 313 kg, arrière) | — | 3,53 | 3,53 | 3,53 | 3,53 | 4,32 | 4,48 | 2,9 à 3 s (de mémoire) |
| `formula_v6` (459 kW, 800 kg, propulsion) | — | 3,31 | 3,68 | 3,31 | 3,68 | 4,11 | 3,70 | 2,6 s (de mémoire) |
| `sedan_16v` (85 kW, 1300 kg, traction) | — | 11,05 | — | 10,92 | 11,05 | 10,96 | 10,81 | 10 à 11,4 s (familiales 2.0 16V de 97 à 99 kW) |
| `sedan_record` (1656 kW, 1500 kg, 4 roues ; launch à 4500) | — | 4,65 | — | 4,66 | 4,66 | 3,27 | 3,23 | — |
| `formula_v10` (685 kW, 605 kg, propulsion) | — | 3,19 | 3,74 | 3,19 | 3,71 | 4,01 | 3,41 | — |

Ce qui se lit :
- **Ce que les coefficients de TNO changent** (première flèche). La fiche bouge de −0,08 à +0,33 s (`flat_six` à `twin_rotor_13`), +0,06 s en moyenne ; les voitures qui ne patinent pas ne bougent pas d'un centième. Le sommet est plus loin et 0,7 % plus bas, mais l'essentiel vient de la chute : de 40 à 200 % de glissement, le pneu tient de 1 à 7 % de moins. Pied au plancher sans antipatinage, l'effet dépassait parfois la seconde, par seuil, la boîte montant en patinant (`hot_hatch_na` 9,21 → 10,24 s, troisième à 36 km/h).
- **Ce que la règle du patinage change** (en gras). Pied au plancher, sans antipatinage, rien ne perd, et de 0,04 à 2,2 s de gagnés : `v8_supercharged` 9,37 → 7,17 s, `inline_six` 8,90 → 6,97, `v8_cross_plane` 9,32 → 7,43, `twin_rotor_13` 8,81 → 7,65, `hot_hatch_na` 10,24 → 9,16, `city_14` 14,20 → 13,49. La fiche gagne de 0,09 à 0,30 s sur dix préréglages (`flat_six` 5,63 → 5,33).
- **Pied au plancher, sans antipatinage**, les propulsions patinent au-delà du sommet et perdent, face au pneu sans sommet, de 0,2 s (`v8_supercharged`) à 1,1 s (`flat_six`) ; les tractions à essence, de 0,15 à 0,6 s ; les quatre roues motrices turbo, rien, et les plus puissantes (V10, V12, W16) de 0,5 à 0,7 s.
- **La fiche** reprend à l'essayeur une part de ce que le patinage coûte encore : 0,6 s sur `v8_cross_plane` (7,43 → 6,79 s) et `flat_six`, 0,5 s sur `v6_gt`, 0,4 s sur `v8_supercharged` et `retro_coupe`, de 0 à 0,2 s sur les tractions à essence. Elle fait mieux que l'antipatinage sport sur six préréglages (`v6_gt`, `flat_six`, `v8_cross_plane`, `retro_coupe`, `carb_twin_cam`, `v16_cadillac`, jusqu'à 0,45 s), moins bien sur ceux qui patinent encore (jusqu'à 0,44 s sur `w16_hypercar`) : un pied qui sent avec 0,2 s de retard ne tient pas le sommet aussi près qu'un calculateur, mais il choisit son régime de départ, ce que le robot ne fait pas. Les quatre roues motrices turbo, l'électrique et la deux-temps gardent leur chiffre, et `w12_continental` aussi : ses roues restent sous le sommet (κ = 0,113).
- **Avec l'antipatinage**, le sport n'est jamais plus lent que pied au plancher sans (jusqu'à 0,8 s de mieux, 3,0 quand la boîte montait en patinant), ni que le complet, sauf sur `v6_gt` et `v8_cross_plane` (0,09 et 0,05 s : « La boucle, revue avec le pneu de TNO ») ; là où les roues ne patinent pas (les quatre roues motrices turbo, l'électrique), rien ne change. Le meilleur départ (sport et launch) retrouve le chiffre du pneu sans sommet à 0,7 s près (`flat_six`), et le bat sur 13 préréglages sur 23.
- **Face aux voitures publiées**, les coefficients de TNO éloignaient plutôt le modèle (onze préréglages sur les seize dont la fiche bouge, de 0,01 à 0,33 s) ; la règle du patinage en rapproche les dix qu'elle touche, sauf `diesel_four`, qui reste dans la plage. Le modèle reste lent sur les plus puissantes (V12, W16, V8 à compresseur : une seule adhérence, des pneus de série, pas de répartition du couple entre les essieux), et sur l'électrique, dont le moteur ne patine pas et que l'antipatinage ne change donc pas : son écart vient de sa courbe de couple, pas du pneu. Rien n'a été réglé pour s'en approcher.

### Le démarrage à froid

**Ce qui calait.** Après un départ à froid, le modèle posé au ralenti (construit moteur tournant : c'est ainsi que partent les trajets, les tests, et le site quand il change de mode) calait en moins d'une seconde : tous les moteurs à injection indirecte par −20 °C, la Cadillac dès 0 °C. Le démarreur, lui, tenait déjà le ralenti par −30 °C pour tous les préréglages. Ni les frottements de l'huile froide, ni l'avance, ni l'autorité du ralenti n'en étaient la cause : le collecteur du moteur posé partait vide, et le film de l'injection indirecte (x-τ d'Aquino, voir « L'injection ») se posait à l'équilibre de ce débit nul. La régulation de ralenti ouvrait, la paroi froide buvait la moitié de l'essence le temps de se mouiller (richesse 0,49 à 0,52, 10 à 17 % du couple), et les frottements l'emportaient. Au démarreur, au contraire, le film se pose quand le moteur prend (`catching_`), à son vrai débit.

**La correction.** Moteur froid, le modèle posé au ralenti part avec ce qu'un ralenti établi a dans son collecteur : l'air qui équilibre ses frottements, huile froide comprise, `frottements / couple indiqué` au ralenti, le même équilibre que la régulation de ralenti. Le film et le carburateur se posent alors sur un vrai débit. Parti chaud, le collecteur part vide, comme à l'origine, au bit près : un creux d'une centaine de tr/min au premier dixième, sans conséquence. Rien n'a été retouché à la physique du froid : frottements, enrichissement, film et ralenti accéléré sont ceux de la thermique et de l'injection.

| Posé au ralenti, puis 10 s au point mort et 5 s pied à 30 % | Avant | Après |
|---|---|---|
| Moteurs à injection indirecte, −20 °C | calent en 0,34 à 0,72 s | ralenti jamais sous 970 tr/min |
| Cadillac, 0 °C ; −30 °C | cale en 1,3 s ; cale en 0,4 s | 1009 tr/min ; 1121 tr/min au plus bas |
| Tous les préréglages, −30 °C, posés ou au démarreur | Cadillac et deux-temps calaient posés | aucun ne cale |

Le test (`cold_start_test.cpp`) démarre chaque préréglage par −20 °C, au démarreur et posé, tient 10 s de ralenti au-dessus de 95 % du ralenti chaud, puis part sans caler ; un second, par −30 °C, posé. Contre-épreuve : sans la correction, le premier échoue sur les 19 préréglages posés à injection indirecte, et le second sur 20 ; sans l'enrichissement du moteur qui prend (`catching_`), le premier échoue au démarreur sur le diesel, la Cadillac, le W12 et le W16. L'empreinte `blips_cold_carb` (carburateurs par −10 °C, posé) change, seule de son espèce.

### La reprise (`--scenario tipin`)

Ce trajet de mesure passait les rapports sur le régime du moteur, quand l'embrayage patinait encore au départ : la deuxième entrait vers 3 km/h, la troisième vers 2,5 km/h, et avec `--advance 6` le moteur calait (« Tip-in from 0 rpm »). Il lit maintenant le régime qu'imposerait le rapport suivant à la vitesse de la voiture, comme au compteur : ni le moteur, qui tourne plus vite que la voiture ne roule tant que l'embrayage patine, ni les roues, qui peuvent patiner. `hot_hatch_na` depuis 1500 tr/min : 145,1 Nm la première seconde avec `--advance 6`, 142,5 sans (143,7 avant, la deuxième broutant à 870 tr/min) ; le creux du carburateur unique reste à 23 % (81,4 Nm). Un test de `ctest` (`tipin_advance`) le tient.

### Les empreintes

Le pneu change toutes les empreintes où la voiture roule : chacune est expliquée dans `CMakeLists.txt`, avec l'écart mesuré (vitesse en fin de trajet, glissement maximal). Celles où elle reste à l'arrêt ne bougent pas : régime tenu, coups de gaz au point mort, démarrages, ralentis. `blips_cold_carb` change par la correction du départ à froid.

Les coefficients de TNO changent ensuite 58 des 96 empreintes `golden_*`, deux des cinq essais de la bibliothèque (les roues d'un hôte : sur le pneu de Revforge, et sur celui de l'hôte avec les freins de Revforge, dimensionnés sur μ) et les deux empreintes de `library_test` (`v8_supercharged` qui part) : chaque ligne de `CMakeLists.txt` dit l'ancienne, la nouvelle, le glissement et le niveau. Ce sont toutes celles où une voiture roule sur ce pneu, y compris les bancs des sons du châssis, dont seul le moteur qui suit change (ses roues viennent du banc) ; les 38 autres, à l'arrêt, sans modèle de conduite, ou sur le pneu de la brique véhicule, ne bougent pas d'un bit. Le niveau entier bouge de 0,11 dB au plus, sauf `drive_drag_track` (−0,23 dB) et `host_city` (−0,72 dB).

### La fiche, hors du thread de la page

Le site calcule la fiche (`Engine.spec`) sur le thread de la page : de 20 à 120 ms par réglage, plus le 0 à 100, de 0,05 à 0,64 s dans le WASM selon le préréglage (l'essayeur fait jusqu'à neuf départs quand les roues patinent). Recalculée à chaque mouvement d'un curseur, elle figeait la page : sur le V8 propulsion, trente mouvements de la masse retenaient chacun la page 198 ms en moyenne, en 33 tâches longues jusqu'à 0,88 s, 418 images perdues, et le glissé d'une demi-seconde durait 7,4 s ; au relâchement, la fiche acoustique (quatre rendus du son) la figeait encore 0,9 s. Le 0 à 100 et la fiche acoustique se calculent maintenant dans un troisième exemplaire du WASM, un worker (`web/src/lib/calcWorker.ts`), qui reçoit les arguments de `config.ts` et rend les mêmes chiffres, un calcul à la fois, la dernière demande de chaque sorte seule attendant. Le reste de la fiche se calcule tout de suite pour un réglage posé et, pendant un glissé, une fois le curseur immobile 150 ms ; « … » tient la place du 0 à 100 jusqu'à ce qu'il soit celui du réglage affiché. Après : 2 à 4 ms par mouvement, aucune tâche longue pendant le glissé, le 0 à 100 affiché quelques dizaines de millisecondes après le relâchement (mesuré sous Chromium sans fenêtre ; `web/tests/fiche.spec.ts`, contre-éprouvé : la fiche recalculée à chaque mouvement le retient 279 ms).

Le son attend aussi. Chaque message de réglage (`car`, `gearbox`, `config`) reconstruit tout le modèle de conduite dans le worklet (`applyPowertrain`) : 0,8 ms sur la citadine, 8,6 ms sur un turbo, 28 ms quand le calculateur régule la pression (son banc d'étalonnage), sur le thread du son, qui dispose de 2,7 ms par bloc de 128 échantillons à 48 kHz. La page envoyait les trois à chaque mouvement : glisser la cylindrée d'un 2 L turbo régulé en 0,5 s lui prenait 87 reconstructions et 2,4 s. `Engine.setConfig` n'envoie plus que ce qui a changé, et un curseur glissé part au worklet une fois immobile 150 ms, comme la fiche, ou au relâchement : une reconstruction, 22 ms, pour le même geste. La vue du moteur fait de même : refaire sa 3D coûtait de 50 à 180 ms par mouvement (douze tâches longues jusqu'à 184 ms, 2,5 s pour un geste de 0,5 s) ; ses pièces suivent maintenant le réglage arrêté (`posed` dans `App.svelte`), et le geste dure 0,75 s, sans tâche longue. Les deux essais de `fiche.spec.ts` sont contre-éprouvés : le son envoyé à chaque mouvement, ou les trois messages à l'arrêt, ou la 3D refaite à chaque mouvement, les font échouer.

Le dimensionnement d'un compresseur mécanique, que le modèle de conduite redemande à chaque pas, passait cinq fois par le faisceau ε-NTU depuis qu'il est de série : un pas de conduite d'un moteur à compresseur coûtait dix fois plus qu'à l'intégration (20 s de départ du V8 à compresseur : 1,57 s de calcul natif contre 0,15), et le 0 à 100 de sa fiche 5,8 s dans le WASM. Les derniers dimensionnements sont gardés (`superchargerSpecFor`), au bit près : 0,27 s et 0,29 s.

### Ce qui manque

- Une seule courbe, sèche, que la gomme ne fait que relever ; ni pluie, ni neige. Les deux roues d'un essieu, et les quatre d'une transmission intégrale, sont une seule roue : ni différentiel, ni répartition du couple. Le chemin des roues d'un hôte, lui, a quatre roues, leurs différentiels et un revêtement par roue : « Les roues d'un hôte ».
- Un seul pneu mesuré, à une seule charge ; le glissement franc publié va de 0,65 à 0,97 du sommet selon la source, et le 0 à 100 sans antipatinage des propulsions en dépend directement.
- Le pilote automatique ne lève pas le pied quand les roues patinent : sans antipatinage, il garde le pied au plancher. L'essayeur de la fiche ne dose que la pédale : l'embrayage reste au robot, les rapports passent au régime de pleine charge. Sa bande passante, son retard et ses quatre pédales de départ sont supposés ; la fiche étant le meilleur de neuf départs, elle garde un peu du hasard d'un départ, quelques centièmes à quelques dixièmes selon la pédale. Elle coûte aussi plus cher à calculer : dans le WASM (mesuré sous Chromium sans fenêtre), de 0,05 s (`hot_hatch_turbo`, qui ne patine pas) à 0,64 s (`two_stroke_triple`), 0,19 s pour `v8_cross_plane` et 0,30 s pour `city_14`. Recalculée à chaque mouvement d'un curseur sur le thread de la page, elle le figeait autant : le site la calcule maintenant dans un worker, une fois le réglage posé (« … » en attendant ; voir « La fiche, hors du thread de la page »).
- **Des tests ont changé de conditions, pas de seuils.** Trois vérifiaient en conduite une affirmation qui supposait l'adhérence illimitée : le sport n'est jamais plus lent que l'éco et l'éco monte avant le normal (`shift_modes_test`), le film d'un carburateur soufflé (`jonctions_test`). Sans antipatinage, le pneu à sommet les contredit pour une raison physique (la voiture patine) ; ils se mesurent maintenant antipatinage sport, à seuils inchangés. Trois autres, sur la fiche (la masse décide du 0 à 100, `powertrain_test` ; le protoxyde fait gagner 0,5 s, `charge_air_test` ; la caisse rétro légère bat la compacte, `retro_body_test`), étaient passés à l'antipatinage sport avec le pneu à sommet : l'essayeur les fait passer de nouveau tels qu'ils étaient écrits. Deux tests de la boîte ont aussi changé de mesure : l'oscillation de la chaîne se lit au sommet de son spectre, et non plus au compte des passages à zéro, que la dérive lente faussait une fois l'oscillation amortie (3,45 Hz en deuxième pour 3,56 attendus, 1,66 avec l'ancien compte) ; le rapport « sous charge » attend que l'embrayage soit serré. À vérifier par la relecture. Avec les coefficients de TNO, deux autres : la durée d'un passage de séquentielle se mesure roues reprises (elle l'était à 28 km/h et κ = 0,3, crabots en attente : 92 ms au lieu de 67), et l'indépendance des deux turbos à la durée des pas se mesure à quatre roues motrices (en propulsion, le rebond au rupteur, roues patinant, amplifiait un quart de tr/min d'écart jusqu'à 0,2 % sur l'arbre ; contre-épreuve : le reste du pas oublié, il échoue).
- L'écoute reste à faire : le cri des pneus (« Les pneus du modèle à une dimension ») suit le glissement, désormais plus fort et plus long sur les propulsions sans antipatinage (`--preset v8_cross_plane --scenario launch`, puis `--traction sport`), et le départ à froid posé (`--preset city_14 --start cold --ambient -20 --scenario lap --seconds 30`).

## Le départ : le temps d'arrêt avant le démarrage

Le site partait d'un moteur chaud (`startTemp: warm`) : par −30 °C, l'eau et l'huile étaient à 90 et 100 °C au premier démarrage. Il part maintenant comme une voiture garée dehors depuis la nuit : eau, huile, métal et radiateur à l'air ambiant. Le choix devient un temps d'arrêt : **vient de rouler** (`warm`, la référence chaude), **30 min** (`half_hour`), **2 h** (`two_hours`), **une nuit** (`cold`, tout à l'air). Les deux arrêts intermédiaires sont venus en fin de `StartTemp`, qui garde `Warm` = 0 et `Cold` = 1.

### Le calcul : le même réseau, moteur coupé

Une demi-heure ou deux heures d'arrêt partent de l'état chaud (eau 90 °C, huile 100 °C, métal 95 °C, faisceau à mi-chemin de l'air) et intègrent le réseau de « La thermique » moteur coupé, à l'air du jour (`ThermalNetwork::soak`) : ni carburant, ni frottements, ni pompe, ni vent. Ce qui reste des équations, la pompe arrêtée :

```
C_m dT_m/dt = − G_me·(T_m − T_e) − 0,3·G_mh·(T_m − T_h) − G_ma·(T_m − T_air)
C_e dT_e/dt =   G_me·(T_m − T_e)
C_h dT_h/dt =   0,3·G_mh·(T_m − T_h) − G_ha·(T_h − T_air)
C_r dT_r/dt = − G_r,calme·(T_r − T_air)
```

Aucune courbe saisie : les capacités, les conductances et la convection naturelle (8 W/(m²·K) sur le bloc et le carter, le tirage du faisceau) sont celles qu'utilise le modèle de conduite à l'arrêt. Le pas est de 1 s, contre 10 ms dans le modèle de conduite : le plus court du réseau moteur coupé est l'échange du métal et de l'eau (8 à 11 s). L'écart reste sous 0,002 K après 30 min par −30 °C (test). Il en sort :

- **La remontée à l'arrêt.** L'eau, immobile, se réchauffe d'abord au métal et à l'huile plus chauds : 93,5 °C au bout d'une minute, partie de 90. L'huile rejoint l'eau en une dizaine de minutes, comme le décrit le brevet Ford US 6 393 357 (l'huile tend vers l'eau, qui tend vers l'air ; sur un arrêt court, l'huile peut monter vers une eau plus chaude, lu).
- **Une constante de temps.** Ensuite, tout refroidit ensemble : τ ≈ (C_m + C_e + C_h)/(G_ma + G_ha), 2,2 h pour la citadine de 1,4 L, 2,9 h pour le V8 de 5 L, 3,4 h pour le W16. Les capacités suivent la cylindrée, les surfaces sa puissance 2/3 : τ croît comme la racine cubique de la cylindrée.
- **Le faisceau** rejoint l'air en quelques minutes : la pompe arrêtée, il ne reçoit plus l'eau du moteur.

**Pas de nœud pour l'air du compartiment.** Le bloc et le carter rendent leur chaleur directement à l'air extérieur, par un coefficient global d'air calme. C'est la méthode d'identification publiée : le mémoire de Chalmers sur le modèle d'eau d'un calculateur Volvo (*Modelisation of the engine coolant warming-up behavior*, lu) tire le produit h·S d'une courbe de refroidissement mesurée entre l'eau et l'air extérieur, l'air sous le capot n'étant pas connu du calculateur. Un nœud de compartiment demanderait deux conductances et une capacité sans donnée pour les caler, et changerait le réseau moteur tournant, donc toutes les empreintes chaudes.

### Les chiffres

Eau et huile au départ (°C), parties chaudes ; `--fuel 1` les écrit (« At the start ») :

| Préréglage | 30 min, 20 °C | 2 h, 20 °C | Une nuit, 20 °C | 30 min, −30 °C | 2 h, −30 °C | Une nuit, −30 °C |
|---|---|---|---|---|---|---|
| `city_14` | 80,1 / 80,6 | 50,2 / 50,5 | 20 / 20 | 69,7 / 70,7 | 20,2 / 20,6 | −30 / −30 |
| `hot_hatch_turbo` | 81,1 / 81,6 | 52,2 / 52,4 | 20 / 20 | 71,4 / 72,2 | 23,4 / 23,9 | −30 / −30 |
| `diesel_four` | 81,1 / 81,6 | 52,2 / 52,5 | 20 / 20 | 71,4 / 72,3 | 23,5 / 23,9 | −30 / −30 |
| `v8_cross_plane` | 83,9 / 84,3 | 58,4 / 58,7 | 20 / 20 | 76,0 / 76,8 | 33,7 / 34,2 | −30 / −30 |
| `v16_cadillac` | 85,1 / 85,5 | 61,3 / 61,6 | 20 / 20 | 78,0 / 78,7 | 38,5 / 39,0 | −30 / −30 |
| `w16_hypercar` | 85,3 / 85,7 | 61,9 / 62,1 | 20 / 20 | 78,3 / 79,1 | 39,5 / 39,9 | −30 / −30 |

La nuit reste exactement l'air ambiant, l'ancien `cold` au bit près : laissé 12 h, le réseau finirait de 0,3 K (citadine) à 2,2 K (W16) au-dessus, dans les ±2 K que demandent les essais refroidis de force.

| Mesure | Modèle | Publié | Source |
|---|---|---|---|
| Eau d'un moteur coupé à 93 °C par 26,7 °C, au bout de 7 h | 2,8 K au-dessus de l'air (citadine) | « égale à l'air en 7 heures environ », sur des courbes relevées par 4,4, 15,6, 26,7 et 37,8 °C | brevet US 9 790 842 B2, diagnostic du circuit de refroidissement (lu) |
| Départ « froid » : moteur à 5,6 K (10 °F) de l'air | 5,7 h (citadine) à 8,8 h (W16) par 20 °C | définition de l'EPA (1993) ; l'essai FTP attend 12 à 36 h | EPA 1993 et CFR, cités par Kockelman et al., TRB 2015 (lu) |
| Rythme du refroidissement | 57 % de l'écart perdu en 2 h, 99,6 % en 12 h (citadine) | « jusqu'à 12 heures pour refroidir entièrement, l'essentiel des pertes dans les deux premières » | Kockelman et al., TRB 2015 (lu) |
| Une nuit d'essai | 9 h à 14 °C : eau à 15,3 °C (citadine, +1,3 K) | 9 h au moins à 14 °C pour l'essai ATCT, qui représente une nuit ; refroidi de force, le moteur doit être à ±2 °C de la consigne | règlement (UE) 2017/1151, sous-annexe 6a (lu) |
| Ce que retient un capot isolé | sans isolation, la citadine est encore à 12 K de l'air au bout de 4 h | une isolation sous le capot garde 9 K d'eau et 11 K d'huile de plus au bout de 4 h ; 6 et 10 K au bout de 9 h | Jaguar Land Rover et Autoneum, cités par Yuan et al., *Applied Thermal Engineering* 164 (2020) ; SAE 2020-01-0158 (lus, valeurs absolues confidentielles) |

Le modèle refroidit un peu plus lentement que la voiture du brevet : il faudrait une constante de temps de 1,7 à 2 h, et non 2,2, pour que l'eau soit à 1 ou 2 K de l'air au bout de 7 h. Rien n'a été recalé : le coefficient d'air calme est celui du réseau, supposé, et le recaler changerait la conduite.

**La consommation** (`city_14`, WLTC complet, `--fuel 1`) : par 20 °C, 6,76 L/100 km parti chaud, 6,76 après 30 min (l'eau est déjà au-dessus de 70 °C, la fin de la mise en température), 6,79 après 2 h, 6,90 après une nuit ; par −30 °C, 7,15, 7,16, 7,31 et 7,70. L'eau atteint 70 °C en 143 s après 2 h d'arrêt par 20 °C, en 271 s après une nuit.

### Sur le site

- **Le défaut.** `DEFAULTS.startTemp` vaut `cold`, une nuit ; le C++, la CLI et `gen_presets.py` gardent `warm`, la référence de banc des empreintes, de la fiche et des tests : c'est l'exception à « valeurs par défaut d'un moteur » dans `CLAUDE.md`. Le résumé du bouton de la voiture dit ce qui diffère d'une nuit (« départ : 2 h »). **Un ancien lien sans le code `start` part désormais froid** : il n'écrivait pas `warm`, qui était le défaut ; un lien `start=cold` reste une nuit.
- **Les jauges avant le premier démarrage.** Elles écrivaient 90 et 100 °C, ou l'air ambiant. Elles lisent maintenant l'état choisi, calculé par le C++ de la page (`rf_start_thermal`, `Spec.startCoolantC`), que le volet affiche aussi.
- **Moteur coupé.** Le modèle refroidit pas à pas tant que le son tourne. Mais 2,2 s après la coupure, le son se suspend, et le modèle avec lui : avant, le moteur restait figé à sa température, et les jauges retombaient à l'état choisi au départ. Les jauges lisent maintenant le refroidissement calculé depuis la dernière télémétrie (`rf_rest_thermal`), et le worklet rattrape le temps suspendu en reprenant (`rf_soak`), avant de relancer le démarreur. Changer l'air ou l'état au départ remet le moteur à l'état choisi.
- **La balade.** Passer en balade, ou en revenir, reconstruit le modèle de conduite : il repartait de l'état choisi, et un moteur chaud redevenait froid. Il garde maintenant ses températures (`carryThermal`).
- **Le modèle posé au ralenti** (balade, trajets, tests) part avec l'air d'un ralenti établi tant que l'eau n'a pas fini sa mise en température (le calculateur tient encore un ralenti accéléré), comme après une nuit (« Le démarrage à froid ») ; au-delà, comme un moteur chaud. Parti du collecteur vide d'un moteur chaud, le régime creuse au premier dixième : jusqu'à 530 tr/min pour 777 sur les carburateurs de `carb_twin_cam` par −30 °C. Sur le deux-temps, l'air d'un ralenti établi à 80 °C d'eau le faisait creuser plus (551 tr/min contre 762) : d'où la limite à la mise en température.

### Les tests, les empreintes et la parité

`tests/depart_test.cpp` : les arrêts se rangent entre le moteur chaud et la nuit pour chaque préréglage, à 20 et −30 °C ; l'arrêt est le refroidissement du modèle de conduite moteur coupé à 0,01 K près ; l'eau remonte d'abord, et la nuit laisse moins de 2,5 K ; le modèle posé après 2 h ne creuse pas ; un modèle reconstruit reprend les températures. Chacun échoue quand on retire ce qu'il protège : le refroidissement au départ, le même chemin que le modèle (du vent dans le pas d'arrêt), le métal plus chaud que l'eau, une convection triplée, le collecteur d'un ralenti établi, `carryThermal`, `soakThermal`. `web/tests/depart.spec.ts` : par défaut, les jauges lisent l'air par −30 °C, puis l'état calculé de 2 h et de 30 min ; moteur coupé, son suspendu, les jauges refroidissent et le moteur repart de là ; changer l'état au départ le remet à l'état choisi. Contre-épreuves : jauges écrites en dur, défaut chaud, pas de rattrapage en reprenant, état gardé après un changement. Les specs qui mesurent un moteur chaud le demandent ; `socle.spec.ts` suit le nouveau défaut.

Aucune empreinte ne change : `Warm` et `Cold` suivent le même chemin qu'avant, au bit près. `check_wasm.mjs` compare un arrêt de 2 h au démarreur par −20 °C (son, consommation, températures, et l'état au départ : `start_coolant_c` et `start_oil_c`, ajoutés à la ligne `raw`) et une demi-heure posée au ralenti par 10 °C.

### Ce qui manque

- **Pas d'air du compartiment** : ni la chaleur qui stagne sous le capot à l'arrêt, ni le capot qui rayonne, ni une isolation. Le coefficient d'air calme est supposé, et fixe : la convection naturelle croîtrait comme (ΔT)^1/4, le rayonnement baisserait par grand froid ; ni vent, ni pluie, ni neige sur une voiture garée dehors.
- **Le faisceau à l'arrêt** ne reçoit plus rien du moteur : pas de thermosiphon, pas de ventilateur qui tourne après la coupure.
- **La nuit est l'air ambiant exact**, comme l'ancien départ à froid ; une voiture rentrée au garage n'est pas proposée.
- **La batterie** : sa température, et ce qu'elle donne au démarreur, sont le sujet du démarreur. Depuis l'intégration, le réseau en a un nœud, qui suit l'arrêt avec son inertie : voir « Quand les réglages se rencontrent (3) ».
- Les deux arrêts intermédiaires valent pour tous les moteurs, rotatif et deux-temps compris : le réseau est le même, aux masses supposées par litre.

### Ce qui se lit, ce qui s'expose

Exposé : `parkedSeconds(StartTemp)`, `ThermalNetwork::soak(secondes, air)` et `place(eau, huile, métal)`, `DrivingModel::startThermal()` (l'état choisi, sans rien changer au modèle), `soakThermal(secondes)` et `carryThermal(réseau)` ; `rf_start_thermal`, `rf_soak`, `rf_rest_thermal`. Le démarreur peut lire l'eau et l'huile au départ dans `DrivingModel::thermal()` dès la construction, et le temps d'arrêt dans `parkedSeconds` (−1 pour une nuit) pour la température de sa batterie.

L'écoute reste à faire, là où le ralenti accéléré change avec l'arrêt : `revforge-render --out depart_2h.wav --preset city_14 --start two_hours --ambient -30 --scenario start --seconds 20`, face à `--start cold` et `--start half_hour`.

## Le démarreur, la batterie et la prise à froid

Avant, par −30 °C, la citadine se lançait à 250-290 tr/min, comme chaude, et prenait au bout de 0,82 s : le démarreur ne voyait ni la batterie froide, ni l'huile épaisse (la loi en racine du moteur qui tourne n'ajoutait que 30 % de frottements au lancement), et le moteur prenait à une heure fixe. Maintenant, la batterie au plomb, le démarreur qu'elle alimente, l'huile de l'époque du moteur et chaque explosion du lancement sont calculés. Code : `core/src/cold_start.cpp` (fonctions pures et `StartModel`), la branche du lancement de `DrivingModel::updateEngine`, `EngineSound::setStart` ; essais : `tests/demarreur_test.cpp` ; constantes refaites par `tools/cold_start_fits.py`.

### Moteur chaud, rien ne change

Le démarreur d'origine est calé sur sa batterie de référence : pleine, au compartiment d'un moteur chaud par 20 °C (32 °C). La batterie réelle n'agit que par l'écart de son courant à celui de cette référence au même régime, `ΔT_pignon = k·(I − I_réf)`, intégrées toutes deux pas à pas : moteur chaud par 20 °C, l'écart vaut exactement zéro, et le couple, le régime et le son sont ceux d'origine, au bit près (des 77 empreintes d'avant, seuls les deux départs à froid changent). Au-dessus de 80 °C d'huile, le lancement garde aussi sa loi de frottements et son heure de synchronisation, en secondes ; et si chaque cycle allume à coup sûr, dispersion comprise, le moteur prend à la première explosion, comme à l'origine.

### La batterie

Une batterie de 12 V dimensionnée sur le moteur, comme au catalogue (Varta Blue Dynamic, de mémoire : 44 Ah 440 A, 60 Ah 540 A, 74 Ah 680 A, 95 Ah 800 A) : `CCA = 300 + 120 A/L`, 1,25 fois sur un diesel, de 300 à 1000 A ; capacité `CCA/9` Ah.

```
V = E(SOC) − I·R(T, SOC) − V_K·x/(1 − x),   x = q/Q(T, SOC)       (Shepherd)
E = 11,8 + 0,9·SOC     dq/dt = I − q/60 s     R(T) ∝ exp(706 K·(1/T − 1/255 K))     Q(T) ∝ exp(−1060 K·(1/T − 1/255 K))
```

- **Calée sur l'essai EN 50342-1** à −18 °C : 7,5 V après 10 s au courant nominal, puis 6 V au bout de 73 s à 60 % de ce courant, après 10 s de repos ; le coude atteint à la fin de l'essai (supposé), la charge qui baisse comprise : `I·R = 5,06 V`, `V_K = 0,139 V`, `Q = 33,3 s × I`. Une batterie qui tient juste sa valeur nominale ; une neuve fait mieux.
- **Le froid.** La résistance suit la convention des courants nominaux (BCI : le courant à 0 °C vaut 1,2 fois celui à −18 °C), 706 K : à 25 °C, 30 % de moins qu'à −18 °C ; à −30 °C, 15 % de plus. La charge à fort débit tombe plus vite (55 % à −18 °C de celle à 25 °C, de l'ordre de Battery University) : c'est elle qui fait qu'une batterie qu'on fait insister s'épuise. La table d'Exide reproduite partout (puissance disponible 100, 65, 40, 25 % à 27, 0, −18, −35 °C) est plus sévère : elle mêle sans doute les deux.
- **L'électrolyte gèle** selon la charge : −60 °C pleine, −24 °C à mi-charge, −7 °C vide (tables de densité). Gelée, la batterie a trente fois sa résistance (supposé).
- **Le courant consommé** fait baisser la charge ; au repos, l'acide revient dans les plaques (60 s, supposé) ; moteur tournant, l'alternateur tient 14,2 V et rend ce que la batterie accepte, quatre fois sa résistance de décharge (supposé), au plus un quart de sa capacité en ampères. Il ne coûte rien au moteur : les frottements calés le comprennent déjà.
- **Sa température.** Une nuit dehors, celle de l'air ; moteur chaud, celle du compartiment, 12 K au-dessus (comme l'air du compartiment du filtre à air, supposé) ; entre les deux, à la part de chemin que l'eau a faite (ce que calcule l'autre sujet, « l'état au départ »). Un moteur central ou arrière a sa batterie à l'avant : à l'air. Les bougies de préchauffage tirent 48 A (quatre fois 12 A, supposé). Depuis l'intégration, c'est l'air autour de la batterie : elle-même le suit avec son inertie, nœud du réseau thermique (« Quand les réglages se rencontrent (3) »).

### Le démarreur

Moteur à courant continu : `I = (E − V_p − k·ω)/(R_bat + R_câbles + R_induit)`, `T = k·I` au pignon, puis la réduction et la couronne (`starterTeeth`). La droite d'origine fixe `k = E_réf/ω_libre` et la résistance totale `E_réf²/(4P)`, celle qui donne la puissance du démarreur ; les câbles font 1,5 mΩ, l'induit le reste. Son cuivre (60 % de sa résistance, supposé) suit 0,393 %/K : par −30 °C, il compense presque la batterie. Le démarreur est à mi-chemin entre l'air et l'eau (supposé). Le régime d'entraînement sort de l'équilibre de ce couple face aux compressions (`compressionLoadNm`) et aux frottements de l'huile à sa température.

**Un petit moteur a un petit démarreur.** Sous 500 cm³, la puissance du démarreur et le courant de la batterie suivent la cylindrée à la puissance 2/3 (`smallEngineShare`, supposé : aucune fiche trouvée pour un 50), et l'inertie de l'induit la suit davantage : un démarreur de voiture lançait un 49 cm³ comme une toupie, trop vite pour qu'il prenne. Au-dessus de 500 cm³, rien ne change.

### L'huile de chaque époque

Une loi de Vogel par grade, ajustée sur trois points : KV40 et KV100 d'une huile typique, et la limite CCS de la SAE J300 de sa classe W (0W : 6200 mPa·s à −35 °C, 10W et 15W : 7000 à −25 et −20 °C, 20W : 9500 à −15 °C), à la même marge que la 5W-30 de référence (4250 mPa·s pour 6600 à −30 °C). La monograde SAE 30, sans classe d'hiver, prend l'extrapolation ASTM D341 (Walther) à −10 °C. À −20 °C : 0W-20 1,0 Pa·s, 5W-30 1,7, 10W-40 2,9, 15W-40 4,5, 20W-50 10, SAE 30 19.

| Préréglage | Huile | Pourquoi |
|---|---|---|
| `three_cyl_turbo` | 0W-20 | petit moteur suralimenté des années 2010 (VW 508, Ford WSS-M2C947) |
| `retro_coupe` | 15W-40 | six cylindres des années 1980, huile minérale |
| `vr6_golf` | 10W-40 | années 1990 (VW 500.00) |
| `carb_twin_cam` | 20W-50 | double arbre à carburateurs des années 1970, minérale |
| `v16_cadillac` | SAE 30 | monograde d'été de 1930 ; on passait à une huile d'hiver |
| les autres | 5W-30 | la référence, années 1995 à 2015 |

**Les frottements.** Au-dessus de 80 °C, chaque grade frotte comme la référence, au bit près : le moteur chaud y est calé, et ses empreintes ne bougent pas. Au-dessous, la forme de sa courbe : moteur tournant, la loi en racine de la thermique (Sandoval et Heywood), raccordée à 80 °C. **Au lancement**, l'huile froide pèse plus : `(μ/μ₈₀)^0,86`, raccordé à 80 °C. L'exposant est ajusté sur la table d'Exide (puissance que demande un moteur au démarreur : 100, 155, 210, 350 % à 27, 0, −18, −35 °C), citadine à 150 tr/min ; Petroff donnerait 1, et la racine 0,5 ne demandait que 129 % à −35 °C : c'est ce qui rendait le démarrage à froid si facile. Le passage d'une loi à l'autre se fait d'un coup, quand le moteur prend.

### La prise

Huile sous 80 °C, le calculateur se synchronise en tours, autant que le démarrage d'origine en fait à son régime d'entraînement moteur chaud (`referenceCrankRpm`) : lancé deux fois moins vite, il attend deux fois plus. Ensuite, chaque cylindre qui passe son point mort haut tente sa chance, d'un générateur à lui :

- **Essence.** Une essence d'hiver en neuf corps purs (butane à décane, Antoine, parts réglées sur la classe d'hiver de l'EN 228 : E70 25 %, E100 48 %, E150 87 %, tension de vapeur vraie à 37,8 °C de 79 kPa). Ce qui arrive au cylindre (le film x-τ de l'injection, celui de la pipe d'un carburateur) se vaporise à l'équilibre dans l'air enfermé, à la température de la paroi (Raoult, Rachford-Rice avec un gaz qui ne condense pas). Par −30 °C, 13 % d'une injection à 8 fois la stœchiométrie ; à 20 °C, 88 % à la stœchiométrie. Le calculateur vise une vapeur riche (φ 1,3, supposé), au plus 20 fois la stœchiométrie par cycle (supposé), et ne compense que le film d'un moteur chaud : les premiers cycles d'un moteur froid sont pauvres de 40 %. Un starter, sans calculateur, compense d'avance la part que mouille une pipe sèche. Le cycle allume si la vapeur, dispersée de ±15 % d'un cycle à l'autre (supposé, loi bornée), tombe entre 0,6 (limite pauvre mesurée au lancement par Shin et al., 1997) et 3 (vapeur légère, Zabetakis). La pompe de reprise jette son essence dans la pipe à chaque coup de pédale.
- **Diesel.** La fin de compression s'intègre de la fermeture de l'admission au point mort haut, avec les pertes aux parois de Hohenberg (qui gardent un échange piston presque immobile) et une fuite aux segments calée sur l'essai de compression (14,7 bar à 10,5:1, 31,6 bar à 18:1 à 250 tr/min moteur chaud ; manuels : 12 à 14 et 25 à 31 bar). Par −30 °C à 150 tr/min : 24 bar, 490 K, exposant 1,25 ; à 90 tr/min, 16 bar, 406 K, exposant 1,18. Le délai est celui du modèle existant (Hardenberg et Hase) ; l'injection rate s'il dépasse 30° (supposé, dispersé de ±20 %). La bougie de préchauffage (métallique : 1000 °C, 3 s) chauffe jusqu'à 850 °C sous 20 °C d'eau, environ 5,8 s, et réchauffe du quart de l'écart le gaz où naît la flamme (supposé).
- **L'explosion** dégage la moitié de la chaleur de la charge à sa richesse (parois froides, flamme lente : supposé) ; ajoutée en pression au point mort haut et détendue en 1,3, elle rend le travail d'un cycle d'Otto. Le moteur a pris quand il dépasse la vitesse libre du pignon, ou une fois et demie son régime d'entraînement (et au moins 150 tr/min : le conducteur l'entend partir, supposé) ; le modèle de conduite reprend la main, la part des cycles qui allument en plus tant qu'il n'a pas atteint son ralenti. S'il retombe, la clé tenue, le pignon le relance.

**Deux-temps et rotatif.** Batterie, démarreur et huile valent pour eux ; l'huile d'un deux-temps est mêlée à l'essence et ses paliers roulent : seul le film de ses jupes s'épaissit, à la température du métal (« Le deux-temps »), et son grade ne compte pas (limite). Le deux-temps passe par son carburateur et ses compressions de lumière, une explosion par tour et par cylindre ; le rotatif par son injection, une par rotor et par tour d'arbre, ses chambres se détendant sur 270°. Ni le noyage d'un rotatif, ni l'essence qui mouille le carter d'un deux-temps ne sont modélisés.

### La clé

Le démarreur tourne tant qu'on tient la clé (`crank`, `releaseKey`). Lâchée avant que le moteur ait pris, le calculateur tient encore le démarreur 10 s au plus (`kAutoCrankS`, l'ordre des manuels : pas plus de 10 s par essai), comme un démarrage par bouton : c'est ainsi qu'un clic court démarre un moteur chaud comme avant. Au-delà, le démarrage est raté : le moteur s'arrête, et l'on peut réessayer. Sur le site, le bouton de redémarrage se tient au doigt (ou la touche D) ; un voyant dit « Préchauffage » et « Ne démarre pas », et une jauge de la batterie montre sa tension et le courant du démarreur. La ligne de commande : `--scenario start` écrit le relevé (temps jusqu'à la prise, régime d'entraînement, ratés, tension minimale, courant, charge), avec `--oil`, `--battery PCT`, `--crank-max S`, `--attempts N` (30 s de repos entre deux) et `--crank FICHIER` (CSV toutes les 10 ms).

### Le son

Le démarreur reçoit le vrai courant, en écart à la batterie de référence (`setStarter`, `supply`) : les balais le suivent, et le contact des dents suit le couple, qui se relâche à chaque explosion. Pendant le lancement, chaque cylindre qui s'ouvre explose à la part que dit le modèle, tirée d'un générateur à lui (`setStart`, `startRandom`) : une explosion rejette sa charge, un raté l'air comprimé seul. Moteur chaud, rien de cela ne s'exécute. Mesuré (`--db 1`, face au démarrage d'avant) : +0,3 dB à 20 °C, +2,2 dB par −30 °C (deux fois plus de démarreur, et le ralenti qui part), −3,4 dB pour le diesel par −20 °C (5,8 s de préchauffage muet).

### Les chiffres

Départ à froid, tout à la température de l'air, batterie pleine : `revforge-render --out none --preset X --scenario start --start cold --ambient T --seconds 14`. Régime d'entraînement moyen avant la première explosion, temps de la clé à la prise, ratés/explosions pendant le lancement, tension la plus basse.

| Préréglage | Huile | 20 °C | −10 °C | −20 °C | −30 °C |
|---|---|---|---|---|---|
| `city_14` | 5W-30 | 283 tr/min, 0,99 s, 0/1, 9,5 V | 249, 1,13 s, 0/1, 8,6 V | 214, 1,30 s, 0/1, 8,3 V | 154, 1,80 s, 0/1, 7,8 V |
| `four_cyl_sport` | 5W-30 | 262, 0,96 s, 0/1, 9,5 V | 225, 1,12 s, 0/1, 8,6 V | 187, 1,33 s, 0/1, 8,2 V | 121, 2,08 s, 0/1, 7,8 V |
| `three_cyl_turbo` | 0W-20 | 293, 1,00 s, 0/1, 9,6 V | 261, 1,12 s, 0/1, 8,7 V | 229, 1,27 s, 0/1, 8,3 V | 172, 1,69 s, 0/1, 7,9 V |
| `hot_hatch_turbo` | 5W-30 | 263, 0,96 s, 0/1, 9,5 V | 224, 1,12 s, 0/1, 8,6 V | 187, 1,34 s, 0/1, 8,2 V | 121, 2,05 s, 0/1, 7,8 V |
| `hot_hatch_na` | 5W-30 | 263, 0,96 s, 0/1, 9,5 V | 223, 1,13 s, 0/1, 8,6 V | 183, 1,36 s, 0/1, 8,2 V | 113, 2,22 s, 0/1, 7,8 V |
| `five_cyl_turbo` | 5W-30 | 247, 1,01 s, 0/1, 9,4 V | 209, 1,19 s, 0/1, 8,5 V | 174, 1,42 s, 0/1, 8,1 V | 116, 2,12 s, 0/1, 7,7 V |
| `inline_six` | 5W-30 | 232, 0,99 s, 0/1, 9,4 V | 197, 1,15 s, 0/1, 8,5 V | 164, 1,38 s, 0/1, 8,1 V | 111, 2,01 s, 0/1, 7,7 V |
| `v6_gt` | 5W-30 | 235, 0,98 s, 0/1, 9,4 V | 203, 1,12 s, 0/1, 8,5 V | 173, 1,31 s, 0/1, 8,1 V | 122, 1,84 s, 0/1, 7,7 V |
| `flat_six` | 5W-30 | 226, 0,93 s, 0/1, 9,3 V | 198, 1,06 s, 0/1, 8,4 V | 169, 1,23 s, 0/1, 8,0 V | 121, 1,70 s, 0/1, 7,6 V |
| `boxer_four_turbo` | 5W-30 | 250, 1,00 s, 0/1, 9,4 V | 216, 1,15 s, 0/1, 8,5 V | 182, 1,36 s, 0/1, 8,1 V | 119, 1,89 s, 0/1, 7,7 V |
| `v8_cross_plane` | 5W-30 | 180, 0,95 s, 0/1, 9,3 V | 165, 1,05 s, 0/1, 8,4 V | 148, 1,16 s, 0/1, 8,0 V | 118, 1,44 s, 0/1, 7,6 V |
| `v10_open` | 5W-30 | 181, 0,91 s, 0/1, 9,2 V | 164, 1,00 s, 0/1, 8,3 V | 147, 1,11 s, 0/1, 7,9 V | 116, 1,39 s, 0/1, 7,5 V |
| `v12` | 5W-30 | 169, 0,93 s, 0/1, 8,9 V | 156, 1,02 s, 0/1, 8,0 V | 141, 1,12 s, 0/1, 7,6 V | 115, 1,35 s, 0/1, 7,2 V |
| `diesel_four` | 5W-30 | 223, 0,98 s, 0/1, 9,7 V | 201, 6,81 s (préchauffage 5,7 s), 0/1, 8,5 V | 178, 6,97 s (5,8 s), 0/1, 8,1 V | 130, 8,17 s (5,8 s), 8/1, 7,7 V |
| `retro_coupe` | 15W-40 | 238, 0,97 s, 0/1, 9,4 V | 192, 1,19 s, 0/1, 8,5 V | 149, 1,52 s, 0/1, 8,1 V | 89, 2,54 s, 0/1, 7,7 V |
| `v8_supercharged` | 5W-30 | 171, 0,92 s, 0/1, 9,1 V | 156, 1,01 s, 0/1, 8,2 V | 141, 1,11 s, 0/1, 7,8 V | 113, 1,38 s, 0/1, 7,4 V |
| `carb_twin_cam` | 20W-50 | 257, 0,98 s, 0/1, 9,5 V | 184, 1,36 s, 0/1, 8,6 V | 115, 2,17 s, 0/1, 8,2 V | 44, 5,65 s, 0/3, 7,8 V |
| `twin_rotor_13` | 5W-30 | 271, 0,93 s, 0/1, 9,4 V | 258, 0,97 s, 0/1, 8,5 V | 245, 1,02 s, 0/1, 8,1 V | 217, 1,15 s, 0/1, 7,7 V |
| `vr6_golf` | 10W-40 | 233, 0,99 s, 0/1, 9,4 V | 193, 1,18 s, 0/1, 8,5 V | 157, 1,44 s, 0/1, 8,1 V | 105, 2,15 s, 0/1, 7,7 V |
| `w12_continental` | 5W-30 | 170, 0,95 s, 0/1, 9,2 V | 155, 1,05 s, 0/2, 8,3 V | 139, 1,15 s, 0/1, 7,9 V | 111, 1,41 s, 0/1, 7,5 V |
| `w16_hypercar` | 5W-30 | 162, 0,99 s, 1/2, 8,3 V | 147, 1,04 s, 0/2, 7,3 V | 133, 1,15 s, 0/2, 6,9 V | 106, 1,40 s, 0/1, 6,5 V |
| `v16_cadillac` | SAE 30 | 154, 1,07 s, 1/3, 8,7 V | 103, 1,46 s, 0/3, 7,7 V | 55 tr/min, **ne démarre pas** (108 explosions en 10 s), 7,3 V | 16 tr/min, **ne démarre pas**, 6,8 V |
| `two_stroke_triple` | 5W-30 | 312, 1,00 s, 0/1, 9,5 V | 280, 1,36 s, 3/2, 8,6 V | 247, 1,68 s, 4/3, 8,2 V | 189, 2,77 s, 9/4, 7,8 V |
| `scooter_50` | 5W-30 | 350, 1,05 s, 0/1, 9,7 V | 329, 1,12 s, 0/1, 8,8 V | 304, 1,22 s, 0/1, 8,4 V | 255, 1,45 s, 0/1, 8,0 V, puis il cale |

| Mesure | Modèle | Publié | Source |
|---|---|---|---|
| Régime d'entraînement à froid | 106 à 172 tr/min par −30 °C en 5W-30 ou 0W-20 (le rotatif, sans jupes, 217) ; 44 à 105 en huiles plus anciennes | 60 à 150 tr/min | ordre de grandeur courant ; minimum d'allumage d'un moteur à essence, 60 à 100 tr/min (Bosch, de mémoire) |
| Régime d'entraînement à chaud | 160 à 310 tr/min | 150 à 300 | idem |
| Puissance demandée au démarreur | ×1,16 à 0 °C, ×1,64 à −18 °C, ×4,0 à −35 °C (citadine, 150 tr/min) | ×1,55, ×2,1, ×3,5 | table d'Exide, reprise par des manuels et forums (vue citée) : l'exposant 0,86 y est ajusté |
| Tension sous le démarreur | 8,3 à 9,7 V à 20 °C, 6,5 à 7,9 V par −30 °C | au moins 9,6 V à mi-courant nominal (essai de charge) ; 7,2 à 7,5 V au courant nominal à −18 °C | EN 50342-1, SAE J537 (de mémoire) |
| Première vapeur | 31 % de l'injecté à 20 °C (5 fois la stœchiométrie), 6 % par −30 °C | 15 à 20 % (premier cycle, à température ambiante), moins de 10 % par grand froid | Shin et al., KSME Int. J. 1997 ; Lang et Cheng, SAE 2004-01-3057 (résumés vus cités) |
| Limite pauvre au lancement | 0,6 (pris) | 0,6 | Shin et al. 1997 |
| Démarrage à −30 °C | 1,4 à 2,2 s, modernes ; la Cadillac en huile d'été ne démarre pas | « environ 5 s » (V6 au méthanol, allumage plasma) ; au-dessous de −30 °C, un réchauffeur est conseillé pour une injection directe | SAE 930331 ; GM TechLink (vus cités) |

Ce qui se lit : la citadine se lance à 154 tr/min par −30 °C au lieu de 250-290, prend en 1,8 s au lieu de 0,82, et sa batterie tombe à 7,8 V. Les huiles anciennes ralentissent le lancement bien plus que le froid seul : la 20W-50 de l'Alfa la lance à 44 tr/min par −30 °C (5,7 s), la SAE 30 de la Cadillac l'empêche de partir dès −20 °C. Le diesel prend vite une fois préchauffé ; par −30 °C, à 130 tr/min, quelques injections ratent avant la prise.

### Ce qui est supposé, et ce qui manque

- **Supposés** : la vapeur visée et le plafond d'injection du calculateur, la dispersion du mélange (±15 %) et du délai (±20 %), la fenêtre du diesel (30°), la chaleur gardée par une explosion (la moitié), la part de la bougie (le quart de l'écart), le seuil de prise (une fois et demie l'entraînement, 150 tr/min au moins), le compartiment (12 K), la part du cuivre du démarreur, les câbles, la recharge de l'alternateur, la marge des huiles du commerce sous leur limite J300.
- **Le premier cycle se vaporise trop bien** : à l'équilibre, tout ce qui arrive au cylindre, quand Shin et al. mesurent deux fois moins ; ni le film sur la chemise et le piston froids, ni le temps de l'évaporation ne sont comptés. Si bien que par −30 °C, un moteur moderne prend dès ses premières explosions : ce sont l'entraînement lent et les tours de la synchronisation qui font sa peine, plus que les ratés.
- **Le délai d'un diesel** (Hardenberg et Hase, le modèle du diesel qui tourne) est calé moteur tournant, de 700 à 900 K : au lancement, son terme de pression domine, et la température y pèse peu. Le préchauffage n'y abaisse le régime minimal que de quelques dizaines de tr/min (entre 90 et 120 tr/min par −30 °C, il ne fait partir qu'une part des injections). Avec la loi de Wolfer, en exp(4650/T), la température dominerait.
- **Le film d'huile ne chauffe pas** pendant le lancement : la loi du lancement vaut jusqu'à la prise, celle du moteur qui tourne ensuite. Un moteur qui allume déjà à chaque cycle mais tourne trop lentement (la Cadillac en SAE 30 par −20 °C, 108 explosions en 10 s) ne prend pas, quand un film qui chauffe l'aiderait sans doute.
- Ni le gazole qui fige (un gazole d'hiver français, à −15 ou −20 °C de filtrabilité, bouche son filtre par −30 °C), ni l'injection directe au lancement (pression de rampe pas encore établie : « un peu plus long » selon GM), ni l'E10 (l'éthanol rend l'essence plus volatile que Raoult ne le dit), ni l'aimant d'un démarreur (une ferrite donne plus de flux au froid), ni l'échauffement de son induit sur un long lancement.
- **Un test a changé de conditions** : l'essai des démarrages à froid (`cold_start_test.cpp`) jugeait le ralenti 2 s après la clé ; il le juge 2 s après la prise, le démarrage prenant maintenant son temps réel (5,8 s de préchauffage pour le diesel). Il ne demande plus à une monograde d'été (la Cadillac) de démarrer par −20 °C ni de tenir posée par −30 °C : elle ne le peut pas (contre-épreuve : avec elle, l'essai échoue ; avec une 0W-20, elle démarre, `demarreur_test.cpp`). À vérifier par la relecture.

### Ce qui est lu, et ce qui est exposé

Lu : la température de l'air (`ambientC`), l'eau et l'huile au moment de la clé (`ThermalNetwork`, que l'état au départ calcule), la pression de l'air (atmosphère), le carburant (`FuelGrade`), le taux de compression du démarreur. Exposé : `batteryStartC`, `starterWindingC`, `batterySpecOf`, `batteryVolts`, `stepBattery`, `crankingViscosityExcess`, `runningViscosityExcess`, `oilViscosityPaS(OilGrade, T)`, `crankCompression`, `vaporizedShare`, `startFuelShare`, `petrolFiringChance`, `crankIgnitionDelayDeg`, `glowPreheatS` ; dans `DrivingModel` : `releaseKey`, `startFailed`, `batteryVolts`, `starterAmps`, `preheatLeft`, `start()` (le relevé).

L'écoute reste à faire, sur fichiers : `revforge-render --out froid.wav --preset city_14 --start cold --ambient -30 --scenario start --seconds 8`, le diesel préchauffé (`--preset diesel_four --start cold --ambient -20 --scenario start --seconds 10`), le deux-temps qui rate (`--preset two_stroke_triple --start cold --ambient -30 --scenario start --seconds 8`), et la Cadillac qui ne prend pas (`--preset v16_cadillac --start cold --ambient -20 --scenario start --seconds 14`).

## Quand les réglages se rencontrent (3) : l'arrêt et le démarreur

Les deux sections précédentes ont été écrites en même temps, chacune sans l'autre : « Le départ » calcule le moteur après un arrêt, « Le démarreur » la batterie, le démarreur, l'huile et la prise. Réunies (`feat/froid`), elles se rencontrent en quatre endroits. Code : le nœud de batterie de `ThermalNetwork` (`thermal.cpp`), `batteryThermalOf` (`cold_start.cpp`), `StartConditions::batteryC` ; essais : la fin de `tests/jonctions_test.cpp` et de `web/tests/jonctions.spec.ts`.

### La batterie après un arrêt

Le démarreur ne connaissait que la nuit (batterie à l'air) et le moteur chaud (au compartiment, 12 K au-dessus) ; entre les deux, il posait la batterie à l'air du compartiment, à la part de chemin que l'eau a faite, d'un coup. Deux choix s'offraient : lire la température du compartiment que donne le réseau, ou donner à la batterie sa propre masse dans le réseau. Le calcul tranche :

```
Varta Blue Dynamic D24 : 60 Ah, 540 A, 14,7 kg, 242 × 175 × 190 mm          (fiches des revendeurs)
masse         m = Ah × 14,7/60 kg                       citadine, 51,5 Ah : 12,6 kg
capacité      C = m × 896 J/(kg·K)                      (plomb-acide, valeur de la littérature citée par le NREL ; 872 mesurés)
                                                        11,3 kJ/K
surface       S = 0,201 m² × (m/14,7)^(2/3)             les cinq faces hors du bac : 0,181 m²
conductance   G = 8 W/(m²·K) × S                        l'air calme du réseau, celui du bloc et du carter : 1,45 W/K
              τ = C/G = 7 800 s ≈ 2,2 h                 diesel de 2 L (75 Ah) : 2,5 h ; Cadillac (111 Ah) : 2,8 h
```

Une batterie met donc autant de temps à refroidir que l'eau du moteur (2,2 h pour la même citadine) : la poser à l'air du compartiment après une demi-heure ou deux heures d'arrêt revenait à lui ôter toute inertie. D'où un **nœud de batterie** dans le réseau, sans rien de saisi :

```
C_b dT_b/dt = G_b·(T_autour − T_b)        T_autour = batteryStartC(T_air, T_eau, place)
```

L'air autour d'elle reste celui du démarreur : celui du compartiment, qui suit l'eau, ou celui du dehors pour un moteur central ou arrière (sa batterie est devant). Le nœud ne rend rien au reste du réseau : ni l'eau, ni l'huile, ni la conduite ne changent. Il avance au pas du réseau, moteur tournant comme coupé, et dans `soak` (pas de 1 s : à 0,01 K du pas de 10 ms, test). Parti chaud, il vaut exactement la batterie de référence du démarreur ; une nuit, l'air : les 80 empreintes d'avant ne bougent pas.

Batterie au départ (°C) et démarrage de la citadine (`city_14`), face à la batterie sans inertie d'avant la réunion :

| Air | Arrêt | Batterie | Sans inertie | Démarrage |
|---|---|---|---|---|
| −30 °C | vient de rouler | −18,0 | −18,0 | 277 tr/min, prise à 0,82 s, 8,67 V |
| −30 °C | 30 min | −18,2 | −20,0 | 282 tr/min, 0,99 s, 8,60 V (8,54 sans inertie) |
| −30 °C | 2 h | −20,6 | −25,0 | 277 tr/min, 1,01 s, 8,35 V (8,21 sans inertie) |
| −30 °C | une nuit | −30,0 | −30,0 | 154 tr/min, 1,80 s, 7,84 V |
| 20 °C | 30 min | 31,9 | | 286 tr/min, 0,82 s, 9,90 V |
| 20 °C | 2 h | 29,5 | | 289 tr/min, 0,97 s, 9,79 V |

Après deux heures par −30 °C, l'huile n'est plus qu'à 20,6 °C, mais le moteur se lance presque comme chaud : sous 80 °C d'huile, le lancement se joue cycle par cycle, mais à 20 °C l'huile freine peu, et la batterie a gardé dix degrés de plus que l'air. Les autres moteurs suivent (`revforge-render --out none --preset X --scenario start --start two_hours --ambient -30`) : le diesel (−20,3 °C, 219 tr/min, sans préchauffage, l'eau étant à 23,5 °C), la 20W-50 de l'Alfa (−20,4 °C, 253 tr/min), la Cadillac (−19,5 °C, 153 tr/min, elle démarre quand la nuit l'en empêche), le flat-six central (sa batterie reste à −30 °C).

**Le tableau des démarrages à froid** de « Le démarreur » est remesuré tel quel : les 23 préréglages à 20, −10, −20 et −30 °C donnent les mêmes chiffres, une nuit mettant la batterie à l'air comme avant. Seule différence dans le code, sans effet sur ces préréglages : le démarreur rangeait un moteur de place « naturelle » à l'avant ; il prend maintenant la place de la caisse (`placementOf`), et une supercar laissée à sa place naturelle (centrale) garde sa batterie à l'air.

Aucune courbe publiée de refroidissement d'une batterie sous le capot n'a été trouvée : τ n'est pas confronté à une mesure.

### Arrêt et redémarrage sur le site

- **Le temps suspendu.** Moteur coupé, le son se suspend 2,2 s après ; en reprenant, le worklet rattrape ce temps (`rf_soak`) : la batterie refroidit avec le reste du réseau, et l'acide revient dans ses plaques (`StartModel::rest`, la solution exacte de `stepBattery` sans courant, constante d'une minute). Le démarreur part de cette batterie-là.
- **La balade.** Passer en balade, ou en revenir, reconstruit le modèle : il gardait ses températures (`carryThermal`), il garde aussi sa batterie, charge et acide compris (`carryBattery`) ; un démarrage raté juste avant ne laisse plus une batterie neuve.
- **Les jauges.** Eau, huile et batterie viennent toutes du C++. Avant le premier démarrage, l'état au départ (`rf_start_thermal` : 0 l'eau, 1 l'huile, 3 la batterie ; `rf_rest_battery_v` pour la tension à vide d'une batterie pleine et reposée, 12,7 V) ; moteur coupé, son suspendu, le refroidissement depuis la dernière télémétrie (`rf_rest_thermal`, qui reçoit la batterie, et `rf_rest_battery_v` depuis `rf_battery_state` : charge, acide appauvri, température) ; en marche, la télémétrie. Sous sa jauge, la batterie dit sa température ; le volet dit la batterie au départ.
- **Sa place.** Le démarreur avait mis la batterie en septième cadran des jauges de droite : une rangée de plus (189 px) repoussait le niveau sonore de 190 px et la dynamique de 30 px, hors de l'écran des essais du tableau (`tableau.spec.ts`, 1440 × 1100 et 1440 × 1320), qui échouaient à chaque passe. Elle est devenue une barre au poste de conduite, sous le démarreur qu'elle alimente (`BatteryGauge`) : de 6 à 16 V, rouge sous 9,6 V (le plus bas qu'admet l'essai de charge), repère à 12,7 V ; le poste, collé et défilant, ne fait pas grandir la rangée.

### Le premier démarrage du site

Le site part d'une nuit dehors : son premier démarrage passe par la prise à froid. Mesuré avec Playwright sur le moteur par défaut du site (4 cylindres de 2 L, citadine), de la clé à la prise, tension la plus basse lue à la télémétrie (30 fois par seconde, qui manque le creux de l'appel ; sur le même moteur, la ligne de commande donne 261 tr/min, 0,96 s et 9,47 V une nuit à 20 °C, 119 tr/min, 2,11 s et 7,76 V par −30 °C) :

| Départ | Entraînement | Prise | Tension lue |
|---|---|---|---|
| une nuit, 20 °C | 257 tr/min | 1,0 s | 9,9 V |
| une nuit, −30 °C | 115 tr/min | 2,1 s | 8,3 V |
| 2 h, −30 °C (batterie −20,4 °C) | 270 tr/min | 0,9 s | 10,7 V |
| vient de rouler, 20 °C | 280 tr/min | 0,8 s | 11,7 V |

### Toutes les valeurs de `StartTemp`

Rien dans le démarreur ne lit l'étiquette du départ : la synchronisation en tours et la loi du lancement (huile sous 80 °C), la prise à coup sûr (huile), le film qui reste d'un moteur qui vient de tourner (eau), le préchauffage (eau sous 20 °C) et la batterie (son nœud) lisent les températures. Le modèle posé au ralenti testait encore `startTemp != Warm` avant de lire l'eau : il ne lit plus que l'eau, et parti chaud elle est à 90 °C, sans ralenti accéléré, au bit près. Restent deux lectures de l'étiquette, hors du démarreur : la fiche se mesure parti chaud (`measurePerformance`), et le relevé de la ligne de commande dit l'arrêt choisi.

### Les tests, les empreintes et la parité

- `tests/jonctions_test.cpp` : chaud, la batterie de référence au bit près, une nuit l'air ; après 30 min et 2 h, plus froide qu'avant, plus chaude que l'air du compartiment ; pas à pas ou d'un coup, la même ; le démarreur lit ce nœud ; un moteur central garde sa batterie à l'air ; `rf_soak` laisse l'acide revenir comme pas à pas, et un modèle reconstruit garde sa batterie. Contre-épreuves, toutes en échec : batterie sans inertie (à l'air du compartiment), démarreur qui reprend l'interpolation sur l'eau, `soakThermal` sans repos de la batterie, `carryBattery` sans effet.
- `web/tests/jonctions.spec.ts` : deux heures par −30 °C, eau, huile et batterie lues du C++ avant le démarrage, et retrouvées en marche ; arrêt puis redémarrage, la batterie refroidie deux heures et lue par le démarreur ; un démarrage raté puis l'arrêt, la tension qui remonte au repos. Contre-épreuves, toutes en échec : la jauge sans température, la batterie moteur coupé sans refroidissement, la tension sans repos, le worklet sans rattrapage.
- **Empreintes** : une de plus, `start_two_hours_minus30` ; aucune autre ne change.
- **Parité** : `check_wasm.mjs` compare la batterie au départ (`start_battery_c`, ajouté à la ligne `raw` de `--fuel 1`) et le démarrage après deux heures par −30 °C.
- **`app.spec.ts:153`**, « la fiche technique suit les réglages », attendait le 0 à 100 du worker 5 s : il avait échoué quatre fois sur quatre en passe chargée sur la branche du départ. Mesuré dans Node sur les demandes que la page envoie (trois réglages, trois passes), le WASM de `main` et celui de la branche réunie calculent aussi vite (0 à 100 en 145 à 262 ms, fiche acoustique en 555 à 731 ms, des deux côtés, parti chaud ou d'une nuit) ; dans la page, 250 à 390 ms puis 1,0 à 1,2 s. Ce n'est pas une régression : il attend maintenant avec `CALCUL_A_PART`, comme ses voisins.

### Ce qui manque

- **L'air autour de la batterie** est celui que supposait le démarreur : le compartiment à 12 K au-dessus de l'air, moteur chaud, puis à la part de chemin que l'eau a faite. Ni la chaleur qui stagne sous le capot juste après la coupure (l'air du compartiment monte d'abord), ni le flux d'air en roulant (la batterie garde l'air calme), ni le manchon isolant de certaines voitures, ni la chaleur que la batterie dégage elle-même sous le démarreur.
- **τ n'est confronté à aucune mesure** ; la masse et la surface suivent une seule batterie du catalogue.
- Changer la place du moteur sur le site garde la batterie du réseau à sa température, jusqu'au prochain changement d'air ou d'état au départ.

L'écoute reste à faire, sur fichiers, sans les jouer (rendus dans `sons2/froid/ecoute`) : la citadine par −30 °C après une nuit, 2 h, puis chaude (`--preset city_14 --ambient -30 --start cold|two_hours|warm --scenario start --seconds 12`), le diesel par −20 °C (`--preset diesel_four --ambient -20 --start cold --seconds 14`), le deux-temps par −30 °C (`--preset two_stroke_triple --ambient -30 --start cold --seconds 10`), la Cadillac par −20 °C qui ne démarre pas (`--preset v16_cadillac --ambient -20 --start cold --seconds 14`), l'Alfa en 20W-50 par −30 °C (`--preset carb_twin_cam --ambient -30 --start cold --seconds 12`), tous avec `--scenario start`.

## Les moteurs de moto et de monoplace à l'écran

Une moto et une monoplace n'ont pas un moteur de voiture en plus petit : ni volant, ni couronne de démarreur, ni courroie, ni boîte derrière une cloche. Quand la carrosserie est `motorcycle` ou `formula` (`familyOf`, `web/src/lib/machine.ts`), les cinq vues dessinent d'autres pièces. C'est la carrosserie qui en décide, jamais un préréglage : un bicylindre en V dans une moto ou un V8 dans une monoplace suivent les mêmes règles. Tout cela est un dessin : rien n'en revient à la physique ni au son, et une voiture garde ses vues.

| | Moto | Monoplace |
|---|---|---|
| Bloc | penché vers l'avant, carter et boîte d'un seul tenant, carter d'huile humide et court | très court et porteur, carter sec et plat, pompes le long du bloc |
| Distribution | chaîne en bout, dans son puits | cascade de pignons, linguets, rappel pneumatique si réglé |
| Admission | un papillon et un cornet par cylindre, sous la boîte à air | cornets sous la prise d'air ; un turbo passe par un plénum |
| Échappement | un collecteur devant le bloc | un collecteur par rangée ; avec un turbo, une seule sortie centrale |
| Turbo | devant le bloc (supposé) | dans le V, en bout de bloc, turbine et compresseur sur un long arbre, et le moteur électrique entre eux si `electricTurboKw` > 0 |
| Compresseur | derrière les cylindres, entraîné par des pignons | idem |
| Embrayage | multidisque humide, à ressorts, mené par la primaire | quatre disques de carbone à sec, diaphragme, en bout de vilebrequin |
| Boîte | deux arbres, barillet et fourchettes, pignon de chaîne | deux arbres, couple conique, puis couple droit jusqu'au différentiel |

**Les cotes publiées.** L'alésage et la course sont ceux du réglage ; le reste s'appuie sur ces chiffres :

- règlement technique de la Formule 1, V8 de 2006 : entraxe des alésages de 106,5 mm pour 98 mm d'alésage, axe du vilebrequin à 58 mm au moins du plan de référence, 95 kg ; V6 de 2014 : axe à 90 mm, 145 kg ;
- embrayage de Formule 1 : 97 mm et quatre disques garnis (Sachs, 1,2 kg) ; AP Racing donne 97 mm pour 900 ch à 18 000 tr/min, puis 115 et 140 mm ;
- embrayage de moto : 9 disques garnis et 9 lisses de 138 mm (STM, superbike), de 112 à 157 mm et de 4 à 11 disques dans les catalogues, disques lisses de 1,5 à 2 mm ;
- quatre cylindres d'un litre : bloc penché de 32°, bielles de 103 mm pour 80 × 49,7 mm (BMW S 1000 RR). `raceRodMm` (course + 0,65 alésage) en donne 102, et le gaz à l'écran prend la même bielle.

**Ce qui est supposé**, faute de source : l'inclinaison des autres moteurs de moto (15° pour un monocylindre, 25° au plus pour un V), la primaire 46/76, le pignon de 17 dents, l'entraxe de 62 mm de la boîte d'un litre, la place des rapports sur les arbres, le nombre de dents (une somme d'environ 49, `pairTeeth`), le partage du rapport final d'une monoplace entre couple conique et couple droit (`formulaFinalTeeth`), la levée du plateau (environ 2,1 mm sur une moto, 1,3 mm sur une monoplace, dessinée trois fois plus grande et dit à l'écran), et la place de l'échangeur, ramené contre le moteur alors qu'il est dans un ponton. Les diamètres d'embrayage suivent la racine cubique d'un couple estimé (`sizingTorqueNm`), pas celui de la simulation.

**L'échelle.** Un petit moteur cadré comme un grand paraît aussi gros. La vue du moteur porte donc, pour toutes les voitures, une règle, l'encombrement du moteur nu en centimètres (`engineEnvelope`, `engineSize.ts`) et une canette de 66 × 115 mm à la même échelle. L'embrayage a une règle de 50 mm, et le gaz, la vraie longueur et le diamètre de la ligne, qui prend toujours la même place à l'écran. Avec ces cotes, le quatre cylindres de moto tient dans 41 × 39 × 37 cm, boîte comprise, le V6 de monoplace dans 29 × 44 × 31, le V10 dans 56 × 49 × 30, et un V8 de voiture dans 50 × 66 × 48.

**Le gaz.** `LINE_SCALE` (0,3) raccourcit la ligne comme en C++. Un V sans turbo, à deux sorties (`routing: dual`) et sans volume sur la ligne, a deux lignes séparées jusqu'à l'air libre (`separateLines`, `fluidGas.ts`), chacune au diamètre d'un demi-moteur ; ailleurs, les deux rangées se rejoignent à l'écran. Un seul panache est calculé, et dessiné aux deux sorties. Le calcul garde un papillon et un volume communs : les papillons par cylindre s'ouvrent donc ensemble.

**Ce qui n'est pas fait.** Le C++ dimensionne une boîte de voiture (trois arbres, pont hypoïde, marche arrière) dont la vue ne reprend que les rapports : le sifflement suit ces dents-là, pas celles qu'on voit. Sur une moto, ce sont les pignons eux-mêmes qui coulissent ; la vue montre des crabots séparés. Une boîte à double embrayage ou à convertisseur garde les vues d'une voiture. Des dentures droites, comme sur ces machines, demandent `boxTeeth: spur` : le défaut est hélicoïdal.

## La fumée des pneus et les flammes à l'écran

Deux effets de la vue de la voiture, sans aucun retour vers la physique ni vers le son. Ils sont calculés en mètres et en temps réel,
comme la voiture et la route, alors que le gaz de la ligne suit le ralenti de l'affichage.

**La fumée** (`tyreSmoke.ts`) suit le glissement des roues motrices que calcule `DrivingModel`. La peau du pneu chauffe de 34 K par mètre
glissé, perd 0,8 fois son échauffement par seconde, commence à fumer à 90 K au-dessus de la gomme qui roule et fume pleinement à 260 K. Un
coup d'accélérateur donne donc un filet, un long patinage un nuage, et la fumée continue le temps que la gomme refroidisse. Chaque bouffée
part de l'aire de contact, reste dans l'air pendant que la voiture s'en va, et s'éclaircit en s'étalant.

**Les flammes** (`exhaustFlames.ts`) naissent des détonations du son (`pops`), une par détonation, jamais d'un minuteur. Leur taille suit la
racine de l'énergie que la ligne laisse sortir (90 J de référence). Une vraie détonation brûle quelques centièmes de seconde : elle est
montrée trois fois plus lente, le temps de la voir.

**Limite :** ces constantes sont des ordres de grandeur choisis à l'œil, pas des mesures.

## Les roues d'un hôte

Pour qu'un jeu vidéo puisse s'en servir, Revforge a un second chemin : le moteur physique du jeu garde la caisse (un solide, avec ses collisions), et Revforge prend tout ce qui tourne et touche la route. Quatre roues séparées, leurs freins, leurs différentiels, et le pneu de « Le pneu, l'antipatinage et le départ », roue par roue ; le moteur, l'embrayage et la boîte sont ceux du modèle interne, avec leur propre façon de choisir les rapports et d'embrayer (« La boîte sur les roues d'un hôte »). C'est l'étape 2 ; l'étape 3 (pneu combiné, suspension, direction) suit l'étude `docs/vehicule.md` de la branche `etude/dynamique`, dont le § 1 a fixé le contrat ci-dessous. Code : `core/src/driving_wheels.cpp` (le chemin dans `DrivingModel`), `core/src/driveline.cpp` (roues et différentiels), `core/src/line_host.cpp` (un hôte de démonstration) ; tests : `tests/roues_test.cpp`.

**Le chemin interne ne bouge pas.** Ce qu'il partage avec le nouveau (l'embrayage, la torsion des arbres de roue, les cônes, le calage : `clutchStep`, `shaftTorque`, `freeShafts`, `guardStall` ; le pas et les pédales : `driving_steps.hpp`) en a été extrait sans changer une opération : toutes les empreintes restent les mêmes, et `check_wasm.mjs` aussi. Ce qui ne sert qu'aux roues d'un hôte est derrière `wheels_`, faux dans le modèle interne.

### Le contrat

Une fois : `attachWheels(WheelLink::Tyre)` (le pneu de Revforge) ou `attachWheels(WheelLink::Torque)` (les pneus de l'hôte). Ensuite seul `stepWheels` fait avancer le modèle. Le réglage des différentiels vient de la voiture (`drivelineSpecOf`), ou de `setDriveline`.

À chaque pas de l'hôte, **avant son propre pas physique** (`FixedUpdate` d'Unity, `_integrate_forces` de Godot) : il applique les forces rendues dans ce même pas ; appliquées au pas suivant, elles arriveraient avec un pas de retard.

| Entrée | Unité | Note |
|---|---|---|
| `dt` | s | le pas de l'hôte, de 1/60 à 1/240 s en pratique |
| `HostBody::massKg` | kg | la masse de sa caisse, que la copie oppose aux pneus ; 0 : pas de copie |
| `HostBody::speedMs` | m/s | sa vitesse le long de la voiture, positive en avant |
| `HostBody::gravityMs2` | m/s² | la gravité le long de la voiture (−g·sin θ en montée) : la copie en a besoin, l'hôte l'applique seul |
| par roue `loadN` | N | la charge normale (report de charge compris : c'est l'hôte qui le connaît) |
| par roue `contactMs` | m/s | la vitesse du point de contact le long de l'axe longitudinal de la roue |
| par roue `surfaceGrip` | — | l'adhérence du revêtement, en part du sec (1 : `kTyreGrip` au sommet) |
| par roue `lateralMs` | m/s | réservé à l'étape 3, lu nulle part |
| `WheelControls` | — | accélérateur, frein, frein à main, contact ; le levier par `setSelector`, les rapports d'une manuelle par `requestShift`, l'embrayage par `setClutchPedal` |
| `Torque` : `reactionNm`, `reactionNmPerRad`, `reactionMaxNm` | Nm, N·m·s/rad, Nm | le couple que le sol oppose à la roue, sa pente selon la vitesse de la roue, sa borne μ·N·r ; les deux derniers facultatifs |

| Sortie | Unité | Note |
|---|---|---|
| `BodyOutput::forceN` | N | la force moyenne des quatre pneus sur la caisse, gravité exclue : l'impulsion appliquée à la copie, divisée par le pas |
| `BodyOutput::speedMs` | m/s | la vitesse de la copie en fin de pas : l'hôte y voit s'il s'en est écarté |
| par roue `forceN`, `driveNm`, `brakeNm` | N, Nm | moyennés de même : force du pneu sur la caisse, couple de transmission, couple de frein |
| par roue `omega`, `slipRatio` | rad/s, — | au dernier sous-pas |
| le reste | | ce que rend déjà `DrivingModel` : régime, rapport, charge, turbo, boîte, consommation, et tout ce que lit le son |

Les signes : une vitesse est positive en marche avant ; un couple de réaction ou de frein est positif quand il retient la marche avant. Les roues : avant gauche, avant droite, arrière gauche, arrière droite.

**Le pas fixe reste exact.** Revforge avance par sous-pas de 1 ms, jamais d'une autre longueur : à 60 Hz, il en fait tantôt 16, tantôt 17, et garde le reste (`pending_`), comme le modèle interne. Diviser l'impulsion des sous-pas faits par le pas ferait battre la force rendue de ±6 % d'un pas à l'autre (6,3 % mesuré sur l'électrique pied à mi-course, à 60 Hz) ; Revforge prolonge donc la dernière force sur le reste qu'il n'a pas encore calculé, et retire au pas suivant ce qu'il avait prolongé. Les pas se raboutent : la somme des impulsions rendues est celle des sous-pas, à la dernière milliseconde près, et la force ne bat plus (0,17 %). Contre-épreuve : sans cette part, le test « la force rendue ne bat pas » échoue à 6,3 %.

**La copie de la caisse.** Une force de pneu raide face à une caisse figée tout le pas de l'hôte fait battre la vitesse à basse allure, puis diverger (l'étude le calcule : en long, roue bloquée ou tenue par le moteur, sous 1 m/s, le pneu répond à la vitesse de la caisse par K/N·g ≈ 213 s⁻¹ ; explicite, il faut un pas sous 9 ms). Revforge intègre donc une copie de la caisse, en long, à chaque sous-pas : elle part de la vitesse que donne l'hôte, et ne gagne que ce que lui donnent les quatre pneus et la gravité. Les contacts se déplacent avec elle. Au pas suivant, elle est recalée sur l'hôte. Mesuré au pas de 1/60 s, citadine freinée à 0,6 jusqu'à l'arrêt puis tenue : avec la copie, la vitesse descend sans rebond (un seul changement de sens, au moment de s'arrêter), et la caisse s'arrête (10⁻²³⁸ m/s) ; sans, la vitesse change de sens 255 fois en 5 s, et la caisse bat encore à 0,09 m/s. Le départ arrêté, lui, est le même avec ou sans : quatre changements de sens de l'accélération en 2 s, ceux que le modèle interne a aussi (les à-coups de la transmission).

**Ce qui est tenu pendant les sous-pas, et ce que cela coûte.**
- La charge, l'adhérence, la vitesse latérale, et pour la copie la masse et la gravité, sont tenues sur le pas. Le report de charge a donc un pas de retard (l'hôte le calcule de son accélération au pas précédent) : sur un départ, de l'ordre de 0,01 s, sans effet mesurable sur le 0 à 100.
- La copie ignore ce que l'hôte ajoute pendant son pas (l'air, un choc contre un mur) : elle se trompe pendant un pas, puis se recale. La résistance à l'avancement de la citadine à 100 km/h (environ 450 N) ne déplace la vitesse de la copie que de 7 mm/s sur un pas de 1/60 s.
- La gravité doit être donnée : en côte de 20 %, freins serrés, une copie qui l'ignore croit chaque pas la caisse immobile, et la caisse descend à 3,3 cm/s ; avec elle, à 0,91 cm/s. Ce reste n'est pas le contrat : le pneu de Pacejka ne tient que par le glissement, sans raideur propre à l'arrêt, et la voiture descend à la vitesse où il équilibre la pente, κ·1 m/s, exactement (test). La déformation du pneu (l'étude, § 2) la tiendra à l'étape 3.
- **Les pneus de l'hôte** (`Torque`) : sa réaction est calculée au début de son pas, à la vitesse de roue que Revforge lui a rendue. Revforge la linéarise autour de ce point par la pente qu'il donne, la borne à `reactionMaxNm`, et la fait suivre la copie de la caisse en supposant qu'elle dépend du glissement ωr − v (sa pente selon la vitesse du contact vaut alors −pente/r ; supposé). Avec pente et borne, le 0 à 100 de la citadine est à 0,03 % de celui du pneu de Revforge à 120 et 240 Hz, à 0,37 % à 60 Hz (la voiture, qui patine plus longtemps en première, y change de rapport à peine plus tard) ; sans pente, la réaction reste figée tout le pas, et la roue change de sens 227 fois sur 300 pas de 1/60 s (20 avec).

**La marche arrière et les vitesses négatives.** Le modèle interne ne recule jamais : sa logique lit la vitesse dans le sens du rapport. Le nouveau chemin garde les roues et la caisse avec leur signe, et ramène ce qu'il donne à la logique interne au sens du rapport engagé (`travelSign`, −1 en marche arrière) : `speedKmh`, `rpmInGear`, le robot et la logique de passage y lisent une vitesse jamais négative ; la vitesse signée est `carSpeedMs`. Le levier (`setSelector`) d'une automatique ou d'une électrique choisit le sens : le robot n'engage un rapport que dans le sens où la voiture roule, ou sous 0,7 m/s ; un rapport qui va contre le levier sort aussitôt ; en marche arrière, il fait comme en marche avant, et sort le rapport presque arrêté, pied levé. Une manuelle passe la marche arrière par `requestShift(-1)`, et sa marche avant attend, de même, que la voiture ne recule plus. Un hôte peut lever ce refus (`setCounterEngage`, la vitesse jusqu'à laquelle on force un rapport contre la marche ; au défaut, rien ne change) : la marche avant s'engage alors sans cône, les crabots craquent, car aucun synchroniseur n'arrête un arbre pour le relancer à l'envers, et l'embrayage patine autour du régime d'un départ jusqu'à ce que les roues tournent dans l'autre sens. Une vraie boîte y laisserait des dents ; ici elle ne s'use pas. Le glissement se compte avec le signe de chaque contact, sous la vitesse de référence de 1 m/s (`kTyreLowSpeedMs`) comme au-dessus. Le primaire peut tourner à l'envers (la voiture recule sur un rapport de marche avant, embrayage ouvert) ; le moteur thermique, non : l'embrayage patine. Une électrique tourne dans le sens choisi ; si les roues l'entraînaient à l'envers, son moteur reste à l'arrêt et les tient (une limite du modèle, pas un maintien en côte).

Deux choses n'existent pas dans le modèle interne, dont les freins agissent sur la caisse et dont les roues ne se bloquent jamais. **Le robot débraye quand les freins tiennent les roues motrices** sous 80 % du ralenti, comme une boîte pilotée qui sent le moteur tomber ; sans cela, la citadine freinée en marche arrière calait. Il ouvre aussi d'un coup (40 ms) quand un choc arrête les roues sans frein (un mur, une autre voiture) : s'il voit le moteur perdre plus de 3000 tr/min par seconde et passer sous 80 % du ralenti dans le dixième de seconde qui vient (supposés) ; sans cela, 37 murs sur 276 calaient le moteur, qui ne repartait pas (`tests/boite_roues_test.cpp` : 23 voitures, trois vitesses, deux modes, pied au plancher ou sur le frein). **L'antipatinage lit la roue motrice qui patine le plus**, chacune face à son propre contact (`κ_cible·max(|v|, 1 m/s)`), et ses gains se placent sur la somme des inerties des roues motrices (`slipPlantGain`), la même que celle du modèle interne. Il ne fait que retenir le moteur : il ne freine pas une roue seule. La propulsion, une roue arrière sur la glace, différentiel libre : sans antipatinage, la roue patine à κ = 52 en moyenne ; avec le réglage sport, 0,52 (jusqu'à 2,5 dans les à-coups).

Le son reçoit la vitesse de la caisse, quel que soit son sens, et le plus fort glissement des quatre roues (`roadSpeedMs`, `roadSlipMs`) ; la boîte, son état comme d'habitude (`gearboxDrive`, arbres dans le sens du rapport).

### Les roues et les freins

| | Valeur | Source |
|---|---|---|
| Inertie d'une roue motrice | 0,8 kg·m² | le modèle interne : 1,6 kg·m² pour « deux roues et le pont », partagés |
| Inertie d'une roue libre | 0,774 kg·m² | jante en acier et pneu 195/60R15 (Ubysz, « Problems of rotational mass in passenger vehicles », *Transport Problems* 5(1), 2010, tableau 3), pour toutes les jantes (supposé) |
| Freins, pédale au fond | 1,5 fois ce que tiennent les pneus sur le sec, μ·m·g·r | supposé : un conducteur qui écrase la pédale bloque ses roues ; pas d'ABS |
| Répartition avant | part du poids à l'avant + μ·h/L | celle qui bloque les deux essieux ensemble au sommet sur le sec : en dessous, l'avant se bloque le premier, comme l'exige le règlement ONU n° 13-H (annexe 5 : la courbe d'adhérence utilisée de l'arrière ne passe pas au-dessus de celle de l'avant, de 0,15 à 0,8 g) |
| Frein à main | 1,5 fois ce que tient un pneu arrière sous sa charge à l'arrêt | supposé ; bien au-delà des 20 % de pente que le même règlement lui demande de tenir |

Les roues libres ont leur inertie, que le modèle interne ne compte pas : deux roues de 0,774 kg·m² pèsent 2·I/r² sur la caisse, 1,75 % de la citadine, dont le 0 à 100 perd 1,50 %. La comparaison au modèle interne (ci-dessous) leur retire donc leur inertie, et prend un central bloqué pour une intégrale : c'est la seule roue du modèle interne.

**L'intégration.** Chaque roue est intégrée implicitement face à la pente de son pneu, comme la roue unique du modèle interne : (I + dt·dR/dω)·Δω = dt·(τ − R − frein). Un frein, des disques ou une réaction bornée sont des frottements : chacun a un régime (le frein tient la roue ou elle tourne ; les disques collent ou glissent ; la réaction est linéaire ou à sa borne). On suppose les régimes que dit l'état, on résout tout le pas (`Driveline::solve`), on vérifie, et on recommence au plus douze fois. Tant qu'un régime ne change pas, tout est linéaire : chaque différentiel a une réponse ω = a + b·T, que le suivant compose. Le moteur s'y relie par un couple T = E − K·ω : K nul pour les arbres de roue, qui poussent d'un couple connu ; K > 0 pour un moteur électrique ou un convertisseur ponté, reliés sans glissement. Rien n'y alloue.

Contre-épreuve : sans le terme implicite, la roue arrière de la propulsion qui patine change de sens 1233 fois en 6000 sous-pas (35 avec, 37 depuis le pneu de TNO), et la comparaison au modèle interne échoue sur les six préréglages (l'intégrale n'atteint même pas 100 km/h).

### Les différentiels

Deux sorties, la première étant la gauche d'un essieu ou l'avant pour le central. Les satellites partagent le couple d'entrée T selon `firstShare` (½ pour un essieu, la répartition pour le central) ; le couplage fait passer en plus Δ vers la sortie la plus lente, borné ou non :

| Genre | Le couplage | Valeur par défaut | Source |
|---|---|---|---|
| Libre | Δ = 0 | | |
| Bloqué | les deux sorties à la même vitesse, Δ sans borne | | |
| À disques (`clutch`) | Δ ≤ précharge + S·\|T\|/2, S le blocage des rampes en traction ou en frein moteur | précharge 50 Nm, S = 25 % dans les deux sens | blocage de 25 % : BMW E30 (« Limited-slip differential 25% locking value », documentation d'atelier) et « jusqu'à 25 % » sur la M3 de 2000 (communiqué BMW) ; de 25 à 40 % pour la plupart (Wünsche, *auto motor und sport*, 2019). Décollement : 50 à 75 Nm sur l'E34, une planétaire tenue, l'autre tournée (BMW). Mêmes rampes dans les deux sens : supposé |
| Torsen | (τ₁/s)/(τ₂/(1 − s)) ≤ R : Δ ≤ (R − 1)·s(1 − s)·\|T\|/(1 − s + R·s) vers la première | R = 3 | type 1 : de 2,8 à 4 ; type 2 : de 2 à 2,5 (Torsen, FAQ). En central à 50:50, R = 3 envoie jusqu'à 75 % à un essieu, comme le Torsen de l'Audi 80 quattro de 1986 (audi-technology-portal). Le central à couronne d'Audi, 40:60 et « jusqu'à 70 % à l'avant, 85 % à l'arrière », se retrouve avec R = 3,5 : 70 et 84 % (test) |
| Visqueux | Δ = c·(ω₂ − ω₁), implicite | c = 31,8 N·m·s/rad | 250 Nm à 75 tr/min d'écart, un coupleur central (brevet Ford US 7 653 471 B2) ; le même pour un essieu (supposé). L'effet « bosse » (Peschke, SAE 860386), où l'huile chaude soude le coupleur, n'est pas modélisé |

Le central est à la sortie de boîte : ramenés aux roues, sa précharge se multiplie par le pont, son coefficient visqueux par le carré du pont (`drivelineSpecOf`). Sa répartition par défaut, 50:50, est supposée ; publiées : Subaru en boîte manuelle 50:50 (visqueux), son DCCD 41:59, la Lancer Evolution 50:50 (ACD), Audi 50:50 puis 40:60, la Porsche 964 Carrera 4 31:69. Une transmission à embrayage piloté (Haldex) se décrit comme un central qui donne tout à l'avant (`--center-split 1`) et un couplage. **Par défaut, tous les différentiels sont libres** : aucun préréglage n'en déclare, et le modèle interne n'en lit aucun. Un central libre limite le départ d'une intégrale puissante à ce que tient l'essieu le plus léger : la W16, 5,87 s au lieu de 4,36 avec un central Torsen (`--scenario host`).

Ce que mesurent les tests, la citadine en première, pied à 60 %, la roue avant gauche sur la glace (μ ≈ 0,1 au sommet face à 0,8 à 0,9 sur l'asphalte sec : Wong, *Theory of Ground Vehicles*, tableau 1.2) :

| Différentiel | Couples gauche / droite | Forces gauche / droite |
|---|---|---|
| Libre | 80 / 80 Nm (la gauche patine, κ = 21) | 275 / 278 N (1602 N par roue sur le sec) |
| À disques | 73 / 255 Nm (Δ = 57 Nm, à sa borne) | 269 / 889 N |
| Torsen | 74 / 232 Nm, rapport 3,12 | |
| Visqueux | Δ = 267 Nm pour 8,4 rad/s d'écart | |
| Bloqué | écart de vitesse nul | 257 / 2138 N |

`hot_hatch_turbo`, l'avant sur la glace : l'arrière pousse de 917 N avec un central libre, 3247 N visqueux, 3526 N bloqué.

### La boîte sur les roues d'un hôte

La boîte du modèle interne a été réglée sur un pilote qui suit un trajet : il ne tient jamais 25 km/h, et sa voiture a une roue. Sur les roues d'un hôte et la brique véhicule (`wheels_`), un joueur le fait, et l'automatique changeait de rapport 8 à 10 fois en 12 s, de 20 à 25 km/h, pied léger ; à chaque retour en première, une propulsion patinait jusqu'à 5 m/s, et ses pneus criaient. Le modèle interne garde sa logique ; ce qui suit ne s'exécute que derrière `wheels_` (`ShiftView::hostWheels` dans `decideShift`), sauf la règle du patinage, qu'il a maintenant aussi. Code : `core/src/shift_logic.cpp`, `core/src/driving_wheels.cpp` ; tests : `tests/boite_roues_test.cpp`.

**La cause.** En mode normal, pied léger, on monte à max(2,6 ralenti, 0,38 N_max) et on descend sous max(1,7 ralenti, 0,23 N_max) : 1,53 à 1,65 d'écart, quand la première et la seconde s'écartent de 1,7 à 2,3. Sur 19 préréglages sur 23, la montée 1→2 retombe donc sous le plancher de la seconde, qui redescend. S'y ajoutaient trois défauts : le plancher lisait le régime du moteur, que les à-coups de la transmission promènent de 200 tr/min après un passage ; le rétrogradage n'attendait rien ; et il ouvrait le papillon aux trois quarts tant que le moteur était sous sa cible, pendant que le cône mettait 0,2 s à synchroniser : sur `inline_six`, 3930 tr/min pour 3400 demandés, que l'embrayage, fermé à 30 % de sa capacité en 15 ms, passait aux roues. La descente retombait, le pied levait, la montée revenait.

**Monter si le rapport suivant tient.** Le point de montée du mode et son plancher, U(g, d) et P, deviennent, pour l'écart s de ces deux rapports et h = 1 + (s − 1)/3 :

- la montée : max(U(g, d), P_éco·h·s) (`heldUpshift`) ;
- le plancher du rapport d'au-dessus : min(P, montée/(s·h)) (`heldFloor`), jamais sous celui d'Éco, max(1,2 ralenti, 0,14 N_max).

On ne redescend donc que si, redescendu, le même pied ne remonterait pas : l'hystérésis vaut h en vitesse, 24 % de première en seconde, 8 % sur les derniers rapports, dans tous les modes et à toute demande (test, sur les 23 moteurs). Le rapport suivant doit aussi tirer 1,25 à 2,6 fois (selon le mode) ce que la route oppose, que la boîte lit sur ses roues : la force des roues motrices moins m·a, lissée sur 1 s, freins lâchés ; une côte ou un virage serré y sont. Le régime de la montée est celui de la voiture ; celui du plancher et du kick-down, le plus grand des roues et de la voiture, sans quoi des roues bloquées au freinage appelaient la première à 94 km/h. Le pied lu est celui du conducteur, pas le papillon que les passages lèvent.

**Pas de montée pendant que les roues patinent** (le modèle interne aussi) : au-delà du sommet du pneu (κ = 0,122) sur une roue motrice, on attend. Le rupteur borne leur vitesse, la voiture les rattrape, et la montée vient alors : sur une route à 0,35 du sec, au plancher, la propulsion patine 19 s, et aucune montée ne part à κ > 0,122. Un rétrogradage, lui, n'est refusé que si toutes patinent.

**Accorder, puis mordre.** Un rétrogradage, ou un rapport engagé en roulant, vise le régime que les roues imposeront (bornées à ±15 % de la voiture) : couple voulu J·Δω/0,1 s, en avance de phase sur le collecteur, dont la pédale est l'inverse de `updateEngine`. L'embrayage n'attend que lui, à 100 tr/min près, au plus 0,6 s. Il ne passe ensuite que le plus grand de ce que le pied demande et de quoi ramener le moteur, T + J·Δω/τ (τ de 0,3 s pied levé à 0,1 s au plancher) ; à 150 tr/min, il serre. Pied au plancher, c'est la loi d'origine. L'embrayage qui arrive d'un double embrayage part de ce qu'il peut passer, au lieu d'être fermé d'avance : il vidait le volant dans les roues en une milliseconde (jusqu'à 583 Nm). Un convertisseur ouvre son pontage au passage, son embrayage interne ne passe pas plus, et le pontage referme en glissant ; d'un coup, c'étaient 2 à 4 m/s de glissement en un sous-pas. Pontage et robot s'ouvrent quand les freins retiennent les roues.

**Le pied.** Le kick-down descend de suite (0,4 s entre deux rapports, au lieu de 2,5 s), si le rapport d'en dessous sert, à h² sous son point de montée ; en normal, seulement sous 0,42 N_max, comme dans le modèle interne. Il garde son rapport 4 s après que le pied est revenu sous la moitié, et une pédale qui s'enfonce (plus de 4 % en 40 ms) ne fait pas monter pendant 0,3 s : un joueur au clavier passait par toutes les demandes légères, montait, puis redescendait. Une voiture posée en roulant prend le rapport que sa vitesse tient. En marche arrière, le robot serre comme en marche avant, au couple que le moteur annonce ; et l'antipatinage par les freins de la brique lit le sens de la marche : en marche arrière, il tenait la roue arrêtée, et la citadine ne reculait pas sous 30 % de pédale.

Six voitures (`city_14`, `four_cyl_sport`, `inline_six`, `flat_six`, `diesel_four`, `retro_coupe`) sur la brique, douze vitesses de 10 à 130 km/h tenues 12 s d'un pied calme, en virage à 0,35 g et en ligne droite :

| Mode, boîte du préréglage | Passages avant (au plus en un essai) | après | Allers-retours | Glissement sous 60 km/h (hors fourgon à 20) |
|---|---|---|---|---|
| Normal, virage | 61 (9) | 3 (1) | 42 → 0 | 4,98 → 0,16 m/s |
| Normal, droite | 59 (9) | 0 | 40 → 0 | 1,83 → 0,08 |
| Éco, virage ; droite | 15 ; 14 | 1 ; 1 | 0 | 0,16 → 0,42 ; 0,07 → 0,06 |
| Sport, virage ; droite | 49 ; 47 (2) | 5 ; 5 (1) | 0 | 0,17 → 0,59 ; 0,14 → 0,53 |
| Piste, virage ; droite | 97 ; 97 (3) | 4 ; 3 (1) | 0 | 0,93 → 0,24 ; 0,87 → 0,18 |
| Normal, toutes en double embrayage, virage | 52 (9) | 1 | 35 → 0 | 6,67 → 0,15 |
| Normal, toutes en convertisseur, virage | 60 (7) | 3 (1) | 20 → 0 | 4,41 → 0,15 |

| Essai, boîte du préréglage ; double embrayage ; convertisseur | Glissement des roues motrices, avant | après |
|---|---|---|
| Accélération à 15, 30 et 50 % de pédale, normal | 2,6 ; 5,3 ; 5,4 m/s (49, 59 et 6 allers-retours) | 1,4 ; 1,4 ; 0,7 (aucun) |
| Freinage à 0,4 g de 130 km/h à l'arrêt, normal | 1,6 ; 3,4 ; 3,0 | 0,6 ; 0,6 ; 0,6 |
| idem, piste | 6,8 ; 7,3 ; 6,4 | 0,9 ; 0,9 ; 0,8 |
| Kick-down à 40, 80 et 110 km/h, piste | 7,5 ; 7,5 ; 10,4 | 2,4 ; 3,2 ; 2,2 |

Au freinage, l'écart entre le moteur et les roues à la morsure passe de 615 tr/min (normal) et 1643 (piste) à 82 et 139. Au clavier, pédale à fond ou lâchée, 35 et 50 km/h en normal : 5 ou 6 passages en 18 s, 1 à 4 maintenant.

**Le 0 à 100** des voitures qui patinent sans antipatinage était le seul à s'écarter du modèle interne, qui montait pendant qu'elles patinaient et s'enlisait en seconde (`city_14` −4,9 %, `inline_six` −21 %, `flat_six` −6,9 %) : il a pris la règle, et l'écart est parti avec elle. `city_14` 13,71 s (+0,02 %), `inline_six` 7,20 s (0,01 %), la W16 à central Torsen 4,15 s pour 4,15 ; `flat_six`, 5,90 s, garde 1,1 % : son double embrayage, ci-dessus. Les autres restent à 0,05 %. Le même conducteur, rapports à la main au même régime des deux côtés, est à 0,04 %, 0,9 % et 0,02 % (test). Sur la brique (TMeasy, report de charge), `city_14`, `inline_six` et `retro_coupe` ne bougent pas (13,98, 6,09 et 9,62 s), `four_cyl_sport` et `diesel_four` gagnent 0,02 et 0,05 s, `flat_six` en perd 0,08 (4,79 s) : son double embrayage ne vide plus le volant dans les roues.

Supposés : l'hystérésis au tiers de l'écart, les temps d'accord, de morsure, de pontage et de pied. Restent : en normal, deux montées s'espacent de 2,5 s, quitte à toucher le rupteur, comme dans le modèle interne (la W12 gagnerait 3,8 %) ; pied levé, le normal ne monte pas ; une boîte séquentielle monte toujours d'un coup, embrayage fermé ; un turbo diesel à convertisseur, qu'aucun préréglage ne monte, cale à 30 % de pédale ; la logique ne sait pas qu'on est en virage (`setCornerRadius`), sinon par ce que les roues lui opposent.

### La validation

L'hôte de test (`LineHost`) fait le travail d'un jeu : une caisse à une dimension, sa masse, la résistance à l'avancement du modèle interne (`roadLoadN`), le report de charge que le modèle interne déduit de l'accélération (`cgHeightM`, `wheelbaseM`), sur le plat et en ligne droite. Pied au plancher depuis le ralenti, mêmes roues que le modèle interne (roues libres sans inertie, central bloqué) :

| Préréglage | Interne : 0 à 100, pointe | Hôte à 1/60 s | 1/120 s | 1/240 s |
|---|---|---|---|---|
| `city_14` (traction, synchros, qui patine) | 13,708 s, 175,9 km/h | +0,02 %, −0,01 % | +0,02 %, −0,00 % | +0,02 %, −0,00 % |
| `inline_six` (propulsion sans antipatinage, qui patine) | 7,199 s, 283,2 km/h | +0,01 %, −0,01 % | +0,01 %, −0,00 % | −0,01 %, −0,00 % |
| `hot_hatch_turbo` (intégrale) | 6,839 s, 265,5 km/h | −0,00 %, −0,01 % | −0,00 %, −0,00 % | +0,00 %, −0,00 % |
| `electric` | 7,747 s, 257,2 km/h | +0,01 %, −0,01 % | +0,01 %, −0,00 % | +0,01 %, −0,00 % |
| `w12_continental` (intégrale, convertisseur) | 5,436 s, 322,8 km/h | −0,04 %, −0,01 % | −0,05 %, −0,01 % | −0,05 %, −0,01 % |
| `flat_six` (propulsion, double embrayage, qui patine) | 5,966 s, 298,9 km/h | −0,75 %, −0,01 % | −1,10 %, −0,00 % | −1,05 %, −0,00 % |

Le seuil des tests est 1 %, sauf le 0 à 100 de `flat_six` (1,5 %) : son double embrayage, sur les roues d'un hôte, part de ce qu'il peut passer (ci-dessus). Un même conducteur, rapports à la main, est à 0,9 % au plus, celui de la propulsion, dont les roues passent le sommet du pneu. Les autres tests : chaque roue sans oscillation (ci-dessus) ; les pneus de l'hôte ; les cinq différentiels et le central ; la marche arrière, l'arrêt et la marche avant de la citadine, de la W12 à convertisseur, du six cylindres à double embrayage et de l'électrique (de −4,2 à −12,8 m/s en 4 s à 30 % de pédale, arrêtées, puis de 4,1 à 12,5 m/s), et d'une manuelle ; le freinage pédale au fond depuis 100 km/h (les quatre roues bloquées, κ = −1, 7,49 m/s² pour 7,29 que donne le pneu glissant ; puis arrêtée, sans caler), le même à 0,4 sans blocage ; le frein à main, qui bloque l'arrière à 50 km/h ; l'antipatinage ; la force qui ne bat pas ; la copie de la caisse au départ arrêté et au freinage jusqu'à l'arrêt, à 1/60 s ; la côte de 20 % ; rien n'alloue pendant un pas.

`--scenario host` fait rouler ce chemin : `revforge-render --preset hot_hatch_turbo --scenario host --center-diff locked` écrit « Host 0-100 km/h: 6.827 s (host step 1/60 s); internal model: 6.829 s », et rend le son, qui suit comme d'habitude (`--host-hz` change le pas de l'hôte). Face au départ du modèle interne (`--scenario launch`), le rendu de la citadine sur 12 s a le même niveau à 0,01 dB et le même spectre par octave à 0,2 dB. Deux empreintes le tiennent (`host_city`, `host_w16_torsen`), et `host_zero_to_100` le 0 à 100 ; `tools/check_library.mjs` les rejoue dans le WebAssembly (la ligne de commande sous WASI), au bit près, et le chemin est exposé par l'interface C (`revforge_car_set_wheels`, docs/integration.fr.md). Tout y passe par `revforge::portable`, hors `sqrt` : le pneu par tyre.cpp, et le reste n'est que sommes, produits et divisions.

### Ce qui est supposé, et ce qui manque

- Supposés : l'inertie d'une roue libre pour toutes les jantes, l'autorité des freins (1,5), le frein à main, la répartition du central à 50:50, les rampes symétriques et la précharge de l'autobloquant à disques, le visqueux d'essieu égal au central, la pente de la réaction des pneus de l'hôte selon la vitesse du contact.
- Pas d'ABS, pas d'antipatinage par les freins, pas de blocage piloté (DCCD, ACD) : leurs réglages fixes seulement. L'effet « bosse » du visqueux, l'usure et l'échauffement des disques manquent.
- La copie de la caisse est en long seulement : la vitesse latérale est réservée, et rien ne dérive ni ne tourne. La brique véhicule de l'étape 3 en fait un solide à six degrés de liberté, avec le pneu combiné et sa déformation, qui tient la voiture arrêtée en côte (« La dynamique du véhicule »).
- Une électrique en marche avant ne recule pas : son moteur reste à l'arrêt. Le site n'expose pas ce chemin, ni les différentiels ; la bibliothèque (`revforge.h`, son WebAssembly et son paquet npm) expose le chemin, et les différentiels par le fichier JSON d'une voiture.
- L'écoute reste à faire : le crissement suit maintenant la roue qui glisse le plus, et une roue bloquée au freinage (`--preset city_14 --scenario host --seconds 16 --host-brake 12`).

## Les sons du châssis

Ce que font les roues, et pas le moteur : le roulement des pneus, leur frottement et leur cri quand ils glissent, les chocs d'un vibreur ou de bandes rugueuses, le gravier, l'herbe, une suspension qui talonne. Ils naissent de l'état de chaque roue, que donne la brique véhicule (`docs/vehicule.md`, § 8 pour ce qui suit) ; un banc d'essai écrit ces états à la main pour les isoler. Code : `core/include/revforge/chassis_drive.hpp` (l'entrée), `core/src/tyre_sound.cpp` (`TyreSound`, un pneu), `core/src/chassis_sound.cpp` (`ChassisSound`, les quatre et le reste), `core/src/chassis_bench.cpp` (le banc) ; essais : `tests/tyre_sound_test.cpp`, `tests/chassis_sound_test.cpp`.

**Rien ne change sans eux.** Tant que `EngineSound::setChassis` n'a pas été appelé, rien d'eux ne tourne. Une voiture au repos sur l'enrobé, roues données, sonne au bit près comme sans elles (un essai le vérifie). Avec les roues, la route ne fait plus que le vent : chaque roue roule, frotte et crie pour elle-même.

### L'entrée

Par roue, à chaque pas de la physique (`ChassisWheel`, dans l'ordre de `driveline.hpp`) :

| Grandeur | Unité | Ce qu'en fait le son |
|---|---|---|
| `at` | m, repère de la voiture | la place de la source de la roue (`Source::WheelFrontLeft`…), à 10 cm au-dessus du contact ; elle ne suit qu'au-delà de 2 cm |
| `loadN` | N | le roulement, le frottement, le cri (une roue en l'air se tait), l'aire de contact, la force des chocs |
| `slipLongMs`, `slipLatMs` | m/s | la vitesse de glissement dans l'aire de contact, et sa direction : frottement, cri, échauffement, gravier qui racle |
| `rollMs`, `radiusM` | m/s, m | ce que parcourt la bande de roulement : roulement, ce que les pains emportent en sortant de l'aire, projections de gravier, herbe, ce qui revient à chaque tour |
| `saturation` | – | le glissement combiné rapporté à celui du sommet d'adhérence (TMeasy, s/s_M) : la part de l'aire de contact qui glisse. Négatif, il est inconnu, et le son l'estime |
| `ground` | `Ground` | enrobé, bandes rugueuses, vibreur, herbe, gravier, bac à graviers, sol lisse (béton peint ou lissé d'un parking) |
| `reliefM` | m | la position du contact le long du relief, qui avance en roulant |
| `bumpStopN` | N | la butée qui talonne |
| `damperN` | N | la force de l'amortisseur et du frottement sec sur la caisse, en moyenne sur le pas : ce qu'une bosse y fait entrer (hors relief) |
| `damperNsPerM` | N·s/m | l'amortisseur à la vitesse où il travaille, pour la roue que le son fait suivre au relief |
| `unsprungKg`, `tyreNPerM`, `springNPerM` | kg, N/m | la roue que le son fait suivre au relief, et la longueur de l'aire de contact (défauts : la compacte du § 3 de l'étude) |
| `treadMm` | mm | l'épaisseur de gomme : la note du cri |

et la vitesse de la voiture (`ChassisDrive::speedMs`, pour l'affichage : le son lit celle de chaque roue). Le relief appartient au sol (`reliefOf`) : une seule table, pour la physique qui fait bouger la roue et pour le son. `restingChassis` place les roues d'une voiture au repos.

**La cadence.** Les états arrivent à 1 ms ou au pas de l'hôte ; tout se synthétise à la fréquence audio et se lisse par rampes de 32 échantillons. La vitesse le long du relief se mesure entre deux repères séparés par du son rendu : plusieurs reçus d'un coup, quand un bloc de son dure plus qu'un pas de physique, n'en font qu'un. La position suivie rejoint le dernier repère en 20 ms, sans saut. `SoundDrive` les transporte (`hasChassis`, appliqué après tout le reste) ; `blendSoundDrive` mêle les grandeurs continues, position sur le relief comprise, et fait basculer le sol : rien ne s'y cumule, les chocs naissant de la position ou d'un tirage.

**Les sources.** Quatre de plus, une par roue, après la route : les six premières gardent leur indice (`rf_source_*`, `REVFORGE_SOURCE_*`). Comme la route, la caisse ne les masque pas, et elles entrent dans l'habitacle par le plancher et les passages de roues (le groupe de la route de `CabinPath`). Ce que la caisse fait vibrer entre directement à la tête (`CabinPath::process`, `chassis`), comme les supports moteur. Chaque son tire de son propre générateur, un par son et par roue : une roue qui crie ne change rien aux autres, et rien ne décale les tirages du moteur. Les quatre lignes à retard de plus prennent 256 ko à 48 kHz ; le module du site tient toujours dans ses 4 Mo (`check_wasm.mjs`).

### Le bruit des pneus

Une première version avait un cri à seuil en vitesse de glissement, puis un palier, et un roulement au spectre fixe. Les mesures étaient proches des prises, et l'écoute l'a rejetée : « les pneus font le même bruit tout le temps et crissent au moindre virage ». Ce qui le causait, mesuré : le seuil, constant au-delà de 60 km/h (1,75 m/s), tombait à 55 à 63 % de la limite à 130 km/h (tableau plus bas) ; passé le seuil, le niveau gagnait son palier (3,5 Pa) en 0,5 m/s et n'en bougeait plus, sans dépendre de rien ; les quatre roues avaient la même note ; sous le seuil, presque rien n'annonçait le cri ; le roulement avait le même spectre à toute vitesse (500 Hz, 2 kHz et 4 kHz à −2, −5 et −13 dB de 1 kHz à 50 km/h, −3, −4 et −11 à 130) et son niveau ne bougeait que de son hasard (0,3 à 0,5 dB, octave de 1 kHz, 125 ms), quand les prises à vitesse tenue bougent de 0,6 à 1,0 dB et un trajet de 2 à 4. Chaque pneu a maintenant toute sa plage (`TyreSound`), d'après ses causes.

**Le roulement.** Le spectre par octave de CNOSSOS (A_R et B_R de la directive 2015/996 modifiée, via RIVM 2019-0023, catégorie 1, de 125 Hz à 4 kHz), dont chaque octave a sa pente : 25,7·lg(v) à 500 Hz, 37,2 à 2 kHz, 39 à 4 kHz. Le timbre bouge donc avec la vitesse (+4 dB entre 2 kHz et 500 Hz de 30 à 130 km/h). Les quatre roues donnent la loi d'avant, 72 + 34·lg(v/70) dB(A) à 7,5 m, à 1,3 dB près de 30 à 110 km/h. La charge : +1,1 dB par doublement (0,7 à 1,5, Taryma cité par Sandberg et Ejsmont). Le sol : +2,5 dB sur un vibreur de béton (CNOSSOS, béton brossé), −3 dB sur un sol lisse (supposé), −6 dB et sans aigus dans l'herbe (supposé). La cadence des pains de gomme, v/29 mm, fait une bande qui suit la vitesse, 9 dB sous l'octave de 1 kHz (supposé). La route change au fil des mètres, sur 1,8 m pour chaque roue et sur 14 m pour les quatre, l'arrière après l'avant (longueurs supposées) : le niveau d'une roue bouge de 1 dB. Par le moyeu, la caisse fait entendre le bruit solidien de route (85, 218 et 320 Hz : la carcasse, l'air du pneu, la ceinture), calé sur dix prises d'habitacle à vitesse tenue (tableau).

| Habitacle, face à l'octave de 1 kHz (dB) | 63 | 125 | 250 | 500 | 2 k | 4 k |
|---|---:|---:|---:|---:|---:|---:|
| Dix prises, de 50 à 130 km/h | +2 à +27 | +9 à +20 | +8 à +22 | +1 à +12 | −3 à −16 | −15 à −26 |
| Synthèse, électrique, 50 à 130 km/h | +17 à +18 | +18 à +20 | +10 à +15 | +2 à +8 | −3 à −4 | −12 à −13 |
| Avant | +4 à +6 | +8 | +6 à +8 | +4 | −4 à −5 | −15 à −17 |

L'habitacle d'une citadine à vitesse tenue donne 55 dB(A) à 50 km/h, 63 à 90, 69 à 130 (52, 61 et 67 avant). À 63 et 125 Hz, il est au bord haut des prises : c'est le bruit aérien de CNOSSOS à travers les parois ; au-dessus de 2 kHz, il reste un peu clair.

**Le frottement.** Les pains qui glissent à l'arrière de l'aire de contact font un bruit large qui monte avec la dérive, bien avant tout cri : 0,28 Pa à 1 m à 1 m/s de glissement, presque proportionnel à lui, et à la racine de la charge ; sa bande suit v/λ, la texture qui défile (λ = 1,6 mm, supposé), de 750 Hz à 2,4 kHz. Calé sur un passage à 30 km/h sous 3500 N de traction (Stalter et Gauterin, Inter-Noise 2014 : +6 dB, « lien direct entre la zone de glissement et l'émission d'aigus »), et sur Sakai : dans l'octave de 700 Hz, de 0° à 4°, il mesure +5 à +7 dB à 30 et 60 km/h ; la synthèse donne +10 et +5. Ejsmont (1990, cité par Li 2018) voit le bruit monter dès 0,5°. Sous une roue à 0,25 m/s de glissement (0,2 à 0,3 g), il ajoute 0,1 dB au roulement à 90 km/h, 0,6 à 60, 4,8 à 30 ; à 0,7 m/s (0,5 à 0,6 g), 0,8, 3,0 et 11,5 dB.

**La cause du cri.** La vibration auto-entretenue des pains de gomme qui glissent, née de la branche descendante du frottement (Senda et al., 1984). Elle ne croît que si la pente du frottement lui donne plus que ce qu'elle perd ; et un pain ne vibre que le temps de la zone qui glisse, puis il quitte l'aire avec sa vibration. Le taux de croissance (`growthPerS`, 1/s) :

> σ = K·w·(1 − e^(−(v_g − v_m)/w)) − v_r / (q·L) − c

avec v_g la vitesse de glissement, v_m celle du sommet du frottement (avant, la pente amortit), K la pente en taux de croissance, w la vitesse sur laquelle elle s'aplatit, v_r la vitesse de roulement, q la part de l'aire qui glisse (pneu à brosse : le glissement rapporté à celui du sommet, au plus 1), L = 2·√(r·Δz) la longueur de l'aire, c = 10 /s l'amortissement de la gomme. C'est ce deuxième terme qui manquait : à 130 km/h, un pain ne reste que 4 ms dans l'aire, quelques périodes ; il faut qu'il y glisse presque toute sa longueur pour que la vibration s'établisse. Une roue bloquée garde ses pains et crie à toute vitesse.

Cette loi retrouve, sans rien y changer que la pente et le sommet de chaque banc, les deux séries de seuils publiées, dont la seconde monte avec la vitesse (Senda l'attribue à l'échauffement) :

| | 30 km/h | 40 | 50 | 60 |
|---|---:|---:|---:|---:|
| Senda (tambour garni ; K = 270, v_m = 0,43), m/s | 1,1 | 1,35 | 1,6 | 1,75 |
| La loi | 1,09 | 1,30 | 1,51 | 1,72 |
| Sakai (toile abrasive ; K = 760, v_m = 0,62), m/s | 0,78 | 0,91 | 0,99 | 1,05 |
| La loi | 0,77 | 0,85 | 0,97 | 1,11 |

Le q de ces bancs est calculé de leur F_y/F_z face à un sommet supposé ; les textes de Sakai disent aussi que le cri vient à une moindre part d'adhérence quand la vitesse ou la charge montent, ce que fait la loi. **Sur l'enrobé**, K = 160 et v_m = 0,65, plus petits que sur ces toiles (supposé) : la macrotexture remplace l'adhésion par l'hystérésis, dont le frottement dépend moins de la vitesse. Ils sont calés sur ce que Senda observe en vrai : une voiture ne crie que « quand les quatre pneus commencent à déraper ». **Un sol lisse** ne laisse que l'adhésion, dont le sommet est à quelques centimètres par seconde (Grosch, Savkoor : de 1 à 1000 mm/s selon la gomme) : v_m = 0,10 m/s, K = 1500 (supposés), il crie à l'allure d'un parking. Un vibreur est du béton peint, entre les deux (supposé). L'herbe et le gravier ne crient pas.

**Où naît le cri** (volant serré peu à peu, vitesse tenue, châssis de référence, ESP coupé ; `revforge-scenes limite-…`) : en part de l'accélération latérale maximale, et l'état du pneu qui crie le premier.

| | 30 km/h | 60 km/h | 90 km/h | 130 km/h |
|---|---:|---:|---:|---:|
| Citadine, avant → après | 80 → 86 % | 83 → 89 % | 75 → 94 % | 61 % → aucun |
| Compacte turbo | 89 → 95 % | 84 → 89 % | 72 → 91 % | 60 % → aucun |
| Supercar (flat-six) | 87 → 98 % | 92 → 95 % | 76 → 98 % | 59 → 100 % |
| V8 | 86 → 93 % | 85 → 89 % | 66 → 86 % | 55 → 98 % |
| Fourgon diesel | 81 → 86 % | 71 → 83 % | 64 → 90 % | 59 % → aucun |
| Coupé des années 80 | 92 → 96 % | 88 → 89 % | 77 → 96 % | 63 % → aucun |

Le pneu qui crie est à 0,81 de son sommet d'adhérence au moins, presque toujours à plus de 0,86. Sous 0,5 g, de 20 à 130 km/h, sur les six carrosseries, aucun ne crie ; ni en freinant à 0,4 g.

**L'amplitude** suit la forme normale d'une bifurcation de Hopf, ce que donne la méthode de la moyenne de Senda (ses équations 3 à 5) : ȧ = (σ − s·|a|²)·a + bruit, sur l'amplitude complexe a de la vibration. Sous le seuil, il ne reste qu'un bruit coloré autour de la note, sous le frottement ; au seuil, la vibration croît en quelques centièmes de seconde, et s'éteint d'elle-même quand σ redevient négatif. Le niveau à 1 m, 3,2·v_g/(v_g + 1,7) Pa pour |a| = 1, retrouve 1,2 Pa (Sakai, 107 dB(A) à 27 cm) à 1,7 Pa (Senda, 97 dB à 1,2 m) à 1,1 à 1,75 m/s, et continue de monter : il n'y a plus de palier (au-delà de 2 m/s, supposé). Les harmoniques sont les puissances de la vibration : 2f comme |a|², 3f comme |a|³, sinusoïdal au seuil (Senda, fig. 2), riche ensuite. Trois groupes de pains par pneu, d'épaule en épaule, à ±4,5 % (supposé). La phase diffuse au rythme où les pains se renouvellent, v_r/(q·L), et où la texture défile sous eux (v_g/6 cm, supposé) : la raie est fine à petite vitesse, large et bruitée à grande vitesse.

**La note** est celle d'un pain en cisaillement : f = (1/2π)·√(E / (ρ·t²·(4,5 + 4t²/b²))), E = 5,88 MPa, ρ = 1050 kg/m³, t l'épaisseur de gomme moins 2 mm, b = 25 mm en travers et 60 mm en long (supposés) : 700 Hz pour 9,7 mm, 2200 Hz pour 4,4 mm, comme Senda ; environ 950 Hz pour les 8 mm du défaut. Elle change avec :

- **la température** : la puissance du frottement chauffe une couche d'un demi-millimètre de gomme, sur toute la bande si la roue tourne, sur la seule aire de contact si elle est bloquée ; son module perd 0,4 % par kelvin (ordre de grandeur). Une roue bloquée à 70 km/h perd 21 % en une seconde (le frein à main d'une Volvo : de 1400 à 950 Hz), une roue en dérive, 3 % ;
- **le glissement** : quand il est lent, les pains adhèrent une partie du cycle, qui s'allonge (−20 % au plus, supposé) ;
- **la direction, la charge** (un pain écrasé est plus court) et **la roue** : les quatre ont leur écart (0, +5, −13 et −9 %, supposé ; les prises d'un virage tenu montrent deux raies, à 750 et 1050 Hz), la route qui change les déplace de quelques pour cent, et un bruit de 9 Hz de 2 %.

**Face aux enregistrements** : la raie, trame par trame, en fenêtres de 32 ms (médiane et étendue de dix-huit passages de prises, hors changements de raie ; les rendus sont ceux de la brique véhicule).

| | Prises | Avant | Après |
|---|---:|---:|---:|
| Note, écart type d'une trame à l'autre | 3,2 à 9 % | 1,9 à 4,0 % | 4,0 à 8,1 % |
| Niveau de la raie, écart type | 2,2 à 5,1 dB | 3,9 à 4,0 dB | 2,6 à 4,0 dB |
| 2f, 3f face à f | −7 à −18 ; −12 à −31 dB | −11 à −14 ; −15 à −17 dB | −11 à −13 ; −15 à −18 dB |
| Raies face au reste (400 Hz à 6 kHz) | −3 à +9,5 dB, médiane +4,8 | +9 à +10,5 dB | +1,5 à +5,3 dB |
| Glissement de la note, frein à main ou roues bloquées | −12 à −32 % | −11 % | −21 à −29 % |

Les spectrogrammes montrent ce qu'aucune de ces lignes ne dit : des raies larges qui ondulent, naissent en un vingtième de seconde, glissent en U ou en cloche, et un bruit large autour. Une prise en habitacle d'un trajet calme qui passe deux ronds-points (Freesound 808203) ne montre aucune raie de pneu.

### Les vibreurs et les bandes rugueuses

**La cause.** La roue suit le relief que voit l'aire de contact (moyenne glissante sur 1,5 fois sa longueur, charge sur gonflage et largeur, supposé), avec sa masse non suspendue, le pneu, le ressort et l'amortisseur, intégrés à chaque échantillon : leur force sur la caisse passe par ses modes (sept, de 31 à 250 Hz, supposés) jusqu'à la tête, 0,015 Pa par newton (calé, voir plus bas ; de l'ordre des fonctions de transfert de caisse usuelles, de mémoire). Dehors, le pneu rayonne : les pains de gomme qui heurtent chaque arête franche (un choc par arête de rainure, la remontée plus que la descente), et un claquement bruité qui suit la vitesse qu'impose le relief à un pain de 30 mm, dans la bande du pneu (500 Hz à 2,5 kHz : NCHRP 1107, rien du pneu sous 400 Hz). La caisse secouée rayonne aussi dehors, comme un dipôle (0,001 Pa à 1 m par newton, calculé). Le relief entre et s'efface en trois pas, autour de sa hauteur moyenne : on n'y entre pas d'une marche.

**Les reliefs.** Bandes fraisées : rainures de 178 mm, 13 mm de profondeur, au pas de 305 mm (NCHRP 641). Vibreur de circuit : **aucun profil publié** ; une vague au pas de 0,30 m et de 13 mm, celle d'une bande sinusoïdale (supposé). Le claquement est calé sur cette vague : 1,5 Pa(A) à 1 m d'une roue à 97 km/h, soit 83 à 89 dB(A) à 7,6 m pour un côté de la voiture (NCHRP 1107). Les rainures en sortent bien plus fortes, comme le disent les études qui ont mené aux bandes sinusoïdales.

| Mesure | Synthèse | Référence |
|---|---:|---:|
| Cadence, 60 et 120 km/h | 55,6 et 111,0 Hz pour 55,6 et 111,1 | v / pas |
| Vibreur à 7,5 m, 97 km/h, côté opposé | 82,6 dB(A) (route et moteur : 76) | 83 à 89 dB(A) à 7,6 m (NCHRP 1107) |
| Habitacle, vibreur, 97 km/h | 77,6 dB(A) (62,4 avant) | 73 à 80,5 (NCHRP 1107) ; 74 à 85 (Asano, 9 à 15 mm, 40 à 80 km/h) ; 58 à 63 sans bande |
| Habitacle, bandes fraisées, 97 km/h | 81 dB(A) | idem |
| Harmoniques dans l'habitacle, bandes, 108 km/h | 0, −30, −33, −35, −35, −43, −39… | 0, −20, −23, −25, −31, −38, −43… (sortie d'autoroute) |
| Harmoniques dehors | de 66 à 800 Hz à ±10 dB | plates de 200 Hz à 1 kHz, puis −3 dB par harmonique |

Dans l'habitacle, la fondamentale domine comme sur la prise, mais les harmoniques 2 à 4 sont 10 dB trop bas ; au-delà de la septième, ils vont de −2 à +13 dB autour de la prise.

### Le gravier

**La cause** (Kebig, 2013) : la bande de roulement écrase des cailloux, et en projette sous la caisse. Le crépitement : des grains serrés (2000 par mètre parcouru, 700 pour les gros cailloux d'un bac ; supposé), d'une force exponentielle, d'un spectre plat de 150 Hz à 2 kHz, qui suit la vitesse de la bande et le raclement d'un glissement. Les projections : 15 par seconde et par roue au-delà de 50 km/h, peu sous 30 (Kebig), d'une force log-normale de 3 dB d'écart type ; chacune claque, fait tinter le bas de caisse (3,6 kHz) et sonner creux une tôle (1 kHz, un caillou sur deux) ; cette tôle est aussi une paroi de l'habitacle et y rayonne sans rien traverser, surtout sa note creuse (le « ping » devient un « thud », Wyerman). Le bac à graviers : des cailloux de 16 à 32 mm, qui volent moins mais frappent plus fort (supposé).

| Mesure | Synthèse | Référence |
|---|---:|---:|
| Près du pneu, 50 km/h : chocs par seconde | 14 | 13 à 26 (deux prises au micro près du pneu) |
| Saillie médiane, 9e décile | 16,1 ; 19,6 dB | 14,2 à 15,3 ; 18,3 à 20,9 dB |
| Part des aigus dans les chocs | 0,31 | 0,25 à 0,61 |
| Octaves face à 1 kHz (125 Hz à 8 kHz) | −2, +1, +2, 0, −3, −10, −20 | −3/−12, −1/−8, +1/0, 0, −6/−4, −13/−11, −18/−17 |
| Dehors à 7,5 m, 50 km/h, face à l'enrobé | +3,6 dB(A) | +4 dB(A) (Leipus 2010) |
| Habitacle à 60 km/h, octaves en dB(A) | 1 k : 63,5 ; 2 k : 56 ; 4 k : 52,5 ; 8 k : 46 ; 16 k : 35 | 63-66 ; 55-56 ; 51-53 ; 44-50 ; 35-44 (Kebig) |
| Habitacle, chocs par seconde, saillie | 63 ; 20,6 dB | 26 ; 15,3 dB (Honda CR-V) |

Dans l'habitacle, les chocs ressortent plus que sur la prise de la Honda : le crépitement y passe par les parois, qui en retirent les aigus, quand les tôles frappées rayonnent directement.

### L'herbe

**Aucune publication et aucun enregistrement.** Supposé, au plus simple : le roulement d'une roue dans l'herbe perd 6 dB et ses aigus, un frottement faible (0,12 Pa à 1 m à 72 km/h, 700 Hz) s'y ajoute, et rien n'y crie.

### Le talonnement

La force de la butée et le coup d'amortisseur sur une bosse passent par les mêmes modes de caisse que le relief : un choc sourd dans l'habitacle, proportionnel à la force (un essai le vérifie), faible dehors. **Sans source** : la fréquence et le niveau d'un talonnement réel ; aucun enregistrement n'a été trouvé. Sur le banc (8 cm à 50 km/h, butée de 2,8 kN à l'avant et 2,1 kN à l'arrière), de 53 à 74 dB(A) dans l'habitacle, en LAF.

**L'amortisseur donne une force, pas une position.** Le son recevait le débattement, en tirait une vitesse, et la multipliait par la pente des basses vitesses. Or l'amortisseur de la brique est dégressif (au-delà de 0,13 m/s, sa pente chute) : sur une bosse de 4 cm à 40 km/h, où la suspension atteint 2,1 m/s, la vraie force vaut 31 % de ce que cette pente donnait. Et une voiture remise en place saute de débattement sans bosse : 93 dB(A) dans l'habitacle, pour rien. Il reçoit maintenant `damperN`, la force que la physique applique, frottement sec compris, en moyenne sur le pas de l'hôte ; sur un relief, où la roue est refaite à la fréquence audio, l'amortisseur vaut sa sécante à la vitesse moyenne de la roue (sur 50 ms, supposé), qui n'en diffère que sous 35 km/h sur un vibreur.

### Le banc d'essai

`--scenario chassis --bench NOM [--kmh N]` (cli/render.cpp, `ChassisBench`) : `turn` (virage à 55 km/h qui glisse peu à peu, l'avant d'abord), `lockup` (roues bloquées depuis 90 km/h), `kerb` (roues gauches sur un vibreur, 60 km/h), `rumble` (bandes fraisées, 100 km/h), `gravel_trap` (sortie dans un bac à 80 km/h), `gravel_road` (route en gravier à 50 km/h), `grass` (roues droites dans l'herbe à 60 km/h), `bottoming` (bosse de 8 cm à 50 km/h). Vitesses, glissements et reports de charge suivent des lois écrites à la main ; seule la suspension est intégrée à 1 ms, sur le relief et les bosses, pour que débattement et butée aient une cause. Le moteur suit la vitesse du banc, qu'il rejoint d'abord sans son. Neuf empreintes (`golden_chassis_*`) en gardent le son.

### Les pneus du modèle à une dimension

Le site et la ligne de commande n'ont qu'un glissement, celui des roues motrices. Leur cri était un bruit passé dans un passe-bande à 1650 Hz, sans harmoniques, au-delà de 2,5 m/s : l'étude le disait faux. Ils passent maintenant par la même synthèse, `TyreSound`, sur les roues motrices (`CarAcoustics::frontDriven`, `rearDriven`), à leur place, 3500 N par roue (supposé), la part du glissement du sommet de `tyre.hpp` pour q. Le roulement et le vent restent ceux de la route, au bit près ; et sous 60 % du glissement du sommet, ou sous 0,8 m/s, là où l'enrobé ne fait pas crier, rien ne tourne. Vingt et une empreintes du modèle à une dimension, et les deux des roues d'un hôte, changent : celles dont les roues patinaient au-delà de 2,5 m/s et criaient déjà, et elles seules (la liste est dans `CMakeLists.txt`). Avec les roues d'un hôte (`DrivingModel::roadSlipMs`), le glissement est signé : une roue qui se bloque ne tourne pas.

### Les scènes d'écoute

`revforge-scenes SCÈNE [--preset ID] [--ground asphalt|smooth|kerb] [--listener chase|roadside|cabin] [--out …] [--csv …] [--sources …]` (`tools/tyre_scenes.cpp`) : des trajets qu'on peut faire en vrai, conduits sur la brique véhicule : ville, ronds-points à 30, 40 et 50 km/h, nationale, autoroute, volant serré jusqu'à la limite à 30, 60, 90 et 130 km/h, freinages doux, appuyé, sous ABS et roues bloquées, départs, frein à main, parking sur enrobé ou sol lisse, touches de clavier, vitesses tenues. `--csv` écrit l'état de chaque roue et son cri, `--sources` la pression à 1 m de chaque roue.

### Ce qui reste supposé, et ce qu'il faut écouter

- Supposés, pour les pneus : la pente et le sommet du frottement de l'enrobé, du vibreur et du sol lisse (bornés par deux bancs et une observation), le niveau du cri au-delà de 2 m/s de glissement, les trois groupes de pains et leurs écarts, la note de chaque roue, la baisse du module avec la température et la couche qui chauffe, l'allongement du cycle à petit glissement, la texture qui brouille la phase ; la note des pains en roulant et son niveau, les longueurs sur lesquelles la route change, le roulement d'un sol lisse ; la gomme reste à 8 mm sur la brique véhicule, la pression de gonflage et l'usure n'existent pas.
- Supposés, pour le reste : le silence du cri sur l'herbe et le gravier ; l'enveloppement par l'aire de contact, le pain de 30 mm, les modes de la caisse et leur amortissement, le profil du vibreur ; le nombre de grains par mètre, la part de la tôle dans l'habitacle, les cailloux d'un bac ; tout ce qui touche l'herbe et le talonnement.
- Calés sur des niveaux publiés, pas dérivés : la fonction de transfert de la caisse (bandes rugueuses), le claquement du pneu (NCHRP 1107), les chocs d'arête (harmoniques d'une prise), le crépitement et les tôles (Leipus, Kebig).
- Aucune de ces mesures ne dit qu'un son est juste. Le premier cri, dont les mesures étaient bonnes, a été rejeté à l'écoute ; celui-ci n'a pas été écouté : il risque l'« orgue » (trop de raies stables), le « ballon en latex » ou la « cocotte-minute » (trop de bruit autour), le gravier la « pluie », le vibreur le « bourdon », le talonnement le « tambour ».

## La dynamique du véhicule

L'étape 3 de Revforge dans un jeu : la **brique véhicule**. Le moteur physique du jeu garde la caisse suspendue, un solide avec ses collisions ; Revforge prend tout ce qui tourne et touche la route : moteur, embrayage, boîte et différentiels (ceux de « Les roues d'un hôte »), et maintenant les quatre roues avec leur débattement, leurs pneus, leur suspension, leurs freins et leur direction. Elle suit l'étude `docs/vehicule.md`, qui fixe le contrat (§ 1), le pneu (§ 2), la suspension (§ 3), la direction (§ 4), les freins (§ 5), l'air (§ 6), la validation (§ 7) et le châssis de référence (§ 9) ; cette section dit ce qui en est fait, ce qui s'en écarte, et pourquoi. Code : `core/include/revforge/vehicle.hpp` (la brique), `tmeasy.hpp` (le pneu), `chassis.hpp` (le châssis par carrosserie), `proving_ground.hpp` (sols, hôte de test, pilote), `steering_assist.hpp` (les aides du clavier et du stick) ; tests : `tests/vehicule_test.cpp`, `tests/conduite_test.cpp`, `tests/tmeasy_test.cpp`.

**Le chemin interne et celui de l'étape 2 ne bougent pas.** Le pneu de Pacejka (`tyre.hpp`) reste celui du modèle interne et des roues d'un hôte (`WheelLink::Tyre` et `Torque`) ; TMeasy ne sert que dans la brique. Toutes les empreintes existantes, `golden_host_*` comprises, sont identiques, et `check_wasm.mjs` aussi.

### Le contrat

Une fois, au montage : `Vehicle car(powertrain)` (ou avec un `ChassisSpec` retouché, et un `Memo*`). L'hôte règle son solide sur `sprungMassKg()` et `sprungInertia()` (diagonal, repère de la caisse) ; il lance ses rayons depuis `attachment(i)` (repère de la caisse), le long de `suspensionAxis()`, sur `rayLength()`. `place(état)` pose la voiture, suspensions à l'équilibre, roues roulant à sa vitesse : une voiture peut apparaître en roulant.

Puis, à chaque pas de l'hôte, **avant** son propre pas physique : `car.step(VehicleInput)`, et il applique `car.output().forceN` et `torqueNm` dans ce même pas.

| Entrée (`VehicleInput`) | Unité | Note |
|---|---|---|
| `dt` | s | le pas de l'hôte |
| `body` : position, orientation (quaternion caisse → monde), vitesses | m, m/s, rad/s | au centre de gravité de la caisse suspendue, repère du monde (z vers le haut) |
| `gravity` | m/s² | la copie l'applique ; l'hôte l'applique seul à sa caisse |
| `ground[i]` : `hit`, `point`, `normal`, `velocity`, `surface`, `grip` | m, m/s | le plan du sol sous la roue pendant le pas, sa vitesse (plateforme), son revêtement, un facteur d'adhérence de l'hôte ; `distanceM` est informatif |
| `controls` : volant (rad), accélérateur, frein, frein à main, contact | | le levier et les rapports par `model()` |
| `wind` | m/s | facultatif |

| Sortie (`VehicleOutput`) | Unité | Note |
|---|---|---|
| `forceN`, `torqueNm` | N, N·m | moyens sur le pas, autour du centre de gravité suspendu, repère du monde, gravité exclue : pneus, ressorts, amortisseurs, barres, butées, air, réaction du moteur et des roues |
| `wheels[i]` | | force du coin sur la caisse et son point ; centre de la roue (repère de la caisse), angle de rotation, braquage, carrossage ; κ, α, glissements de Rill, vitesses de glissement ; charge, forces du pneu, moment d'autoalignement, part de l'adhérence ; revêtement, relief, débattement, butée ; couples de transmission et de frein, pression, ABS |
| `end` | | la copie en fin de pas : l'hôte y voit s'il a divergé |
| `steeringTorqueNm` | N·m | ce que la route renvoie au volant, assistance déduite |
| `absActive`, `tractionActive`, `stabilityActive`, `yawTarget`, `sideslip` | | ce que font les aides |

Repères : le monde est celui de l'hôte, z vers le haut (il convertit ses axes) ; la caisse est celle de l'ISO 8855, x vers l'avant, y vers la gauche, z vers le haut. Les roues : avant gauche, avant droite, arrière gauche, arrière droite.

**Le pas fixe.** Revforge avance par sous-pas de 1 ms, jamais d'une autre longueur : à 60 Hz il en fait 16 ou 17 et garde le reste. Comme pour les roues d'un hôte, la dernière force se prolonge sur ce reste et se retire au pas suivant : la somme des impulsions rendues est celle des sous-pas.

**La copie de la caisse.** Recalée sur l'hôte au début de chaque pas ; ses coins, ses roues et ses pneus, eux, sont à Revforge et gardent leur état. Si un mur a touché la caisse, la copie se trompe pendant un pas, puis se recale.

### Ce qui est intégré à chaque milliseconde

| Degrés de liberté | Nombre | Intégration |
|---|---|---|
| Caisse suspendue | 6 | Euler semi-implicite (vitesses, puis positions), orientation en quaternion renormalisé ; vitesse angulaire dans le repère de la caisse, équation d'Euler, gyroscope explicite (Baraff, SIGGRAPH 1997) |
| Débattement de chaque coin (la masse non suspendue) | 4 | Euler semi-implicite, le long de l'axe z de la caisse |
| Rotation des roues | 4 | implicite face à la pente du pneu, avec la transmission et les différentiels de l'étape 2 |
| Déformation de la carcasse, en long et en travers | 8 | premier ordre de Rill |

**Les coins suivent la caisse en travers.** Chaque masse non suspendue coulisse le long de l'axe de la caisse ; dans le plan de la caisse (son x et son y), elle est menée par elle. Leur inertie entre donc dans celle de la caisse : un système 6 × 6 (la caisse et les coins, projetés sur son plan), symétrique défini positif, factorisé une fois (Cholesky) aux centres des roues à l'équilibre, et résolu à chaque sous-pas. La force rendue à l'hôte est celle que reçoit la caisse suspendue seule : la masse de son solide est bien la masse suspendue.

**Où s'appliquent les forces (§ 1).** Le pneu agit au contact ; la force latérale de chaque roue, redirigée vers le centre de roulis de son essieu, ajoute à la caisse une force verticale −F_y·h_cr/y (et l'inverse au coin) : le report géométrique. De même pour la longitudinale, par la géométrie de côté du train (« La suspension »). La rotation de chaque roue renvoie à la caisse −I·ω̇ autour de son axe (la réaction du moteur et des freins, moins ce que le pneu prend) et son gyroscope, −I·ω·(Ω × axe).

**Le sol.** Le plan que l'hôte a trouvé, tenu pendant son pas ; la roue le suit en se déplaçant avec la copie. Le relief fin du revêtement (un vibreur) s'y ajoute à chaque milliseconde, à la place de la roue sur lui : le chemin qu'elle y a roulé, que reçoit aussi le son.

### Le pneu : TMeasy

Le pneu de Rill (`tmeasy.hpp`), en glissement combiné : un glissement généralisé normé (Rill, éq. 3.128 à 3.133), une fraction rationnelle jusqu'au sommet puis une cubique jusqu'au glissement franc. Les glissements sont ceux de Rill, s_x = (r·Ω − v_x)/(r·|Ω| + v_N), s_y = −v_y/(r·|Ω| + v_N). Les paramètres par défaut (`TmeasySpec`) sont le jeu de l'étude (§ 2) : la forme de l'exemple TNO MF 6.1 205/60R15, calculée, et ce que TNO ne donne pas, de Chrono et de Rill.

**Trois formes de pneu** (`TyreShape`). Un seul échantillon des années 1990 prêté à toutes les voitures était la mauvaise donnée : sa raideur de dérive (13,3 par unité de charge) et son sommet (9°) ne sont pas ceux des pneus montés sur les voitures des essais. Les jeux publics, réduits à leur propre F_N par la règle de l'indice, sont ramenés au même niveau en long (μ_x = 1,04 à F_N, celui des toutes saisons sur route : 0,97 à 1,05, NHTSA, DOT HS 811 154 et 809 747, lu) par la règle de Rill (éq. 3.111 : sommets et glissements multipliés, pentes gardées). Le niveau en long et les λ_μ ne changent donc pas ; la raideur, le sommet, l'isotropie et la dépendance à la charge viennent des mesures.

| Forme | dF_x0 ; s_xM ; F_xM, à F_N puis 2·F_N | dF_y0 ; s_yM ; F_yM, à F_N puis 2·F_N | Carrosseries | Source |
|---|---|---|---|---|
| `Tno` | 21,7 ; 0,12 ; 1,04 puis 23,5 ; 0,12 ; 0,96 | 13,3 ; 0,160 ; 0,88 puis 7,6 ; 0,230 ; 0,81 | années 80 (195/60R14) | TNO 205/60R15, le plus ancien (calculé) |
| `HighProfile` | 20,9 ; 0,126 ; 1,04 puis 24,1 ; 0,126 ; 0,95 | 15,4 ; 0,156 ; 0,91 puis 10,2 ; 0,213 ; 0,80 | citadine (185/65R15), fourgon (215/65R16C) | moyenne de TNO, de MSC PAC2002 235/60R16 (× 0,895) et de Chrono « 70 » (× 0,92) (lus, calculé) |
| `LowProfile` | 29,9 ; 0,098 ; 1,04 puis 34,7 ; 0,063 ; 0,93 | 19,6 ; 0,0945 ; 0,953 puis 13,4 ; 0,090 ; 0,746 | compacte (225/45R17), coupé, supercar | Continental UC6 225/50R18, MF 6.2, 2020 (Tencent TAD_Sim, coefficients lus ; × 0,843, le banc étant 10 à 16 % au-dessus de la route, SAE 2026-26-0578) |
| `Racing` | 0,97 puis 0,81 (F_xM) | 1,09 puis 0,94 (F_yM) | monoplace (slicks, F_N 5 kN) | TU München, `F1_Shanghai.ini` (lu : μ de 1,65 et 1,85 à 3 kN, 0,05 de moins par kN), divisé par les 1,60 d'un slick ; pentes et glissements de `LowProfile` (supposé) |

Le glissement franc suit : F_xS/F_xM 0,71 à 0,74 (TNO), 0,82 et 0,80 (UC6) ; F_yS/F_yM 0,83 et 0,85 (Chrono). La chasse du pneu bas est la sienne (33 mm à 4,49 kN, 0,21 de la longueur de contact). Ce qui reste discutable : les trois jeux sont des exemples d'éditeurs de logiciels, l'UC6 est le seul pneu récent public et n'est qu'un pneu, son rapport banc/route n'est pas connu en travers, et la seule mesure routière latérale lue (Klempau, Darmstadt 2004 : μ_y 0,85 à 3,5 kN sur un 195/65R15) est sous tous ces jeux.

| Grandeur (`Tno`) | à F_N | à 2·F_N | Source |
|---|---|---|---|
| dF_x0/F_z ; s_xM ; F_xM/F_z ; s_xS ; F_xS/F_z | 21,7 ; 0,12 ; 1,04 ; 0,50 ; 0,74 | 23,5 ; 0,12 ; 0,96 ; 0,50 ; 0,71 | TNO, calculé ; s_xS supposé |
| dF_y0/F_z ; s_yM ; F_yM/F_z ; s_yS ; F_yS/F_yM | 13,3 ; 0,16 ; 0,88 ; 0,97 ; 0,83 | 7,6 ; 0,23 ; 0,81 ; 1,07 ; 0,85 | TNO, calculé ; Chrono |
| (n/L)₀ ; s_0y ; s_Ey | 0,178 ; 0,16 ; 0,97 | 0,19 ; 0,20 ; 1,07 | Rill, Chrono |
| Carcasse c_x ; d_x ; c_y ; d_y ; v_N | 160 kN/m ; 500 N·s/m ; 180 kN/m ; 250 N·s/m ; 0,01 m/s | | Rill |
| Amortissement vertical | 100 N·s/m | | Besselink 2023 : 53 à 109 en roulant droit, 163 à l'arrêt (lu) |

Le test retrouve TNO : C_α de 32,9 à 60,6 kN/rad de 2 à 8 kN, à 3 % près ; μ_y 0,88 et 0,81, sommet à 9,0° et 12,8°.

- **La charge** : les forces suivent la parabole de Rill par F_N et 2·F_N (éq. 3.109), les glissements une droite (éq. 3.110). Au-delà de 2·F_N, la valeur par newton de 2·F_N (supposé : la parabole y redescendrait jusqu'à s'annuler vers 13 kN). F_N suit l'indice de charge du pneu : 4 kN × charge maximale / 615 kg (la règle de Chrono, rapportée à TNO, supposé), les indices des tailles de l'étude étant pris de mémoire (supposés) : 185/65R15 88, 225/45R17 91, 235/40R18 95, 245/35R20 95, 305/30R21 104, 215/65R16C 109, 195/60R14 86.
- **Le carrossage** : un glissement latéral de plus, porté par la rotation de la roue (il s'éteint à l'arrêt), qui donne la raideur de carrossage de TNO, 0,9·F_z par radian, en régime établi. Le sommet ne change pas : la courbe se décale.
- **Le moment d'autoalignement** : la chasse pneumatique de Rill, qui s'annule avant le sommet de F_y, sur une longueur de contact 2·√(r₀·Δz) ; avec (n/L)₀ = 0,178, elle donne 27 mm à 4 kN, les 28 mm de TNO (calculé). Les glissements de la chasse suivent λ (supposé).
- **λ_μ** multiplie s_M, F_M, s_S et F_S (Rill, éq. 3.111), sans toucher la pente : tourisme 1, été 1,12, sport 1,18, semi-slick 1,30, dragster 1,70 (`TyreGrade`, § 2), fois le revêtement, fois le facteur de l'hôte.
- **La résistance au roulement** : Pauwelussen, f_R = 0,0082 + 0,0015·(V/100) + 0,0003·(V/100)⁴ (0,0095 à 80 km/h), ou celle du revêtement. Elle agit comme un frottement sur la roue, F_z·f_R·r, que la transmission traite comme un frein : la roue arrêtée reste tenue.

**La carcasse** (le premier ordre de Rill, § 4.2) : un ressort amorti, c·x + d·ẋ, dont la vitesse ẋ fait que sa force égale celle du régime établi au glissement qu'il voit, (v*·d + f)·ẋ = f·(r·Ω − v) − |r·Ω|·c·x, f la dérivée globale F/s. **La variante d'arrêt** retire v_N du terme de transport : à l'arrêt, la carcasse garde sa force, comme un ressort. Elle borne aussi la force : par l'ellipse des sommets tant que le pneu adhère ; quand il glisse, chaque composante par celle du régime établi, sans quoi une roue bloquée, sans transport, verrait sa carcasse s'enrouler. À l'arrêt ou presque (roue et contact sous 0,25 m/s, supposé), la borne est celle du vecteur, dans la direction de la carcasse : l'ellipse des sommets, ou la part qu'en garde le régime établi au-delà. La vitesse du contact n'y est plus un glissement, mais le balancement de la carcasse elle-même, dont la direction change sans cesse : bornée composante par composante, la force qui retenait la voiture y passait, et une voiture freinée en travers d'une pente de 15 % se balançait sans fin vers 4 Hz en descendant de 300 à 440 mm par minute. La déformation avance par Euler semi-implicite : en long, la force est exactement linéaire en la vitesse de roulement de fin de pas, ce qui donne à la roue sa pente sans approximation ; en travers, explicite face à la caisse (ω·h ≈ 0,02, loin de la limite).

Le sol est celui des sons du châssis (`Ground`, chassis_drive.hpp) : une seule table, et un seul relief (`reliefOf`, `reliefHeightM`), pour la physique qui fait bouger la roue et pour le son. La brique n'y ajoute que ce que le pneu en voit (`surfaceSpec`) :

| Sol (`Ground`) | λ | f_R | Relief (`reliefOf`) | Source |
|---|---|---|---|---|
| Enrobé (`Asphalt`) | 1 | celle du pneu | | Wong, tableaux 1.1 et 1.2 |
| Bandes rugueuses (`RumbleStrip`), vibreur (`Kerb`) | 1 | celle du pneu | rainures de 178 mm tous les 305 mm, 13 mm ; vagues de 0,30 m et 13 mm | aucune adhérence publiée, la surface reste une route (supposé) ; les reliefs : « Les sons du châssis » |
| Herbe sèche (`Grass`) | 0,45 | 0,10 | | Cenek et al. ; f_R au bas de la plage d'un champ (supposé) |
| Gravier de route (`Gravel`) | 0,7 | 0,03 | | Wong |
| Bac à graviers (`GravelTrap`) | 0,6 | 0,30 | | Ambrož et al. 2020 ; l'enfoncement en roulement (supposé) |

### La couture avec l'étape 2

La transmission reçoit de chaque roue, à chaque milliseconde, la force du pneu TMeasy et sa pente. `DrivingModel::substepWheels(commandes, WheelSubstep)` fait un sous-pas du moteur, de l'embrayage, de la boîte et de leur logique, comme `stepWheels`, mais avec, pour chaque roue : la vitesse de son contact, le couple que son pneu lui oppose (F_x·r), sa pente (r²·dF_x/dw, jamais négative), sa borne (la variante d'arrêt), et ce que peuvent donner ses freins et son roulement. `Driveline` intègre la roue implicitement face à cette pente, avec les différentiels, exactement comme avec le pneu de Pacejka ou ceux de l'hôte ; `reactionSaturated` dit si la réaction est restée à sa borne (le pneu glisse). La brique relit la force vraiment reçue (`reactionUsedNm`) pour la caisse : rien ne se perd entre la roue et la caisse.

`WheelLink::Tyre` et `Torque`, et leurs tests, sont intacts : le nouveau chemin passe un pointeur nul partout ailleurs. Deux choses s'ajoutent au chemin des roues d'un hôte, sans effet sur l'étape 2 : `setWheelOmegas` (une voiture posée en roulant, ou remise en place : le rotor d'une électrique et un moteur embrayé prennent la vitesse des roues ; à un régime que le moteur ne tient pas, l'embrayage s'ouvre et une automatique reprend du point mort), et le robot qui, roues branchées et voiture déjà lancée, engage le rapport que sa vitesse tient au lieu de la première ; parti de l'arrêt, c'est toujours la première. Sans le premier, une voiture remise à l'arrêt l'accélérateur enfoncé faisait glisser ses roues de 14 à 26 m/s, et le diesel calait.

### La suspension

Les choix de l'étude par carrosserie (§ 3 et synthèse), et le reste calculé pour la masse, la jante et la place du moteur de la voiture (`chassisSpecOf`) : le test retrouve les raideurs, les masses suspendues, les centres de gravité, les inerties et les diamètres de braquage du tableau de l'étude à 3 % près. L'amortissement, le frottement, la géométrie de côté, le carrossage et la pince sont ceux du tableau, plus bas.

| | City | Compact | Coupe | Supercar | Van | Retro |
|---|---|---|---|---|---|---|
| Fréquences avant / arrière | 1,15 / 1,30 Hz | 1,25 / 1,40 | 1,45 / 1,60 | 1,70 / 1,85 | 1,10 / 1,30 | 1,10 / 1,25 |
| ζ moyen sous 0,13 m/s ; pente au-delà, en part | 0,45 ; 0,30 | 0,50 ; 0,25 | 0,70 ; 0,20 | 0,80 ; 0,20 | 0,45 ; 0,30 | 0,40 ; 0,50 |
| Frottement sec avant / arrière, par roue | 130 / 75 N | 145 / 80 | 140 / 80 | 90 / 90 | 200 / 120 | 180 / 100 |
| Anti-plongée ; anti-soulèvement ; anti-cabrage avant ; anti-affaissement | 22 ; 59 ; 9 ; 25 % | 22 ; 59 ; 9 ; 25 | 25 ; 45 ; 0 ; 30 | 32 ; 23 ; 0 ; 30 | 22 ; 59 ; 9 ; 25 | 15 ; 40 ; 0 ; 25 |
| Carrossage avant / arrière ; pince par roue | −0,6 / −1,4° ; 0,08 / 0,04° | −0,5 / −1,33 ; 0,08 / 0,08 | −1,0 / −1,75 ; 0,08 / 0,10 | −0,7 / −1,5 ; 0,08 / 0,08 | −0,5 / −1,0 ; 0,08 / 0,04 | 0 / 0 ; 0,08 / 0 |
| Part avant au roulis ; gradient visé | 0,65 ; 6,0 °/g | 0,63 ; 5,0 | 0,57 ; 3,5 | 0,48 ; 2,0 | 0,62 ; 7,0 | 0,58 ; 5,5 |
| Centres de roulis | 80 / 150 mm | 80 / 120 | 60 / 100 | 50 / 80 | 100 / 200 | 100 / 150 |
| Débattements ; butée engagée avant la fin | 90 / 100 mm ; 25 | 95 / 105 ; 25 | 75 / 85 ; 20 | 60 / 70 ; 20 | 110 / 120 ; 30 | 90 / 100 ; 25 |
| Masses non suspendues ; pneu vertical | 38 / 33 kg ; 200 kN/m | 42 / 40 ; 230 | 45 / 45 ; 250 | 50 / 55 ; 280 / 300 | 60 / 65 ; 300 | 33 / 32 ; 190 |
| Trains (supposé, par classe) | MacPherson, torsion | MacPherson, torsion | MacPherson, multibras | double triangle, multibras | MacPherson, torsion | MacPherson, rigide |

**Les barres antiroulis s'écartent de l'étude.** Elle les calcule comme ce qui manque aux ressorts pour le gradient visé, pneus rigides et sans le moment de la pesanteur sur le centre de gravité que le roulis déplace ; ses barres de 13,3 et 1,6 kN·m/rad donnent à la citadine 7,7 °/g mesurés au lieu de 6. Or le gradient visé est celui de voitures mesurées, caisse par rapport au sol : ici, la raideur totale vérifie m_s·g·h'/(K − m_s·g·h') = gradient, chaque essieu en série avec ses pneus (`rollGradientDegPerG`). Les barres sont plus raides (21 kN·m/rad à l'avant de la citadine), et la citadine roule à 5,6 °/g mesurés (6,2 sans le frottement sec).

**L'amortisseur** est bilinéaire, à la roue : une pente sous le coude (0,13 m/s), une autre au-delà, la détente et la compression de même moyenne dans un rapport de 1,9 à l'avant et 2,7 à l'arrière. Avant, l'étude prenait ζ = 0,22 à 0,40 d'un texte d'OptimumG, dont la pente tombait de moitié au-delà de 0,1 m/s : la caisse en gardait 0,12 à 0,15 en roulis, et rebondissait. De vraies courbes disent autre chose :

| Source | Ce qu'elle donne |
|---|---|
| Volvo « standard dynamic », courbes fournisseur (Albinsson et Routledge, Chalmers 2013:47, fig. 12, 14, 15, 22 ; lu) | ζ moyen à la roue : 0,77 à 0,05 m/s ; 0,71 à 0,13 ; 0,44 à 0,27 ; 0,33 à 0,40 ; 0,28 à 0,54 ; 0,21 à 1,08. Pente au-delà du coude : 0,18 à 0,20 fois celle d'avant. Détente/compression : 1,95 à l'avant, 2,7 à l'arrière. ζ de roulis : 0,78 à 10 °/s, 0,40 à 30, 0,22 à 115 |
| Honda Civic 2007 (Bennett, Oxford Brookes 2012 ; lu) | 4,7 kN·s/m à l'avant de 1 à 4 Hz, frottement compris, ζ ≈ 0,69 ; 3,66 et 2,45 sur toute la bande, ζ 0,43 et 0,50 |
| Mini Cooper (Ibicek, Oxford Brookes 2012 ; lu) | ζ 0,55 à l'avant, 0,34 à l'arrière (calculé) |
| VAZ-2110, Moskvich 2141, tarages d'usine à 0,31 m/s (vu cité) | 752/153 N, 799/247 N, 1127/284 N en détente et compression |
| Hillman Minx 1968 (Watson, Aston 1970 ; lu) | progressif, sans coude ; ζ 0,34 d'hydraulique, 0,41 avec le frottement |
| Porsche 964 RS (Bilstein, forum, vu cité) | 259/84 et 415/237 daN à 0,5 m/s : ζ ≈ 0,55, presque deux fois la Volvo |

Le coupé est la Volvo (l'essai le compare à ses courbes et à son ζ de roulis) ; la compacte, la Civic, son frottement retiré ; les autres sont supposés entre ces points, par classe.

**Le frottement sec** (tige et joints de l'amortisseur, rotules, silentblocs), qui manquait tout à fait : 135 à 222 N par roue sur des MacPherson avant (Civic 135 à 155, Isuzu D-Max 158, Minx 222, berlines américaines des années 60 133 à 245), 70 à 90 sur l'essieu de torsion de la Civic, 18 à 111 sur des essieux rigides, 35 à 50 pour une tige d'amortisseur seule (Bennett 2012, Guzek et Zdanowicz 2020, Watson 1970, TTI 140-9, Stretz, TU Darmstadt 2012 ; lus). Le double triangle et le fourgon sont supposés. À 0,1 m/s, 150 N valent 1900 N·s/m : c'est lui qui finit l'oscillation. Le modèle est celui de Dahl, dF/dz = (F_c/z_c)·(1 − F/F_c·signe(ż)), avancé par Euler implicite : borné à F_c quel que soit le pas, un ressort raide tant qu'il n'a pas glissé, sans mouvement ni bruit à l'arrêt (moins de 25 µm en 3 s). z_c = 0,5 mm est supposé : les boucles de Bennett basculent en moins de 0,2 mm, aucune valeur n'est publiée. La voiture s'arrête à 0,1° et 2 mm de son équilibre au plus.

**La géométrie de côté** (anti-plongée…) : la force longitudinale remonte par le chemin du train, par les travaux virtuels, j = ±(F_x·tan θ_c + (couple de frein/r)·(tan θ_b − tan θ_c)) : θ_b le chemin du contact, roue bloquée sur le porte-moyeu (freins au moyeu), θ_c celui du centre de la roue (la traction, le différentiel étant porté par la caisse). Acura RSX, plans mesurés : 16 % d'anti-plongée, 59 % d'anti-soulèvement, 8,8 % d'anti-cabrage en traction (lu) ; voitures de tourisme, 14 à 48 % et 40 à 120 % (Heißing et Ersoy, vu cité) ; Dodge Viper 32, 23 et 30 % (forum, vu cité). L'essieu rigide est supposé au bas de la plage. La plongée en sort à 2,3 °/g sur la citadine et 1,8 sur la compacte (4,4 et 3,3 avant), pour 1,63 mesurés sur une VW Polo (Jensen et al., MSSP 2025, lu) et 2,4 à 3,4 de crête sur sept voitures (AAFS 2008, calculé).

**Carrossage et pince statiques** : Golf −0,5°/−1,33° et 10′ par essieu, Fiesta −0,7°/−1,5°, BMW M3 E46 −1,0°/−1,75°, Porsche 991 0°/−1,5°, Corvette −0,7°/−0,8° (vwgolf.org, fofiesta7, forums ; lus ou vus cités) ; le fourgon, supposé.

**Les butées** : nulles avant l'engagement, puis une raideur qui part de celle du ressort et décuple sur la longueur d'engagement, k·10^(x/e), et continue ainsi au-delà (supposé, d'après la forme du brevet DuPont). La même en détente (supposé). La roue bat à 12 Hz sur son pneu et son ressort (11 à 13 Hz publiés).

### La direction et le sous-virage

Démultiplication, braquage maximal de la roue intérieure et part d'Ackermann par carrosserie (synthèse de l'étude) ; la crémaillère s'arrête quand la roue intérieure atteint son braquage maximal, et le test retrouve les diamètres de braquage de l'étude (9,8 à 11,6 m).

L'étude montre que les pneus et le report de charge ne donnent que 0,1 à 0,7 °/g de sous-virage, quand les voitures mesurées en font environ 3. Ce qui manque est modélisé par les **cinématiques et élasticités** de chaque train (`axleKinematics`), sourcées par une recherche faite pour cette étape :

| Effet | Avant (MacPherson) | Arrière (torsion) | Arrière (multibras) | Sources |
|---|---|---|---|---|
| Élasticité sous le moment autour du pivot (direction volant tenu à l'avant) | 0,6 °/100 N·m, entre les deux plages (supposé) | 0,1 °/100 N·m, survireur | 0,1 | Chen, thèse, Leeds 1997, K&C Michelin de la Hyundai X2 : 0,33 à 0,49 (lu) ; 0,40 à 1,6 à l'avant, 0 à 0,25 à l'arrière (vu cité) |
| Braquage sous la force latérale | 0,05 °/kN, sous-vireur | 0,03 °/kN | 0,105 °/kN | Kawata et al., Trans. JSME 2023, et Ogawa et Kawata 2026, quatre tractions au banc ABD : 0,02 à 0,09 (lu) ; forum FSAE, 0,03 (vu cité, faible) ; Huang et Tsai, Appl. Sci. 2019 (lu) |
| Braquage au roulis | 0,082 °/°, la moyenne de la X2 | 0,02 °/° (supposé) | 0,023 °/° | Milliken, manuel MMM, 4 °/m (lu) ; Chen, 3,4 à 9,7 °/m (lu) ; Huang et Tsai (lu) |
| Carrossage gardé au roulis (1 : la roue suit la caisse) | 0,85 (0,80 double triangle) | 0,55 | 0,80 | Reimpell, Stoll et Betzler (vu cité) ; Chen, 0,93 (lu) |
| Carrossage sous la force latérale | 0,2 °/kN | 0,2 | 0,2 | Danielsson et González Cocaña, Chalmers 2015 (lu) |
| Chasse mécanique au sol | 18 mm | | | Jacobson, Vehicle Dynamics Compendium, Chalmers 2017 : 15 à 20 mm (lu) |

L'essieu rigide du coupé des années 80 garde sa roue droite (Reimpell : 0) ; ni braquage ni élasticité n'y sont sourcés (supposés nuls). Rien n'a été tordu dans le pneu : avec ces élasticités, le gradient mesuré à rayon constant est de 2,4 °/g (citadine), 2,2 (compacte), 3,2 (fourgon), dans la tolérance de 3 ± 1 °/g. Les élasticités avant y font 1,8 °/g ; Vilela et Barbosa (2011, lu) en attribuent 1,95 à 2,24 à celles de deux voitures mesurées à 3,85 et 4,03 °/g. Les premières valeurs (0,4 °/100 N·m et 0,05 °/°, le bas des plages) n'en faisaient que 1,2.

**Le couple au volant** : Σ (M_z − chasse·F_y) des roues avant, ramené au volant par la démultiplication, puis l'assistance. Sans elle, 2,6 à 3,4 N·m à 0,1 g et 6 à 8 à 0,3 g, ce que rend une direction manuelle (20,7 N·m/g sur la X2, Chen). Avec elle, l'effort que laisse une **carte de fournisseur** (Volvo EPAS, « untuned », Ljungberg, KTH, fig. 20, lu sur la figure) selon la force de crémaillère, lue par un pignon de 8 mm (Han 2014 : 7,95), et la vitesse : presque pas d'aide près du centre, et de plus en plus ensuite. S'y ajoute le frottement de la direction, 0,7 N·m à la jante (0,5 à 0,8 moteur compensé ; couple à 0 g mesuré de 0,9 à 1,7, KTH), un élément de Dahl sur l'angle du volant (1,5°, supposé d'après la zone morte de 1,2 à 2°). À 100 km/h :

| | Gradient au centre | 0,1 g | 0,3 g | 0,5 g | 0,7 g |
|---|---|---|---|---|---|
| Citadine / compacte / coupé | 26 / 32 / 32 N·m/g | 2,4 / 2,7 / 2,7 N·m | 3,3 / 3,5 / 3,5 | 3,6 / 3,9 / 3,9 | 3,8 / 4,0 / 4,1 |
| Avant (85 % d'aide fixe) | 3,5 | 0,35 | 1,0 | 1,6 | |
| Mesuré (Norman, Higuchi, Han, Li ; Volvo, Gil Gómez 2015 ; sportives, Pfeffer et Harrer) | 18 à 32 | 2,4 à 2,8 (sport 2,7 à 4,2) | 3,6 à 4,5 (3,9 à 5,3) | 4,3 à 4,7 (4,3 à 5,8) | plafonne ou baisse |

Les grands efforts restent 10 à 15 % sous la mesure : la carte de Volvo n'est pas réglée, et celle d'une Golf V (VW SSP 317, lu) est plus lourde, mais son rapport de vis n'est pas publié. À l'arrêt, 1,5 N·m et le frottement, pour 3 à 4 mesurés : le frottement du pneu qui pivote sur place n'est pas modélisé.

### Les aides de direction

`SteeringAssist` change une touche ou un stick en angle de volant, avant la brique. Ce ne sont pas de la physique : elles se coupent pour un volant.

**Le défaut d'avant.** La commande était un angle : zone morte, gamma, puis une borne au virage de μ·g plus la dérive au sommet. Cette borne laissait presque deux fois le sommet des pneus, et à 130 km/h un stick à 30 % ou une touche de 0,3 s atteignaient déjà 0,66 à 0,76 g : au moindre virage, tout glissait.

**La commande demande maintenant un virage**, en accélération latérale. L'aide en tire le braquage du régime établi : L/R, plus la dérive de chaque essieu pour cette accélération (ses deux pneus, inégalement chargés du report de charge, par dichotomie sur TMeasy), plus ce que reprennent les élasticités. Puis elle le borne, boucle fermée, par la **dérive réelle** des roues avant (le braquage reste à 95 % de la dérive au sommet du chemin que suit l'essieu, des deux côtés : Assetto Corsa Advanced Gamepad Assist, `targetSlip` 0,95, lu), ce qui laisse contre-braquer autant qu'on veut et redresse seul une roue qui dépasserait. Elle contre-braque ce que l'arrière dérape au-delà de sa dérive d'un virage à la limite : 0,85 au clavier, 0,5 au stick (Vehicle Physics Pro, 0,8 à 0,9 et 0,4 à 0,6, lu), l'aide du stick s'effaçant quand on commande (AGA, lu). Sous 2 à 4 m/s, ces deux bornes s'effacent ; en marche arrière, la touche garde son sens et il n'y a pas de contre-braquage automatique.

**Un virage relevé.** La pesanteur y tire la voiture vers la corde, et la route, plus chargée, donne plus d'adhérence (`Vehicle::lean`, la charge des quatre roues). L'aide lisait une route plate : sur un anneau penché de 0,5 rad, elle bornait la demande à ce que des pneus tiennent à plat, et à haute vitesse la voiture sortait large, touche tenue. La limite de chaque côté compte maintenant cette part (4,7 m/s² vers la corde), et la charge mesurée, lissée sur 0,3 s ; à plat, la part est exactement nulle. L'ESP lisait la même route plate et prenait le virage relevé pour un survirage : il freinait la roue extérieure pendant tout le tour (18,5 s sur 18,5 à 130 comme à 180 km/h, rayon de 170 m), et ne la freine plus. À 180 km/h la compacte sportive reste à 2,9 m de sa ligne au plus et la supercar V12 à 1,7 m ; à plat, la même vitesse les sort de la piste.

Les lois de demande sont des **choix**, fixés en ordres de grandeur pour le jeu, et non des valeurs publiées :

- **Le clavier** (`applyKeys`, `revforge_vehicle_assist_keys`) : une touche tenue dit qu'on veut tourner davantage. La demande monte de 7,5 m/s³, de plus en plus lentement jusqu'à la moitié de cette vitesse à la limite (1 − 0,5·demande/limite), sans palier ni marche : 0,3 à 0,4 g vers 0,7 s, la limite vers 1,5 à 2 s, à toute vitesse. Sous 60 km/h elle monte moins vite (0,45 fois à l'arrêt), la voiture y répondant presque sans retard, quand à grande vitesse elle en a 0,3 s ; sur un sol glissant, elle met au moins 1,2 s à atteindre la limite. Une touche de 0,2 à 0,3 s corrige de 0,1 à 0,2 g. Lâchée, tout droit en 0,5 s (en proportion au-dessus de 3,5 m/s²) ; le sens inverse 1,4 fois plus vite (Assetto Corsa, 2,5/1,8, lu). Le volant d'une touche tourne à 400 °/s au plus à l'arrêt, la butée en 1,3 s.
- **Le stick** (`apply`) : zone morte de 12 % (AGA), puis la part de la limite, à la puissance 1,15 : un sixième à 30 % de course, 0,3 à 0,4 g à moitié, la limite à fond (98 % de ce que tient l'essieu avant) ; la commande met au moins 0,45 s de rien à la limite.
- **La vitesse de volant** : 800 °/s à l'arrêt, moitié à 90 km/h (500 à 1000 °/s en urgence, Breuer et NHTSA, lus) ; toute la vitesse quand l'arrière glisse (BeamNG, lu).

Une première version s'en tenait au virage d'un conducteur ordinaire (85ᵉ centile de Xu et al. 2015 : 0,32 g à 50 km/h, 0,15 à 130), tenu une seconde avant de chercher la limite. Elle faisait le contraire du défaut d'origine : sur un circuit, une courbe de 110 km/h demande 0,6 g tout de suite, et le joueur au clavier sortait large. Un joueur simulé (il regarde le chemin à 0,8 s, presse ou lâche la touche, 0,14 s de retard) sur une épingle de 18 m à 40 km/h (0,70 g) et une courbe de 160 m à 110 km/h (0,59 g), sans transition :

| Écart au chemin (m), épingle ; courbe | `main` | virage ordinaire et palier | maintenant |
|---|---|---|---|
| Citadine | 3,0 ; 18 | 13 ; 54 | 1,8 ; 2,1 |
| Compacte sportive | 3,5 ; 23 | 13 ; 54 | 1,5 ; 1,5 |
| Coupé | 2,1 ; 21 | 13 ; 53 | 1,1 ; 1,2 |
| Supercar | 3,5 ; 18 | 13 ; 53 | 1,1 ; 1,1 |
| Fourgon | 14 ; 84 | 13 ; 64 | 3,9 ; 2,7 |
| Années 80 | 4,6 ; 28 | 14 ; 61 | 2,6 ; 2,6 |

| Compacte sportive (`hot_hatch_turbo`) | `main` | virage ordinaire et palier | maintenant |
|---|---|---|---|
| Touche tenue à 50 km/h : à 0,5 s ; 1 s ; 2 s | 0,69 ; 0,81 ; 0,79 g, 5 s au-delà du sommet | 0,17 ; 0,32 ; 0,34 g | 0,29 ; 0,53 ; 0,78 g, jamais au-delà |
| à 80 km/h | 0,72 ; 0,83 ; 0,80 | 0,10 ; 0,21 ; 0,23 | 0,27 ; 0,53 ; 0,79 |
| à 110 km/h | 0,70 ; 0,83 ; 0,76 | 0,07 ; 0,14 ; 0,16 | 0,25 ; 0,51 ; 0,78 |
| à 130 km/h | 0,70 ; 0,82 ; 0,72 | 0,06 ; 0,14 ; 0,15 | 0,25 ; 0,49 ; 0,74 |
| Touche de 0,3 s, à 50, 80, 110 km/h | 0,55 ; 0,62 ; 0,64 g | 0,10 ; 0,05 ; 0,03 g | 0,17 ; 0,15 ; 0,14 g |
| Stick à 30 %, à 50, 80, 110 km/h | 0,39 ; 0,62 ; 0,71 g | 0,09 ; 0,06 ; 0,05 g | 0,14 ; 0,14 ; 0,13 g |
| Stick à moitié | 0,77 ; 0,73 ; 0,76 g | 0,20 ; 0,13 ; 0,09 g | 0,32 ; 0,31 ; 0,30 g |
| Glissement le plus fort d'une touche tenue 6 s | 5,2 ; 7,4 ; 10,3 m/s | 1,1 ; 1,5 ; 1,9 m/s | 1,1 ; 1,7 ; 2,4 m/s |
| L'arrière lancé à 14° à 70 km/h, touche lâchée | 37 à 64° de dérive, aide comprise | 16 à 18°, rattrapé | 16 à 18°, rattrapé |

**Les écarts à ces ordres de grandeur.** À 15 km/h, la butée de direction est la limite (0,35 à 0,45 g), et une touche de 0,3 s fait balancer la caisse jusqu'à 0,18 à 0,25 g quand le virage (v·lacet) n'en fait que 0,1. La compacte et la citadine atteignent 90 % de leur limite en 1,5 à 1,7 s, le coupé et la supercar, qui tiennent plus, en 1,8 à 2,1. À grande vitesse la caisse répond 0,3 s après le volant : une touche de 0,2 s n'y fait que 0,07 g d'accélération de caisse, mais 0,13 à 0,15 g de v·lacet. La supercar à mi-stick fait 0,40 à 0,43 g, sa limite étant plus haute. Une touche tenue met l'avant à 95 % de son sommet, et l'y laisse.

### Les freins et les aides

| | Valeur | Source |
|---|---|---|
| Couple total, pression au maximum | 1,3·μ·m·g·r (μ = 1, 1,2 en supercar) ; la marge de 1,3 supposée | l'étude, § 5 |
| Répartition avant | 0,77 / 0,74 / 0,68 / 0,58 / 0,72 / 0,70 | l'étude, d'après R13-H (β ≥ ψ + 0,8·h/L) |
| Frein à main | le couple de l'étude, à l'échelle de la masse | l'étude |
| Montée de la pression | 0,17 s de zéro au maximum : plus de 550 bar/s à l'avant au freinage d'urgence, 60 à 100 bar pendant la régulation (TRL PPR 227, 2008, lu) ; le maximum, 104 bar, fait 1,3 fois la pression de blocage | calculé |
| ABS | sur ce que mesure un vrai : le glissement λ = 1 − r·Ω/v et l'accélération de la roue. Lâche au-delà de −40 m/s² avec λ > 0,09, ou de λ > 0,17 ; tient dès +20 m/s² ; remonte d'un coup à 90 % de la pression du lâcher, puis lentement. −500 bar/s, +275, puis 15 bar/s qui croissent avec le temps sans glissement. Les seuils d'accélération, la remontée et son coude sont ceux d'un ABS Bosch relevé sur une BMW Série 5 ; la baisse, celle du frein hydraulique de son banc (Gérard, TU Delft 2011, § 4.6, lu) ; les seuils de glissement, la montée à 90 % et sa croissance sont supposés. Il ne demande plus que la roue touche le sol : avant, une roue en l'air recevait la pleine pression et se bloquait jusqu'à son retour | Gérard 2011 |
| Antipatinage par les freins | freine la roue motrice qui patine au-delà de s_x = 0,2 (supposé), comme un différentiel qui se bloque | |
| ESP | consigne v·δ/(L·(1 + v²/v_ch²)), v_ch tirée de 3 °/g, bornée par 0,85·μ·g/v, le dévers de la route et la charge qu'il ajoute compris, comme l'appui des ailerons s'il y en a ; survirage : la roue avant extérieure freinée, sous-virage : l'arrière intérieure ; au-delà de 5° de dérive, plus fort | Rajamani (de mémoire) ; brevet US 5 671 143 (lu) ; seuils et gain supposés |

Chaque aide se coupe (`VehicleAids`). L'ABS cycle de 3,6 à 6 fois par seconde (2 à 15 publiés, 2,4 relevés sur la Série 5), sa pression balançant de ±8 %, et tire 93 à 97 % de ce que donneraient les quatre pneus à leur sommet à chaque instant. Cinq voitures américaines atteignaient 0,81 à 0,90 du μ de leur pneu à la remorque (DOT HS 809 747, 2005, lu) : il n'est pas à améliorer.

### L'aérodynamique

La traînée C_x·S de la carrosserie, à la masse volumique du jour, au centre de poussée, à mi-hauteur de la caisse (supposé), le long du vent relatif ; la portance C_z·S de chaque essieu (§ 6) : +0,05 / +0,10 m² pour la citadine jusqu'à −0,15 / −0,25 pour la supercar. Elle entre dans la charge des pneus.

### Le châssis de référence

La copie livrée à elle-même (`stepAlone`, § 9) : rien ne la recale, et son sol est sondé à chaque sous-pas. Il n'y a qu'un code ; ce que valident les tests est ce qui tourne dans un jeu. Les sols, derrière l'interface `Terrain` (un rayon, comme celui d'un jeu) : `FlatGround` (plan, incliné, avec des bandes d'autres sols) et `HeightGround` (une carte de hauteurs, bilinéaire, sa normale tirée du gradient). L'hôte de test, `RigidHost`, joue le rôle d'un jeu : un solide intégré à sa cadence par Euler semi-implicite, ses rayons, `Vehicle::step`, puis la force et le couple appliqués ; `setMidpoint` avance sa position de la vitesse moyenne du pas, pour séparer son erreur d'intégration de celle de la brique. Le pilote, `PathDriver`, suit un chemin au point visé (pure pursuit), avec un terme intégral pour tenir un rayon, ou par l'essieu avant (écart de cap et écart latéral, la courbure en anticipation) là où le chemin frôle les plots ; il régule sa vitesse.

### La validation

Les essais du § 7, sur le châssis de référence. Les tolérances sont celles de l'étude. Un écart qui reste n'est pas corrigé en tordant un paramètre : le test vérifie alors ce que le modèle fait, l'écart borné, et il est écrit ici. « Avant » : les pneus TNO, l'amortissement et l'ABS d'origine.

| # | Essai | Visé | Avant | Obtenu | Statut |
|---|---|---|---|---|---|
| 1 | Skidpad 45,72 m, citadine | 0,82 ± 0,03 g | 0,757 | 0,772 | −6 %, hors |
| 2 | idem, compacte | 0,84 ± 0,03 | 0,765 | 0,817 | tenu |
| 3 | idem, compacte en pneus d'été | 0,95 ± 0,04 | 0,815 | 0,885 | −7 %, hors |
| 4 | idem, coupé en pneus sport (fixe λ) | 0,97 ± 0,05 | 0,920 | 0,998 | tenu |
| 5 | idem, supercar en pneus sport | 1,04 ± 0,05 | 0,951 | 1,066 | tenu |
| 6 | idem, supercar en semi-slicks | 1,11 ± 0,03 | 1,036 | 1,154 | +4 %, hors |
| 7 | idem, fourgon | 0,79 ± 0,03 | 0,715 | 0,691 | −13 %, hors (0,713 comptait une seconde de montée pendant que la roue patinait) |
| 8 | Skidpad 30,48 m, coupé des années 80 | 0,78 ± 0,04 | 0,788 | 0,792 | tenu |
| 9 | Gradient de sous-virage à rayon constant | 3,0 ± 1,0 °/g, K > 0 | 2,21 / 2,29 / 2,76 | 2,45 / 2,26 / 3,22 (citadine, compacte, fourgon) | tenu |
| 10 | K selon la méthode | vitesse constante > rayon constant > volant constant | 2,24 ; 2,29 ; 2,55 °/g | 2,25 ; 2,26 ; 2,27 °/g | ordre non reproduit, les trois à 0,5 °/g près |
| 11 | Slowly Increasing Steer, citadine | A = 25,0 ± 1,5° | 22,6° | 22,9° | −9 %, hors |
| 12 | idem, compacte | 24 à 35° | 24,7° | 23,8° | tenu (± 10 %) |
| 13 | idem, fourgon | 29,4 à 35,6° | 33,4° | 35,4° | tenu |
| 14 | Gradient de roulis | 5,5 ± 1,5 °/g | 6,2 / 5,2 / 5,8 | 6,2 / 5,0 / 5,4 (citadine, compacte, années 80) | tenu |
| 15 | Dérive nulle, citadine | 51 ± 10 km/h | 51,4 | 54,7 km/h | tenu |
| 16 | Échelon, temps de réponse du lacet | 0,18 ± 0,05 s | 0,167 | 0,133 s | à la borne (Astra 0,184, CATARC 0,16) |
| 17 | idem, pic du lacet ; dépassement | 0,30 ± 0,08 s ; 20 à 45 % | 0,41 s ; 21 % | 0,29 s ; 20 % | tenu |
| 18 | idem, réponse et pic de a_y | 0,27 ± 0,05 ; 0,50 ± 0,1 s | 0,44 ; 0,83 s | 0,30 ; 0,50 s | tenu |
| 19 | Astra H recopiée | 0,569 g/rad, 0,282 s⁻¹ ± 5 % | 0,593 ; 0,302 | 0,600 ; 0,304 | +5 % ; +8 %, hors : démultiplication inconnue (15,5 au lieu de 14,5 rendrait les deux) |
| 20 | Sinus avec palier, à 1,07 s | ≥ 1,83 m (2,8 à 3,8 observés) | 2,79 / 2,71 m | 2,88 / 3,07 m | tenu |
| 21 | idem, lacet avec ESP | ≤ 35 % et ≤ 20 % | 0,8 % et 0,04 % | 0,8 % et 0,1 % | tenu |
| 22 | Freinage 100-0, citadine, été, +200 kg | 34,5 ± 2 m | 40,3 m | 38,3 m dès la pédale ; 35,6 m en tranche | tenu en tranche |
| 23 | idem, compacte | 34,5 ± 2 | 39,3 | 38,4 ; 35,9 | tenu en tranche |
| 24 | idem, coupé, sport | 33,5 ± 1,5 | 36,3 | 35,8 ; 33,3 | tenu en tranche |
| 25 | idem, supercar, sport, freins chauds | 31,0 ± 1,5 | 35,1 | 34,3 ; 32,1 | tenu en tranche |
| 26 | idem, semi-slicks | 29 ± 1 | 32,8 | 31,8 ; 29,3 | tenu en tranche |
| 27 | idem, fourgon | 37,0 ± 2 | 41,2 | 38,3 ; 35,4 | tenu |
| 28 | idem, années 80, sans ABS, freinage au seuil | 45 ± 4 | 53,1 (roues bloquées) | 43,4 ; 41,9 | tenu |
| 29 | Slalom de 18 m, citadine | 62 ± 3 km/h | 56,9 | 57,9 | −7 %, hors |
| 30 | idem, compacte | 64,5 ± 2,5 | 58,0 | 62,7 | tenu |
| 31 | idem, supercar | 72 ± 1,5 | 60,9 | 67,0 | −7 %, hors |
| 32 | ISO 3888-2, compacte, été, vitesse d'entrée | 76 ± 5 km/h | non reproduit | 77,5 (76,0 sans ESP) | tenu |
| 33 | idem, fourgon | 70 ± 4 | non reproduit | 63,6 | −9 %, hors |

**D'où venaient les écarts d'adhérence.** Les essais limités par l'adhérence étaient tous de 5 à 18 % en deçà, pour quatre raisons, et aucune n'était le niveau du pneu en long, que les mesures routières confirment.

1. **La caisse qui se balance.** Au freinage, l'arrière de la citadine quittait le sol 0,2 s à chaque plongée, ses roues s'y bloquaient (l'ABS ne gardait que les roues au contact) et l'avant, surchargé, n'était plus freiné à sa limite. Avec l'amortissement, le frottement et l'anti-plongée, l'arrêt de la citadine passe de 40,3 à 38,3 m, celui du fourgon de 41,2 à 38,3, à pneu inchangé.
2. **La raideur de dérive du pneu.** Un pneu deux fois trop souple travaille à 9° de dérive au lieu de 6 : la traînée de virage est plus grande, la traction la fournit par ses roues avant, et celle de l'intérieur patine sur son différentiel libre. La forme du pneu bas vaut 5 à 12 % de skidpad et le retard de l'échelon.
3. **Le point de départ du freinage.** Dès la pédale, la montée de pression et la plongée coûtent 2,2 à 2,8 m (TRL PPR 227 : 1,04 g à 0,26 s, l'équivalent de 3,1 m à 100 km/h, lu). Un appareil réglé sur une fenêtre de vitesse ne les compte pas (Racelogic, lu ; Edmunds, vu cité), et ni l'ADAC, ni *sport auto*, ni *auto motor und sport* ne publient leur déclencheur. L'essai écrit les deux : la tranche est dans la tolérance partout, la pédale de 4 à 11 % au-dessus du milieu de la plage.
4. **L'essayeur de 1985** freinait au seuil, sans bloquer l'avant : la pédale la plus forte qui ne bloque pas donne 43,4 m, les roues bloquées 53.

**Ce qui reste loin.** La citadine et le fourgon au skidpad, la compacte en pneus d'été et le slalom : des tractions à différentiel libre, dont la roue avant intérieure, chargée de 70 à 100 kg, patine (le fourgon est en plus à 0,85 m de centre de gravité, celui d'un fourgon chargé, quand les essais sont ceux de fourgonnettes à 0,65-0,70 m : c'est aussi son évitement) ; leur pneu haut garde un sommet à 9 à 12°, moyenne de trois jeux anciens. Les semi-slicks passent de 4 % : le λ de 1,30 vient d'un skidpad calculé avec l'ancien pneu ; les rapports lus donnent 1,09 à 1,12 fois l'UHP à chaud (1,30/1,18 = 1,10, tenu) et 0,93 à 1,0 à froid. Le Slowly Increasing Steer de la citadine suit son sous-virage, 2,4 °/g pour environ 3. L'ordre des méthodes de Dixit tient aux non-linéarités de la direction et des pneus à basse vitesse, que le modèle, presque linéaire de 0,1 à 0,4 g, n'a pas. Le lacet répond un peu tôt (0,133 s).

**L'évitement ISO 3888-2** se joue maintenant. La géométrie était presque juste, le chemin faux : les couloirs (2002 et 2011, tableau et figures lus ; 12, 13,5, 11, 12,5 et 12 m ; 1,1·W + 0,25, W + 1, 1,3·W + 0,25 et **au moins** 3 m ; le bord droit du troisième à 1 m à gauche du bord gauche du premier ; le cinquième aligné **à gauche** sur le premier ; cinq paires de plots tangents, au pas supposé égal) déportent le centre de W + 1 = 2,8 m au moins, que le pilote suivait d'un axe à l'autre, dans les 13,5 m libres : 2 g. Un essayeur rase les plots : il reste à droite, braque dans le premier couloir, culmine au milieu du troisième et se redresse dans le cinquième. Le chemin de chaque voiture est cherché hors du dépôt par une stratégie d'évolution (12 points, vitesse montée de 1,5 en 1,5 km/h), comme un essayeur s'exerce, et gardé dans le test ; changer la physique demande de le refaire. Accélérateur lâché 2 m après l'entrée, sans frein : la compacte entre à 77,4 km/h, sort à 54, à 1,09 g au plus ; une Volvo S60 au robot, 74,3 (65,9 sans ESP), un Hyundai Kona 67 à 77 (a_y de caisse 1,0 à 1,15 g, sortie à 47-54) et la presse 69 à 83.

**Les tests du contrat**, et leurs contre-épreuves :

| Test | Obtenu | Contre-épreuve |
|---|---|---|
| Côte de 20 %, frein à main, de 5 à 65 s | 0,048 mm (châssis de référence), 0,0002 mm (hôte à 60 Hz) ; < 1 mm | sans la variante d'arrêt : 13,6 mm ; sans carcasse : 241 mm |
| En travers de 15 %, freins serrés, six voitures et quatre caps, de 5 à 65 s | 0,22 mm au plus (`diesel_four`), 0,1 mm/s au plus après 20 s ; < 1 mm | borne par composante : 300 à 440 mm, 25 à 40 mm/s sans fin |
| Même trajectoire à 50 et 60 Hz, 10 s de slalom ouvert (volant par paliers de 100 ms) | 0,15 cm ; < 1 cm | sans la copie de la caisse : 8,0 cm. Un hôte en Euler semi-implicite y ajoute sa propre erreur, (h/2)·Δv : 1,07 cm, qui ne vient pas de Revforge |
| Départ et arrêt à 50 Hz : changements de sens de la vitesse latérale à moins de 100 ms d'intervalle, sous 3 m/s | 0 | forces de pneu une fois par pas (sans copie ni carcasse) : 475 ; sans copie seule : 41 ; sans carcasse seule : 233 |
| Natif et WASM au bit près | `check_library.mjs` : les empreintes `golden_vehicle_*` et `golden_host_*` de la ligne de commande compilée en WebAssembly, et cinq essais par l'interface C (`tools/library_trials.cpp`) rejoués depuis JavaScript, son et états identiques | un écart de 1e-7 sur une commande change les deux empreintes |
| Rien ne bouge sans voiture | toutes les empreintes existantes identiques | |

Plus : un pas de l'hôte n'alloue rien et rend le même résultat à chaque fois ; la roue bat vers 12 Hz ; une bosse de 6 cm à 40 km/h fait travailler la butée ; l'antipatinage par les freins tire mieux une traction dont une roue est sur l'herbe (33 km/h en 5 s, contre 27 sans) ; l'état des roues dans le son, sur un vibreur et roue bloquée.

### Ce que sent le conducteur

Ces 33 essais mesurent la voiture à la limite, ou sur un volant de robot. Aucun ne voyait une caisse qui rebondit ni un pneu qui glisse au moindre virage, et le premier conducteur l'a dit. `tests/conduite_test.cpp` mesure ce qu'il sent, pour chaque carrosserie. Sur le code d'avant, huit de ses neuf essais échouent (le neuvième est celui du frottement sec, qui n'existait pas), et chaque essai de caisse rejoue l'ancien amortissement comme contre-épreuve.

**Les modes libres** : la caisse lâchée d'un écart tenu de 0,25 g (pompage, roulis) ou d'un freinage (tangage), à 50 km/h ; les extrêmes successifs. Les publiés : une Mercury Tracer en roulis, ζ 0,21 lâchée à l'arrêt et 0,56 à 0,70 en roulant (Cameron, Penn State 2005, lu).

| | Pompage (mm), avant | maintenant | Roulis (°), avant | maintenant | Tangage (°), avant | maintenant |
|---|---|---|---|---|---|---|
| Citadine | −46, +19,1, −11,1, +3,1, −1,7 | −49, 0 | 1,16, −0,47, +0,16, −0,06 | 1,01, −0,03 | 1,47, −0,74, +0,29, −0,12 | 0,51, 0 |
| Compacte | −40, +15,3, −8,8, +2,4 | −41, 0 | 0,98, −0,42, +0,15, −0,06 | 0,90, −0,05 | 1,05, −0,48, +0,18, −0,07 | 0,44, 0 |
| Coupé | −31, +8,9, −4,8, +1,0 | −28, 0 | 0,72, −0,29, +0,09 | 0,59, −0,01 | 0,67, −0,26, +0,08 | 0,28, −0,01 |
| Supercar | −23, +3,9, −1,9 | −22, 0 | 0,45, −0,16, +0,03 | 0,36, −0,01 | 0,57, −0,14, +0,03 | 0,31, 0 |
| Fourgon | −49, +20,2, −11,4, +3,0 | −53, +0,6 | 1,36, −0,59, +0,23, −0,09 | 1,45, −0,14 | 1,42, −0,71, +0,27, −0,09 | 0,66, 0 |
| Années 80 | −50, +23,4, −14,7, +4,9, −2,6 | −49, 0 | 1,12, −0,45, +0,15, −0,06 | 0,68, 0 | 1,47, −0,78, +0,35, −0,15 | 0,45, 0 |

À l'arrêt, en roulis : 68 % de dépassement avant pour la citadine (ζ 0,12), 13 % maintenant ; 46 % pour le fourgon, le plus haut, celui de la Tracer étant de 51 %.

**Le dos d'âne** de Watts (TRRL LR597, 3,66 m × 0,10 m) à 30 km/h, hauteur de la caisse derrière lui (mm) :

| | Avant | Maintenant |
|---|---|---|
| Citadine | +44, −39, +18, −12, +4 | +8, 0 |
| Compacte | +36, −32, +14, −10, +3 | +15, −2 |
| Coupé | −20, +21, −22, +9, −6 | −35, +12, −2 |
| Supercar | −33, +10, −11, +1 | −36, +8, −2 |
| Fourgon | +38, −33, +14, −9, +3 | +10, −1 |
| Années 80 | −56, +55, −47, +25, −17 | −46, +3 |

Au siège avant, la citadine prend 0,35 g à 24 km/h et 0,69 à 32 ; Watts mesurait 0,58 et 0,93 g sur les genoux du passager d'une Mini (plus courte, plus raide, le siège compris).

**Ce qui fait quoi** (le retirer, citadine) : sans frottement sec, le pompage dépasse de 15 %, le roulis de 30 %, le tangage de 25 %, et le dos d'âne laisse +25, −15 mm ; avec les anciens amortisseurs et le frottement, 14, 6 et 0 %, et +32, −11 mm ; sans la géométrie de côté, la plongée double ; l'amortissement vertical du pneu ne compte pas. Le frottement finit les petits mouvements, l'amortisseur les grands.

**À l'arrêt**, freiné à 0,3 de pédale : la citadine se balançait de −1,13, +0,49, −0,24, +0,11°, elle se repose (moins de 0,03°). **Les aides** : le tableau de « Les aides de direction ».

### Le son des roues

Les sons du châssis (« Les sons du châssis », plus haut) entendent les roues réelles de la brique. Elle remplit, à chaque sous-pas de 1 ms (`substepCount`, `substepWheel`), une `ChassisWheel` par roue (chassis_drive.hpp) : le contact dans le repère acoustique de la voiture (au sol, au milieu de sa longueur), la charge, les vitesses de glissement dans l'aire de contact en long (r·Ω − v_x) et en travers (−v_y), la vitesse périphérique r·Ω, le rayon sous charge, le sol et la place de la roue sur son relief (le chemin roulé), la force de la butée de compression, celle de l'amortisseur et du frottement sec (moyenne depuis le début du pas), l'amortisseur à la vitesse où il travaille, la masse non suspendue et les raideurs du pneu et du ressort, et le glissement combiné rapporté à celui du sommet (s/s_M, TMeasy, à cette charge et cette adhérence) ; l'épaisseur de gomme garde le défaut des sons (8 mm, supposé). `Vehicle::soundDrive` les pose dans `SoundDrive` (`hasChassis`, `chassis`, au dernier sous-pas, avec `ChassisDrive::speedMs`), avec ce que rend le modèle : `EngineSound::apply` les fait entendre, et les scénarios de la ligne de commande aussi. À 60 km/h, le frottement ajoute 6 dB(A) au roulement entre 0 et 0,73 g, et le cri, né à 0,76 g, 7 de plus à la limite (derrière la voiture) ; l'écoute reste à faire.

### La ligne de commande

`revforge-render --preset city_14 --scenario skidpad|step-steer|brake|slalom` fait rouler la brique sur le châssis de référence (ou sous l'hôte de test, `--host on`, à `--host-hz`), le son suivant son modèle comme d'habitude, et écrit ses mesures et ce qu'elle coûte. `--tyre touring|summer|sport|semislick`, `--abs`, `--esp`, `--tcs on|off`, `--kmh`, `--steer-deg`, et `--body` pour la carrosserie. Le son du châssis y suit les roues réelles. Quatre empreintes (`golden_vehicle_*`) et la distance de freinage de la citadine (`vehicle_brake_distance`) les tiennent.

### Le coût

Mesuré sur la machine de développement : **91 µs par pas de 1/60 s** pour une voiture, sous l'hôte de test, soit 5,4 µs par sous-pas de 1 ms (quatre pneus, suspension, caisse, et la transmission avec le moteur, sa thermique et sa logique) ; 54 µs par pas de 1/120 s. Un jeu qui fait rouler dix voitures à 60 Hz y passe moins d'une milliseconde par image.

### Ce qui est supposé, et ce qui manque

- Supposés : s_xS = 0,5, l'extrapolation au-delà de 2·F_N, les indices de charge des tailles de l'étude, la forme de pneu de chaque carrosserie (par son rapport d'aspect), les glissements de la chasse à l'échelle de λ, le relief du vibreur, le f_R de l'herbe et du bac, les trains par classe, l'élasticité de la direction entre deux plages publiées, le braquage au roulis de l'essieu de torsion, l'essieu rigide sans élasticité, l'amortissement hors de la Volvo, de la Civic et de la Minx, le frottement sec du double triangle et du fourgon, son déplacement caractéristique (0,5 mm), l'anti-plongée de l'essieu rigide et du fourgon, le carrossage du fourgon, la loi des butées, la butée de détente, le rayon libre du pneu (r_D + écrasement/3, Rill de mémoire), les seuils de glissement de l'ABS, sa remontée à 90 % et sa croissance, l'antipatinage par les freins, les seuils et le gain de l'ESP, le centre de poussée, les vitesses de demande du clavier, la puissance du stick, la démultiplication de l'Astra, le pas des plots de l'ISO 3888-2.
- Le pneu : trois jeux d'éditeurs de logiciels et un seul pneu récent, sans rapport banc/route publié en travers ; λ_μ est le même en long et en travers, quand les rapports mesurés entre classes diffèrent (1,05 à 1,15 au freinage, 1,06 à 1,10 au skidpad) ; μ_x baisse de 6 % de 20 à 64 km/h (NHTSA), ce que le modèle n'a pas.
- Le pneu de Pacejka (`tyre.hpp`) a depuis pris les coefficients du même exemple de TNO (« La loi du pneu ») : à la forme TNO (les années 80), les deux lois décrivent le même pneu à 4 kN, à 10 % près en traction ; les autres carrosseries ont une autre forme en travers. Elles restent deux équations.
- Ni pression de gonflage, ni température, ni usure du pneu ; ni mouillé, ni neige ; ni enveloppement d'un obstacle court ; la carte de hauteurs est tenue plane pendant le pas de l'hôte.
- La chasse et l'inclinaison du pivot ne changent pas le carrossage au braquage ; les centres de roulis ne migrent pas ; l'inertie latérale des coins agit au centre de la roue, et non le long des bras.
- L'assistance de direction est une seule carte pour toutes les voitures, non réglée ; le pneu qui pivote sur place ne résiste pas, donc l'effort à l'arrêt est trop faible. Le moteur ne réduit pas son couple quand l'ESP freine. Le frein à main, dimensionné pour 20 % de pente, ne bloque pas l'arrière sur le sec.
- La brique est exposée par l'interface C (`revforge_vehicle_*`, `revforge_terrain_*`), son WebAssembly et le paquet npm (`RevforgeVehicle`), et roule dans la piste d'essai (`examples/web/track.html`, docs/integration.fr.md) ; pas par le site. L'écoute de ses rendus reste à faire.
