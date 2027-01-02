#include "revforge/engine_sound.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "acoustics.hpp"
#include "chassis_sound.hpp"
#include "revforge/tyre.hpp"
#include "tyre_sound.hpp"
#include "dsp.hpp"
#include "exhaust_gas.hpp"
#include "half_band.hpp"
#include "exhaust_line.hpp"
#include "gearbox_sound.hpp"
#include "injector_sound.hpp"
#include "intake_path.hpp"
#include "knock_sound.hpp"
#include "open_gate.hpp"
#include "surge_sound.hpp"
#include "kotlin_math.hpp"
#include "revforge/air_filter.hpp"
#include "revforge/injection.hpp"
#include "revforge/cam.hpp"
#include "revforge/valve_float.hpp"
#include "revforge/two_stroke.hpp"
#include "revforge/valvetrain.hpp"
#include "starter_sound.hpp"
#include "supercharger_sound.hpp"
#include "valvetrain_sound.hpp"
#include "wave_front.hpp"

namespace revforge {

namespace {

constexpr int kControlSamples = 32;
constexpr float kMinRpm = 100.0f;
constexpr float kSilenceGain = 1e-4f;
/** Un moteur qui vient se prépare par morceaux, un toutes les `kPreparedEvery` fois : tant de fréquences de sa ligne, tant de ses filtres. */
constexpr int kPreparedEvery = 4;
constexpr int kPreparedLineBins = 256;
constexpr int kPreparedBins = 128;
constexpr float kRpmTauS = 0.035f;
constexpr float kSlopeTauS = 0.12f;
constexpr float kGainTauS = 0.05f;
constexpr float kDriftTauS = 0.25f;
constexpr float kRpmDrift = 0.03f;
constexpr float kLoadCruise = 0.3f;
constexpr float kLoadAttackS = 0.03f;
constexpr float kLoadReleaseS = 0.04f;
constexpr float kFullLoadRpmPerS = 1200.0f;
constexpr float kLimitCeiling = 0.85f;
constexpr float kSoftKnee = 0.9f;
constexpr float kKneeRange = 0.08f;

// Calage des soupapes dans le cycle de 720°, à partir de l'explosion.
constexpr float kEvo = 130.0f / 720.0f;
constexpr float kEvc = 370.0f / 720.0f;
constexpr float kIvo = 350.0f / 720.0f;
constexpr float kIvc = 590.0f / 720.0f;

// ── Le moteur rotatif : ses lumières sont dans `ExhaustGas`, `kPortEvo` à `kPortIvc` ──
// La pression maximale reste de l'ordre de 40 bar au lieu de 70 : 5 dB de moins dans la loi d'Anderton (supposé). Sans distribution, un plancher plus bas.
constexpr float kRotaryBlockDb = -5.0f;
constexpr float kRotaryFloorDb = -3.0f;
// Le gaz brûlé repasse d'une lumière à l'autre à faible charge : les combustions varient bien plus au ralenti (supposé).
constexpr float kRotaryIdleSpread = 3.0f;
constexpr float kPistonIdleSpread = 1.6f;
// Pas de masse alternative : l'arbre tourne bien plus rond, et les supports reçoivent moins (supposé).
constexpr float kRotaryAcyclism = 0.02f;
constexpr float kPistonAcyclism = 0.05f;
constexpr float kRotaryStructure = 0.5f;

// ── Le deux-temps : des lumières (`ExhaustGas`), un carter qui balaie, des ratés à faible charge. Voir « Le deux-temps » dans docs/modele.md ──
// Pression maximale de 35 à 45 bar au lieu de 70 : 5 dB de moins dans la loi d'Anderton, mais deux fois plus d'explosions, 3 dB de
// plus (supposé). Sans distribution, le plancher du ralenti baisse comme sur le rotatif, et le souffle mécanique perd la part de la
// distribution (30 %, comme pour le simple arbre).
constexpr float kTwoStrokeBlockDb = -2.0f;
constexpr float kTwoStrokeFloorDb = -3.0f;
constexpr float kTwoStrokeHash = 0.84f;
// Le remplissage du carter au ralenti, celui que demande le modèle de conduite.
constexpr float kTwoStrokeIdleAir = 0.11f;

constexpr float kSoundHotMS = 520.0f;
// Une soupape s'ouvre à un angle fixe : deux bouffées restent en phase bien au-delà de 1 kHz.
constexpr float kPathJitterS = 0.00003f;
// La turbulence décale le gaz d'un instant à l'autre, d'autant plus qu'il file : les raies se défont peu à peu vers les aigus. Valeur efficace de ce
// décalage dès `kJitterFullMs` dans le tube (vitesse efficace, bouffées comprises), et la bande où il varie. Au ralenti, à 6 m/s, il n'en reste presque
// rien : la même gigue partout y mettait 5 dB de trop à 2 kHz. Jusqu'à 10 kHz, elle changeait les raies en un bruit blanc jusqu'en haut du spectre ;
// plus lente, elle ne les étale qu'autour d'elles.
constexpr float kSampleJitterS = 0.00004f;
constexpr float kJitterFullMs = 60.0f;
constexpr float kJitterHz = 1500.0f;
constexpr int kJitterDelay = 16;
// La ligne raidit encore le front, qui avance sur le reste de l'onde et s'use dans le choc qu'il devient (`WaveFront`).
// De quoi avancer de 2,5 ms, et reculer de 1,7.
constexpr float kFrontAheadS = 0.0025f;
constexpr float kFrontBehindS = 0.0017f;
// La part de la plus longue portion de tube nu où l'onde garde sa force.
constexpr float kFrontRun = 1.0f;
// Du collecteur à la bouche, le gaz perd une centaine de kelvins sur un millier : son débit se contracte d'autant.
constexpr float kLineCooling = 0.9f;
// Le souffle du gaz a deux causes, chacune à sa couleur. Un jet au siège de chaque soupape (`ExhaustGas::seatJet`), le temps d'une décharge : mince et
// rapide, il monte vers les aigus, au-dessus de `kRushSeatHz` ; c'est ce qu'on entend au ralenti. Ses tourbillons vivent le temps que le gaz parcoure
// `kRushEddies` diamètres : une rafale par explosion à fond, une houle au ralenti, où le gaz se traîne. Éteints avec le jet, ils faisaient claquer les
// ralentis, un tic par soupape. Et la turbulence du tube, aux coudes et aux changements de section : un dipôle, en U³ (60 dB par décade ; 57 mesurés sur
// un silencieux, Selamet), rien à bas régime, et tout ce qu'on entend au-dessus de 2 kHz quand un gros turbo souffle à pleine puissance. En vitesse, valeur
// efficace : `kRushShare`·(√(`kRushSeatMs`·J) + U³/`kRushPipeMs`²), toutes en mètres par seconde, U suivant le gaz en 0,3 ms. Calé sur 19 vraies montées
// en régime, 15 retombées et 19 ralentis à l'échappement, dont les octaves médianes, de 63 Hz à 8 kHz, reviennent à 4 dB près.
constexpr float kRushShare = 0.007f;
constexpr float kRushSeatMs = 30.0f;
constexpr float kRushSeatHz = 3000.0f;
constexpr float kRushPipeMs = 200.0f;
constexpr float kRushEddies = 2.0f;
constexpr float kRushS = 0.0003f;
constexpr float kRushTopHz = 18000.0f;
constexpr float kSwirlS = 0.1f;
// ── La charge enfermée quand la soupape d'échappement quitte son siège, 75° avant le point mort bas (bar) ──
// L'air de l'admission, comprimé puis redétendu : 1,15 fois sa pression. Et ce qu'y ajoute la combustion de la pleine charge : 5,3 bar en tout, un
// cylindre rempli à 90 % dont le gaz est encore à 1 440 K.
constexpr float kMotoredRise = 1.15f;
constexpr float kBurnBar = 4.15f;
// Elle suit le carburant brûlé, donc la charge ; une petite charge perd un peu plus aux parois. À un cinquième de charge, 1,4 bar : la soupape
// s'ouvre presque à l'équilibre. C'est ce qui sépare un moteur qui tourne d'un moteur qui tire.
constexpr float kLightBurn = 0.84f;
// La charge est un couple ; ce qui brûle, c'est du carburant. À vide, il faut encore payer le pompage et une combustion lente dans des gaz résiduels : au
// ralenti, un dixième du couple coûte de 16 à 20 % du carburant (`ConsumptionModel`, et 0,8 L/h pour deux litres sur de vrais moteurs). Sans cela, le
// cylindre s'ouvrait à 0,7 bar au lieu d'un, et chaque soupape aspirait la ligne.
constexpr float kPumpedBurn = 0.06f;
// Papillon fermé, l'admission est encore à 0,2 bar ; et 85 % de la pression du compresseur arrive au cylindre, refroidie et détendue.
constexpr float kClosedAir = 0.2f;
constexpr float kBoostedAir = 0.85f;
// À pleine charge, ce gaz est (1,15 + 4,15)/1,15 fois plus chaud que l'air comprimé puis redétendu ; sans combustion, il garde ses 313 K.
constexpr float kBurnHeat = (kMotoredRise + kBurnBar) / kMotoredRise;
constexpr float kColdGas = 1.0f / kBurnHeat;
// Pied levé, l'injection est coupée, et un cylindre n'est plus qu'une pompe : très régulière, chacun aspirant la ligne à son tour. Mais un moteur
// parfaitement régulier a des raies trop nettes de 10 dB, et rien entre elles : un reste de carburant prend encore un cycle sur douze. Sur quinze vraies
// retombées, ce qui tombe entre les demi-ordres, de 90 à 700 Hz, est à -13,5 dB(A) du tout en médiane, de -15 à -10 pour la moitié d'entre elles : -24 sans
// aucune explosion, -13,6 ainsi, et -6,5 quand six cycles sur dix prenaient. Les V8 en gardaient un grondement de graves désordonnées, de 10 à 20 dB trop fort.
constexpr float kCoastLit = 0.08f;
// Un calculateur réglé pour pétarader laisse passer du carburant pied levé : ce qui n'explose pas dans la ligne brûle au hasard dans les cylindres. Les deux
// vraies retombées qui crépitent, un V12 et un V8 à compresseur, sont à -5 et -8 dB entre les demi-ordres : plus d'un cycle sur deux.
constexpr float kPopLitLight = 0.3f;
constexpr float kPopLitStrong = 0.6f;
// Au lancement : l'air comprimé puis détendu sans brûler, un peu sous l'atmosphère.
constexpr float kMotoredBar = 0.85f;
// La couleur du souffle du silencieux suit la vitesse du gaz (Strouhal) : à 2 m/s, au ralenti, il ne peut pas siffler comme à 150 m/s. Pleine bande
// dès 8 m/s dans la sortie, donc partout sauf au voisinage du ralenti. Cette référence est calée sur 19 vrais ralentis pris à l'échappement.
constexpr float kTailHz = 1500.0f;
constexpr float kGasNoiseFullMs = 8.0f;
constexpr float kGasNoiseLeast = 0.25f;
constexpr float kCombustionMemory = 0.55f;
constexpr float kReferenceCylinder = 0.084f * 0.084f * 0.09f;
constexpr float kCombustionSpread = 0.2f;
constexpr float kTimingSpread = 0.0003f;
constexpr float kRumbleLevel = 0.1f;
constexpr float kIntakeLevel = 0.08f;
constexpr float kHashLevel = 0.007f;
// Les aigus du souffle et de l'admission viennent avec la charge. À pleine bande et à niveau presque fixe,
// ils restaient derrière le moteur comme un bruit blanc à part, dès que l'échappement se faisait discret.
constexpr float kNoiseTopHz = 3000.0f;
constexpr float kValveLevel = 0.005f;
// Le culbuteur d'un simple arbre, qui rattrape son jeu à chaque ouverture : son bras vibre autour de 2,4 kHz (supposé). Il vit
// dans le plancher du ralenti, celui de la distribution ; son choc suit la vitesse de la came, bien moins vite que le bloc.
// Sa part dans ce plancher est supposée : de quoi se détacher sous le capot au ralenti, sans ressortir de la voiture.
constexpr float kRockerHz = 2400.0f;
constexpr float kRockerQ = 1.2f;
constexpr float kRockerDecayS = 0.0007f;
constexpr float kRockerShare = 3.0f;
// Le souffle mécanique, où la distribution compte pour 30 % de l'énergie (supposé) et a deux fois moins de cames.
constexpr float kSohcHash = 0.92f;
constexpr float kDieselKnock = 0.05f;
constexpr float kEvLevel = 1.0f;
constexpr float kOverrunLoad = 0.45f;
// Sous cette charge seulement, l'injection se coupe : une croisière à faible charge brûle encore son carburant.
constexpr float kFuelCutLoad = 0.15f;
// Quand on connaît l'accélérateur, c'est lui qui le dit.
constexpr float kLiftedThrottle = 0.03f;
constexpr float kOverrunMinIdleRatio = 1.35f;
constexpr float kOverrunDelayS = 0.02f;
constexpr float kOverrunTauS = 0.05f;
constexpr float kOverrunPressureDrop = 0.72f;
constexpr float kPopMinRpm = 1800.0f;
constexpr float kPopWindowS = 1.1f;
constexpr float kPopHeatTauS = 0.35f;
constexpr float kPopMinGapS = 0.09f;
// De vraies pétarades viennent souvent par rafales, de deux à quatre coups espacés de 40 à 60 ms : le tube encore chaud allume la charge suivante.
constexpr float kPopVolley = 0.45f;
constexpr int kPopVolleyMax = 3;
// Moins de premiers coups, pour autant de coups en tout.
constexpr float kPopFirstShare = 0.6f;
constexpr float kPopVolleyFromS = 0.042f;
constexpr float kPopVolleySpanS = 0.022f;
constexpr float kPopAttackS = 0.0005f;
// La force d'un coup suit la racine de son énergie : une poche ordinaire, 90 J ; ou la charge entière d'un cylindre que la cartographie laisse passer,
// papillon entrouvert, 1,2 kJ dans un demi-litre, et d'autant plus que le compresseur souffle encore.
constexpr float kPopLight = 0.55f;
constexpr float kPopStrong = 2.0f;
constexpr float kPopPush = 0.5f;
// Une flamme dans un tube est turbulente : elle avance comme l'agitation du gaz à la puissance 0,7 (Damköhler, Bradley). Le débit qu'elle pousse va avec elle, et
// la sortie en rayonne la variation : plus vive, elle compte deux fois, d'où 1,4. Le gaz d'un collecteur suit le piston : une poche claque plus fort à haut
// régime. Le niveau de `kPopPa` vaut à cette vitesse, 3000 tr/min sur une course de 90 mm. Sans cela, un coup gardait sa force quand le moteur entraîné monte de
// 10 à 20 dB : à 15 ou 20 dB au-dessus de lui à mi-régime, il s'y noyait près du rupteur, et une moto n'en laissait rien entendre.
constexpr float kFlameExponent = 1.4f;
constexpr float kFlamePistonMs = 9.0f;
constexpr float kPopBodyQ = 3.0f;
constexpr float kPopBodyHighQ = 1.5f;
constexpr float kPopBody = 0.35f;
constexpr float kPopBodyHigh = 0.6f;
constexpr float kPopBlast = 1.0f;
// Un claquement franc et large : trente-quatre pétarades enregistrées (sans doublon) ont leurs octaves de 500 Hz à 2 kHz à 5 à 8 dB sous le total, encore
// -13 dB à 4 kHz et -17 à 8 kHz, en dB(A) ; toutes s'éteignent ensemble, en 30 à 40 ms. Se règle sur la sortie complète : ce qui traverse la ligne
// (`kPopInPipe`) en ressort bien plus aigu qu'il n'y est entré, et une mesure du seul bus d'événements ne le voit pas.
constexpr float kPopSlopeHz = 380.0f;
constexpr float kPopOpenHz = 3.5f;
constexpr float kPopDecayShare = 0.75f;
constexpr float kPopInPipe = 0.3f;
constexpr float kPopInPipeHz = 1000.0f;
// L'anti-lag. Une chance par ouverture de soupape que ce qui arrive imbrûlé parte d'un coup, et la part de la chaleur qui part ainsi
// (supposés : l'écoute tranche). Le retard brûle surtout dans le cylindre ; un cylindre coupé envoie toute sa charge ; une flamme continue laisse peu de poches.
constexpr float kAntiLagBangRetard = 0.05f;
constexpr float kAntiLagSlugRetard = 0.15f;
constexpr float kAntiLagBangAir = 0.015f;
constexpr float kAntiLagSlugAir = 0.1f;
constexpr float kAntiLagBangCut = 0.45f;
constexpr float kAntiLagSlugCut = 1.0f;
// La force d'une détonation ordinaire, et son énergie (`POP_JOULES` à l'écran, ligne sport) : l'amplitude suit la racine de l'énergie.
constexpr float kAntiLagBangForce = 0.75f;
constexpr float kAntiLagPopJoules = 90.0f;
// La flamme au collecteur : du bruit de combustion, grave, qui traverse la ligne comme le reste du gaz.
constexpr float kAntiLagFlameHz = 380.0f;
constexpr float kAntiLagFlameInPipe = 0.5f;
// La came : voir « La came » dans docs/modele.md.
// La bascule d'une came à deux profils : une goupille de quelques grammes que l'huile pousse dans le culbuteur. Une goupille
// de 5 g à 1 m/s contre une soupape de 40 g à 0,5 m/s : moitié moins d'énergie que le tic du siège (supposés).
constexpr float kCamPinHz = 4500.0f;
constexpr float kCamPinQ = 1.6f;
constexpr float kCamPinDecayS = 0.0004f;
constexpr float kCamPinShare = 0.707f;
// Sous ce reste de pression, la combustion est ratée : la flamme ne s'est pas propagée.
constexpr float kCamMisfire = 0.05f;
// L'air au collecteur et la ligne, comme dans le calcul du remplissage (cam.cpp) : pression ambiante, contre-pression au nominal.
constexpr float kCamAmbientKpa = 101.325f;
constexpr float kCamBackKpa = 8.0f;
constexpr float kCamIdleLoad = 0.13f;
constexpr float kTurboSpoolS = 0.75f;
constexpr float kTurboFallS = 0.22f;
constexpr float kTurboHoldS = 2.5f;
constexpr float kTurbineUpS = 0.9f;
constexpr float kTurbineDownS = 1.5f;
constexpr float kTurboReleaseMinBoost = 0.3f;
constexpr float kTurboWhistle = 0.03f;
constexpr float kTurboAir = 0.05f;
constexpr float kTurboWastegate = 0.09f;
constexpr float kTurboRelease = 1.7f;
constexpr float kWastegateRattleHz = 31.0f;
constexpr float kReleaseAttack = 0.004f;
constexpr float kReleaseFollowS = 0.003f;
// Le jet souffle large, et le cornet de sortie de la soupape chante en quart d'onde : une note entre 500 et 900 Hz sur la plupart des vraies décharges, de
// 7 à 19 dB au-dessus de ses voisines. Un cornet de 10 cm pour un 2 L (supposé), dans un air à 50 °C.
constexpr float kReleaseQ = 0.45f;
constexpr float kReleaseHornM = 0.10f;
constexpr float kReleaseHornMs = 360.0f;
constexpr float kReleaseHornQ = 9.0f;
constexpr float kReleaseHorn = 0.2f;
constexpr float kWhistleLowShare = 0.3f;
// Le retour par la roue du compresseur fait bien plus de bruit que le même débit par une soupape.
constexpr float kBackflowLevel = 2.5f;
// La wastegate à l'air libre : la part du gaz suit la membrane, lissée d'un pas de réglage à l'autre. Sans modèle de turbo, la moitié à fond.
constexpr float kGateS = 0.004f;
constexpr float kGuessedGateShare = 0.5f;
constexpr float kFlutterLowHz = 10.0f;
constexpr float kFlutterSpanHz = 16.0f;

constexpr float kRoadSpeedRef = 40.0f;
// Les pneus du modèle à une dimension : la charge d'une roue motrice, et d'où à où ils se mettent à s'entendre, en part du glissement
// du sommet d'adhérence et en vitesse de glissement (m/s). En dessous, ce qu'ils frottent se perd dans le roulement.
constexpr float kRoadTyreN = 3500.0f;
constexpr float kRoadTyreFrom = 0.6f;
constexpr float kRoadTyreFull = 0.95f;
constexpr float kRoadTyreFromMs = 0.8f;
constexpr float kRoadTyreFullMs = 1.2f;
// Leurs rampes durent un contrôle : le même ici que dans tyre_sound.hpp.
static_assert(kControlSamples == TyreSound::kControlSamples);

// ── Niveaux absolus : ce que chaque source produit à 1 m, en pascals ──
// L'unité du gaz : une bouffée de 1 rejette environ une fois et demie le volume du cylindre, sur une durée de référence. Elle s'annule pour celles que
// calcule `ExhaustGas`, qui ont leur propre débit ; le grondement du collecteur s'y rapporte encore.
constexpr float kBlowVolume = 1.45f;
constexpr float kDieselFilter = 0.5f;
// La pression d'un monopôle à 1 m : ρ/(4π)·dQ/dt.
constexpr float kMonopoleAt1m = acoustics::kAirDensity / (4.0f * static_cast<float>(km::kPi));
constexpr float kIntakePa = 8.0f;
constexpr float kMechanicalPa = 8.0f;
// Une poche de 90 J qui brûle dans le tube pousse un quart de litre en une à deux millisecondes : de 20 à 80 Pa à 1 m d'une ligne directe, selon la
// raideur du front. Réglé sur dix-huit vraies retombées : les coups ordinaires y dépassent le bruit du moteur de 10 à 20 dB entre 1 et 8 kHz.
constexpr float kPopPa = 270.0f;
constexpr float kTurboPa = 8.0f;
constexpr float kStarterPa = 3.0f;
constexpr float kUnderfloorPa = 1.0f;
constexpr float kTyrePa = 4.7f;
constexpr float kWindPa = 1.8f;
// Le vent d'une carrosserie est grave : centré sur 1500 Hz, il soufflait comme un bruit blanc dès 130 km/h. À 500 Hz, l'habitacle retrouve,
// à 3,5 dB près de 500 Hz à 4 kHz, le spectre médian de sept vraies cabines (docs/modele.md, « Le souffle à haute vitesse »).
constexpr float kWindHz = 500.0f;
constexpr float kElectricPa = 0.4f;
// La loi d'Anderton donne des dB(A) : on passe en pascals, puis on retire le gain du bruit de bloc par rapport à 1 Pa.
constexpr float kBlockPa = 2e-5f * 8.0f;
constexpr float kBlockTopHz = 4500.0f;
// D'un cycle à l'autre, un cylindre frappe le bloc presque pareil : la même montée de pression, les mêmes jeux rattrapés au même angle. Ce bruit est
// donc fait de raies, 9 à 15 dB au-dessus de l'entre-deux dans de vrais compartiments (0,2 à 2,5 kHz, plein gaz). Tiré au hasard d'un bout à l'autre,
// il n'en gardait que 4 et soufflait derrière le moteur. Une part reste sans rythme : segments, pompes, accessoires (docs/modele.md).
constexpr float kStrikeShare = 0.85f;
constexpr float kStrikeS = 0.005f;
// Une montée arrondie : un coup sourd, pas un claquement.
constexpr float kStrikeRiseS = 0.0006f;
// Les cylindres se ressemblent en partie : dans ces mêmes compartiments, les rangs d'explosion dépassent les autres rangs du cycle de 4 dB sous 1 kHz et
// de 1,5 dB jusqu'à 2,5 kHz (médianes). Ce qui les distingue est leur chemin jusqu'aux parois : sous 400 Hz environ, le bloc bouge d'une
// pièce, et ils frappent tous pareil (supposé).
constexpr float kStrikeCommon = 0.08f;
constexpr float kStrikeOwnHz = 400.0f;
// Le coup ne tombe pas chaque fois au même instant : cette gigue efface les raies peu à peu vers les aigus.
constexpr float kStrikeJitterS = 0.00013f;
// Un cylindre entraîné sans combustion frappe encore : pistons, soupapes, chaîne.
constexpr float kMotoredStrike = 0.25f;
// Ce bruit perd ses aigus dès 1,8 kHz (calé sur les mêmes compartiments) ; le gain lui rend le niveau en dB(A) de la loi d'Anderton.
constexpr float kStruckTopHz = 1800.0f;
constexpr float kStruckGain = 1.32f;
constexpr float kTailPa = 1.0f;
// Le fond de souffle du silencieux au ralenti. Trois fois plus fort, il couvrait les bouffées d'une ligne silencieuse : à 2 kHz, une citadine n'était qu'à
// 7 dB sous le total, contre 19 sur vingt vrais ralentis (médiane, de 6 à 28).
constexpr float kTailFloorPa = 0.015f;
constexpr float kBodyShare = 0.3f;
constexpr float kInletPa = 6.0f;
constexpr float kStructurePa = 0.05f;

// ── Le carburateur : voir docs/modele.md ──
// Turbulence confinée, un dipôle sur les obstacles du conduit : W = K ρ A v⁶ / c³, soit un rendement acoustique de 2K M³ (Nelson et Morfey, 1981). K supposé.
constexpr float kCarbHissK = 1e-3f;
constexpr float kCarbSoundMs = 340.0f;
constexpr float kCarbVolumetric = 0.9f;
constexpr float kCarbStrouhal = 0.5f;
constexpr float kCarbQ = 0.9f;
// La boîte à air garde environ 12 dB de ce souffle sur un carburateur unique, un petit filtre plat 3 dB. Supposé.
constexpr float kCarbBoxedHiss = 0.25f;
constexpr float kCarbOpenHiss = 0.7f;
// Le niveau d'aspiration est calé sur une boîte à air : un corps par cylindre n'a que ses filtres plats. 6 dB supposés, en bas de ce que retire une boîte (de 10 à 20 dB).
constexpr float kCarbOpenInlet = 2.0f;
// Valeur efficace inverse d'un bruit uniforme dans [-1, 1[.
constexpr float kNoiseRmsInverse = 1.732f;
// Pied levé, le circuit de ralenti alimente encore : la détonation reste possible, sans décroître comme après une coupure.
constexpr float kCarbPopFloor = 0.4f;

// ── Du niveau réel à ce qui sort des haut-parleurs ──
// Le réel couvre de 40 à plus de 130 dB, un haut-parleur bien moins : une courbe de correspondance, comme pour
// une image, resserre l'écart sans inverser l'ordre. Niveau réel en dB(A) ; sortie en sonie, sous la pleine échelle à volume 1.
constexpr std::array<float, 9> kToneInDb{20.0f, 40.0f, 60.0f, 80.0f, 90.0f, 100.0f, 110.0f, 120.0f, 145.0f};
constexpr std::array<float, 9> kToneOutDb{-38.0f, -31.0f, -24.5f, -19.0f, -16.7f, -14.5f, -12.4f, -11.0f, -10.0f};
// La sonie d'une sortie (UIT-R BS.1770, sans son relief d'aigus) compte tout à partir de 40 Hz. Le dB(A) y oublierait les graves : pied léger, un
// moteur en est fait, et sortait aussi fort que plein gaz.
constexpr float kLoudnessHz = 38.0f;
constexpr float kLoudnessQ = 0.5f;
constexpr float kToneStartDb = 70.0f;
// Un moteur en a d'ordinaire 8 dB de plus que ses dB(A) : de quoi partir, et ce que suppose `toneGainOf`.
constexpr float kToneBassDb = 8.0f;
// Où s'accorde la sortie d'un jeu (`setPerspective`) : le niveau de la voiture à 1 m d'elle, moins cela, est ce qu'entend une caméra de poursuite. Calé sur les
// 26 préréglages : à 6 m derrière, le volume d'avant à 1 dB près en moyenne en roulant (de −10 à +5 selon le moteur), 4 de plus au ralenti.
constexpr float kNearDb = 14.0f;
// Le gain se pose en un quart de seconde quand le son monte : un coup de gaz enfle ensuite avec le régime, au lieu de rester au plafond. Il ne remonte
// qu'en deux secondes : au lever de pied, le son tombe de tout son écart, et les détonations en sortent.
constexpr float kToneAttackS = 0.25f;
// Quand on se déplace, c'est la tête qui change le niveau, pas le moteur : le gain suit plus vite.
constexpr float kToneMovingS = 0.04f;
// Vers une position toute prête, la tête va vite sans faire chanter le Doppler.
constexpr float kPresetSpeed = 6.0f;
constexpr float kToneReleaseS = 2.0f;
// Un coup n'est pas un moteur qui monte : le temps qu'il sonne, le gain ne se pose qu'en quatre secondes. Il le prenait pour un coup de gaz, et baissait le
// moteur et les coups suivants de 3 à 4 dB pendant deux secondes.
constexpr float kToneBangS = 4.0f;
constexpr float kBangHeardS = 0.25f;
constexpr float kOutFadeS = 0.008f;
// Une partition courte : le retard de la convolution ne doit pas décaler l'admission face au reste du moteur.
constexpr int kIntakePartition = 32;
// Niveau efficace le plus haut à volume 1, avec une crête de 4 en moyenne : sous le seuil du limiteur.
constexpr float kOutputRmsMax = 0.25f;

using dsp::Svf;
using dsp::kSineSize;
using dsp::sineTable;

/** Le gain linéaire qui mène des pascals à la sortie numérique, à volume 1 : pour un niveau en dB(A), et la sonie (dB) de ce même son. */
float toneGain(float heardDb, float loudDb) {
    float out = kToneOutDb[0];
    if (heardDb >= kToneInDb[kToneInDb.size() - 1]) {
        out = kToneOutDb[kToneOutDb.size() - 1];
    } else {
        for (std::size_t i = 1; i < kToneInDb.size(); ++i) {
            if (heardDb <= kToneInDb[i]) {
                const float t = km::max((heardDb - kToneInDb[i - 1]) / (kToneInDb[i] - kToneInDb[i - 1]), 0.0f);
                out = kToneOutDb[i - 1] + (kToneOutDb[i] - kToneOutDb[i - 1]) * t;
                break;
            }
        }
    }
    // Sans correspondance, 1 Pa vaudrait 94 dB : on lui retire la différence.
    return km::pow(10.0f, (out - (km::max(loudDb, kToneInDb[0]) - 94.0f)) / 20.0f);
}

/** Ce qui ramène à une valeur efficace de 1 le générateur lissé deux fois par `c` : il ne lui reste que c⁴(1 + a²)/(1 − a²)³ de sa variance, a = 1 − c. */
float smoothedRms(float c) {
    const float kept = (1.0f - c) * (1.0f - c), lost = 1.0f - kept;
    return kNoiseRmsInverse * km::sqrt(lost * lost * lost / (1.0f + kept)) / (c * c);
}

/** Le gaz d'une rangée, du collecteur à la sortie : son propre souffle et sa propre ligne. */
struct GasPath {
    float jitterFirst = 0.0f;
    float jitterState = 0.0f;
    std::array<float, 1024> jitterLine{};
    int jitterAt = 0;
    float flowMean = 0.0f;
    float front = 0.0f;       // l'onde qui sort du raidissement, sans le débit moyen
    WaveFront steep;
    float hiss = 0.0f, rushSpeed = 0.0f, rushFirst = 0.0f, rushSecond = 0.0f, rushLow = 0.0f;
    float swirl = 0.0f;       // le carré de la vitesse du gaz dans le tube, moyenné (m²/s²)
    dsp::Convolver line;
    Svf highPass, highPassSecond;
};

}  // namespace

struct EngineSound::State {
    float sr;
    /** Ce que chaque tirage d'un bruit continu garde à cette fréquence de calcul (`dsp::noiseShare`) : exactement 1, sauf à demi-cadence. */
    float noiseShare;
    /** Le retard moyen de la gigue, en échantillons (`kJitterDelay` à pleine cadence). */
    float jitterDelay;
    std::uint32_t rng;
    const dsp::SineTable& sine = sineTable();

    EngineProfile wanted;
    EngineProfile active;
    std::uint64_t wantedGeneration = 0;
    std::uint64_t activeGeneration = 0;
    /** Un moteur est monté ; et celui qu'on prépare d'avance, s'il y en a un (`prepare`). */
    bool mounted = false;
    bool preparing = false;
    std::uint64_t preparedFor = 0;
    int prepareWait = 0;
    ExhaustSpec spec{};

    // ── Contrôle (tous les kControlSamples) ──
    bool driven = false;
    float driveLoad = 0.0f;
    float driveThrottle = -1.0f;
    float driveBoost = 0.0f;
    bool driveCut = false;
    bool driveCrank = false;
    float chargeFill = 0.0f;
    std::uint32_t popCount = 0;
    float popLast = 0.0f;
    float popHeard = 0.0f;         // ce qui reste de temps à un coup pour sonner (s), pour le gain de sortie

    // ── Écoute et route ──
    Listener listener = Listener::Outside;
    bool presetPosition = true;
    bool stereo = false;
    acoustics::SoundField field;
    acoustics::CabinPath cabin;
    acoustics::LevelMeter meter;
    // Les sources de cet échantillon, en pascals à 1 m. Voir `Source` : tout ce qui s'entend passe par ici.
    std::array<float, kSources> stems{};
    float structure = 0.0f;
    bool cabinActive = false;
    bool cabinPending = false;
    CarAcoustics cabinCar;
    float cabinFade = 1.0f;
    float cabinCoef = 0.0f;
    float cabinLevel = 0.0f;
    float cabinStep = 0.0f;
    float toneDb = kToneStartDb;
    float toneLoudDb = kToneStartDb + kToneBassDb;
    Svf loudnessLeft, loudnessRight;
    float outputEnergy = 0.0f;
    float outputCoef = 0.0f;
    float outGain = 0.0f;
    float outGainStep = 0.0f;
    float roadSpeed = 0.0f, roadSlip = 0.0f, roadLevel = 0.0f;
    float tyreLevel = 0.0f, windLevel = 0.0f;
    /** Ce qu'on a choisi d'entendre de la route (`setRoadNoise`), et où l'on en est du fondu. */
    float windWanted = 1.0f, rollWanted = 1.0f, windMix = 1.0f, rollMix = 1.0f;
    /** Le mélange (`setMix`) : ce qu'on veut, où l'on en est, et le pas du fondu d'ici au prochain contrôle. */
    std::array<std::atomic<float>, kMixParts> mixWanted;
    std::array<float, kMixParts> mix{}, mixAt{}, mixStep{};
    bool mixMoves = false;
    /**
     * La perspective (`setPerspective`) : la part de l'effet de la place d'écoute qui reste dans la sortie. Le niveau de la voiture elle-même, à
     * 1 m d'elle, avant le mélange du joueur : `dry`, et son sonomètre. Rien n'en tourne à 0.
     */
    std::atomic<float> perspectiveWanted{0.0f};
    float perspective = 0.0f;
    float dry = 0.0f;
    acoustics::LevelMeter dryMeter;
    Svf dryLoudness;
    float dryEnergy = 0.0f;
    float dryDb = kToneStartDb + kNearDb;
    float dryLoudDb = kToneStartDb + kNearDb + kToneBassDb;
    std::uint32_t roadRng = 0x51A7E;
    Svf windBand, tyreBand, roadTone;
    // Les pneus du modèle à une dimension (`setRoad`) : la même synthèse que ceux du châssis (tyre_sound.hpp), sur les roues motrices,
    // pour leur frottement et leur cri seulement ; le roulement reste celui de la route. Rien ne tourne tant qu'ils ne glissent pas.
    std::array<TyreSound, kWheelSources> roadTyres{};
    bool roadTyresOn = false;
    float roadPeakSlip = 0.11f;
    // Ce que le roulement de la route garde quand les roues sont données : chacune fait alors le sien.
    float roadRolling = 1.0f;
    StarterSound starter;
    SuperchargerSound supercharger;
    bool superchargerDriven = false;
    SuperchargerDrive superchargerIn;
    GearboxSound gearbox;
    // Les sons du châssis (chassis_sound.hpp), chacun à sa roue : rien ne tourne tant que `setChassis` n'a pas été appelé.
    ChassisSound chassis;
    bool chassisOn = false;
    // Ce que les suspensions font entendre dans l'habitacle, déjà à la tête (Pa), pour cet échantillon.
    float chassisCabin = 0.0f;
    // L'injection directe : le tic des injecteurs et de la pompe, à son propre générateur. Rien ne tourne sans elle.
    InjectorSound injectors;
    bool direct = false;
    // La rampe commune et la recirculation changent la voix de la combustion : un écart en dB, selon la charge (lignes) et le
    // régime rapporté au régime maximal (colonnes), tiré du calcul à chaque changement de moteur.
    bool combustionTuned = false;
    std::array<float, 81> combustionDb{};
    float knockShare = 1.0f;
    GearboxSpec gearboxSpec{};
    bool gearboxKnown = false;
    float crankHush = 1.0f;
    float starterLevel = 0.0f;
    bool wasCranking = false;

    int controlLeft = 0;
    float controlDt;
    float rpm = 0.0f;
    float rpmInput = 0.0f;
    float slowRpm = 0.0f;
    float load = kLoadCruise;
    float rpmFrac = 0.0f;
    float phaseInc = 0.0f;
    float gain = 0.0f;
    float gainStep = 0.0f;
    float eventGain = 0.0f;
    float eventGainStep = 0.0f;
    float overrun = 0.0f;
    float overrunSeconds = 0.0f;
    float wobble = 0.0f;
    float openPressure = 0.0f;
    float bodyGain = 1.0f;
    float hashLevel = 0.0f;
    float hashTop = 0.0f, intakeTop = 0.0f, noiseTopCoef = 0.0f;
    // Sous le capot, le bloc garde tous ses aigus, quelle que soit la charge.
    float noiseOpen = 0.0f;

    // ── Cylindres ──
    float phase = 0.0f;
    /**
     * Pendant le passage d'un calcul à l'autre (`setDetail`), celui qui ne s'entend pas encore cale son vilebrequin sur l'autre, `leadS` plus loin : ce qu'il
     * sort plus tard. Nul le reste du temps.
     */
    const State* leader = nullptr;
    float leadS = 0.0f;
    float leadStep = 0.0f;
    int cylinders = 0;
    std::array<float, kMaxCylinders> pressure{};
    std::array<float, kMaxCylinders> timing{};
    std::array<float, kMaxCylinders> nextTiming{};
    std::array<bool, kMaxCylinders> exhaustOpen{};
    std::array<bool, kMaxCylinders> intakeOpen{};
    // Les cylindres, ou les rotors : ce qu'un tour ramène à la même place. Deux explosions du cycle passent par chacun d'un rotatif et d'un deux-temps.
    int pieces = 0;
    // Tout le gaz, du cylindre à l'entrée de la ligne.
    ExhaustGas exhaustGas;
    float gasUnit = 1.0f;          // m³/s pour une bouffée de 1
    float chargeAir = 0.0f;        // la charge enfermée (bar), et ce qu'une combustion de 1 y ajoute
    float chargeBurn = 0.0f;
    float frontPerFlow = 0.0f;     // l'avance d'un front dans la ligne (échantillons, par unité de débit de la source)
    float pipeM = 0.05f;
    float rushFollow = 0.0f, rushTop = 0.0f, rushNorm = 0.0f, rushSeat = 0.0f, rushFade = 1.0f, swirlFollow = 0.0f;
    float rushPerFlow = 100.0f;
    // Par cylindre, ou par chambre sur un rotatif : c'est elle qui garde les gaz résiduels d'un cycle au suivant.
    std::array<float, 3 * kMaxCylinders / 2> burnMemory{};
    // Le calage de ce moteur : soupapes, ou lumières sur un rotatif.
    float evo = kEvo, evc = kEvc, ivo = kIvo, ivc = kIvc;
    float idleSpread = kPistonIdleSpread;
    float coastLit = kCoastLit;                   // pied levé, la part des cycles qui prennent encore
    float acyclismDepth = kPistonAcyclism;
    // Sur un rotatif, la face qui passe sur chaque rotor.
    std::array<int, kMaxCylinders> rotorFace{};
    float jetShape = 1.0f;
    float gasNoisePitch = 1.0f;
    float cutGate = 1.0f;
    float idleShake = 0.0f;
    float flowMeanCoef = 0.0f;
    float jitterCoef = 0.0f;
    float jitterSamples = 0.0f, jitterNow = 0.0f;
    // La seconde rangée tire d'un autre générateur : la suite des tirages de la première ne change pas.
    std::uint32_t bankRng = 0x3C6EF35F;
    // Les bruits ajoutés depuis tirent de leur propre générateur : toute la suite du moteur reste la même.
    std::uint32_t addedRng = 0x1B873593;
    std::array<GasPath, 2> gas;
    float crossover = 0.0f;
    bool twoPaths = false;
    float linePressure = 0.0f;
    /**
     * L'air du jour, rapporté à l'air de référence : σ = ρ/ρ₀ et √θ. Toute source rayonne dans cet air : un débit en ρ·Q̇/4πr,
     * une paroi en ρc·v. À même température les deux valent σ, et d'une température du réglage à l'autre ils ne diffèrent que de
     * √θ, 0,4 dB au plus : un seul facteur σ sur toutes les sources à 1 m (`stems`). Exactement 1 dans l'air de référence.
     */
    float airDensity = 1.0f;
    float airSound = 1.0f;
    float exhaustLaw = 1.0f;
    float lineGain = 1.0f;
    bool wasCut = false;
    float boostPitch = 1.0f;
    float boostLevel = 1.0f;
    float popBus = 0.0f;
    float turboBus = 0.0f;

    // ── Échappement ──
    ExhaustLine line;
    // Le trajet de l'admission, quand on a quitté le filtre d'origine : le rapport des deux, en plus de ce qui est calibré.
    IntakePath intakePath;
    dsp::Convolver intakeResponse;
    bool otherFilter = false;
    Source intakeOut = Source::Intake;
    Svf turbulence, rumble;

    // ── Admission et mécanique ──
    Svf intakeBand, hashBand, valveBand, valveBandHigh;
    Svf inletTone, blockBand, blockBody, tailBand, jetLow, jetLower;
    float inletLast = 0.0f;
    float inletLevel = 0.0f;
    // Le carburateur : son générateur à lui, pour ne décaler aucun tirage du reste du son.
    std::uint32_t carbRng = 0x7A3D9C15;
    bool carbActive = false;
    bool carbMulti = false;
    bool carbOpensBox = false;
    float carbCrestShare = 1.0f;
    bool carbTuned = false;
    Svf carbBand;
    float carbTop = 0.0f;
    float carbArea = 1e-3f;
    float carbPa = 0.0f;
    float carbLobeMean = 0.25f;
    float carbSpeed = 0.0f;
    float carbNorm = 1.0f;
    float blockEnv = 0.0f;
    float blockTop = 0.0f;
    float blockTopCoef = 0.0f;
    float struckTopCoef = 0.0f;
    float blockDecay = 0.0f;
    /** Les coups que reçoit le bloc : chaque cylindre rejoue sa propre suite, toujours la même, depuis son explosion. */
    std::array<std::uint32_t, kMaxCylinders> strikeRng{};
    std::array<std::uint32_t, kMaxCylinders> strikeSharedRng{};
    std::array<float, kMaxCylinders> strikeRise{};
    std::array<float, kMaxCylinders> strikeEnv{};
    std::array<int, kMaxCylinders> strikeWait{};
    float strikeGain = 0.0f;
    float blockSteady = 2.2f;
    float strikeBeat = 0.0f;
    float strikeRest = 1.0f;
    float strikeLow = 0.0f;
    float strikeSharedLow = 0.0f;
    float strikeLowCoef = 0.0f;
    float strikeRiseStep = 0.0f;
    float blockLevel = 0.0f;
    float tailLevel = 0.0f;
    float tailTop = 0.0f;
    float popTop = 0.0f;
    float tailTopCoef = 0.0f;
    float popTopCoef = 0.0f;
    float popInPipeCoef = 0.0f;
    float bodyDamp = 0.0f;
    float bodyShare = kBodyShare;
    float bodyDampCoef = 0.0f;
    float jetMean = 0.0f;       // vitesse moyenne du gaz en sortie (m/s)
    float jetDensity = 0.7f;
    float outletArea = 0.002f;
    std::array<float, 2> jetFlow{};
    float jetLeak = 0.0f;
    float valveEnv = 0.0f;
    float valveRise = 1.0f;
    float valveDecay;
    // Le simple arbre : le culbuteur a son propre générateur, et ne décale jamais les tirages du moteur.
    bool sohc = false;
    float seatLevel = 1.0f;
    float rockerEnv = 0.0f;
    float rockerRise = 1.0f;
    float rockerDecay = 0.0f;
    float rockerTop = 0.0f;
    float rockerLevel = 0.0f;
    std::uint32_t rockerRng = 0x51ED270Bu;
    Svf rockerBand;
    // Les culbuteurs et l'affolement (voir `ValvetrainSound`) : leurs générateurs à eux, et rien ne tourne sans leur cause.
    ValvetrainSound valvetrainSound;
    bool pushrods = false;
    float pushrodTick = 0.0f;
    // Au-delà de l'affolement : la charge perdue en moyenne, la vitesse d'arrivée au siège sur celle de la rampe, le premier rebond.
    float floatLost = 0.0f;
    float floatLanding = 0.0f;
    float floatBounceS = 0.0f;
    int clatterLeft = 0;
    Svf knockBand;
    float knockEnv = 0.0f;
    float knockDecay;

    // ── Sortie ──
    Svf tone;
    float limiterPeak = 0.0f;
    float limiterGain = 1.0f;
    float limiterRelease;
    float limiterAttack;
    float limiterRecover;

    // ── Turbo ──
    float boost = 0.0f;
    float turbine = 0.0f;
    // Le vrai turbo, quand le modèle le donne. Son bruit a son propre tirage : la soupape qui s'ouvre ne décale pas le reste du son.
    bool turboDriven = false;
    TurboDrive turboIn;
    std::uint32_t turboRng = 0x9E3779B9;
    float releaseGoal = 0.0f;
    float releaseCoef = 0.0f;
    float whistleFlow = 0.0f;
    Svf whistleLow;
    float wastegate = 0.0f;
    float releaseEnv = 0.0f;
    float releaseRise = 0.0f;
    float flutterPhase = 0.0f;
    float dumpDecay;
    float flutterDecay;
    Svf whistleBand, airBand, wastegateBand, releaseBand, releaseHorn;
    // Le second arbre d'un biturbo : ses filtres et son tirage à lui. Rien ne s'exécute sans `setTurboB`.
    bool turboDrivenB = false;
    TurboDrive turboInB;
    std::uint32_t turboRngB = 0x7F4A7C15;
    float turbineB = 0.0f;
    float whistleFlowB = 0.0f;
    float wastegateB = 0.0f;
    Svf whistleBandB, whistleLowB, wastegateBandB;

    // ── Détonations ──
    float popEnv = 0.0f;
    float popDecay = 0.0f;
    float popAttack = 1.0f;
    float popInPipe = 0.0f;
    float popInPipeLow = 0.0f;
    float popHeat = 0.0f;
    float popCooldown = 0.0f;
    // Les rafales tirent de leur propre générateur.
    std::uint32_t popRng = 0x7F4A7C15;
    float volleyWait = 0.0f;
    float volleyForce = 0.0f;
    int volleyLeft = 0;
    bool poppedThisLift = false;
    Svf popBlast, popBody, popBodyHigh;

    // ── La came : rien de tout cela ne tourne sur la came d'origine, et ses tirages sont à part ──
    bool camTuned = false;
    CamDrive camIn;
    bool camHigh = false;
    float camPhaser = 0.0f;
    float camCovExcess = 0.0f;
    // L'écart de vitesse que laissent les combustions irrégulières, que le régulateur de ralenti efface peu à peu.
    float camLope = 0.0f;
    float camLopeDecay = 1.0f;
    std::uint32_t camRng = 0x2545F491u;
    // La bascule de profil : chaque cylindre verrouille son culbuteur sur son cercle de base, à son propre tirage.
    std::uint32_t camPinRng = 0x68E31DA5u;
    std::array<bool, kMaxCylinders> camPinPending{};
    float camPinEnv = 0.0f;
    float camPinRise = 1.0f;
    float camPinDecay = 0.0f;
    Svf camPinBand;
    // ── Deux temps : rien de tout cela ne tourne sur un quatre-temps, et ses ratés tirent de leur propre générateur ──
    bool twoStroke = false;
    std::uint32_t twoStrokeRng = 0x2545F491u;
    // La pureté de la charge que chaque cylindre vient d'enfermer : c'est elle qui décide s'il allume.
    std::array<float, kMaxCylinders> purity{};
    // Le balayage de ce régime et de cette charge, et la pureté sur laquelle `firingGain` a été compté.
    float scavengingNow = 1.0f;
    float purityRated = 1.0f;
    std::uint32_t misfireCount = 0;
    std::uint32_t twoStrokeEvents = 0;

    // ── Anti-lag : rien de tout cela ne tourne sans lui, et son tirage est à part ──
    bool antiLagOn = false;
    std::uint32_t antiLagRng = 0x85EBCA6B;
    std::uint32_t antiLagEvent = 0;
    float antiLagFlame = 0.0f;
    Svf antiLagFlameBand;

    // ── Le cliquetis : rien de tout cela ne tourne tant que le modèle ne le dit pas possible, et son tirage est à part ──
    KnockSound knock;
    SurgeSound surge;
    // ── La wastegate à l'air libre : son tube, et la part du gaz de chaque rangée qui contourne la turbine ──
    OpenGate openGate;
    bool gateOpens = false;
    float gateGoal[2] = {0.0f, 0.0f};
    float gateShare[2] = {0.0f, 0.0f};
    float gateCoef = 0.001f;
    bool knockOn = false;
    KnockDrive knockIn;
    // ── Le lancement d'un moteur froid : rien de tout cela ne tourne moteur chaud, et ses explosions tirent de leur propre générateur ──
    StartDrive startIn;
    bool startOn = false;
    std::uint32_t startRng = 0x9E3779B9u;
    float startRandom() {
        std::uint32_t x = startRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        startRng = x;
        return static_cast<float>(x) * 2.3283064e-10f;
    }
    // ── Le calculateur : rien de tout cela ne tourne quand il n'agit pas, et son tirage est à part ──
    EcuDrive ecuIn;
    bool ecuOn = false;
    std::uint32_t ecuRng = 0x27D4EB2F;
    float ecuFiring = 0.0f;

    /** `mount` : avec un moteur de départ. Sans lui, il attend celui de l'autre calcul de cette voiture (`follow`). */
    State(int sampleRate, std::int32_t seed, bool mount = true)
        : sr(static_cast<float>(sampleRate)),
          noiseShare(dsp::noiseShare(static_cast<float>(sampleRate))),
          jitterDelay(static_cast<float>(dsp::sameTime(kJitterDelay, static_cast<float>(sampleRate)))),
          rng(seed == 0 ? 1u : static_cast<std::uint32_t>(seed)),
          field(static_cast<float>(sampleRate)),
          cabin(static_cast<float>(sampleRate)),
          starter(static_cast<float>(sampleRate)),
          supercharger(static_cast<float>(sampleRate)),
          gearbox(static_cast<float>(sampleRate)),
          chassis(static_cast<float>(sampleRate)),
          injectors(static_cast<float>(sampleRate)),
          controlDt(static_cast<float>(kControlSamples) / static_cast<float>(sampleRate)),
          exhaustGas(static_cast<float>(sampleRate)),
          line(static_cast<float>(sampleRate)),
          intakePath(static_cast<float>(sampleRate)),
          valvetrainSound(static_cast<float>(sampleRate)),
          knock(static_cast<float>(sampleRate)),
          surge(static_cast<float>(sampleRate)),
          openGate(static_cast<float>(sampleRate)) {
        for (std::size_t k = 0; k < mix.size(); ++k) {
            mixWanted[k].store(1.0f, std::memory_order_relaxed);
            mix[k] = mixAt[k] = 1.0f;
        }
        gateCoef = 1.0f - km::exp(-1.0f / (kGateS * sr));
        intakeResponse.init(dsp::sameTime(kIntakePartition, sr), IntakePath::kLength / kIntakePartition);
        valveDecay = km::exp(-1.0f / (0.0009f * sr));
        blockDecay = km::exp(-1.0f / (kStrikeS * sr));
        strikeRiseStep = 1.0f / (kStrikeRiseS * sr);
        strikeLowCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kStrikeOwnHz / sr);
        blockTopCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kBlockTopHz / sr);
        struckTopCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kStruckTopHz / sr);
        jetLeak = km::exp(-2.0f * static_cast<float>(km::kPi) * 4.0f / sr);
        inletTone.set(220.0f, 1.3f, sr);
        blockBand.set(900.0f, 0.45f, sr);
        blockBody.set(350.0f, 1.0f, sr);
        tailBand.set(kTailHz, 0.5f, sr);
        tailTopCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * 2000.0f / sr);
        popTopCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kPopSlopeHz / sr);
        popInPipeCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kPopInPipeHz / sr);
        bodyDampCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * 1800.0f / sr);
        jetLow.set(300.0f, 0.7f, sr);
        jetLower.set(300.0f, 0.7f, sr);
        knockDecay = km::exp(-1.0f / (0.012f * sr));
        limiterRelease = km::exp(-1.0f / (0.12f * sr));
        limiterAttack = 1.0f - km::exp(-1.0f / (0.0005f * sr));
        limiterRecover = 1.0f - km::exp(-1.0f / (0.08f * sr));
        dumpDecay = km::exp(-1.0f / (0.2f * sr));
        flutterDecay = km::exp(-1.0f / (0.42f * sr));

        meter.init(sr);
        cabinCoef = 1.0f - km::exp(-controlDt / kOutFadeS);
        outputCoef = 1.0f - km::exp(-1.0f / (0.06f * sr));
        loudnessLeft.set(kLoudnessHz, kLoudnessQ, sr);
        loudnessRight.set(kLoudnessHz, kLoudnessQ, sr);
        dryLoudness.set(kLoudnessHz, kLoudnessQ, sr);
        dryMeter.init(sr);
        gasNoisePitch = 1.0f;
        for (GasPath& path : gas) {
            path.line.init(dsp::sameTime(128, sr), ExhaustLine::kImpulseLength / 128);
            path.highPass.set(85.0f, 0.707f, sr);
            // Un petit tube rayonne mal les très basses fréquences : deux étages, soit 24 dB par octave.
            path.highPassSecond.set(85.0f, 0.707f, sr);
        }
        jitterCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kJitterHz / sr);
        jitterSamples = kSampleJitterS * sr * smoothedRms(jitterCoef) / kNoiseRmsInverse;
        noiseTopCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kNoiseTopHz / sr);
        flowMeanCoef = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * 10.0f / sr);
        for (GasPath& path : gas) path.steep = WaveFront(sr, kFrontAheadS, kFrontBehindS);
        rushFollow = 1.0f - km::exp(-1.0f / (kRushS * sr));
        rushTop = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kRushTopHz / sr);
        rushNorm = smoothedRms(rushTop);
        rushSeat = 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * kRushSeatHz / sr);
        swirlFollow = 1.0f - km::exp(-1.0f / (kSwirlS * sr));
        turbulence.set(900.0f, 0.6f, sr);
        rumble.set(130.0f, 0.7f, sr);
        intakeBand.set(850.0f, 0.55f, sr);
        hashBand.set(5200.0f, 0.5f, sr);
        valveBand.set(3600.0f, 1.1f, sr);
        valveBandHigh.set(7400.0f, 1.4f, sr);
        knockBand.set(1000.0f, 0.5f, sr);
        antiLagFlameBand.set(kAntiLagFlameHz, 0.7f, sr);
        whistleBand.set(1900.0f, 16.0f, sr);
        whistleLow.set(1000.0f, 16.0f, sr);
        whistleBandB.set(1900.0f, 16.0f, sr);
        whistleLowB.set(1000.0f, 16.0f, sr);
        wastegateBandB.set(5200.0f, 1.0f, sr);
        releaseCoef = 1.0f - km::exp(-1.0f / (kReleaseFollowS * sr));
        airBand.set(3200.0f, 0.7f, sr);
        wastegateBand.set(5200.0f, 1.0f, sr);
        releaseBand.set(2600.0f, 0.8f, sr);
        windBand.set(kWindHz, 0.5f, sr);
        roadTone.set(2200.0f, 0.707f, sr);
        tyreBand.set(900.0f, 0.7f, sr);
        for (int k = 0; k < kWheelSources; ++k) {
            roadTyres[static_cast<std::size_t>(k)].init(sr, 0x9E3779B9u * static_cast<std::uint32_t>(k + 1), TyreSound::kWheelNote[static_cast<std::size_t>(k)]);
        }
        roadPeakSlip = static_cast<float>(tyrePeakSlip());

        if (!mount) return;
        // Moteur de départ tant qu'aucun n'a été choisi.
        EngineConfig start;
        start.boreMm = 86;
        start.redlineRpm = 7200;
        start.exhaust = Exhaust::Sport;
        start.pops = PopLevel::Light;
        wanted = start.toProfile();
        applyProfile(wanted);
    }

    /** Dans [-1, 1[. */
    float random() {
        std::uint32_t x = rng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    /** Sinus d'une phase exprimée en tours, par table interpolée. */
    float sinFast(float turns) const {
        const float position = (turns - km::floor(turns)) * static_cast<float>(kSineSize);
        const int index = static_cast<int>(position);
        const float t = position - static_cast<float>(index);
        return sine[index] + (sine[index + 1] - sine[index]) * t;
    }

    float smoothing(float tauSeconds) const { return 1.0f - km::exp(-controlDt / tauSeconds); }

    float twoStrokeRandom() {
        std::uint32_t x = twoStrokeRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        twoStrokeRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    /**
     * Le balayage de ce régime et de cette charge : le cycle intégré donne la pureté à pleine charge (`purity`) ; le papillon ne laisse
     * passer que `load` du débit, et le modèle de Benson et Brandham dit ce que cela change. Même calcul que `twoStrokePartLoad`.
     */
    void updateTwoStroke() {
        const EngineProfile& a = active;
        const float at = km::coerceIn((rpm / a.redlineRpm - 0.1f) / 1.1f, 0.0f, 1.0f) * static_cast<float>(kTwoStrokePoints - 1);
        const int low = std::min(static_cast<int>(at), kTwoStrokePoints - 2);
        const float share = at - static_cast<float>(low);
        const float delivery = a.delivery[static_cast<std::size_t>(low)] + (a.delivery[static_cast<std::size_t>(low + 1)] - a.delivery[static_cast<std::size_t>(low)]) * share;
        const float pure = a.purity[static_cast<std::size_t>(low)] + (a.purity[static_cast<std::size_t>(low + 1)] - a.purity[static_cast<std::size_t>(low)]) * share;
        // Pied levé, le papillon sur sa butée laisse passer le même filet qu'au ralenti, sonique : autant par seconde, donc moins par tour. Sans coupure
        // d'injection, le mélange qui s'amasse finit par prendre, de loin en loin.
        const float leak = a.overrunFuel > 0.0f ? kTwoStrokeIdleAir * a.idleRpm / km::max(rpm, a.idleRpm) : 0.0f;
        const float fill = km::max(km::coerceIn(load, 0.0f, 1.0f), leak);
        const float full = static_cast<float>(scavengingEfficiency(delivery, a.scavengeDisplacement, a.scavengeShortCircuit));
        const float part = static_cast<float>(scavengingEfficiency(delivery * fill, a.scavengeDisplacement, a.scavengeShortCircuit));
        scavengingNow = full > 0.0f ? km::coerceIn(pure * part / full, 0.0f, 1.0f) : 0.0f;
        exhaustGas.setDelivery(delivery * fill);
    }

    /** Mêmes pièces, autres dimensions : le changement s'entend sans rien interrompre. */
    static bool sameParts(const EngineProfile& a, const EngineProfile& b) {
        return a.rotary == b.rotary && a.twoStroke == b.twoStroke && a.chamber == b.chamber && a.portEvo == b.portEvo && a.portTo == b.portTo && a.portIo == b.portIo && a.firingCount == b.firingCount && a.firing == b.firing && a.firingGain == b.firingGain && a.headerM == b.headerM &&
               a.exhaust == b.exhaust && a.exhaustScale == b.exhaustScale && a.diesel == b.diesel && a.turbo == b.turbo &&
               a.electric == b.electric && a.supercharged == b.supercharged && a.routing == b.routing && a.bank == b.bank && a.twoBanks == b.twoBanks && a.turbines == b.turbines && a.turbineEntries == b.turbineEntries && sameShell(a.car, b.car) &&
               a.airFilter == b.airFilter && (a.airFilter == AirFilter::Stock || (a.boreM == b.boreM && a.strokeM == b.strokeM && a.cylinders == b.cylinders && a.stackM == b.stackM)) && a.camshaft == b.camshaft &&
               a.fuelSystem == b.fuelSystem && a.filterResistance == b.filterResistance && a.mufflerSize == b.mufflerSize;
    }

    /** La même caisse aux mêmes endroits : seule l'isolation change, et l'habitacle se recalcule sans couper le moteur. */
    static bool sameShell(const CarAcoustics& a, const CarAcoustics& b) {
        CarAcoustics other = b;
        other.insulation = a.insulation;
        other.windowsOpen = a.windowsOpen;
        return a == other;
    }

    /**
     * Le simple arbre : une soupape d'échappement au lieu de deux, donc une section plus petite pour vider le même volume.
     * Le double arbre est le modèle d'origine : il ne passe par rien de ce qui suit, sauf les réglages d'origine des filtres.
     */
    void applyValves(const EngineProfile& p) {
        // `sohc` : deux soupapes, sous un simple arbre ou des culbuteurs. Les culbuteurs ont en plus leurs poussoirs.
        sohc = twoValves(p.camshaft) && !p.electric;
        pushrods = p.camshaft == Camshaft::Ohv && !p.electric;
        if (!sohc) {
            valveBand.set(3600.0f, 1.1f, sr);
            valveBandHigh.set(7400.0f, 1.4f, sr);
            valvetrainSound.setup(p.valves, 3600.0f, 7400.0f);
            return;
        }
        const double boreMm = static_cast<double>(p.boreM) * 1000.0;
        const ValveTrainGeometry two = valveTrainOf(Camshaft::Sohc, boreMm);
        const ValveTrainGeometry four = valveTrainOf(Camshaft::Dohc, boreMm);
        // Le siège résonne plus bas sous une tête plus grande (raideur en d, masse en d³), et chaque fermeture
        // ne frappe qu'une tête : à masse totale presque égale, l'énergie du choc reste la même.
        const float deeper = static_cast<float>(four.intakeMm / two.intakeMm);
        valveBand.set(3600.0f * deeper, 1.1f, sr);
        valveBandHigh.set(7400.0f * deeper, 1.4f, sr);
        const double massTwo = two.intakeMm * two.intakeMm * two.intakeMm;
        const double massFour = 2.0 * four.intakeMm * four.intakeMm * four.intakeMm;
        seatLevel = km::sqrt(static_cast<float>(massTwo / massFour));
        rockerBand.set(kRockerHz, kRockerQ, sr);
        rockerDecay = km::exp(-1.0f / (kRockerDecayS * sr));
        valvetrainSound.setup(p.valves, 3600.0f * deeper, 7400.0f * deeper);
        pushrodTick = pushrods ? static_cast<float>(p.valves.pushrodTick) : 0.0f;
    }

    /** Ce qui découle des dimensions du moteur, recalculé sans toucher aux ondes en cours. */
    void applyDimensions(const EngineProfile& p) {
        // L'unité du gaz (`gasUnit`) : une durée de référence, qui croît avec la course, ou celle des lumières. La vraie durée d'une bouffée, sa force et
        // sa forme sortent d'`ExhaustGas`.
        const float blowdownS = km::coerceAtLeast(p.rotary || p.twoStroke ? p.blowdownS : 0.002f * km::sqrt(p.strokeM / 0.09f), 0.0005f);
        applyValves(p);
        const float volume = p.boreM * p.boreM * p.strokeM * static_cast<float>(p.cylinders);
        const float sizeScale = km::pow(km::coerceIn(4.0f * kReferenceCylinder / km::max(volume, 1e-6f), 0.2f, 4.0f), 0.27f);
        const float cylinder = km::max(p.boreM * p.boreM * p.strokeM, 1e-6f);
        // Ce que vaut une bouffée de 1, en pascals à 1 m : le volume rejeté, sur sa durée.
        linePressure = kBlowVolume * 0.7854f * cylinder / blowdownS * kMonopoleAt1m;
        airDensity = p.car.air.densityRatio;
        airSound = p.car.air.soundSpeedRatio;
        jetShape = km::sqrt(km::coerceIn(kReferenceCylinder / cylinder, 0.15f, 3.0f));
        turbulence.set(km::coerceIn(900.0f * jetShape, 350.0f, 1800.0f), 0.6f, sr);
        popBlast.set(km::min(spec.popCutoffHz * kPopOpenHz, sr * 0.3f), 0.7f, sr);
        popBody.set(p.popBodyHz, kPopBodyQ, sr);
        const float litres = 785.4f * p.boreM * p.boreM * p.strokeM * static_cast<float>(p.cylinders);
        releaseHorn.set(kReleaseHornMs / (4.0f * kReleaseHornM * km::pow(km::max(litres, 0.3f) / 2.0f, 1.0f / 3.0f)), kReleaseHornQ, sr);
        popBodyHigh.set(p.popBodyHz * 2.3f, kPopBodyHighQ, sr);
        starter.setup(p.starter, sizeScale);
        // Plus de pression, turbine plus rapide : un sifflement plus aigu et plus fort.
        const float bar = km::sqrt(km::max(p.boostBar, 0.1f));
        boostPitch = km::coerceIn(bar, 0.7f, 1.6f);
        boostLevel = km::coerceIn(bar, 0.6f, 1.8f);
        if (p.supercharged) supercharger.setup(p);
        carbActive = !p.electric && p.fuelSystem != FuelSystem::Injection;
        carbMulti = carbActive && p.fuelSystem == FuelSystem::MultiCarb;
        // Des cônes ou des cornets ont déjà retiré la boîte, et leur réponse le compte : elle ne se retire pas deux fois.
        carbOpensBox = carbMulti && !airFilterSpec(p.airFilter).underBonnet;
        if (carbActive) applyCarburetor(p);
        if (carbTuned && !carbMulti) {
            inletTone.set(220.0f, 1.3f, sr);
            carbTuned = false;
        }
        knock.setup(p);
        surge.setOpen(p.airFilter == AirFilter::Cone || p.airFilter == AirFilter::Stacks);
        gateOpens = p.openWastegate && !p.electric;
        if (gateOpens) openGate.setProfile(p);
        else gateShare[0] = gateShare[1] = gateGoal[0] = gateGoal[1] = 0.0f;
        direct = p.directInjection && !p.electric;
        if (direct) injectors.setup(p);
        combustionTuned = (p.commonRail || p.egr) && !p.electric;
        knockShare = 1.0f;
        if (combustionTuned) applyCombustionNoise(p);
        applyCamProfile(p);
        gasUnit = linePressure / kMonopoleAt1m;
        if (!p.electric) {
            exhaustGas.setProfile(p);
            if (!camTuned && !p.rotary && !p.twoStroke) exhaustGas.setTiming(evo, evc);
            pipeM = static_cast<float>(exhaustPipeM(p, p.twoBanks ? 2 : 1));
            const float frontPerBar = ExhaustGas::kSteepening / ExhaustGas::kLineBar * kFrontRun * static_cast<float>(plainRunM(p.exhaust, p.exhaustScale)) / kSoundHotMS * sr;
            frontPerFlow = frontPerBar * exhaustGas.linePressure(gasUnit);
        }
    }

    /** La table du bruit de combustion : 81 points, une fois par moteur, jamais pour chaque échantillon. */
    void applyCombustionNoise(const EngineProfile& p) {
        CombustionNoiseEngine engine;
        engine.diesel = p.diesel;
        engine.commonRail = p.commonRail;
        engine.egr = p.egr;
        engine.charged = p.turbo || p.supercharged;
        engine.cylinderM3 = 0.7854 * static_cast<double>(p.boreM) * p.boreM * p.strokeM;
        engine.strokeM = static_cast<double>(p.strokeM);
        engine.redlineRpm = static_cast<double>(p.redlineRpm);
        engine.boostBar = static_cast<double>(p.boostBar);
        for (int row = 0; row < 9; ++row) {
            for (int column = 0; column < 9; ++column) {
                const double rpm = std::max(column / 8.0 * engine.redlineRpm, static_cast<double>(p.idleRpm));
                combustionDb[static_cast<std::size_t>(row * 9 + column)] = static_cast<float>(combustionNoiseDb(engine, row / 8.0, rpm));
            }
        }
    }

    /** L'écart du bruit de combustion à cette charge et à ce régime (dB) : la table, interpolée. */
    float combustionOffsetDb(const EngineProfile& p, float rpmNow) const {
        const float x = km::coerceIn(load, 0.0f, 1.0f) * 8.0f;
        const float y = km::coerceIn(rpmNow / km::max(p.redlineRpm, 1.0f), 0.0f, 1.0f) * 8.0f;
        const int row = km::min(static_cast<int>(x), 7);
        const int column = km::min(static_cast<int>(y), 7);
        const float fx = x - static_cast<float>(row);
        const float fy = y - static_cast<float>(column);
        const auto at = [this](int r, int c) { return combustionDb[static_cast<std::size_t>(r * 9 + c)]; };
        const float low = at(row, column) + (at(row, column + 1) - at(row, column)) * fy;
        const float high = at(row + 1, column) + (at(row + 1, column + 1) - at(row + 1, column)) * fy;
        return low + (high - low) * fx;
    }

    /**
     * La came : son calage, sa bouffée, la dispersion de ses combustions. Sur la came d'origine, le calage d'origine, tel
     * quel : rien d'autre ne change.
     */
    void applyCamProfile(const EngineProfile& p) {
        // Un deux-temps n'a pas de came : ses lumières ont leur propre calage (`portEvo`…), que rien ici ne doit remplacer.
        camTuned = p.camTuned && !p.electric && !p.rotary && !p.twoStroke;
        if (!camTuned) {
            if (!p.rotary && !p.twoStroke) {
                evo = kEvo;
                evc = kEvc;
                ivo = kIvo;
                ivc = kIvc;
            }
            return;
        }
        camHigh = p.camTwoStep && camIn.high;
        camPhaser = camIn.phaserDeg;
        applyCamTiming(p);
        camPinBand.set(kCamPinHz, kCamPinQ, sr);
        camPinPending.fill(false);
        camPinDecay = km::exp(-1.0f / (kCamPinDecayS * sr));
        camLopeDecay = km::exp(-1.0f / (kDriftTauS * sr));
    }

    /** Le profil en prise, l'admission décalée par le déphaseur. */
    void applyCamTiming(const EngineProfile& p) {
        const std::array<float, 4>& timing = camHigh ? p.camHighTiming : p.camTiming;
        const float shift = camPhaser / 720.0f;
        evo = timing[0];
        evc = timing[1];
        ivo = timing[2] - shift;
        ivc = timing[3] - shift;
        // Une came qui ouvre plus vite et plus haut vide le cylindre plus vite.
        exhaustGas.setTiming(evo, evc, 1.0f / (camHigh ? p.camBlowStretchHigh : p.camBlowStretch));
    }

    /** La pression à l'ouverture de l'échappement, face à la came d'origine, à ce régime : la table d'`applyCam` (cam.cpp). */
    float camOpening(float rpmNow) const {
        const EngineProfile& p = active;
        const std::array<float, kCamPoints>& table = camHigh ? p.camOpeningHigh : p.camOpening;
        const float position = (rpmNow - p.camFirstRpm) / p.camStepRpm;
        if (position <= 0.0f) return table[0];
        if (position >= static_cast<float>(kCamPoints - 1)) return table[kCamPoints - 1];
        const int index = static_cast<int>(position);
        const float a = table[static_cast<std::size_t>(index)];
        return a + (table[static_cast<std::size_t>(index + 1)] - a) * (position - static_cast<float>(index));
    }

    /**
     * Ce que la came ajoute à la dispersion d'origine : les gaz résiduels de Fox, Cheng et Heywood au remplissage du moment,
     * puis la flamme qu'ils ralentissent (cam.hpp). Seul l'excédent sur la came d'origine s'ajoute : le son en a déjà une.
     */
    void updateCamDispersion() {
        const EngineProfile& p = active;
        if (camIn.high != camHigh || camIn.phaserDeg != camPhaser) {
            // La bascule : chaque cylindre verrouillera son culbuteur à sa prochaine fermeture d'admission.
            if (p.camTwoStep && camIn.high != camHigh) camPinPending.fill(true);
            camHigh = p.camTwoStep && camIn.high;
            camPhaser = camIn.phaserDeg;
            applyCamTiming(p);
        }
        camCovExcess = 0.0f;
        if (!p.camDispersion) return;
        const double rpmNow = static_cast<double>(km::max(rpm, 300.0f));
        // La pression au collecteur, du ralenti que demande chaque came jusqu'à l'air ambiant, selon le remplissage : celui du
        // modèle de conduite au ralenti vaut de 0,11 à 0,15 selon le moteur.
        const double fill = static_cast<double>(km::coerceIn((load - kCamIdleLoad) / (1.0f - kCamIdleLoad), 0.0f, 1.0f));
        const double ambient = static_cast<double>(kCamAmbientKpa);
        const double idleKpa = static_cast<double>(camHigh ? p.camIdleKpaHigh : p.camIdleKpa);
        const double stockKpa = static_cast<double>(p.camStockIdleKpa);
        const double share = rpmNow / static_cast<double>(p.camRatedRpm);
        const double exhaustKpa = ambient + static_cast<double>(kCamBackKpa) * share * share;
        const double compression = static_cast<double>(p.camCompression);
        const double factor = static_cast<double>(camHigh ? p.camOverlapFactorHigh : p.camOverlapFactor);
        const double cov = combustionCov(residualGasFraction(factor, rpmNow, idleKpa + (ambient - idleKpa) * fill, exhaustKpa, compression));
        const double stock = combustionCov(residualGasFraction(static_cast<double>(p.camStockOverlapFactor), rpmNow, stockKpa + (ambient - stockKpa) * fill, exhaustKpa, compression));
        camCovExcess = static_cast<float>(std::sqrt(std::fmax(cov * cov - stock * stock, 0.0)));
    }

    float camRandom() {
        std::uint32_t x = camRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        camRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    /** Le verrou d'un culbuteur : un tic bref et aigu, à son propre tirage. */
    float camPinSample(bool hit) {
        std::uint32_t x = camPinRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        camPinRng = x;
        const float draw = static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
        if (hit) {
            camPinEnv = 0.7f + 0.15f * (draw + 1.0f);
            camPinRise = 0.0f;
        }
        if (camPinEnv < 1e-4f) return 0.0f;
        camPinRise = km::min(camPinRise + 1.0f / (0.0002f * sr), 1.0f);
        camPinBand.process(draw * noiseShare * camPinEnv * camPinRise);
        camPinEnv *= camPinDecay;
        return camPinBand.bp;
    }

    /**
     * Ce que le son tire du venturi : sa section donne la vitesse de l'air, donc le souffle. Un corps par cylindre n'a plus
     * ni boîte à air ni collecteur : son conduit droit résonne en quart d'onde, et il rayonne presque sans obstacle.
     */
    void applyCarburetor(const EngineProfile& p) {
        const float radius = p.carbThroatM * 0.5f;
        carbArea = static_cast<float>(km::kPi) * radius * radius;
        const float mouthOut = km::sqrt(kCarbHissK * carbArea / (4.0f * static_cast<float>(km::kPi))) * acoustics::kAirDensity / (kCarbSoundMs * airSound);
        carbPa = mouthOut * (carbMulti ? kCarbOpenHiss : kCarbBoxedHiss);
        carbLobeMean = 2.0f / static_cast<float>(km::kPi) * (p.rotary ? kPortIvc - kPortIvo : (p.camTuned ? p.camTiming[3] - p.camTiming[2] : kIvc - kIvo));
        // La crête d'une bouffée dans un corps : un rotor en fait passer deux par cycle.
        carbCrestShare = carbLobeMean * (carbMulti ? static_cast<float>(p.firingCount / p.carbThroats) : 1.0f);
        if (carbMulti) {
            inletTone.set(kCarbSoundMs * airSound / (4.0f * (p.carbRunnerM + 0.6f * radius)), 1.3f, sr);
            carbTuned = true;
        }
    }

    /**
     * Le souffle du venturi : une turbulence confinée, en puissance W = K ρ A v⁶ / c³, donc en pression en v³ : presque rien à
     * bas régime, et il ne peut pas passer devant le moteur. `flows` : le débit de chaque bouffée en cours, en part de sa crête.
     */
    float carburetorSample(float sumLobes, float sixthLobes) {
        const float noise = carbRandom();
        carbBand.process(noise);
        carbTop += (carbBand.bp - carbTop) * noiseTopCoef;
        const float bright = km::max(km::min(load * load, 1.0f), noiseOpen);
        const float heard = (carbTop + (carbBand.bp - carbTop) * bright) * carbNorm;
        if (carbMulti) {
            // Chacun son col : les puissances s'ajoutent, et chacune suit sa propre crête.
            const float peak = carbSpeed / carbCrestShare;
            return heard * carbPa * km::sqrt(sixthLobes) * peak * peak * peak;
        }
        // Un col pour tous : c'est le débit total qui passe.
        const float now = carbSpeed * sumLobes / (static_cast<float>(cylinders) * carbLobeMean);
        return heard * carbPa * now * now * now;
    }

    static IntakeGeometry intakeGeometryOf(const EngineProfile& p) {
        IntakeGeometry geometry;
        geometry.displacementM3 = 0.7854 * static_cast<double>(p.boreM) * p.boreM * p.strokeM * p.cylinders;
        geometry.stackM = static_cast<double>(p.stackM);
        geometry.stackRadiusM = static_cast<double>(p.stackRadiusM);
        // L'air du jour : exactement 343 m/s et 1,2 kg/m³ dans l'air de référence.
        geometry.soundSpeedMs = geometry.soundSpeedMs * static_cast<double>(p.car.air.soundSpeedRatio);
        geometry.densityKgM3 = geometry.densityKgM3 * static_cast<double>(p.car.air.densityRatio);
        return geometry;
    }
    static bool filtersIntake(const EngineProfile& p) { return !p.electric && p.airFilter != AirFilter::Stock; }

    /**
     * Un pas vers ce que `applyProfile` a de long pour ce moteur (sa ligne, son entrée d'air, sa caisse), sans rien changer à ce qui joue. Rend vrai quand
     * c'est prêt. `like` : le même moteur à l'autre cadence, dont la ligne part du même instant.
     */
    bool prepare(const EngineProfile& p, std::uint64_t generation, const ExhaustLine* like = nullptr) {
        if (!preparing || preparedFor != generation) {
            preparing = true;
            preparedFor = generation;
            if (!p.electric) {
                if (like != nullptr) line.startWith(*like);
                line.begin(p);
            }
            if (filtersIntake(p)) intakePath.begin(p.airFilter, intakeGeometryOf(p));
            cabin.begin(p.car);
            prepareWait = 0;
            return false;
        }
        if (++prepareWait < kPreparedEvery) return false;
        prepareWait = 0;
        if (!p.electric && !line.prepare(kPreparedLineBins)) return false;
        if (filtersIntake(p) && !intakePath.prepare(kPreparedBins)) return false;
        return cabin.prepare(kPreparedBins);
    }

    void applyProfile(const EngineProfile& p) {
        preparing = false;
        mounted = true;
        active = p;
        activeGeneration = wantedGeneration;
        spec = exhaustSpec(p.exhaust);
        spec.pipeM *= p.exhaustScale;
        // La ligne de ce moteur et de cette voiture : c'est long, et c'est pour cela qu'on change de moteur en silence.
        twoPaths = p.twoBanks;
        crossover = p.routing == ExhaustRouting::XPipe ? 0.4f : (p.routing == ExhaustRouting::HPipe ? 0.18f : 0.0f);
        if (!p.electric) {
            const std::vector<float>& impulse = line.compute(p);
            lineGain = line.gain();
            gas[0].line.setImpulse(impulse.data(), static_cast<int>(impulse.size()));
            if (twoPaths) gas[1].line.setImpulse(impulse.data(), static_cast<int>(impulse.size()));
            // Ce qui détone dans le tube sort par la ligne : autant retenu que le reste de ses médiums.
            spec.popOpening = km::pow(10.0f, static_cast<float>(-line.lossDb(100.0, 800.0)) / 20.0f);
        }
        otherFilter = filtersIntake(p);
        if (otherFilter) {
            const std::vector<float>& inlet = intakePath.compute(p.airFilter, intakeGeometryOf(p));
            intakeResponse.setImpulse(inlet.data(), static_cast<int>(inlet.size()));
            // Sans boîte, il s'ouvre dans le compartiment moteur, et en sort avec lui.
            intakeOut = airFilterSpec(p.airFilter).underBonnet ? Source::Bay : Source::Intake;
        }
        field.setCar(p.car, !p.electric);
        if (presetPosition) applyListenerPreset();
        cabin.setCar(p.car);
        cabinPending = false;
        phase = 0.0f;
        cylinders = p.firingCount;
        pieces = p.rotary ? p.rotors : (p.twoStroke ? p.pistons : cylinders);
        evo = p.rotary ? kPortEvo : kEvo;
        evc = p.rotary ? kPortEvc : kEvc;
        ivo = p.rotary ? kPortIvo : kIvo;
        ivc = p.rotary ? kPortIvc : kIvc;
        twoStroke = p.twoStroke && !p.electric;
        if (twoStroke) {
            // Les lumières d'un deux-temps : l'échappement autour du point mort bas, l'admission dans le carter autour du haut.
            evo = p.portEvo;
            evc = p.portEvc;
            ivo = p.portIo;
            ivc = p.portIc;
            purity.fill(1.0f);
            const float at = km::coerceIn((static_cast<float>(kTwoStrokeRated) - 0.1f) / 1.1f, 0.0f, 1.0f) * static_cast<float>(kTwoStrokePoints - 1);
            const std::size_t low = static_cast<std::size_t>(at);
            purityRated = km::max(p.purity[low] + (p.purity[low + 1] - p.purity[low]) * (at - static_cast<float>(low)), 0.05f);
        }
        idleSpread = p.rotary ? kRotaryIdleSpread : kPistonIdleSpread;
        coastLit = km::max(km::max(kCoastLit, p.overrunFuel), p.pops == PopLevel::Strong ? kPopLitStrong : (p.pops == PopLevel::Light ? kPopLitLight : 0.0f));
        acyclismDepth = p.rotary ? kRotaryAcyclism : kPistonAcyclism;
        rotorFace.fill(0);
        burnMemory.fill(0.0f);
        pressure.fill(0.0f);
        timing.fill(0.0f);
        nextTiming.fill(0.0f);
        exhaustOpen.fill(false);
        intakeOpen.fill(false);
        for (GasPath& path : gas) {
            path.jitterLine.fill(0.0f);
            path.jitterAt = 0;
            path.front = 0.0f;
            path.steep.clear();
            path.flowMean = 0.0f;
            path.rushSpeed = 0.0f;
            path.swirl = 0.0f;
        }
        applyDimensions(p);
        exhaustGas.clear();
        openGate.clear();
    }

    float roadRandom() {
        std::uint32_t x = roadRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        roadRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    float antiLagRandom() {
        std::uint32_t x = antiLagRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        antiLagRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    float ecuRandom() {
        std::uint32_t x = ecuRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        ecuRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    float turboRandom() {
        std::uint32_t x = turboRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        turboRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    float turboRandomB() {
        std::uint32_t x = turboRngB;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        turboRngB = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    /** Le culbuteur qui rattrape son jeu : un tic sourd comme celui du siège, plus grave, à son propre tirage. */
    float rockerSample(bool hit) {
        std::uint32_t x = rockerRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rockerRng = x;
        const float draw = static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
        if (hit) {
            rockerEnv = 0.5f + 0.25f * (draw + 1.0f);
            rockerRise = 0.0f;
        }
        rockerRise = km::min(rockerRise + 1.0f / (0.0005f * sr), 1.0f);
        rockerBand.process(draw * noiseShare * rockerEnv * rockerRise);
        rockerEnv *= rockerDecay;
        return rockerBand.bp;
    }

    float addedRandom() {
        std::uint32_t x = addedRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        addedRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    /** Un cylindre frappe le bloc : sa suite repart du début, à un instant près. */
    void strike(int c, float force) {
        const std::size_t i = static_cast<std::size_t>(c);
        strikeRng[i] = 0x9E3779B9u * static_cast<std::uint32_t>(c % pieces + 1);
        strikeSharedRng[i] = 0x2545F491u;
        strikeEnv[i] = force;
        strikeRise[i] = 0.0f;
        strikeWait[i] = static_cast<int>((0.5f + 0.5f * addedRandom()) * kStrikeJitterS * sr + 0.5f);
    }

    /** La somme des coups en cours, à la puissance du bruit continu qu'ils remplacent (`strikeGain`). */
    float strikeSample() {
        const auto draw = [](std::uint32_t& x) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
        };
        float own = 0.0f, shared = 0.0f;
        for (int c = 0; c < cylinders; ++c) {
            const std::size_t i = static_cast<std::size_t>(c);
            if (strikeEnv[i] < 0.01f) continue;
            if (strikeWait[i] > 0) {
                --strikeWait[i];
                continue;
            }
            strikeRise[i] = km::min(strikeRise[i] + strikeRiseStep, 1.0f);
            const float force = strikeEnv[i] * strikeRise[i];
            if (noiseShare == 1.0f) {
                own += draw(strikeRng[i]) * force;
                shared += draw(strikeSharedRng[i]) * force;
            } else {
                // À demi-cadence, la même suite, deux tirages à la fois : lue un par un, le même coup sonnerait une octave plus bas.
                own += 0.5f * (draw(strikeRng[i]) + draw(strikeRng[i])) * force;
                shared += 0.5f * (draw(strikeSharedRng[i]) + draw(strikeSharedRng[i])) * force;
            }
            strikeEnv[i] *= blockDecay;
        }
        strikeLow += (own - strikeLow) * strikeLowCoef;
        strikeSharedLow += (shared - strikeSharedLow) * strikeLowCoef;
        return ((own - strikeLow) * km::sqrt(1.0f - kStrikeCommon) + strikeSharedLow + (shared - strikeSharedLow) * km::sqrt(kStrikeCommon)) * strikeGain;
    }

    float carbRandom() {
        std::uint32_t x = carbRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        carbRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    float bankRandom() {
        std::uint32_t x = bankRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        bankRng = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }

    /** Les positions toutes prêtes, à la mesure de cette voiture. */
    void applyListenerPreset() {
        const CarAcoustics& car = active.car;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float back = -car.lengthM / 2.0f;
        constexpr float kEarHeight = 1.6f;
        switch (listener) {
            case Listener::Cabin: field.setTarget(car.seat, 0.0f, kPresetSpeed); break;
            case Listener::EngineBay: field.setTarget({car.engine.x, car.engine.y + 0.1f, car.engine.z + 0.55f}, nan, kPresetSpeed); break;
            case Listener::Front: field.setTarget({-back + 3.0f, 0.5f, kEarHeight}, nan, kPresetSpeed); break;
            case Listener::Side: field.setTarget({0.0f, -5.0f, kEarHeight}, nan, kPresetSpeed); break;
            case Listener::Far: field.setTarget({-20.0f, -24.0f, kEarHeight}, nan, kPresetSpeed); break;
            case Listener::Pipe: {
                // L'oreille à 8 cm de la sortie, un peu de côté pour ne pas être dans le jet, et la tête derrière elle.
                const SourcePlace& outlet = car.sources[static_cast<std::size_t>(Source::ExhaustA)];
                const Point3& axis = car.outletAxis[0];
                const float side = outlet.at.y >= 0.0f ? 1.0f : -1.0f;
                constexpr float kAlong = 0.82f;
                constexpr float kAcross = 0.57f;
                const float reach = 0.08f + acoustics::kHeadRadius;
                // De côté, c'est vers l'extérieur de la voiture : la perpendiculaire à l'axe, (y, −x) à gauche.
                const float toX = kAlong * axis.x + kAcross * side * axis.y, toY = kAlong * axis.y - kAcross * side * axis.x;
                const Point3 head{outlet.at.x + toX * reach, outlet.at.y + toY * reach, outlet.at.z + 0.02f};
                // L'oreille gauche vers la sortie : le regard est à sa droite.
                const float facing = static_cast<float>(std::atan2(static_cast<double>(toX), static_cast<double>(-toY)));
                field.setTarget(head, facing, kPresetSpeed);
                break;
            }
            case Listener::Microphone: {
                // Le micro du contrôle de bruit à l'arrêt (ISO 5130) : à 50 cm de la sortie, à 45° de son axe, à sa hauteur, tourné vers elle. C'est là
                // qu'un son se compare à un enregistrement. Deux sorties derrière la voiture : entre elles, à 45° de chacune, et à 50 cm au moins.
                const Point3& first = car.sources[static_cast<std::size_t>(Source::ExhaustA)].at;
                const Point3& second = car.sources[static_cast<std::size_t>(Source::ExhaustB)].at;
                const Point3& axis = car.outletAxis[0];
                constexpr float kReach = 0.354f;  // 0,5 m à 45°
                const float height = km::max(first.z, 0.2f);
                if (first.y * second.y < 0.0f && axis.x < -0.9f) {
                    field.setTarget({first.x - km::max(km::abs(first.y), kReach), 0.0f, height}, 0.0f, kPresetSpeed);
                } else {
                    // Du côté extérieur, comme le veut la norme.
                    const float side = first.y >= 0.0f ? 1.0f : -1.0f;
                    const float toX = kReach * (axis.x + side * axis.y), toY = kReach * (axis.y - side * axis.x);
                    field.setTarget({first.x + toX, first.y + toY, height}, static_cast<float>(std::atan2(static_cast<double>(-toY), static_cast<double>(-toX))), kPresetSpeed);
                }
                break;
            }
            case Listener::Outside: field.setTarget({back - 5.0f, 0.0f, kEarHeight}, nan, kPresetSpeed); break;
        }
    }

    void control(float wantedRpm, float volume) {
        const float wantedTarget = wantedRpm;
        // Le démarreur s'entend avant même que le vilebrequin ait pris de la vitesse.
        const bool engineOn = wantedTarget >= kMinRpm || (driven && driveCrank);

        // Changement de profil : silence bref, pour ne pas mélanger deux états.
        const bool switching = wantedGeneration != activeGeneration;
        if (switching) {
            // Le moteur d'avant finit de se taire : de quoi préparer les filtres du suivant par morceaux, au lieu d'un seul bloc dix fois trop long.
            if (gain < kSilenceGain) {
                applyProfile(wanted);
            } else {
                prepare(wanted, wantedGeneration);
            }
        }

        // Moteur qui démarre : directement au ralenti, sans montée parasite depuis zéro.
        if (rpm < kMinRpm && engineOn) {
            rpm = km::min(wantedTarget, wanted.idleRpm);
            rpmInput = rpm;
            slowRpm = rpm;
        }
        // Deux étages : le régime arrive par marches, que le multiplicateur agrandit.
        // Avec le vrai régime du modèle, pas de lissage : les rebonds du rupteur doivent s'entendre.
        if (driven) {
            rpmInput = wantedTarget;
            rpm += (rpmInput - rpm) * smoothing(0.004f);
        } else {
            rpmInput += (wantedTarget - rpmInput) * smoothing(kRpmTauS);
            rpm += (rpmInput - rpm) * smoothing(kRpmTauS);
        }
        const float previousSlow = slowRpm;
        slowRpm += (rpm - slowRpm) * smoothing(kSlopeTauS);
        const float slope = (slowRpm - previousSlow) / controlDt;

        // Le régime qui monte trahit l'accélérateur, et cette seule donnée suffit.
        const float wantedLoad = driven ? km::coerceIn(driveLoad, 0.0f, 1.0f) : km::coerceIn(kLoadCruise + slope / kFullLoadRpmPerS, 0.0f, 1.0f);
        load += (wantedLoad - load) * smoothing(wantedLoad > load ? kLoadAttackS : kLoadReleaseS);

        const EngineProfile& a = active;
        rpmFrac = km::coerceIn((rpm - a.idleRpm) / (a.redlineRpm - a.idleRpm), 0.0f, 1.0f);
        if (twoStroke) updateTwoStroke();
        idleShake = (1.0f - rpmFrac) * (1.0f - rpmFrac) * (1.0f - rpmFrac) * (1.0f - rpmFrac);

        // Le moteur ne tourne jamais rond : lente dérive, plus marquée au ralenti.
        const float driftNoise = random() * noiseShare;
        wobble += (driftNoise * kRpmDrift - wobble) * smoothing(kDriftTauS);
        const float drift = 1.0f + wobble * (1.0f - 0.7f * rpmFrac);
        phaseInc = km::max(rpm, 0.0f) * drift / 120.0f / sr;
        leadStep = 0.0f;
        if (leader != nullptr) {
            float behind = leader->phase + leader->phaseInc * leader->sr * leadS - phase;
            behind -= km::floor(behind + 0.5f);
            leadStep = km::coerceIn(behind * smoothing(0.02f) / static_cast<float>(kControlSamples), -0.5f * phaseInc, phaseInc);
        }

        // Pied levé, moteur lancé : l'injection se coupe, le moteur n'est plus qu'une pompe.
        // Un filet de gaz brûle encore : tenir un régime à vide ou rouler pied léger, ce n'est pas lever le pied.
        const bool lifted = driven && driveThrottle >= 0.0f ? driveThrottle < kLiftedThrottle : wantedLoad < kFuelCutLoad;
        // L'anti-lag n'est pas un lever de pied : il brûle, et rien ne se coupe.
        antiLagOn = turboDriven && driven && turboIn.antiLag.active;
        const bool cutting = engineOn && lifted && !antiLagOn && rpm > a.idleRpm * kOverrunMinIdleRatio;
        overrunSeconds = cutting ? overrunSeconds + controlDt : 0.0f;
        if (!cutting) poppedThisLift = false;
        const float overrunTarget = overrunSeconds > kOverrunDelayS ? 1.0f : 0.0f;
        overrun += (overrunTarget - overrun) * smoothing(kOverrunTauS);
        popHeat *= km::exp(-controlDt / kPopHeatTauS);
        popCooldown = km::max(popCooldown - controlDt, 0.0f);
        popHeard = km::max(popHeard - controlDt, 0.0f);
        if (volleyWait > 0.0f) {
            volleyWait -= controlDt;
            if (volleyWait <= 0.0f && engineOn) {
                ignite(volleyForce);
                planVolley();
            }
        }
        // Plein gaz, le cylindre s'ouvre sur bien plus de pression : c'est l'écart qui fait la vie du son.
        const float boostFill = driven ? 0.4f * driveBoost * km::coerceIn(a.boostBar, 0.3f, 2.5f) : 0.0f;
        float fill = 0.2f + 0.8f * load * load + boostFill;
        // Le cylindre s'ouvre sur sa vraie charge : l'air, à la pression de l'admission, et ce que la combustion y ajoute. `pressure` porte ensuite,
        // cylindre par cylindre, tout ce qui change celle-ci : étincelle, coupures, came, dispersion. Celui d'un deux-temps est toujours plein : le papillon
        // n'y change que la part d'air frais, donc ce qui brûle (`purity`).
        const float pedal = twoStroke ? 1.0f : km::min(load, 1.0f), charged = pedal * (driven ? 1.0f + kBoostedAir * driveBoost * a.boostBar : 1.0f);
        // Un diesel n'a pas de papillon : il comprime une pleine charge d'air à toute charge, et ne dose que son carburant.
        const float burnt = a.diesel || twoStroke ? charged : charged + kPumpedBurn * (1.0f - pedal) * (1.0f - overrun);
        const float air = a.diesel ? charged - pedal + 1.0f : kClosedAir * (1.0f - pedal) + burnt;
        chargeBurn = kBurnBar * burnt * (kLightBurn + (1.0f - kLightBurn) * pedal) / fill;
        float trapped = 1.0f;
        // L'air de charge : le protoxyde brûle plus, une charge plus froide pèse plus. Rien au défaut.
        if (driven && chargeFill != 0.0f) fill = km::max(fill + chargeFill, 0.05f);
        openPressure = fill * (1.0f - kOverrunPressureDrop * overrun);
        // Sans coupure, le mélange du circuit de ralenti brûle encore un cycle sur deux.
        if (a.overrunFuel > 0.0f) openPressure = fill * (1.0f - kOverrunPressureDrop * (1.0f - a.overrunFuel) * overrun);
        // Le gaz finit de brûler pendant la détente : la soupape s'ouvre sur autant de pression de plus qu'il reste de chaleur.
        if (antiLagOn) openPressure *= turboIn.antiLag.evoRatio;
        // Le calculateur qui retarde l'étincelle fait de même, au chiffre de son propre bilan (ecu.cpp).
        ecuOn = driven && ecuIn.active && !antiLagOn;
        if (ecuOn) openPressure *= ecuIn.evoRatio;
        if (antiLagOn || antiLagFlame > 0.0f) {
            const float flameWanted = antiLagOn ? km::sqrt(km::max(turboIn.antiLag.heatShare, 0.0f)) : 0.0f;
            antiLagFlame += (flameWanted - antiLagFlame) * smoothing(0.03f);
            if (antiLagFlame < 1e-4f && !antiLagOn) antiLagFlame = 0.0f;
        }
        // Ce qui n'est pas entré par une section trop petite ne ressort pas : la bouffée s'affaiblit vers le rupteur.
        if (sohc) {
            trapped = static_cast<float>(sohcFillingRatio(static_cast<double>(a.boreM) * 1000.0, static_cast<double>(a.strokeM) * 1000.0, static_cast<double>(km::max(rpm, 0.0f))));
            openPressure *= trapped;
        }
        // La came : ce qu'elle laisse entrer, et l'instant où elle ouvre l'échappement, tels que les donne le cycle calculé.
        if (camTuned) {
            updateCamDispersion();
            openPressure *= camOpening(km::max(rpm, 0.0f));
        }
        // Au-delà de l'affolement, la soupape a quitté la came : l'admission ferme tard, et elle retombe sans sa rampe.
        floatLost = 0.0f;
        floatLanding = 0.0f;
        if (a.valves.floatRpm > 0.0 && static_cast<double>(rpm) > a.valves.floatRpm) {
            const double rpmNow = static_cast<double>(rpm);
            const float kept = static_cast<float>(floatTrappedShare(a.valves, rpmNow));
            floatLost = 1.0f - kept;
            openPressure *= kept;
            trapped *= kept;
            // Le choc suit la vitesse d'arrivée (impulsion m·v). Le tic d'origine du siège est calé au ralenti, où la soupape se
            // pose à la vitesse de la rampe à ce régime : c'est à lui qu'on rapporte celle-ci.
            const double landing = floatLandingMs(a.valves, rpmNow);
            floatLanding = static_cast<float>(landing / (a.valves.rampMsPerRpm * static_cast<double>(a.idleRpm)));
            floatBounceS = static_cast<float>(a.valves.bounceSPerMs * landing);
        }
        // Rupteur : la combustion s'arrête net, explosion par explosion. Le papillon, lui, reste ouvert,
        // mais plus rien ne pousse : tout ce qui suit le débit tombe avec elle.
        const bool cutNow = driven && driveCut && !driveCrank;
        if (cutNow) openPressure *= 0.05f;
        cutGate += ((cutNow ? 0.1f : 1.0f) - cutGate) * smoothing(0.006f);
        // Des lumières qui se referment et se rouvrent au même volume ne comprennent pas cette avance : l'air y est revenu à sa pression.
        chargeAir = twoStroke ? air : kMotoredRise * air * trapped;
        if (driveCrank) {
            openPressure = 0.0f;
            chargeAir = kMotoredBar;
            chargeBurn = kBurnBar;
        }
        // Le lancement d'un moteur froid : des explosions isolées parmi les compressions (cold_start.hpp).
        startOn = driven && driveCrank && startIn.active;
        // Du carburant arrive encore pendant la coupure : il peut s'enflammer à la reprise.
        if (wasCut && !cutNow) popOnRecovery();
        wasCut = cutNow;
        wasCranking = driveCrank;
        starterLevel += ((driveCrank ? 1.0f : 0.0f) - starterLevel) * smoothing(driveCrank ? 0.012f : 0.025f);
        crankHush = 1.0f - 0.85f * starterLevel;
        const float carSpeed = km::coerceIn(roadSpeed / kRoadSpeedRef, 0.0f, 3.0f);
        roadLevel += (carSpeed - roadLevel) * smoothing(0.1f);
        controlRoadTyres();
        const float at70 = roadLevel * kRoadSpeedRef / 19.44f;
        tyreLevel = kTyrePa * km::pow(at70, 1.7f);
        // Avec les sons du châssis, chaque roue roule pour elle-même : celui de la route se tait, en un dixième de seconde.
        if (chassisOn) {
            roadRolling *= 1.0f - smoothing(0.03f);
            if (roadRolling < 1e-4f) roadRolling = 0.0f;
            tyreLevel *= roadRolling;
        }
        // Un dixième de seconde pour ôter ou rendre le vent et le roulement ; au défaut, exactement 1.
        controlMix();
        windMix += (windWanted - windMix) * smoothing(0.05f);
        rollMix += (rollWanted - rollMix) * smoothing(0.05f);
        tyreLevel *= rollMix;
        windLevel = kWindPa * at70 * at70 * at70 * windMix;
        hashLevel = (0.8f + 0.2f * km::sqrt(rpmFrac)) * (0.6f + 0.4f * load) * (a.diesel ? 3.0f : 2.0f);
        if (sohc) hashLevel *= kSohcHash;
        if (twoStroke) hashLevel *= kTwoStrokeHash;
        updateLevels();

        if (a.electric) tone.set(km::min(a.lowpassIdleHz + (a.lowpassRedlineHz - a.lowpassIdleHz) * rpmFrac, sr * 0.3f), 0.707f, sr);
        if (a.turbo) updateTurbo(wantedLoad);
        if (a.supercharged) updateSupercharger();
        knockOn = driven && knockIn.active && !a.electric && !a.diesel;
        if (knockOn) knock.control(knockIn, rpm);
        // Pendant le lancement, l'air pompé par l'échappement est un souffle à peine audible.
        const float gainTarget = (!engineOn || switching) ? 0.0f : 1.0f - 0.97f * starterLevel;
        const float smoothed = gain + (gainTarget - gain) * smoothing(kGainTauS);
        gainStep = (smoothed - gain) / static_cast<float>(kControlSamples);
        // Ces bruits ont leur propre niveau.
        const float eventTarget = (engineOn && !switching) ? 1.0f : 0.0f;
        // Le claquement du solénoïde est le tout premier son : pas de fondu qui l'avalerait.
        const float eventSmoothed = eventGain + (eventTarget - eventGain) * smoothing(driveCrank ? 0.001f : kGainTauS);
        eventGainStep = (eventSmoothed - eventGain) / static_cast<float>(kControlSamples);

        field.control(kControlSamples);
        updateCabin();
        // Tout près du bloc, il garde tous ses aigus, quelle que soit la charge.
        noiseOpen += (field.bayOpen() - noiseOpen) * smoothing(0.08f);

        // Ce qui sort des haut-parleurs : le niveau réel, resserré. Figé moteur coupé, pour ne pas tout amplifier au démarrage.
        if (engineOn) {
            const float heardDb = meter.db();
            const float attack = popHeard > 0.0f ? kToneBangS : (field.moving() ? kToneMovingS : kToneAttackS);
            const float follow = smoothing(heardDb > toneDb ? attack : kToneReleaseS);
            toneDb += (heardDb - toneDb) * follow;
            toneLoudDb += (94.0f + 10.0f * km::log10(km::max(outputEnergy, 1e-10f)) - toneLoudDb) * follow;
            if (perspective > 0.0f) {
                const float carDb = dryMeter.db();
                const float carFollow = smoothing(carDb > dryDb ? (popHeard > 0.0f ? kToneBangS : kToneAttackS) : kToneReleaseS);
                dryDb += (carDb - dryDb) * carFollow;
                dryLoudDb += (94.0f + 10.0f * km::log10(km::max(dryEnergy, 1e-10f)) - dryLoudDb) * carFollow;
            }
        }
        perspective = perspectiveWanted.load(std::memory_order_relaxed);
        // La marge : le gain ne laisse pas le niveau efficace dépasser ce que supporte la sortie. Le limiteur, lui,
        // ne s'occupe plus que des crêtes, et ne travaille plus en continu à pleine charge.
        const float effective = km::sqrt(km::max(outputEnergy, 1e-10f));
        float tone = toneGain(toneDb, toneLoudDb);
        // La correspondance accordée à la voiture, et non à ce que la tête en reçoit : s'éloigner, passer de côté ou monter à bord s'entend alors en entier.
        if (perspective > 0.0f) tone *= km::pow(toneGain(dryDb - kNearDb, dryLoudDb - kNearDb) / tone, perspective);
        const float wanted = km::min(tone, kOutputRmsMax / effective) * volume;
        const float nextOut = outGain + (wanted - outGain) * smoothing(kOutFadeS);
        outGainStep = (nextOut - outGain) / static_cast<float>(kControlSamples);
    }

    /** L'habitacle ne tourne que si on y est, et se recalcule sans couper le moteur quand l'isolation change. */
    void updateCabin() {
        const float inside = field.inside();
        if (inside > 0.0f && !cabinActive) {
            cabin.reset();
            cabinActive = true;
        } else if (inside <= 0.0f && cabinLevel <= 0.0f) {
            cabinActive = false;
        }
        // Un moteur qui arrive monte son habitacle avec lui, et le prépare déjà : celui qu'on attendait lui laisse la place.
        if (cabinPending && wantedGeneration == activeGeneration) {
            cabinFade += (0.0f - cabinFade) * cabinCoef;
            if (cabinFade < 0.01f) {
                cabin.setCar(cabinCar);
                cabinPending = false;
            } else {
                cabin.prepare(kPreparedBins);
            }
        } else {
            cabinFade += (1.0f - cabinFade) * cabinCoef;
        }
        const float target = km::sqrt(inside) * cabinFade;
        cabinStep = (target - cabinLevel) / static_cast<float>(kControlSamples);
    }

    /** Les niveaux absolus qui suivent le régime et la charge : voir docs/modele.md. */
    void updateLevels() {
        const EngineProfile& a = active;
        if (a.electric) return;
        const float rpmNow = km::max(rpm, 200.0f);
        // Bloc : la loi d'Anderton donne les dB(A) à 1 m, à pleine charge, selon le régime et l'alésage.
        const float bore = a.boreM * 1000.0f;
        const float logN = km::log10(rpmNow);
        const float logB = km::log10(bore);
        float blockDb = 50.0f * logN + 60.0f * logB - 203.0f;
        if (a.rotary) blockDb += kRotaryBlockDb;
        if (twoStroke) blockDb += kTwoStrokeBlockDb;
        if (a.diesel) blockDb = (a.turbo || a.supercharged) ? 40.0f * logN + 50.0f * logB - 135.0f : 30.0f * logN + 50.0f * logB - 106.0f;
        // Sans charge, un moteur essence perd un peu ; un diesel presque rien (Austen et Priede, 1959 ; mesures sur une Saturn : presque rien non plus).
        blockDb -= (a.diesel ? 2.0f : 5.0f) * (1.0f - km::min(load, 1.0f));
        // Un délai d'auto-inflammation plus long fait brûler plus de gazole d'un coup : la pente de pression, donc le bruit de combustion, suit.
        if (a.diesel && a.dieselKnockScale != 1.0f) blockDb += 20.0f * km::log10(a.dieselKnockScale);
        // Au ralenti, accessoires et distribution tiennent un plancher.
        const float floorDb = 65.0f + 15.0f * km::log10(bore / 86.0f) + (a.diesel ? 7.0f : (a.rotary ? kRotaryFloorDb : (twoStroke ? kTwoStrokeFloorDb : 0.0f)));
        // La rampe commune et la recirculation : une pente de pression plus douce, un bruit de combustion plus bas.
        if (combustionTuned) {
            const float offset = combustionOffsetDb(a, rpmNow);
            blockDb += offset;
            knockShare = km::pow(10.0f, offset / 20.0f);
        }
        // Les coups, ramenés à la puissance d'un bruit continu : à haut régime ils se recouvrent, au ralenti ils se détachent.
        const float strikesPerTau = km::max(rpmNow, 200.0f) * static_cast<float>(cylinders) / 120.0f * kStrikeS;
        // La montée en ôte un peu : à force e^(-t/τ), monter en 0,12 τ laisse 85 % de l'énergie.
        strikeGain = 1.0f / km::sqrt(0.85f * 0.5f * strikesPerTau);
        const float swell = strikesPerTau * (1.0f - km::exp(-1.0f / strikesPerTau));
        const float swellSquare = 0.5f * strikesPerTau * (1.0f - km::exp(-2.0f / strikesPerTau));
        blockSteady = km::sqrt(0.55f * 0.55f + 2.0f * 0.55f * 1.65f * swell + 1.65f * 1.65f * swellSquare);
        const float combustionPower = km::pow(10.0f, blockDb / 10.0f), floorPower = km::pow(10.0f, floorDb / 10.0f);
        // Le plancher du ralenti (accessoires, distribution) n'a pas le rythme des explosions : les coups n'en prennent rien.
        const float beat = kStrikeShare * combustionPower / (combustionPower + floorPower);
        strikeBeat = km::sqrt(beat);
        strikeRest = km::sqrt(1.0f - beat);
        blockLevel = kBlockPa * km::sqrt(combustionPower + floorPower);
        if (direct) injectors.control(rpmNow, load, kBlockPa * km::pow(10.0f, floorDb / 20.0f));
        if (sohc) rockerLevel = kBlockPa * km::pow(10.0f, floorDb / 20.0f) * kRockerShare * rpmNow / a.idleRpm;
        // La caisse ne suit pas le bloc : les supports filtrent, et sa part recule quand le régime monte.
        bodyShare = kBodyShare * km::min(km::pow(a.idleRpm / rpmNow, 0.7f), 1.0f);

        // Les pressions et les fronts sont calculés : les 10 dB par doublement du régime que montrent les registres en sortent seuls. Reste ce que le gaz
        // perd en refroidissant.
        exhaustLaw = kLineCooling;
        // Un diesel a aussi une turbine et un filtre à particules : les registres le donnent 4 dB sous un essence de même taille.
        if (a.diesel) exhaustLaw *= kDieselFilter;

        // Le débit moyen : le cylindre rejette ce qu'il a avalé, dilaté par la chaleur. Vitesse dans le tube de sortie.
        const float displacement = 0.7854f * a.boreM * a.boreM * a.strokeM * static_cast<float>(a.cylinders);
        const float charged = (a.turbo || a.supercharged) ? boost * a.boostBar : 0.0f;
        const float fillNow = 0.1f + 0.85f * load * (1.0f + 0.9f * charged);
        const float hot = 1.6f + 1.0f * load;
        float flowNow = displacement * rpmNow / 120.0f * fillNow * hot;
        // L'anti-lag envoie plus de gaz, et plus chaud, que le remplissage ne le dit : le calcul le donne.
        if (antiLagOn) flowNow = turboIn.antiLag.exhaustM3s;
        // Ce que la wastegate envoie dehors ne passe pas dans la ligne.
        if (gateOpens) flowNow *= 1.0f - (twoPaths ? 0.5f * (gateShare[0] + gateShare[1]) : gateShare[0]);
        const float paths = (twoPaths || a.routing != ExhaustRouting::Single) ? 2.0f : 1.0f;
        const float radius = a.car.outletRadiusM;
        outletArea = static_cast<float>(km::kPi) * radius * radius;
        jetMean = flowNow / paths / outletArea;
        jetDensity = 1.204f * airDensity / hot;
        rushPerFlow = gasUnit / (0.25f * static_cast<float>(km::kPi) * pipeM * pipeM);
        const float swirlMs = km::sqrt(twoPaths ? 0.5f * (gas[0].swirl + gas[1].swirl) : gas[0].swirl);
        jitterNow = jitterSamples * km::min(swirlMs / kJitterFullMs, 1.0f);
        rushFade = 1.0f - km::exp(-1.0f / (km::max(kRushEddies * pipeM / km::max(swirlMs, 1.0f), kRushS) * sr));
        const float pitchNow = km::coerceIn(jetMean / kGasNoiseFullMs, kGasNoiseLeast, 1.0f);
        if (pitchNow != gasNoisePitch) {
            gasNoisePitch = pitchNow;
            tailBand.set(kTailHz * pitchNow, 0.5f, sr);
        }
        field.setJet(km::min(jetMean, 200.0f), hot);

        // Le bruit d'écoulement dans le silencieux ne traverse plus rien : il suit la vitesse (Selamet : 57 dB par décade de régime).
        // Au ralenti, un souffle de fond demeure : la coque du silencieux, les fuites, le gaz qui brasse.
        tailLevel = (spec.tailNoise * kTailPa * km::pow(km::max(jetMean, 3.0f) / 100.0f, 2.85f) + spec.tailFloor * kTailFloorPa) * cutGate;
        // L'admission : le remplissage se fait entendre, surtout papillon ouvert.
        inletLevel = kInletPa * (0.12f + 0.88f * load * load) * km::pow(rpmNow / 5000.0f, 1.25f) * crankHush * displacement / 0.002f;
        if (carbActive) updateCarburetor(displacement, rpmNow);
    }

    /** La vitesse moyenne au col d'un corps, ce qui en fait la hauteur, et ce qu'on en entend. */
    void updateCarburetor(float displacement, float rpmNow) {
        const EngineProfile& a = active;
        const float admitted = kCarbVolumetric * (0.08f + 0.92f * load);
        carbSpeed = displacement * rpmNow / 120.0f * admitted / static_cast<float>(a.carbThroats) / carbArea;
        // Strouhal : la turbulence du col se tient autour de 0,5 v/d. Elle monte avec la crête des bouffées.
        const float crest = carbMulti ? carbSpeed / carbCrestShare : carbSpeed;
        const float hz = km::coerceIn(kCarbStrouhal * crest / a.carbThroatM, 300.0f, km::min(6000.0f, sr * 0.4f));
        carbBand.set(hz, kCarbQ, sr);
        // Un filtre passe-bande laisse passer d'autant moins de bruit blanc qu'il est étroit : on ramène sa sortie à une valeur efficace de 1.
        const float kept = km::sqrt(static_cast<float>(km::kPi) * hz * kCarbQ / sr);
        carbNorm = kNoiseRmsInverse / kept;
        // Sur un corps par cylindre, plus de boîte entre les cornets et l'air : l'aspiration sort presque entière.
        if (carbOpensBox) inletLevel *= kCarbOpenInlet;
    }

    /** Pression : monte avec retard sous charge. Turbine : continue sur son élan pied levé. */
    void updateTurbo(float wantedLoad) {
        if (turboDriven && driven) {
            updateRealTurbo();
            return;
        }
        const float pressureNow = driven ? km::coerceIn(driveBoost, 0.0f, 1.0f) : km::coerceIn(km::sqrt(rpmFrac) * ((load - 0.3f) / 0.7f), 0.0f, 1.0f);
        if (wantedLoad < kOverrunLoad && boost > kTurboReleaseMinBoost && releaseEnv < 0.05f) {
            releaseEnv = boost * boostLevel;
            releaseRise = 0.0f;
        }
        // Régime stable ne veut pas dire pied levé : la pression ne s'effondre qu'au lever de pied.
        const float boostTau = pressureNow > boost ? kTurboSpoolS : (wantedLoad < kOverrunLoad ? kTurboFallS : kTurboHoldS);
        // Le modèle a déjà son retard de turbo : on ne l'ajoute pas une seconde fois.
        if (driven) boost = pressureNow;
        else boost += (pressureNow - boost) * smoothing(boostTau);
        const float turbineTarget = km::max(boost, 0.06f * rpmFrac);
        turbine += (turbineTarget - turbine) * smoothing(turbineTarget > turbine ? kTurbineUpS : kTurbineDownS);
        whistleBand.set(km::min(1900.0f + 5200.0f * turbine * boostPitch, km::min(9000.0f, sr * 0.4f)), 16.0f, sr);
        wastegate += (km::coerceIn((boost - 0.8f) / 0.2f, 0.0f, 1.0f) * load - wastegate) * smoothing(0.12f);
        gateGoal[0] = gateGoal[1] = gateOpens ? kGuessedGateShare * wastegate : 0.0f;
        exhaustGas.setPassage(active.diesel ? 0.7f + 0.2f * wastegate : 0.5f + 0.4f * wastegate);
        const float releaseHz = active.turboRelease == TurboRelease::Flutter ? 1250.0f : 1800.0f + 2000.0f * releaseEnv;
        releaseBand.set(releaseHz, 0.8f, sr);
    }

    /**
     * Le turbo calculé : rien à deviner. Le sifflement est à la vitesse de l'arbre (l'ordre 2 domine, le balourd donne l'ordre 1),
     * la décharge et le flutter sont les débits, tels qu'ils varient.
     */
    void updateRealTurbo() {
        boost = km::coerceIn(driveBoost, 0.0f, 1.0f);
        turbine = km::min(turboIn.shaftShare, 1.3f);
        const float top = km::min(9000.0f, sr * 0.4f);
        whistleBand.set(km::coerceIn(2.0f * turboIn.shaftHz, 200.0f, top), 16.0f, sr);
        whistleLow.set(km::coerceIn(turboIn.shaftHz, 100.0f, top), 16.0f, sr);
        whistleFlow += (km::min(turboIn.flowShare, 1.0f) - whistleFlow) * smoothing(0.05f);
        wastegate += (km::min(2.0f * turboIn.wastegateFlowShare, 1.0f) - wastegate) * smoothing(0.05f);
        // La soupape tenue fermée par l'anti-lag, l'air ne peut revenir que par la roue, sauf quand il part au collecteur.
        const bool flutter = active.turboRelease == TurboRelease::Flutter || antiLagOn;
        // Déjà bornés, et à l'échelle du turbo : `releaseLoudness`.
        surge.control(flutter ? kBackflowLevel * turboIn.backflowShare : 0.0f, turboIn.shaftHz);
        releaseGoal = flutter ? 0.0f : turboIn.blowOffShare;
        releaseBand.set(1800.0f + 2000.0f * km::min(releaseEnv, 1.0f), kReleaseQ, sr);
        if (turboDrivenB) updateTurboB(top);
        // Deux turbos : chacun la moitié du passage.
        exhaustGas.setPassage(turboDrivenB ? 0.5f * (turboIn.passage + turboInB.passage) : turboIn.passage);
        if (gateOpens) {
            const float one = gateShareOf(turboIn), two = turboDrivenB ? gateShareOf(turboInB) : one;
            // Deux turbos sur une seule ligne : chacun prend sa part du gaz.
            gateGoal[0] = twoPaths ? one : 0.5f * (one + two);
            gateGoal[1] = two;
        }
    }

    /** La part du gaz qui contourne cette turbine : deux orifices en parallèle, devant la même pression. */
    static float gateShareOf(const TurboDrive& t) {
        if (t.wastegateFlowShare <= 0.0f) return 0.0f;
        const float open = static_cast<float>(kWastegateOverTurbine) * t.wastegate;
        return open / (1.0f + open);
    }

    /** Le second arbre : même loi, sa vitesse à lui. Deux turbos qui ne tournent pas tout à fait ensemble battent. */
    void updateTurboB(float top) {
        turbineB = km::min(turboInB.shaftShare, 1.3f);
        whistleBandB.set(km::coerceIn(2.0f * turboInB.shaftHz, 200.0f, top), 16.0f, sr);
        whistleLowB.set(km::coerceIn(turboInB.shaftHz, 100.0f, top), 16.0f, sr);
        whistleFlowB += (km::min(turboInB.flowShare, 1.0f) - whistleFlowB) * smoothing(0.05f);
        wastegateB += (km::min(2.0f * turboInB.wastegateFlowShare, 1.0f) - wastegateB) * smoothing(0.05f);
    }

    /** Le compresseur : le modèle dit son état ; sans modèle, la charge le laisse deviner. */
    void updateSupercharger() {
        const EngineProfile& a = active;
        boost = driven ? km::coerceIn(driveBoost, 0.0f, 1.0f) : km::coerceIn((load - 0.3f) / 0.7f, 0.0f, 1.0f);
        if (superchargerDriven && driven) {
            supercharger.control(superchargerIn);
            return;
        }
        SuperchargerDrive guess;
        guess.ratio = a.superchargerRatio;
        guess.liftPa = boost * a.boostBar * 1e5f;
        guess.flowShare = km::max(rpm, 0.0f) / (0.88f * a.redlineRpm) * load * (1.0f + boost * a.boostBar) / (1.0f + a.boostBar);
        guess.speedShare = km::max(rpm, 0.0f) / (0.88f * a.redlineRpm);
        supercharger.control(guess);
    }

    /** Du carburant imbrûlé s'enflamme dans le tube : d'autant plus juste après le lever de pied. */
    void maybePop() {
        const EngineProfile& p = active;
        // Sur un carburateur, le mélange arrive sans qu'on l'ait réglé pour : assez pour une détonation de temps en temps.
        if ((p.pops == PopLevel::Off && p.overrunFuel <= 0.0f) || overrun < 0.5f || rpm < kPopMinRpm || popCooldown > 0.0f) return;
        const float firingsPerSecond = km::max(rpm / 120.0f * static_cast<float>(cylinders), 1.0f);
        const float freshness = km::exp(-overrunSeconds / kPopWindowS);
        float rate = popsPerSecond(p.pops) * spec.popRate * (0.1f + 0.9f * freshness) * (0.5f + 0.5f * rpmFrac) * (1.0f + popHeat);
        if (p.overrunFuel > 0.0f) {
            const float level = popsPerSecond(p.pops == PopLevel::Off ? PopLevel::Light : p.pops);
            rate = level * (p.pops == PopLevel::Off ? p.overrunFuel : 1.0f + p.overrunFuel) * spec.popRate * (kCarbPopFloor + (1.0f - kCarbPopFloor) * freshness) * (0.5f + 0.5f * rpmFrac) * (1.0f + popHeat);
        }
        rate *= kPopFirstShare;
        const float roll = random() * 0.5f + 0.5f;
        // Beaucoup de carburant imbrûlé : le premier coup part presque à chaque lever de pied.
        const bool firstBang = p.pops == PopLevel::Strong && !poppedThisLift && overrunSeconds > 0.12f;
        if (!firstBang && roll >= rate / firingsPerSecond) return;
        poppedThisLift = true;
        // Une détonation est franche : pas de poussière de petits craquements.
        const float draw = random() * 0.5f + 0.5f;
        firePop(draw);
    }

    float popRandom() {
        std::uint32_t x = popRng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        popRng = x;
        return static_cast<float>(x >> 8) * 5.9604645e-8f;
    }

    /** Après un coup, un autre suit parfois de près, d'une force à lui. */
    void planVolley() {
        volleyWait = 0.0f;
        if (volleyLeft <= 0 || popRandom() >= kPopVolley) return;
        --volleyLeft;
        volleyWait = kPopVolleyFromS + kPopVolleySpanS * popRandom();
        volleyForce = popLast * (0.45f + 0.6f * popRandom());
    }

    /** Une poche s'enflamme : sa force suit son énergie (`popLast`, la taille de sa flamme), et son claquement, l'agitation du gaz en plus. */
    void ignite(float force) {
        const float pistonMs = km::max(rpm, 0.0f) * active.strokeM / 30.0f;
        popEnv = force * km::pow(km::coerceIn(pistonMs / kFlamePistonMs, 0.3f, 4.0f), kFlameExponent);
        popAttack = 0.0f;
        popHeard = kBangHeardS;
        ++popCount;
        popLast = force;
        popCooldown = kPopMinGapS;
    }

    void firePop(float draw) {
        const EngineProfile& p = active;
        float strength = kPopLight;
        if (p.pops == PopLevel::Strong) strength = kPopStrong * km::sqrt(1.0f + (driven && (p.turbo || p.supercharged) ? km::max(driveBoost, 0.0f) * p.boostBar : 0.0f));
        ignite((0.55f + 0.45f * draw * draw) * strength * p.popForce);
        popDecay = km::exp(-1.0f / ((kPopDecayShare * spec.popDecayS * (0.7f + 0.6f * draw)) * sr));
        popHeat = km::min(popHeat + 0.5f, 1.0f);
        volleyLeft = kPopVolleyMax;
        planVolley();
    }

    /** Ce qui arrive imbrûlé au collecteur peut partir d'un coup, s'il y fait assez chaud. Même chemin que les détonations. */
    void maybeAntiLagPop(bool fires) {
        const AntiLag kind = turboIn.antiLag.kind;
        const bool cutting = kind == AntiLag::CylinderCut;
        const float chance = cutting ? (fires ? 0.0f : kAntiLagBangCut) : (kind == AntiLag::Retard ? kAntiLagBangRetard : kAntiLagBangAir);
        // La chaleur du collecteur, ouverture par ouverture : seuls les cylindres coupés portent cette charge.
        const float eventsPerSecond = km::max(rpm / 120.0f * static_cast<float>(cylinders), 1.0f) * (cutting ? 1.0f - static_cast<float>(kAntiLagFiredShare) : 1.0f);
        const float slug = cutting ? kAntiLagSlugCut : (kind == AntiLag::Retard ? kAntiLagSlugRetard : kAntiLagSlugAir);
        const float size = km::sqrt(km::max(turboIn.antiLag.heatW, 0.0f) / eventsPerSecond * slug / kAntiLagPopJoules);
        const float roll = antiLagRandom() * 0.5f + 0.5f;
        const float draw = antiLagRandom() * 0.5f + 0.5f;
        if (popCooldown > 0.0f || roll >= chance * turboIn.antiLag.ignition) return;
        ignite((0.55f + 0.45f * draw * draw) * kAntiLagBangForce * size * active.popForce);
        popDecay = km::exp(-1.0f / ((kPopDecayShare * spec.popDecayS * (0.7f + 0.6f * draw)) * sr));
        // Ni rafale : le modèle donne déjà sa cadence, ouverture par ouverture.
        volleyWait = 0.0f;
    }

    /**
     * Le mélange d'un cylindre dont le calculateur n'a coupé que l'étincelle arrive au collecteur : même chemin et mêmes
     * chiffres qu'un cylindre coupé par l'anti-lag, à l'énergie que le modèle donne pour cette ouverture.
     */
    void maybeEcuPop() {
        const float roll = ecuRandom() * 0.5f + 0.5f;
        const float draw = ecuRandom() * 0.5f + 0.5f;
        if (popCooldown > 0.0f || roll >= kAntiLagBangCut * ecuIn.ignition) return;
        const float size = km::sqrt(km::max(ecuIn.unburntJoules * ecuIn.ignition, 0.0f) * kAntiLagSlugCut / kAntiLagPopJoules);
        ignite((0.55f + 0.45f * draw * draw) * kAntiLagBangForce * size * active.popForce);
        popDecay = km::exp(-1.0f / ((kPopDecayShare * spec.popDecayS * (0.7f + 0.6f * draw)) * sr));
        // Ni rafale : le modèle donne déjà sa cadence, ouverture par ouverture.
        volleyWait = 0.0f;
    }

    /** La flamme du collecteur : un grondement, sans rythme propre. */
    float antiLagFlameSample() {
        antiLagFlameBand.process(antiLagRandom() * noiseShare);
        return antiLagFlameBand.bp * antiLagFlame * kAntiLagFlameInPipe;
    }

    void popOnRecovery() {
        const EngineProfile& p = active;
        if ((p.pops == PopLevel::Off && p.overrunFuel <= 0.0f) || popCooldown > 0.0f) return;
        const float chance = p.pops == PopLevel::Strong ? 0.55f : 0.18f;
        if (random() * 0.5f + 0.5f >= chance) return;
        firePop(random() * 0.5f + 0.5f);
    }

    /**
     * Une onde de choc : un front raide, un souffle large qui s'éteint en quelques dizaines de millisecondes, et le tube qui résonne
     * dessous. La ligne en retient plus ou moins les aigus.
     * Renvoie la part qui remonte la ligne ; l'essentiel sort par le bus d'événements.
     */
    float popSample() {
        if (popEnv < 1e-3f && km::abs(popBody.bp) < 1e-4f) return 0.0f;
        popAttack = km::min(popAttack + 1.0f / (kPopAttackS * sr), 1.0f);
        const float envelope = popEnv * popAttack * (2.0f - popAttack);
        const float noise = random() * noiseShare;
        popBlast.process(noise * envelope);
        const float pressureNow = popBlast.lp;
        popBody.process(pressureNow + envelope * kPopPush);
        popBodyHigh.process(pressureNow);
        popEnv *= popDecay;
        popBus += (popBody.bp * kPopBody + popBodyHigh.bp * kPopBodyHigh + pressureNow * kPopBlast) * spec.popOpening;
        popInPipe += (pressureNow - popInPipe) * popInPipeCoef;
        popInPipeLow += (popInPipe - popInPipeLow) * popInPipeCoef;
        return popInPipeLow * kPopInPipe;
    }

    void realTurboSample() {
        const float whistleNoise = turboRandom() * noiseShare;
        whistleBand.process(whistleNoise);
        whistleLow.process(whistleNoise);
        const float airNoise = turboRandom() * noiseShare;
        airBand.process(airNoise);
        const float shaft = turbine * turbine * kTurboWhistle * boostLevel * (0.35f + 0.65f * whistleFlow) * turboIn.levelShare;
        float out = (whistleBand.bp + kWhistleLowShare * whistleLow.bp) * shaft;
        out += airBand.bp * boost * boost * kTurboAir;
        if (wastegate > 1e-3f) {
            flutterPhase += kWastegateRattleHz / sr;
            if (flutterPhase >= 1.0f) flutterPhase -= 1.0f;
            const float gateNoise = turboRandom() * noiseShare;
            wastegateBand.process(gateNoise);
            out += wastegateBand.bp * wastegate * kTurboWastegate * (0.72f + 0.28f * sinFast(flutterPhase));
        }
        // Pas d'enveloppe : le niveau suit le débit, sur quelques millisecondes pour ne pas cliquer.
        releaseEnv += (releaseGoal - releaseEnv) * releaseCoef;
        if (releaseEnv > 1e-3f) {
            const float releaseNoise = turboRandom() * noiseShare;
            releaseBand.process(releaseNoise);
            releaseHorn.process(releaseNoise);
            out += (releaseBand.bp + releaseHorn.bp * kReleaseHorn) * releaseEnv * kTurboRelease;
        }
        if (turboDrivenB) out += turboSampleB();
        turboBus += out;
    }

    /** Le sifflement et la soupape du second arbre, à son propre tirage : le premier n'en est pas décalé. */
    float turboSampleB() {
        const float whistleNoise = turboRandomB() * noiseShare;
        whistleBandB.process(whistleNoise);
        whistleLowB.process(whistleNoise);
        const float shaft = turbineB * turbineB * kTurboWhistle * boostLevel * (0.35f + 0.65f * whistleFlowB) * turboInB.levelShare;
        float out = (whistleBandB.bp + kWhistleLowShare * whistleLowB.bp) * shaft;
        if (wastegateB > 1e-3f) {
            const float gateNoise = turboRandomB() * noiseShare;
            wastegateBandB.process(gateNoise);
            out += wastegateBandB.bp * wastegateB * kTurboWastegate * (0.72f + 0.28f * sinFast(flutterPhase));
        }
        return out;
    }

    void turboSample() {
        if (turboDriven && driven) {
            realTurboSample();
            return;
        }
        const float whistleNoise = random() * noiseShare;
        whistleBand.process(whistleNoise);
        const float airNoise = random() * noiseShare;
        airBand.process(airNoise);
        float out = whistleBand.bp * turbine * turbine * kTurboWhistle * boostLevel * (0.35f + 0.65f * load);
        out += airBand.bp * boost * boost * kTurboAir;
        if (wastegate > 1e-3f) {
            flutterPhase += kWastegateRattleHz / sr;
            const float gateNoise = random() * noiseShare;
            wastegateBand.process(gateNoise);
            out += wastegateBand.bp * wastegate * kTurboWastegate * (0.72f + 0.28f * sinFast(flutterPhase));
        }
        if (releaseEnv > 1e-3f) {
            releaseRise = km::min(releaseRise + kReleaseAttack, 1.0f);
            const float releaseNoise = random() * noiseShare;
            releaseBand.process(releaseNoise);
            float shape = 1.0f;
            if (active.turboRelease == TurboRelease::Flutter) {
                // La pression repasse par le compresseur par saccades, de plus en plus lentes.
                flutterPhase += (kFlutterLowHz + kFlutterSpanHz * releaseEnv) / sr;
                const float beat = 0.5f + 0.5f * sinFast(flutterPhase);
                shape = beat * beat;
            }
            out += releaseBand.bp * releaseEnv * releaseRise * shape * kTurboRelease;
            releaseEnv *= active.turboRelease == TurboRelease::Flutter ? flutterDecay : dumpDecay;
        }
        turboBus += out;
    }

    void combustionSample() {
        const EngineProfile& p = active;
        popBus = 0.0f;
        turboBus = 0.0f;
        // Le vilebrequin accélère à chaque explosion et ralentit à chaque compression, surtout au ralenti.
        const float acyclism = 1.0f + idleShake * acyclismDepth * sinFast(phase * static_cast<float>(cylinders));
        float phaseStep = phaseInc * acyclism;
        if (camTuned) {
            // Des combustions inégales lancent le vilebrequin inégalement : le ralenti galope.
            phaseStep *= 1.0f + camLope;
            camLope *= camLopeDecay;
        }
        phase += phaseStep + leadStep;
        if (phase >= 1.0f) phase -= 1.0f;
        const float exhaustFromPhase = exhaustGas.opens(), exhaustToPhase = exhaustGas.closes();

        float collector[2] = {0.0f, 0.0f};
        float intake = 0.0f;
        float carbSixth = 0.0f;
        bool valve = false;
        bool rockerHit = false;
        bool camPinHit = false;
        for (int c = 0; c < cylinders; ++c) {
            float theta = phase + p.firing[c] + timing[c];
            if (theta >= 1.0f) theta -= 1.0f;
            if (theta < 0.0f) theta += 1.0f;

            if (theta >= exhaustFromPhase && theta < exhaustToPhase) {
                if (!exhaustOpen[c]) {
                    exhaustOpen[c] = true;
                    rockerHit = true;
                    // Aucune combustion n'est identique à la précédente.
                    const float first = random();
                    const float second = random();
                    // Chaque rotor présente ses trois faces à tour de rôle : les gaz résiduels restent dans leur chambre, donc une période de trois tours d'arbre.
                    int chamber = c;
                    if (p.rotary) {
                        const int rotor = c % p.rotors;
                        chamber = rotor * 3 + rotorFace[static_cast<std::size_t>(rotor)];
                        rotorFace[static_cast<std::size_t>(rotor)] = (rotorFace[static_cast<std::size_t>(rotor)] + 1) % 3;
                    }
                    float& memory = burnMemory[static_cast<std::size_t>(chamber)];
                    // Une combustion hérite en partie de la précédente : gaz résiduels, mélange.
                    memory = memory * kCombustionMemory + (first + second) * (1.0f - kCombustionMemory);
                    // À bas régime, le mélange brûle mal : les combustions varient bien plus, jusqu'au raté partiel.
                    const float spread = km::max(1.0f + kCombustionSpread * memory * (1.0f + idleSpread * idleShake), 0.25f);
                    pressure[c] = km::max(openPressure * p.firingGain[c] * spread, 0.02f);
                    if (camTuned && camCovExcess > 0.0f) {
                        // Les gaz résiduels de la came ralentissent la flamme : la pression moyenne indiquée varie d'un cycle à
                        // l'autre de ce qu'ajoute la came, en loi normale (somme de trois tirages uniformes, de variance 1).
                        const float normal = camRandom() + camRandom() + camRandom();
                        const float burn = km::max(1.0f + camCovExcess * normal, kCamMisfire);
                        pressure[c] = km::max(pressure[c] * burn, 0.02f);
                        // Une explosion plus faible lance moins le vilebrequin : de l'ordre de son à-coup au ralenti.
                        camLope += (burn - 1.0f) * acyclismDepth * idleShake;
                    }
                    // Une soupape affolée rebondit au hasard : chaque cycle garde plus ou moins de sa charge, air et combustion ensemble.
                    float kept = 1.0f;
                    if (floatLost > 0.0f) {
                        kept = valvetrainSound.cycleShare(floatLost);
                        pressure[c] = km::max(pressure[c] * kept, 0.02f);
                    }
                    nextTiming[c] = random() * (kTimingSpread + kPathJitterS * km::max(rpm, 300.0f) / 120.0f);
                    maybePop();
                    // La coupure de cylindres : sans explosion, ni pression à l'ouverture, ni coup dans la structure.
                    bool fires = true;
                    if (antiLagOn) {
                        if (turboIn.antiLag.kind == AntiLag::CylinderCut) fires = antiLagFires(antiLagEvent++);
                        maybeAntiLagPop(fires);
                    } else if (ecuOn) {
                        // Le calculateur coupe : franchement (le rupteur, `setDrive`), ou une explosion sur quelques-unes,
                        // dans l'ordre d'allumage, à la part qu'il demande.
                        if (wasCut) {
                            fires = false;
                        } else {
                            ecuFiring += ecuIn.firedShare;
                            fires = ecuFiring >= 1.0f;
                            if (fires) ecuFiring -= 1.0f;
                        }
                        if (!fires && ecuIn.fuelOnCut) maybeEcuPop();
                    }
                    // Le deux-temps : la charge enfermée part si elle est assez pure. Après un raté, le cylindre garde son mélange, et le
                    // balayage suivant le complète : la pureté monte, et le tour d'après allume. À faible charge, un tour sur deux ou trois.
                    if (twoStroke) {
                        float& pure = purity[static_cast<std::size_t>(c % p.pistons)];
                        const float spreadDraw = 0.5f * (twoStrokeRandom() + twoStrokeRandom());
                        const bool lit = pure + static_cast<float>(kPuritySpread) * spreadDraw > static_cast<float>(kPurityMin);
                        ++twoStrokeEvents;
                        if (!lit) {
                            fires = false;
                            ++misfireCount;
                        }
                        pressure[c] *= pure / purityRated;
                        pure = lit ? scavengingNow : 1.0f - (1.0f - scavengingNow) * (1.0f - pure);
                    }
                    // Le lancement d'un moteur froid : ce cylindre explose à la part que dit le modèle, à son propre tirage. Raté, il
                    // ne rejette que l'air comprimé.
                    if (startOn) {
                        fires = startRandom() < startIn.firing;
                        if (fires) pressure[c] = km::max(startIn.fill * p.firingGain[c] * spread, 0.02f);
                    }
                    // Un cylindre qui n'a rien brûlé rend l'air qu'il a comprimé puis détendu (`chargeAir`) : c'est cet écart avec ses voisins qui hache le son.
                    if (!fires && !startOn) pressure[c] = 0.0f;
                    // La combustion frappe la structure : le bloc rayonne un coup à chaque explosion.
                    if (fires) blockEnv = km::max(blockEnv, spread);
                    strike(c, fires ? spread : kMotoredStrike);
                    if (p.diesel) knockEnv = km::max(knockEnv, spread);
                    float charge = chargeAir * kept + chargeBurn * pressure[c];
                    // Pied levé, un reste de carburant prend de temps en temps, plus ou moins bien (`coastLit`). Un deux-temps a ses propres ratés.
                    if (overrun > 0.0f && !twoStroke) {
                        const float caught = 0.5f + 0.5f * addedRandom(), strength = 1.0f + addedRandom();
                        if (caught < coastLit) charge += overrun * kBurnBar * kClosedAir * strength;
                    }
                    // Sa chaleur dit ce que la combustion a ajouté à l'air : quatre fois et demie sa température à pleine charge, rien si rien ne brûle.
                    exhaustGas.open(c, charge, km::sqrt(km::coerceIn(charge / (km::max(chargeAir, 0.05f) * kBurnHeat), kColdGas, 1.2f)));
                }
            } else if (exhaustOpen[c]) {
                // Une soupape ne s'entend qu'en retombant sur son siège. Une lumière ne retombe sur rien.
                exhaustOpen[c] = false;
                valve = !p.rotary && !twoStroke;
            }

            if (theta >= ivo && theta < ivc) {
                if (!intakeOpen[c]) {
                    intakeOpen[c] = true;
                    rockerHit = true;
                }
                const float lobe = sinFast((theta - ivo) / (ivc - ivo) * 0.5f);
                intake += lobe;
                if (carbMulti) carbSixth += lobe * lobe * lobe * lobe * lobe * lobe;
            } else if (intakeOpen[c]) {
                intakeOpen[c] = false;
                valve = !p.rotary && !twoStroke;
                // Son culbuteur est revenu sur le cercle de base : la goupille de la bascule peut entrer.
                if (camPinPending[static_cast<std::size_t>(c)]) {
                    camPinPending[static_cast<std::size_t>(c)] = false;
                    camPinHit = true;
                }
                // Soupapes fermées : on peut décaler la prochaine explosion sans à-coup.
                timing[c] = nextTiming[c];
            }

            if (knockOn) knock.watch(c, theta);

            exhaustGas.step(c, twoPaths ? p.bank[static_cast<std::size_t>(c)] : 0, exhaustOpen[c], theta, phaseStep);
        }

        exhaustGas.join();
        collector[0] = exhaustGas.flow(0) / gasUnit;
        if (twoPaths) collector[1] = exhaustGas.flow(1) / gasUnit;
        float vented = 0.0f;
        if (gateOpens) {
            for (int side = 0; side < (twoPaths ? 2 : 1); ++side) {
                gateShare[side] += (gateGoal[side] - gateShare[side]) * gateCoef;
                const float part = collector[side] * gateShare[side];
                collector[side] -= part;
                vented += part;
            }
        }

        float detonation = popSample();
        if (antiLagFlame > 0.0f) detonation += antiLagFlameSample();
        float waves[2] = {collector[0], collector[1]};
        if (twoPaths && crossover > 0.0f) {
            // Un pont entre les rangées : chacune reçoit une part des bouffées de l'autre.
            const float a = waves[0];
            const float b = waves[1];
            waves[0] = a + (b - a) * crossover;
            waves[1] = b + (a - b) * crossover;
        }

        const float outA = gasPathSample(gas[0], waves[0], detonation, false);
        float exhaustA = outA;
        float exhaustB = 0.0f;
        if (twoPaths) {
            exhaustB = gasPathSample(gas[1], waves[1], detonation, true);
        } else if (active.routing != ExhaustRouting::Single) {
            // Une seule ligne, deux sorties : le débit se partage, et les deux restent en phase.
            exhaustA *= 0.5f;
            exhaustB = exhaustA;
        }

        // Grondement : gaz et carrosserie, sans rythme propre. Il suit le niveau de la ligne.
        const float rumbleNoise = random() * noiseShare;
        rumble.process(rumbleNoise);
        const float rumbled = rumble.lp * kRumbleLevel * (0.4f + 0.6f * load) * (0.5f + 0.5f * rpmFrac) * crankHush * cutGate * lineGain * linePressure * exhaustLaw;
        const float rumbleShare = (twoPaths || active.routing != ExhaustRouting::Single) ? 0.5f : 1.0f;
        if (field.inJet()) jetSample(0);
        const float gasA = exhaustA + rumbled * rumbleShare;
        const float gasB = exhaustB + rumbled * rumbleShare;

        const float intakeNoise = random() * noiseShare;
        intakeBand.process(intakeNoise);
        // Pied levé, seul le bas du bruit reste ; les aigus reviennent avec la charge.
        const float bright = km::max(km::min(load * load, 1.0f), noiseOpen);
        intakeTop += (intakeBand.bp - intakeTop) * noiseTopCoef;
        const float intakeHeard = intakeTop + (intakeBand.bp - intakeTop) * bright;
        const float inducted = intakeHeard * intake * kIntakeLevel * (0.2f + 0.8f * load) * (0.4f + 0.6f * rpmFrac) * crankHush;

        // Mécanique : souffle aigu du moteur, et claquements de soupapes.
        const float struck = strikeSample();
        const float hashNoise = random() * noiseShare;
        hashBand.process(hashNoise * strikeRest + struck * strikeBeat);
        // Petits cylindres, pièces légères et rapides : la mécanique s'entend plus haut et plus fort.
        const float metal = km::coerceIn(jetShape, 0.45f, 1.3f);
        hashTop += (hashBand.bp - hashTop) * noiseTopCoef;
        const float hashHeard = hashTop + (hashBand.bp - hashTop) * bright;
        float mechanical = hashHeard * kHashLevel * hashLevel * metal * km::sqrt(metal) * crankHush;
        const float valveDraw = random();
        if (valve) {
            // Jamais deux chocs identiques, et une attaque arrondie : un tic sourd, pas un claquement.
            valveEnv = 0.5f + 0.25f * (valveDraw + 1.0f);
            valveRise = 0.0f;
        }
        valveRise = km::min(valveRise + 1.0f / (0.0005f * sr), 1.0f);
        const float tick = random() * noiseShare * valveEnv * valveRise;
        valveBand.process(tick);
        valveBandHigh.process(tick);
        const float seatTick = (valveBand.bp + 0.35f * valveBandHigh.bp) * kValveLevel * (0.5f + 0.5f * rpmFrac) * metal;
        mechanical += sohc ? seatTick * seatLevel : seatTick;
        valveEnv *= valveDecay;
        // La goupille d'une came à deux profils, au niveau du tic du siège.
        if (camTuned && active.camTwoStep) mechanical += camPinSample(camPinHit) * kCamPinShare * kValveLevel * (0.5f + 0.5f * rpmFrac) * metal;
        // Au-delà de l'affolement, le siège claque plus fort que la rampe ne le pose, puis rebondit : à son propre générateur.
        // Il finit ses rebonds quand le régime retombe.
        float clatter = 0.0f;
        if (floatLanding > 0.0f) clatterLeft = static_cast<int>(0.05f * sr);
        if (clatterLeft > 0) {
            --clatterLeft;
            clatter = valvetrainSound.seatSample(valve, floatLanding, floatBounceS) * kValveLevel * 0.5f * metal * (sohc ? seatLevel : 1.0f);
        }

        if (p.diesel) {
            const float knockNoise = random() * noiseShare;
            knockBand.process(knockNoise);
            // Sans combustion, plus de claquement.
            float knock = knockBand.bp * knockEnv * kDieselKnock * (1.0f - 0.5f * load) * (1.0f - overrun) * p.dieselKnockScale;
            if (combustionTuned) knock *= knockShare;
            mechanical += knock;
            knockEnv *= knockDecay;
        }
        if (p.turbo) turboSample();
        // Le carter rayonne sous le capot ; l'air qu'il aspire sort par le conduit d'admission. Il a son propre générateur.
        if (p.supercharged) {
            float casing = 0.0f, inlet = 0.0f;
            supercharger.sample(phaseInc * acyclism, phase * static_cast<float>(cylinders), casing, inlet);
            put(Source::Bay, casing * eventGain, MixPart::Turbo);
            put(Source::Intake, inlet * eventGain, MixPart::Turbo);
        }

        // Ce que le bloc rayonne : la combustion, et un fond mécanique large.
        // Le reste sans rythme suit les explosions de loin ; les coups, eux, portent déjà leur enveloppe.
        const float blockSwell = 0.55f + 1.65f * km::min(blockEnv, 1.5f);
        blockBand.process(addedRandom() * noiseShare * strikeRest * blockSwell + struck * strikeBeat * blockSteady);
        blockBody.process(collector[0] + collector[1]);
        // Il suit les explosions, plus qu'un fond continu, et perd ses aigus : les parois du bloc en rayonnent peu.
        // Plus continu et sans cette coupure, il sonnait comme un bruit blanc sous le capot : 4 à 8 dB au-dessus de vrais compartiments, de 2 à 8 kHz.
        blockTop += (blockBand.bp - blockTop) * struckTopCoef;
        float block = blockTop * kStruckGain * (0.4f + 0.6f * cutGate);
        block += blockBody.bp * 0.25f * cutGate;
        blockEnv *= blockDecay;

        // L'admission : chaque cylindre aspire, et le conduit résonne.
        const float inletRate = (intake - inletLast) * sr / 1000.0f;
        inletLast = intake;
        inletTone.process(inletRate);

        // Le souffle du silencieux, à la sortie.
        const float tailNoise = addedRandom() * noiseShare;
        tailBand.process(tailNoise);
        // La bouche ne rayonne plus en (ka)² dans les aigus : ce souffle tombe vite au-dessus de quelques kilohertz.
        tailTop += (tailBand.bp - tailTop) * tailTopCoef;
        const float tail = (tailTop + (tailBand.bp - tailTop) * km::min(load * load, 1.0f)) * tailLevel;

        // Chaque bruit rejoint la source d'où il sort : c'est l'écoute qui décide ensuite ce qu'on en entend.
        popTop += (popBus - popTop) * popTopCoef;
        // La ligne a déjà retenu sa part dans `popSample` : une seule fois.
        const float pops = popTop * kPopPa * eventGain;
        const bool twoOutlets = twoPaths || active.routing != ExhaustRouting::Single;
        const float intakeMix = mixOf(MixPart::Intake), turboMix = mixOf(MixPart::Turbo), engineMix = mixOf(MixPart::Engine);
        put(Source::ExhaustA, (gasA + (twoOutlets ? tail * 0.7f : tail)) * gain + (twoOutlets ? pops * 0.5f : pops), MixPart::Exhaust);
        if (twoOutlets) put(Source::ExhaustB, (gasB + tail * 0.7f) * gain + pops * 0.5f, MixPart::Exhaust);
        // Le pompage sort par la bouche d'admission : son timbre et ce qu'en garde la boîte à air sont déjà dans `SurgeSound`.
        put(Source::Intake, surge.sample() * eventGain, MixPart::Turbo);
        // La wastegate à l'air libre sort sous le plancher, sans silencieux.
        if (gateOpens) put(Source::Underfloor, openGate.sample(vented * gasUnit) * eventGain, MixPart::Turbo);
        // Le compresseur et sa décharge sont sur le conduit d'admission : ils sortent avec lui.
        const float inducing = (inducted * cutGate * kIntakePa + inletTone.bp * inletLevel * cutGate) * gain, blowing = turboBus * kTurboPa * eventGain;
        const float hissing = carbActive ? carburetorSample(intake, carbSixth) * gain : 0.0f;
        const float inletStem = inducing * intakeMix + blowing * turboMix;
        const float carbHiss = hissing * intakeMix;
        dry += inducing + blowing + hissing;
        if (otherFilter) {
            // Le col d'un carburateur unique est derrière le filtre : son souffle remonte le même chemin que l'aspiration. Chaque corps
            // d'un carburateur par cylindre a sa bouche à lui : son souffle n'a que l'air devant lui, et sort là où ces bouches s'ouvrent.
            if (carbActive && !carbMulti) {
                stem(intakeOut) += intakeResponse.process(inletStem + carbHiss);
            } else {
                stem(intakeOut) += intakeResponse.process(inletStem);
                if (carbActive) stem(intakeOut) += carbHiss;
            }
        } else {
            stem(Source::Intake) += inletStem;
            if (carbActive) stem(Source::Intake) += carbHiss;
        }
        float engineNoise = (mechanical * (0.4f + 0.6f * cutGate) * kMechanicalPa + block) * blockLevel * gain;
        if (sohc) {
            // Le couvre-culasse rayonne ce choc comme le bloc : peu au-dessus de 4 à 5 kHz. Sous des culbuteurs, c'est le poussoir
            // qui frappe, à son propre générateur, à l'échelle de son impulsion face au culbuteur d'un simple arbre.
            const float tick = pushrods ? valvetrainSound.pushrodSample(rockerHit) * pushrodTick : rockerSample(rockerHit);
            rockerTop += (tick - rockerTop) * blockTopCoef;
            engineNoise += rockerTop * rockerLevel * crankHush * gain;
        }
        if (clatter != 0.0f) engineNoise += clatter * kMechanicalPa * blockLevel * gain;
        put(Source::Bay, engineNoise, MixPart::Engine);
        // Le cliquetis : la chambre résonne, et le bloc la rayonne. Pas par la caisse, qui ne rayonne pas ces aigus.
        if (knockOn || knock.ringing()) put(Source::Bay, knock.sample() * gain, MixPart::Engine);
        // Les injecteurs et la pompe, sur la culasse : ils rayonnent sous le capot. Rien n'est injecté pendant une coupure.
        if (direct) {
            const float fuelGate = cutGate > 0.5f && overrun < 0.5f ? 1.0f : 0.0f;
            put(Source::Bay, injectors.sample(phase, cylinders, p.firing, timing, fuelGate) * gain, MixPart::Engine);
        }
        // Le moteur fait vibrer toute la caisse : elle en rayonne une part, de partout, mais pas les aigus.
        bodyDamp += (engineNoise - bodyDamp) * bodyDampCoef;
        put(Source::Underfloor, bodyDamp * bodyShare, MixPart::Engine);
        put(Source::Bay, starter.sample(rpm, driveCrank, starterLevel) * kStarterPa * eventGain, MixPart::Engine);
        // Les supports moteur : la force des explosions, dont seuls les bas ordres passent.
        structure = (collector[0] + collector[1]) * kStructurePa * gain;
        if (p.rotary) structure *= kRotaryStructure;
        structure *= engineMix;
    }

    /**
     * Dans le jet, l'oreille ne reçoit plus un son mais du vent : la pression dynamique ½ρU², qui suit les bouffées,
     * et la turbulence, à spectre plat sous 300 Hz, de 116 dB à 12 m/s (Korhonen, 2021) et en U².
     */
    void jetSample(int) {
        const float noise = addedRandom() * noiseShare;
        jetLow.process(noise);
        jetLower.process(jetLow.lp);
        const float turbulence = jetLower.lp * 2.4f;
        for (int outlet = 0; outlet < 2; ++outlet) {
            const float u = km::max(jetMean + jetFlow[static_cast<std::size_t>(outlet)] / outletArea, 0.0f);
            const float dynamic = 0.5f * jetDensity * (u * u - jetMean * jetMean);
            const float wind = 0.146f * 0.5f * jetDensity * jetMean * jetMean * turbulence;
            field.setJetSignal(outlet, (dynamic + wind) * gain * mixOf(MixPart::Exhaust));
        }
    }

    /** Du collecteur à la sortie : retour de turbine, gigue, souffle, puis toute la ligne. En pascals à 1 m. */
    float gasPathSample(GasPath& path, float collected, float detonation, bool second) {
        float wave = collected;
        wave += detonation;
        // Là où l'onde est forte, elle va plus vite : le front rattrape ce qui le précède, et le choc avale la crête.
        path.flowMean += (wave - path.flowMean) * flowMeanCoef;
        wave = path.flowMean + path.steep.step(wave - path.flowMean, frontPerFlow);

        // La turbulence agite le gaz, en proportion de sa vitesse : une petite gigue d'échantillon à échantillon, qui défait les raies
        // progressivement vers les aigus, sans coupure.
        path.jitterLine[static_cast<std::size_t>(path.jitterAt)] = wave;
        const float jitterDraw = second ? bankRandom() : random();
        path.jitterFirst += (jitterDraw * kNoiseRmsInverse - path.jitterFirst) * jitterCoef;
        path.jitterState += (path.jitterFirst - path.jitterState) * jitterCoef;
        const float readAt = static_cast<float>(path.jitterAt) - jitterDelay - path.jitterState * jitterNow;
        const float shaken = dsp::readRing(path.jitterLine, readAt);
        path.jitterAt = path.jitterAt + 1 == static_cast<int>(path.jitterLine.size()) ? 0 : path.jitterAt + 1;

        const float noiseDraw = second ? bankRandom() : random();
        // La turbulence naît de la vitesse du gaz dans le tube, à l'instant même : un souffle par bouffée, que la ligne filtre comme le reste.
        path.front = shaken - path.flowMean;
        path.rushSpeed += (km::max(shaken, 0.0f) - path.rushSpeed) * rushFollow;
        path.hiss += (exhaustGas.takeHiss(second ? 1 : 0) / gasUnit - path.hiss) * rushFade;
        path.rushFirst += (noiseDraw - path.rushFirst) * rushTop;
        path.rushSecond += (path.rushFirst - path.rushSecond) * rushTop;
        const float gasMs = path.rushSpeed * rushPerFlow, share = gasMs / kRushPipeMs, speed = shaken * rushPerFlow;
        path.swirl += (speed * speed - path.swirl) * swirlFollow;
        const float noise = rushNorm * path.rushSecond;
        path.rushLow += (noise - path.rushLow) * rushSeat;
        const float seat = (noise - path.rushLow) * km::sqrt(kRushSeatMs * path.hiss * rushPerFlow);
        const float agitated = path.front + kRushShare * (seat + noise * gasMs * share * share) / rushPerFlow;

        // Toute la ligne d'échappement : tubes, catalyseur, silencieux, sortie à l'air libre.
        const float raw = path.line.process(agitated) * linePressure * exhaustLaw;
        // Le débit qui sort, pour le jet : l'intégrale de ce que la pression rayonnée doit à sa dérivée.
        float& flow = jetFlow[second ? 1 : 0];
        flow = flow * jetLeak + raw / kMonopoleAt1m / sr;
        path.highPass.process(raw);
        const float firstPass = raw - path.highPass.lp - path.highPass.k * path.highPass.bp;
        path.highPassSecond.process(firstPass);
        return firstPass - path.highPassSecond.lp - path.highPassSecond.k * path.highPassSecond.bp;
    }

    void electricSample() {
        phase += phaseInc * 2.0f;
        if (phase >= 1.0f) phase -= 1.0f;
        // Le rotor et l'onduleur : quelques raies pures, donc aucun repliement.
        const float pole = sinFast(phase * 4.0f);
        const float second = sinFast(phase * 8.0f);
        const float inverter = sinFast(phase * 12.0f);
        const float body = 0.42f * pole + 0.16f * second + (0.05f + 0.12f * load) * inverter;
        const float noise = random() * noiseShare;
        turbulence.process(noise);
        tone.process((body * (0.5f + 0.5f * load) + turbulence.lp * 0.03f * (0.4f + 0.6f * load)) * kEvLevel);
        put(Source::Bay, tone.lp * kElectricPa * gain, MixPart::Engine);
    }

    /** Limiteur à gain variable, le même pour les deux oreilles : garde la forme d'onde et l'image. */
    void limit(float& left, float& right) {
        limiterPeak = km::max(km::max(km::abs(left), km::abs(right)), limiterPeak * limiterRelease);
        const float wantedGain = limiterPeak > kLimitCeiling ? kLimitCeiling / limiterPeak : 1.0f;
        limiterGain += (wantedGain - limiterGain) * (wantedGain < limiterGain ? limiterAttack : limiterRecover);
        // Dernier filet pour la milliseconde d'attaque du limiteur.
        const auto knee = [](float y) {
            const float a = km::abs(y);
            return a <= kSoftKnee ? y : km::sign(y) * (kSoftKnee + kKneeRange * km::tanh((a - kSoftKnee) / kKneeRange));
        };
        left = knee(left * limiterGain);
        right = knee(right * limiterGain);
    }

    /**
     * Les bruits qui sortent de sous le plancher, au milieu de la voiture : boîte de vitesses, transmission.
     * C'est une source placée : l'écoute la traite selon sa position. À l'échelle du bus d'événements.
     */
    float underfloorSample() { return gearbox.sample(phase); }

    /**
     * Les pneus des roues motrices du modèle à une dimension : un seul glissement, en long, celui que dit le modèle. Le cri ne naît que
     * près du sommet d'adhérence : sous 60 % de son glissement, ou sous 0,8 m/s (là où la pente du frottement ne fait pas encore crier), rien ne tourne.
     * Avec les sons du châssis, chaque roue crie pour elle-même : ceux-ci se taisent.
     */
    void controlRoadTyres() {
        const float speed = km::abs(roadSpeed);
        const float saturation = km::abs(roadSlip) / km::max(speed, static_cast<float>(kTyreLowSpeedMs)) / roadPeakSlip;
        const bool sliding = !chassisOn && saturation > kRoadTyreFrom && km::abs(roadSlip) > kRoadTyreFromMs;
        if (!sliding && !roadTyresOn) return;
        ChassisWheel w;
        const float share = km::min(km::coerceIn((saturation - kRoadTyreFrom) / (kRoadTyreFull - kRoadTyreFrom), 0.0f, 1.0f),
                                    km::coerceIn((km::abs(roadSlip) - kRoadTyreFromMs) / (kRoadTyreFullMs - kRoadTyreFromMs), 0.0f, 1.0f));
        w.loadN = kRoadTyreN;
        w.slipLongMs = sliding ? roadSlip * share * share * (3.0f - 2.0f * share) : 0.0f;
        // Une roue qui se bloque roule moins que la route : jamais à l'envers.
        w.rollMs = km::max(speed + roadSlip, 0.0f);
        w.saturation = sliding ? km::min(saturation, 10.0f) : 0.0f;
        roadTyresOn = sliding;
        for (TyreSound& tyre : roadTyres) {
            tyre.control(w, false);
            roadTyresOn = roadTyresOn || !tyre.silent();
        }
    }

    /** Vent et pneus : ils ne viennent pas du moteur, et n'ont pas son niveau. */
    void surroundings() {
        const float tyreMix = mixOf(MixPart::Tyres);
        put(Source::Underfloor, underfloorSample() * kUnderfloorPa * eventGain, MixPart::Transmission);
        if (roadLevel > 1e-3f) {
            const float windDraw = roadRandom() * noiseShare;
            windBand.process(windDraw);
            const float tyreDraw = roadRandom() * noiseShare;
            tyreBand.process(tyreDraw);
            // Le pneu suit 34·lg(v) (CNOSSOS, à 7,5 m : 72 dB(A) à 70 km/h sur revêtement d'essai), l'air 60·lg(v) : il passe devant vers 130 km/h.
            // Peu d'énergie vers le haut (CNOSSOS : 13 dB de moins à 4 kHz qu'à 1 kHz, 23 dB à 8 kHz). Trop riche en aigus,
            // ce bruit couvrait tout, comme une pluie, dès que la voiture roulait.
            roadTone.process(tyreBand.bp * tyreLevel * tyreMix + windBand.bp * windLevel * mixOf(MixPart::Wind));
            stem(Source::Road) += roadTone.lp * eventGain;
            dry += roadTone.lp * eventGain;
        }
        if (roadTyresOn) {
            for (int k = 0; k < kWheelSources; ++k) {
                if (!(k < 2 ? active.car.frontDriven : active.car.rearDriven)) continue;
                put(wheelSource(k), roadTyres[static_cast<std::size_t>(k)].sample() * eventGain, MixPart::Tyres);
            }
        }
        // Les sons du châssis : chacun à sa roue, et ce que la caisse fait entendre dans l'habitacle. Sur le bus d'événements,
        // comme la route : ils se fondent avec elle quand le son change de moteur ou s'éteint.
        if (chassisOn) {
            std::array<float, kWheels> wheels{};
            chassis.sample(wheels, chassisCabin);
            for (int k = 0; k < kWheels; ++k) put(wheelSource(k), wheels[static_cast<std::size_t>(k)] * eventGain, MixPart::Tyres);
            chassisCabin *= eventGain * tyreMix;
        }
    }

    float& stem(Source source) { return stems[static_cast<std::size_t>(source)]; }
    /** Un bruit rejoint sa source, au goût du joueur ; `dry` garde ce que la voiture en fait, quel que soit ce goût. */
    void put(Source source, float pa, MixPart part) {
        stem(source) += pa * mixOf(part);
        dry += pa;
    }
    float mixOf(MixPart part) const { return mix[static_cast<std::size_t>(part)]; }

    /** Où va chaque famille d'ici au prochain contrôle ; au bout du fondu, exactement ce qu'on a demandé. */
    void controlMix() {
        mixMoves = false;
        for (std::size_t k = 0; k < mix.size(); ++k) {
            const float wanted = mixWanted[k].load(std::memory_order_relaxed);
            mix[k] = mixAt[k];
            const float left = wanted - mixAt[k];
            mixAt[k] = km::abs(left) < 1e-4f ? wanted : mixAt[k] + left * smoothing(0.05f);
            mixStep[k] = (mixAt[k] - mix[k]) / static_cast<float>(kControlSamples);
            mixMoves = mixMoves || mixAt[k] != mix[k];
        }
    }

    /** Les sources de cet échantillon, en pascals à 1 m, dans l'air du jour : `stems` et `structure`. */
    void generateFrame(float wantedRpm, float volume) {
        if (controlLeft == 0) {
            control(wantedRpm, volume);
            controlLeft = kControlSamples;
        }
        --controlLeft;
        stems.fill(0.0f);
        structure = 0.0f;
        dry = 0.0f;
        chassisCabin = 0.0f;
        if (active.electric) electricSample();
        else combustionSample();
        surroundings();
        eventGain += eventGainStep;
        gain += gainStep;
        if (mixMoves) {
            for (std::size_t k = 0; k < mix.size(); ++k) mix[k] += mixStep[k];
        }

        // Tout rayonne dans l'air du jour (voir `airDensity`). Les supports moteur, eux, ne passent pas par l'air.
        if (airDensity != 1.0f) {
            for (float& s : stems) s *= airDensity;
        }
        if (perspective > 0.0f) {
            const float source = dry * airDensity;
            dryMeter.addMono(source);
            dryLoudness.process(source);
            const float a = source - dryLoudness.k * dryLoudness.bp - dryLoudness.lp;
            dryEnergy += (a * a - dryEnergy) * outputCoef;
        }
    }

    /** La puissance de ce qui sort, sans ce qu'aucun haut-parleur ne rend : moyenne des deux voies. */
    float loudness(float l, float r) {
        loudnessLeft.process(l);
        const float a = l - loudnessLeft.k * loudnessLeft.bp - loudnessLeft.lp;
        if (!stereo) return a * a;
        loudnessRight.process(r);
        const float b = r - loudnessRight.k * loudnessRight.bp - loudnessRight.lp;
        return 0.5f * (a * a + b * b);
    }

    /** Ce que la voiture envoie tout autour d'elle, à cet échantillon (`SoundField::around`) : zéro si personne ne le demande. */
    float around = 0.0f;

    void nextFrame(float wantedRpm, float volume, float& left, float& right) {
        generateFrame(wantedRpm, volume);
        float l = 0.0f, r = 0.0f;
        field.process(stems, l, r);
        if (cabinActive) {
            float insideL = 0.0f, insideR = 0.0f;
            cabin.process(stems, structure, insideL, insideR, stereo, chassisCabin);
            l += insideL * cabinLevel;
            r += insideR * cabinLevel;
            cabinLevel += cabinStep;
        }
        // Le sonomètre lit la pression, avant le volume.
        if (stereo) meter.add(l, r);
        else meter.addMono(l);
        outputEnergy += (loudness(l, r) - outputEnergy) * outputCoef;
        left = l * outGain;
        right = r * outGain;
        around = field.around() * outGain;
        outGain += outGainStep;
        limit(left, right);
    }

    // ── Ce qu'on règle : chaque réglage vaut pour le calcul complet et pour le réduit ──

    void setProfile(const EngineProfile& profile) {
        // Même moteur : pas de fondu inutile.
        if (profile == wanted) return;
        const bool live = wantedGeneration == activeGeneration && sameParts(profile, active);
        wanted = profile;
        if (live) {
            // Seule l'isolation a changé ? L'habitacle se recalcule à part.
            if (!(profile.car == active.car)) {
                cabinCar = profile.car;
                cabinPending = true;
                cabin.begin(cabinCar);
            }
            active = profile;
            applyDimensions(profile);
        } else {
            ++wantedGeneration;
        }
    }

    void setChassis(const ChassisDrive& drive) {
        chassisOn = true;
        chassis.setDrive(drive);
        placeWheels(drive);
    }

    void placeWheels(const ChassisDrive& drive) {
        // Chaque roue rayonne là où l'hôte la met. Le contact bouge de quelques millimètres à chaque pas, avec la suspension : la
        // source ne suit qu'au-delà de 2 cm, sans refaire sa géométrie à chaque pas.
        for (int k = 0; k < kWheels; ++k) {
            const Point3& at = drive.wheels[static_cast<std::size_t>(k)].at;
            const Point3 wantedAt{at.x, at.y, at.z + kWheelSourceHeightM};
            const Point3& now = field.placeOf(wheelSource(k));
            const float dx = wantedAt.x - now.x, dy = wantedAt.y - now.y, dz = wantedAt.z - now.z;
            if (dx * dx + dy * dy + dz * dz > 0.02f * 0.02f) field.movePlace(wheelSource(k), wantedAt);
        }
    }

    void setGearbox(const GearboxSpec& spec, const GearboxDrive& drive) {
        if (!gearboxKnown || !(spec == gearboxSpec)) {
            gearboxSpec = spec;
            gearboxKnown = true;
            gearbox.setup(spec);
        }
        gearbox.setDrive(drive);
    }

    void setStereo(bool on) {
        if (stereo == on) return;
        stereo = on;
        field.setStereo(on);
    }

    /** De loin : les sources voisines et les quatre pneus n'en font qu'un. */
    void setGathered(bool on) {
        field.setGathered(on);
        chassis.setGathered(on);
    }

    /**
     * Reprend là où en est `o`, le même moteur calculé à une autre cadence : ses réglages, son vilebrequin, ses cylindres, son écoute. Les filtres, les
     * lignes à retard et tout ce qui se remet en moins de quelques dixièmes de seconde se remplissent ensuite, avant qu'on l'entende. Ne fait appel à
     * aucune mémoire nouvelle ; un autre moteur y recalcule sa ligne, comme à tout changement de moteur.
     */
    void follow(const State& o) {
        wanted = o.wanted;
        if (!mounted || !(wanted == active)) {
            if (!preparing && o.active == wanted && !wanted.electric) line.startWith(o.line);
            applyProfile(wanted);
        } else if (cabinPending) {
            // Une isolation changée pendant qu'il ne tournait pas.
            cabin.setCar(wanted.car);
        }
        activeGeneration = wantedGeneration;
        cabinPending = false;
        cabinFade = 1.0f;

        driven = o.driven;
        driveLoad = o.driveLoad;
        driveThrottle = o.driveThrottle;
        driveBoost = o.driveBoost;
        driveCut = o.driveCut;
        driveCrank = o.driveCrank;
        chargeFill = o.chargeFill;
        roadSpeed = o.roadSpeed;
        roadSlip = o.roadSlip;
        superchargerDriven = o.superchargerDriven;
        superchargerIn = o.superchargerIn;
        turboDriven = o.turboDriven;
        turboIn = o.turboIn;
        turboDrivenB = o.turboDrivenB;
        turboInB = o.turboInB;
        camIn = o.camIn;
        ecuIn = o.ecuIn;
        knockIn = o.knockIn;
        startIn = o.startIn;
        starter.follow(o.starter);
        if (o.gearboxKnown) {
            setGearbox(o.gearboxSpec, GearboxDrive{});
            gearbox.follow(o.gearbox);
        }
        chassisOn = o.chassisOn;
        chassis.follow(o.chassis);

        // Le mélange et la route, en fondu chez l'autre.
        windWanted = o.windWanted;
        rollWanted = o.rollWanted;
        windMix = o.windMix;
        rollMix = o.rollMix;
        for (std::size_t k = 0; k < mix.size(); ++k) mix[k] = mixAt[k] = o.mixAt[k];
        perspective = o.perspective;
        roadLevel = o.roadLevel;
        roadRolling = o.roadRolling;

        // Le moteur, là où il tourne.
        phase = o.phase;
        rpm = o.rpm;
        rpmInput = o.rpmInput;
        slowRpm = o.slowRpm;
        load = o.load;
        wobble = o.wobble;
        overrun = o.overrun;
        overrunSeconds = o.overrunSeconds;
        cutGate = o.cutGate;
        wasCut = o.wasCut;
        wasCranking = o.wasCranking;
        starterLevel = o.starterLevel;
        gain = o.gain;
        eventGain = o.eventGain;
        gainStep = eventGainStep = 0.0f;
        noiseOpen = o.noiseOpen;
        pressure = o.pressure;
        timing = o.timing;
        nextTiming = o.nextTiming;
        exhaustOpen = o.exhaustOpen;
        intakeOpen = o.intakeOpen;
        rotorFace = o.rotorFace;
        burnMemory = o.burnMemory;
        purity = o.purity;
        camLope = 0.0f;
        boost = o.boost;
        turbine = o.turbine;
        whistleFlow = o.whistleFlow;
        wastegate = o.wastegate;
        releaseEnv = o.releaseEnv;
        releaseRise = o.releaseRise;
        turbineB = o.turbineB;
        whistleFlowB = o.whistleFlowB;
        wastegateB = o.wastegateB;
        gateShare[0] = o.gateShare[0];
        gateShare[1] = o.gateShare[1];
        antiLagFlame = o.antiLagFlame;
        popHeat = o.popHeat;
        popCooldown = o.popCooldown;
        poppedThisLift = o.poppedThisLift;
        volleyWait = 0.0f;
        volleyLeft = 0;
        popEnv = 0.0f;

        // Qui écoute, et d'où.
        listener = o.listener;
        presetPosition = o.presetPosition;
        setStereo(o.stereo);
        field.setAround(o.field.givesAround());
        field.follow(o.field);
        // L'autre n'a pas encore monté son moteur : sa tête est à la place que lui donnait une autre voiture.
        if (presetPosition && !(o.active == wanted)) applyListenerPreset();
        if (chassisOn) placeWheels(chassis.drive());
        cabinLevel = o.cabinLevel;
        cabinStep = 0.0f;
        cabinActive = false;
        controlLeft = 0;
        followLevels(o);
    }

    /** Un pas vers `follow` : vrai quand le moteur de `o` est monté ici, ou prêt à l'être d'un coup. */
    bool mounts(const State& o) {
        if (!preparing && mounted && o.wanted == active) return true;
        return prepare(o.wanted, o.wantedGeneration, o.active == o.wanted ? &o.line : nullptr);
    }

    /** Le niveau de sortie suit ce qui s'entendait : sans cela, un calcul qui sort du silence arriverait trop fort. */
    void followLevels(const State& o) {
        toneDb = o.toneDb;
        toneLoudDb = o.toneLoudDb;
        outputEnergy = o.outputEnergy;
        dryDb = o.dryDb;
        dryLoudDb = o.dryLoudDb;
        dryEnergy = o.dryEnergy;
        outGain = o.outGain;
        outGainStep = 0.0f;
        limiterGain = o.limiterGain;
        limiterPeak = o.limiterPeak;
        popCount = o.popCount;
        popLast = o.popLast;
        popHeard = o.popHeard;
        misfireCount = o.misfireCount;
        twoStrokeEvents = o.twoStrokeEvents;
    }
};

/**
 * Le même moteur à demi-cadence, et le passage de l'un à l'autre. Le nouveau calcul tourne d'abord `kWarmS` sans s'entendre, le temps que ses lignes à
 * retard (un trajet de 110 m), sa ligne d'échappement et ses filtres se remplissent ; puis un fondu de `kFadeS`, et l'ancien s'arrête.
 */
struct EngineSound::Reduced {
    static constexpr float kWarmS = 0.45f;
    static constexpr float kFadeS = 0.06f;

    Reduced(float fullRate, std::int32_t seed) : state(static_cast<int>(fullRate) / 2, seed, false), fadeStep(1.0f / (kFadeS * fullRate)), warmSamples(static_cast<int>(kWarmS * fullRate)) {
        later = static_cast<float>(dsp::HalfBandUp::kDelay) / fullRate;
    }

    State state;
    std::array<dsp::HalfBandUp, 3> up;
    /** Le second des deux échantillons que donne chaque pas : le résultat ne dépend pas de la taille des blocs. */
    std::array<float, 3> spare{};
    bool spared = false;
    /** Lequel tourne. */
    bool runs = false, fullRuns = true;
    /** Vers quoi l'on va, et où l'on en est : 0, le complet seul ; 1, le réduit seul. */
    bool down = false;
    float share = 0.0f;
    /** Celui qui vient n'a pas encore ce moteur : il se prépare, par morceaux, tous les `kControlSamples` échantillons. */
    bool preparing = false;
    int nextStep = 0;
    float fadeStep;
    int warm = 0;
    int warmSamples;
    float later = 0.0f;  // le retard du réduit sur le complet, celui du suréchantillonnage (s)

    void next(float rpm, float volume, std::array<float, 3>& out) {
        if (spared) {
            out = spare;
            spared = false;
            return;
        }
        std::array<float, 3> at{};
        state.nextFrame(rpm, volume, at[0], at[1]);
        at[2] = state.around;
        if (!state.stereo) at[1] = 0.0f;
        for (std::size_t k = 0; k < up.size(); ++k) up[k].push(at[k], out[k], spare[k]);
        spared = true;
    }

    /** Un échantillon de plus : la part du réduit dans celui-ci. */
    float advance(State& full) {
        const float goal = down ? 1.0f : 0.0f;
        if (warm > 0) {
            if (--warm == 0) (down ? state : full).followLevels(down ? full : state);
        } else if (share != goal) {
            const float before = share;
            share = km::coerceIn(share + (down ? fadeStep : -fadeStep), 0.0f, 1.0f);
            // Celui qui s'entend compte les détonations : le compte ne recule pas quand on passe de l'un à l'autre.
            if ((before < 0.5f) != (share < 0.5f)) {
                State& to = down ? state : full;
                const State& from = down ? full : state;
                if (static_cast<std::int32_t>(from.popCount - to.popCount) > 0) to.popCount = from.popCount;
            }
        }
        if (share == goal && warm == 0 && runs && fullRuns) {
            (down ? fullRuns : runs) = false;
            state.leader = full.leader = nullptr;
        }
        return share * share * (3.0f - 2.0f * share);
    }
};

float toneGainOf(float heardDb) { return toneGain(heardDb, heardDb + kToneBassDb); }

EngineSound::EngineSound(int sampleRate, std::int32_t seed) : s_(std::make_unique<State>(sampleRate, seed)) {}

EngineSound::~EngineSound() = default;

const EngineSound::State& EngineSound::heard() const {
    const Reduced* reduced = reduced_.load(std::memory_order_acquire);
    return reduced != nullptr && reduced->share >= 0.5f ? reduced->state : *s_;
}

template <typename Setting>
void EngineSound::each(Setting&& setting) {
    setting(*s_);
    Reduced* reduced = reduced_.load(std::memory_order_acquire);
    if (reduced != nullptr && reduced->runs) setting(reduced->state);
}

void EngineSound::setDetail(Detail detail) {
    if (s_->sr < dsp::kReducedBelow) return;
    if (detail != Detail::Full && held_ == nullptr) {
        held_ = std::make_unique<Reduced>(s_->sr, 0x3A51C7D);
        if (far_) held_->state.field.reachFar();
        for (std::size_t k = 0; k < kMixParts; ++k) held_->state.mixWanted[k].store(s_->mixWanted[k].load(std::memory_order_relaxed), std::memory_order_relaxed);
        held_->state.perspectiveWanted.store(s_->perspectiveWanted.load(std::memory_order_relaxed), std::memory_order_relaxed);
        reduced_.store(held_.get(), std::memory_order_release);
    }
    detail_.store(static_cast<int>(detail), std::memory_order_release);
}

float EngineSound::reducedShare() const {
    const Reduced* reduced = reduced_.load(std::memory_order_acquire);
    return reduced != nullptr ? reduced->share : 0.0f;
}

void EngineSound::engage(Reduced& h) {
    const Detail wanted = static_cast<Detail>(detail_.load(std::memory_order_acquire));
    const bool down = wanted != Detail::Full;
    if (down) h.state.setGathered(wanted == Detail::Distant);
    if (down == h.down) return;
    h.down = down;
    if (h.preparing) {
        // On change d'avis avant même qu'il ait commencé : l'autre n'a pas cessé de jouer.
        h.preparing = false;
        return;
    }
    if (h.runs && h.fullRuns) {
        // Un demi-tour en plein passage : les deux tournent déjà. Si rien ne s'entendait encore du nouveau, il s'arrête.
        h.warm = 0;
        return;
    }
    if (started_) {
        h.preparing = true;
        h.nextStep = 0;
    } else {
        join(h);
    }
}

void EngineSound::join(Reduced& h) {
    const bool down = h.down;
    State& to = down ? h.state : *s_;
    State& from = down ? *s_ : h.state;
    to.follow(from);
    (down ? h.runs : h.fullRuns) = true;
    if (down) h.spared = false;
    if (!started_) {
        // Rien ne s'est encore entendu : pas de passage, et l'autre n'a pas à tourner.
        h.share = down ? 1.0f : 0.0f;
        (down ? h.fullRuns : h.runs) = false;
        return;
    }
    h.warm = h.warmSamples;
    to.leader = &from;
    from.leader = nullptr;
    to.leadS = down ? h.later : -h.later;
}

void EngineSound::renderBoth(Reduced& h, float* left, float* right, float* around, int count) {
    const bool stereo = right != nullptr;
    if (h.runs) {
        h.state.setStereo(stereo);
        h.state.field.setAround(around != nullptr);
    }
    for (int i = 0; i < count; ++i) {
        const float rpm = targetRpm_.load(std::memory_order_relaxed), volume = volume_.load(std::memory_order_relaxed);
        std::array<float, 3> full{}, reduced{};
        if (h.fullRuns) {
            s_->nextFrame(rpm, volume, full[0], full[1]);
            full[2] = s_->around;
        }
        if (h.runs) h.next(rpm, volume, reduced);
        if (h.preparing && --h.nextStep <= 0) {
            h.nextStep = kControlSamples;
            State& to = h.down ? h.state : *s_;
            const State& from = h.down ? *s_ : h.state;
            if (to.mounts(from)) {
                h.preparing = false;
                join(h);
            }
        }
        const float share = h.preparing ? h.share : h.advance(*s_);
        const auto mixed = [&](std::size_t k) { return share <= 0.0f ? full[k] : (share >= 1.0f ? reduced[k] : full[k] + (reduced[k] - full[k]) * share); };
        left[i] = mixed(0);
        if (stereo) right[i] = mixed(1);
        if (around != nullptr) around[i] = mixed(2);
    }
}

void EngineSound::setProfile(const EngineProfile& profile) {
    each([&](State& s) { s.setProfile(profile); });
}

bool EngineSound::isSilent() const {
    const State& s = heard();
    if (volume_.load(std::memory_order_relaxed) == 0.0f && s.outGain < kSilenceGain) return true;
    return s.gain < kSilenceGain && targetRpm() < kMinRpm;
}

void EngineSound::render(float* out, int count) {
    s_->setStereo(false);
    if (Reduced* reduced = reduced_.load(std::memory_order_acquire)) {
        engage(*reduced);
        if (reduced->runs) {
            renderBoth(*reduced, out, nullptr, nullptr, count);
            started_ = started_ || count > 0;
            return;
        }
    }
    started_ = started_ || count > 0;
    float unused = 0.0f;
    for (int i = 0; i < count; ++i) {
        s_->nextFrame(targetRpm_.load(std::memory_order_relaxed), volume_.load(std::memory_order_relaxed), out[i], unused);
    }
}

void EngineSound::renderStereo(float* left, float* right, int count, float* around) {
    s_->field.setAround(around != nullptr);
    s_->setStereo(true);
    if (Reduced* reduced = reduced_.load(std::memory_order_acquire)) {
        engage(*reduced);
        if (reduced->runs) {
            renderBoth(*reduced, left, right, around, count);
            started_ = started_ || count > 0;
            return;
        }
    }
    started_ = started_ || count > 0;
    for (int i = 0; i < count; ++i) {
        s_->nextFrame(targetRpm_.load(std::memory_order_relaxed), volume_.load(std::memory_order_relaxed), left[i], right[i]);
        if (around != nullptr) around[i] = s_->around;
    }
}

void EngineSound::renderSources(float* const* out, int count) {
    for (int i = 0; i < count; ++i) {
        s_->generateFrame(targetRpm_.load(std::memory_order_relaxed), volume_.load(std::memory_order_relaxed));
        for (int k = 0; k < kSources; ++k) {
            if (out[k] != nullptr) out[k][i] = s_->stems[static_cast<std::size_t>(k)];
        }
    }
}

void EngineSound::setDrive(float load, float boost, bool cut, bool cranking, float throttle) {
    each([&](State& s) {
        s.driven = true;
        s.driveThrottle = throttle;
        s.driveLoad = load;
        s.driveBoost = boost;
        s.driveCut = cut;
        s.driveCrank = cranking;
    });
}

void EngineSound::setTurbo(const TurboDrive& drive) {
    each([&](State& s) {
        s.turboDriven = true;
        s.turboIn = drive;
    });
}

void EngineSound::setTurboB(const TurboDrive& drive) {
    each([&](State& s) {
        s.turboDrivenB = true;
        s.turboInB = drive;
    });
}

void EngineSound::setSupercharger(const SuperchargerDrive& drive) {
    each([&](State& s) {
        s.superchargerDriven = true;
        s.superchargerIn = drive;
    });
}

void EngineSound::setKnock(const KnockDrive& drive) {
    each([&](State& s) { s.knockIn = drive; });
}

std::uint32_t EngineSound::knocks() const { return heard().knock.knocks(); }

void EngineSound::setEcu(const EcuDrive& drive) {
    each([&](State& s) { s.ecuIn = drive; });
}

void EngineSound::setCam(const CamDrive& drive) {
    each([&](State& s) { s.camIn = drive; });
}

void EngineSound::setCharge(float fill) {
    each([&](State& s) { s.chargeFill = fill; });
}

void EngineSound::setStarter(bool powered, bool meshed, float load, float supply) {
    each([&](State& s) { s.starter.setState(powered, meshed, load, supply); });
}

void EngineSound::setStart(const StartDrive& drive) {
    each([&](State& s) { s.startIn = drive; });
}

void EngineSound::setRoadNoise(bool wind, bool tyres) {
    each([&](State& s) {
        s.windWanted = wind ? 1.0f : 0.0f;
        s.rollWanted = tyres ? 1.0f : 0.0f;
    });
}

void EngineSound::setMix(MixPart part, float gain) {
    if (part < MixPart::Exhaust || part >= MixPart::Count || !(gain >= 0.0f)) return;
    const auto at = static_cast<std::size_t>(part);
    s_->mixWanted[at].store(km::min(gain, 4.0f), std::memory_order_relaxed);
    // De n'importe quel fil : au réduit aussi, qu'il tourne ou non.
    if (Reduced* reduced = reduced_.load(std::memory_order_acquire)) reduced->state.mixWanted[at].store(km::min(gain, 4.0f), std::memory_order_relaxed);
}

void EngineSound::setPerspective(float share) {
    if (!(share >= 0.0f)) return;
    s_->perspectiveWanted.store(km::min(share, 1.0f), std::memory_order_relaxed);
    if (Reduced* reduced = reduced_.load(std::memory_order_acquire)) reduced->state.perspectiveWanted.store(km::min(share, 1.0f), std::memory_order_relaxed);
}

void EngineSound::setRoad(float speedMs, float slipMs) {
    each([&](State& s) {
        s.roadSpeed = speedMs;
        s.roadSlip = slipMs;
    });
}

void EngineSound::setChassis(const ChassisDrive& drive) {
    each([&](State& s) { s.setChassis(drive); });
}

float EngineSound::chassisSquealHz(int wheel) const { return heard().chassis.squealHz(wheel); }
float EngineSound::chassisSquealShare(int wheel) const { return heard().chassis.squealShare(wheel); }
float EngineSound::chassisReliefHz(int wheel) const { return heard().chassis.reliefHz(wheel); }
std::uint32_t EngineSound::chassisStones() const { return heard().chassis.stones(); }

void EngineSound::setGearbox(const GearboxSpec& spec, const GearboxDrive& drive) {
    each([&](State& s) { s.setGearbox(spec, drive); });
}

void EngineSound::apply(const SoundDrive& d, const GearboxSpec* box) {
    // L'ordre des appels qu'elle remplace, dans `advance` (wasm/exports.cpp) et `play` (cli/render.cpp).
    if (d.hasDrive) setDrive(d.load, d.boost, d.cut, d.cranking, d.throttle);
    if (d.hasTurbo) {
        setTurbo(d.turbo);
        if (d.twinTurbo) setTurboB(d.turboB);
    }
    if (d.hasSupercharger) setSupercharger(d.supercharger);
    if (d.hasDrive) {
        setEcu(d.ecu);
        setCharge(d.chargeFill);
        setStarter(d.starterPowered, d.starterMeshed, d.starterLoad, d.starterSupply);
        setStart(d.start);
        setRoad(d.roadSpeedMs, d.roadSlipMs);
    }
    if (d.hasGearbox && box != nullptr) setGearbox(*box, d.gearbox);
    if (d.hasDrive) {
        setKnock(d.knock);
        setCam(d.cam);
    }
    if (d.hasChassis) setChassis(d.chassis);
    setTargetRpm(d.rpm);
}

void EngineSound::setListener(Listener listener) {
    each([&](State& s) {
        s.listener = listener;
        s.presetPosition = true;
        s.applyListenerPreset();
    });
}

void EngineSound::setListenerPosition(float x, float y, float z, float maxSpeed) {
    each([&](State& s) {
        s.presetPosition = false;
        s.field.setTarget({x, y, z}, std::numeric_limits<float>::quiet_NaN(), maxSpeed);
    });
}

void EngineSound::setListenerPose(const ListenerPose& pose) {
    // L'axe des oreilles, vers la gauche : le haut vectoriel le regard (x avant, y gauche, z haut).
    const Point3 up = pose.up.x == 0.0f && pose.up.y == 0.0f && pose.up.z == 0.0f ? Point3{0.0f, 0.0f, 1.0f} : pose.up;
    const Point3& f = pose.forward;
    const Point3 left{up.y * f.z - up.z * f.y, up.z * f.x - up.x * f.z, up.x * f.y - up.y * f.x};
    each([&](State& s) {
        s.presetPosition = false;
        s.field.setPose(pose.at, left, pose.seconds, pose.time);
    });
}

void EngineSound::reachFar() {
    s_->field.reachFar();
    far_ = true;
}

float EngineSound::listenerX() const { return heard().field.position().x; }

float EngineSound::gearboxLoose(int index) const { return heard().gearbox.looseShare(index); }
float EngineSound::gearboxStrike() const { return heard().gearbox.strike(); }
float EngineSound::listenerY() const { return heard().field.position().y; }

float EngineSound::listenerZ() const { return heard().field.position().z; }

float EngineSound::levelDbA() const { return heard().meter.db(); }

float EngineSound::limiterGain() const { return heard().limiterGain; }

std::uint32_t EngineSound::pops() const { return heard().popCount; }
float EngineSound::lastPopForce() const { return km::min(heard().popLast / kPopStrong, 1.0f); }

float EngineSound::misfireShare() const {
    return heard().twoStrokeEvents == 0 ? 0.0f : static_cast<float>(heard().misfireCount) / static_cast<float>(heard().twoStrokeEvents);
}

std::uint32_t EngineSound::twoStrokeEvents() const { return heard().twoStrokeEvents; }

float EngineSound::turbine() const { return heard().turbine; }

float EngineSound::turboRelease() const { return heard().releaseEnv; }

float EngineSound::load() const { return heard().load; }

float EngineSound::boost() const { return heard().boost; }

}  // namespace revforge
