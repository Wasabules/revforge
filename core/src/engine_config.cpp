#include "revforge/engine_config.hpp"

#include <algorithm>
#include <cmath>

#include "kotlin_math.hpp"
#include "revforge/air_filter.hpp"
#include "revforge/architecture.hpp"
#include "revforge/supercharger.hpp"
#include "revforge/carburetor.hpp"
#include "revforge/combustion.hpp"
#include "revforge/injection.hpp"
#include "revforge/particulate_filter.hpp"
#include "revforge/cam.hpp"
#include "revforge/valve_float.hpp"
#include "portable_math.hpp"
#include "revforge/two_stroke.hpp"

namespace revforge {

static_assert(2 * kMaxRotors <= kMaxCylinders, "deux explosions par rotor doivent tenir dans les tableaux par cylindre");

namespace {

// Un V8 cross-plane allume à intervalles égaux, mais pas en alternance : gauche, droite, gauche,
// gauche, droite, gauche, droite, droite. Deux bouffées de suite dans une même rangée se gênent
// dans son collecteur : c'est ce déséquilibre qui fait le « glouglou ».
const std::array<bool, 8> kCrossPlaneLeft{true, false, true, true, false, true, false, false};
const std::array<float, 8> kCrossPlaneCrowded{1.0f, 1.0f, 1.0f, 0.74f, 1.0f, 1.0f, 1.0f, 0.74f};
const std::array<float, 6> kHeaderSpread{0.0f, 1.0f, -1.0f, 0.5f, -0.5f, 0.8f};
const std::array<float, 6> kCylinderSpread{1.0f, 0.88f, 1.10f, 0.94f, 1.04f, 0.90f};

constexpr float kMinCarRpm = 100.0f;
constexpr float kSoftCeilingFrom = 0.8f;
// Pied levé, le circuit de ralenti débite encore, mais ce mélange très dilué par les gaz résiduels ne brûle qu'un cycle sur deux environ (supposé).
constexpr float kOverrunBurn = 0.5f;

/** Ce que le son doit savoir du carburateur. Le partage ne donne pas à chaque cylindre le même mélange : les explosions en diffèrent. */
void applyCarburetor(const EngineConfig& engine, EngineProfile& p) {
    const CarburetorSpec carb = carburetorSpecOf(engine);
    p.fuelSystem = carb.kind;
    p.carbThroats = carb.throats;
    p.carbThroatM = static_cast<float>(carb.throatM);
    p.carbRunnerM = static_cast<float>(carb.pipeLengthM + 0.15);
    p.overrunFuel = kOverrunBurn;
    if (carb.throats > 1) return;
    // Sur une pipe commune, les cylindres du bout sont plus pauvres que ceux du milieu : un sur deux dans l'ordre d'allumage d'un 4 en ligne.
    const double settled = 1.0 / carb.partLambda;
    const double lean = torqueOfRichness(settled * (1.0 - carb.spread)) / torqueOfRichness(settled);
    const double rich = torqueOfRichness(settled * (1.0 + carb.spread)) / torqueOfRichness(settled);
    // Sur un deux-temps, chaque cylindre allume deux fois par cycle : son mélange reste le sien.
    for (int i = 0; i < p.firingCount; ++i) p.firingGain[i] *= static_cast<float>((p.twoStroke ? i % p.pistons : i) % 2 == 0 ? lean : rich);
}

/**
 * Ce que le son doit savoir de l'injection : le tic d'une injection directe, ce que la rampe commune et la recirculation font
 * au bruit de combustion, le filtre dans la ligne. Rien de tout cela sur l'injection indirecte et la pompe mécanique d'origine.
 */
void applyInjection(const EngineConfig& e, EngineProfile& p) {
    p.directInjection = directInjected(e);
    if (particulateFiltered(e)) {
        const ParticulateFilterSpec spec = particulateFilterSpecOf(e);
        ParticulateFilter mean;
        mean.configure(spec);
        p.filterResistance = static_cast<float>(filterLineResistance(spec, mean.sootG()));
    }
    p.commonRail = commonRailed(e);
    p.egr = recirculated(e);
}

// ── Le moteur rotatif : voir « Le moteur rotatif » dans docs/modele.md ──
// Proportions du moteur de référence : R 105, e 15, b 80 mm, soit 654 cm³ par chambre.
constexpr double kRotaryEccentricityShare = 15.0 / 105.0;
constexpr double kRotaryWidthShare = 80.0 / 105.0;
constexpr double kSqrtThree = 1.7320508075688772;
constexpr double kRotaryCompressionNatural = 9.4;
constexpr double kRotaryCompressionBoosted = 8.5;
constexpr double kPistonCompressionNatural = 10.5;
constexpr double kPistonCompressionBoosted = 9.5;
constexpr double kExpansionGamma = 1.3;
// Part de la cylindrée déjà parcourue quand la lumière s'ouvre, 195° d'arbre après le point mort haut : (1 - cos(2·195°/3))/2.
constexpr double kOpenedShare = 0.821;
// Section de la lumière d'échappement, en part de R·b : environ 14 cm² sur le moteur de référence (supposé, à 30 % près).
constexpr double kExhaustPortShare = 0.167;
// La référence du son : un cylindre de 500 cm³, à 10,5 de compression, et une soupape de 30 mm levée de 9 mm (8,5 cm²).
constexpr double kPistonBlowdownS = 0.002;
constexpr double kPistonVolumeOverAreaCm = 500.0 * (1.0 / 9.5 + kOpenedShare) / 8.5;
// Une unité de surface en plus, sur le rapport au cylindre carré, coûte cette part du rendement indiqué : une part de la chaleur
// perdue aux parois serait devenue du travail. Ordre de grandeur (Heywood : de 10 à 15 % de l'énergie du carburant passe aux parois).
constexpr double kWallLossPerRatio = 0.125;
// Fuites par les segments d'apex : la part que les mesures de compression laissent attendre (supposé).
constexpr double kApexLeakLoss = 0.05;

double cubeRoot(double value) {
    double x = 100.0;
    for (int i = 0; i < 48; ++i) x = (2.0 * x + value / (x * x)) / 3.0;
    return x;
}

double compressionOf(Aspiration aspiration, double natural, double boosted) { return aspiration != Aspiration::Natural ? boosted : natural; }

/** Le rendement du cycle idéal, à ce taux de compression. */
double ottoEfficiency(double ratio) { return 1.0 - portable::pow(ratio, 1.0 - kExpansionGamma); }

/** Ce qui change sur un rotatif, une fois le moteur rempli comme les autres : voir `EngineProfile::rotary`. */
void applyRotary(const EngineConfig& e, EngineProfile& p) {
    const int rotors = e.rotors();
    const int firings = 2 * rotors;
    const double chamberCc = static_cast<double>(e.displacementCc) / rotors;
    // Un autre rotor, plus ou moins creusé : la lumière s'ouvre sur un gaz plus ou moins détendu, et le démarreur le sent.
    const double compression = e.compressionRatio > 0.0f ? static_cast<double>(compressionRatioOf(e)) : compressionOf(e.aspiration, kRotaryCompressionNatural, kRotaryCompressionBoosted);
    const double pistonCompression = compressionOf(e.aspiration, kPistonCompressionNatural, kPistonCompressionBoosted);
    p.rotary = true;
    p.rotors = rotors;
    p.cylinders = firings;
    p.firingCount = firings;
    // Au même moment de la détente, un plus faible taux a moins détendu le gaz : la lumière s'ouvre sur plus de pression.
    const double expandedRotary = 1.0 + kOpenedShare * (compression - 1.0);
    const double expandedPiston = 1.0 + kOpenedShare * (pistonCompression - 1.0);
    const float release = static_cast<float>(portable::pow(expandedPiston / expandedRotary, kExpansionGamma));
    for (int i = 0; i < kMaxCylinders; ++i) {
        p.firing[static_cast<std::size_t>(i)] = 0.0f;
        p.firingGain[static_cast<std::size_t>(i)] = 0.0f;
        p.headerM[static_cast<std::size_t>(i)] = 0.0f;
        p.bank[static_cast<std::size_t>(i)] = 0;
    }
    for (int i = 0; i < firings; ++i) {
        // Une explosion par rotor et par tour d'arbre, à intervalles égaux : 360°/rotors, sur un cycle de deux tours.
        const std::size_t at = static_cast<std::size_t>(i);
        const std::size_t rotor = static_cast<std::size_t>(i % rotors);
        p.firing[at] = static_cast<float>(i) / static_cast<float>(firings);
        p.firingGain[at] = kCylinderSpread[rotor % kCylinderSpread.size()] * release;
        // Une lumière par rotor, donc un seul tube : deux explosions du même rotor passent par le même.
        p.headerM[at] = 0.42f + 0.04f * kHeaderSpread[rotor % kHeaderSpread.size()];
        p.bank[at] = static_cast<int>(rotor % 2);
    }
    p.twoBanks = rotors >= 2 && e.routing != ExhaustRouting::Single;
    // Un cylindre équivalent, carré : le volume seul compte pour le débit et la ligne.
    const float side = static_cast<float>(cubeRoot(chamberCc * 1000.0 / 0.7854)) / 1000.0f;
    p.boreM = side;
    p.strokeM = side;
    const double portCm2 = rotorPortM2(chamberCc * 1e-6) * 1e4;
    const double openCc = chamberCc * (1.0 / (compression - 1.0) + kOpenedShare);
    p.blowdownS = static_cast<float>(kPistonBlowdownS * (openCc / portCm2) / kPistonVolumeOverAreaCm);
    p.starter.compressionRatio = static_cast<float>(compression);
}

// ── Les architectures : voir « Les architectures » dans docs/modele.md ──
// Le groupe arrière d'un moteur en ligne à deux turbos rejoint la ligne commune par un trajet un peu plus long. Sur un six, l'allumage passe d'un groupe à
// l'autre à chaque explosion : cet écart fait les rangs 1,5 et 4,5, le grain qu'un collecteur unique n'a pas. 6 cm (supposé) met le rang 4,5 de 9 à 17 dB
// sous le plus fort, comme sur l'enregistrement d'un trois-litres biturbo séquentiel d'origine (8 à 16 dB) ; deux autres, préparés, en ont moins.
constexpr float kRearGroupHeaderM = 0.06f;
// Longueur de collecteur d'une culasse seule (celle d'un moteur en ligne), et des deux culasses d'un V : la plus proche de la
// jonction, puis l'autre. Mêmes ordres de grandeur qu'en ligne et en V ci-dessus.
constexpr float kOneHeadHeaderM = 0.62f;
constexpr float kNearHeadHeaderM = 0.55f;
constexpr float kFarHeadHeaderM = 0.72f;
// Le dessin du site : bielle de 1,6 course, axe de piston à 0,36 alésage sous le haut du piston (`engineLayout.ts`).
constexpr double kRodPerStroke = 1.6;
constexpr double kPinBelowCrownPerBore = 0.36;

// Des tubes égaux d'un cylindre et d'une rangée à l'autre : la longueur d'un collecteur en ligne, ou de longs tubes de course.
constexpr float kEqualHeaderM = 0.62f;
constexpr float kLongHeaderM = 0.85f;
// L'entraxe de deux cylindres voisins d'une culasse, en alésages : 1,08 à 1,15 sur des moteurs courants. Les deux rangées d'un VR ou d'un banc de W
// s'imbriquent : 65 mm pour un alésage de 81 sur le VR6 de VW, soit 0,8.
constexpr float kBorePitch = 1.1f;
constexpr float kStaggeredPitch = 0.8f;
constexpr float kShortestHeaderM = 0.08f;

/**
 * Un autre collecteur que celui de série. Des tubes égaux ne laissent que l'ordre d'allumage. Une fonte longe la culasse : chaque cylindre y entre à sa
 * place, et le plus loin de la sortie a le plus de chemin ; la longueur moyenne d'une rangée, elle, ne change pas. Rien n'est tiré au hasard : les rangs
 * qu'elle ajoute viennent de l'ordre d'allumage et de l'entraxe. Un six en ligne à deux turbos a une fonte par turbine.
 */
void applyHeaders(const EngineConfig& e, EngineProfile& p, bool splitInline) {
    const Architecture a = architectureOf(e);
    const int n = p.firingCount;
    const bool cast = e.headers == Headers::Cast || e.headers == Headers::CastCenter;
    if (!cast) {
        for (int c = 0; c < n; ++c) p.headerM[static_cast<std::size_t>(c)] = e.headers == Headers::Long ? kLongHeaderM : kEqualHeaderM;
        return;
    }
    if (a.cylinders != n) return;
    std::array<int, kMaxCylinders> group{}, at{};
    std::array<int, 2> first{kMaxCylinders, kMaxCylinders}, last{-1, -1}, count{0, 0};
    std::array<float, 2> mean{0.0f, 0.0f}, reach{0.0f, 0.0f};
    const bool flat = e.layout == Layout::Boxer;
    for (int c = 0; c < n; ++c) {
        const std::size_t i = static_cast<std::size_t>(c);
        const int number = a.order[static_cast<std::size_t>(c == 0 ? 0 : n - c)];
        group[i] = splitInline ? (number > n / 2 ? 1 : 0) : a.head[static_cast<std::size_t>(number - 1)];
        at[i] = a.position[static_cast<std::size_t>(number - 1)];
        const std::size_t g = static_cast<std::size_t>(group[i]);
        first[g] = std::min(first[g], at[i]);
        last[g] = std::max(last[g], at[i]);
        // À plat, les tubes de série vont du simple au double : une fonte a ceux d'un V.
        mean[g] += flat ? (g == 0 ? kNearHeadHeaderM : kFarHeadHeaderM) : p.headerM[i];
        ++count[g];
    }
    const auto away = [&](std::size_t i) {
        const std::size_t g = static_cast<std::size_t>(group[i]);
        const float behind = static_cast<float>(last[g] - at[i]);
        return e.headers == Headers::Cast ? behind : km::abs(behind - 0.5f * static_cast<float>(last[g] - first[g]));
    };
    for (int c = 0; c < n; ++c) reach[static_cast<std::size_t>(group[static_cast<std::size_t>(c)])] += away(static_cast<std::size_t>(c));
    // À plat, le rang compte les deux culasses : un cylindre de la même en avance de deux.
    const float pitch = (a.rowAngleDeg > 0.0 ? kStaggeredPitch : kBorePitch) * (flat ? 0.5f : 1.0f) * p.boreM;
    for (int c = 0; c < n; ++c) {
        const std::size_t i = static_cast<std::size_t>(c), g = static_cast<std::size_t>(group[i]);
        const float share = static_cast<float>(count[g]);
        p.headerM[i] = km::max(kShortestHeaderM, mean[g] / share + (away(i) - reach[g] / share) * pitch);
    }
}

/**
 * Ce que le son tire de l'architecture : l'instant de chaque allumage, la culasse où il souffle, la longueur de son conduit.
 * L'indice suit la convention d'origine : l'indice c allume au rang N − c de l'ordre (le temps à rebours), d'où des instants
 * croissants. Rien n'est réglé à l'oreille : l'irrégularité de chaque ligne vient de l'ordre et du partage entre les culasses.
 */
void applyArchitecture(const EngineConfig& e, EngineProfile& p) {
    const Architecture a = architectureOf(e);
    const int n = a.cylinders;
    // Manetons communs : la rangée la plus proche de la jonction est celle qui allume 90° après l'autre. Calé sur un vrai V10 à 90° ; à l'inverse, ses
    // rangs s'éloignent de l'enregistrement de 2 dB.
    const int near = oddFire(e) ? 1 : 0;
    p.cylinders = n;
    p.firingCount = n;
    // La rangée loin de l'échappement a un conduit plus long dans la culasse : l'écart des deux rangées au plan de joint.
    const double strokeM = static_cast<double>(e.strokeMm()) / 1000.0;
    const double deckM = (0.5 + kRodPerStroke) * strokeM + kPinBelowCrownPerBore * static_cast<double>(e.boreMm) / 1000.0;
    const double halfRow = a.rowAngleDeg / 2.0 * portable::kPi / 180.0;
    const float rowGapM = static_cast<float>(2.0 * (deckM * portable::sin(halfRow) + a.rowOffsetMm / 1000.0 * portable::cos(halfRow)));
    for (int c = 0; c < n; ++c) {
        const int slot = c == 0 ? 0 : n - c;
        const std::size_t at = static_cast<std::size_t>(c);
        const std::size_t number = static_cast<std::size_t>(a.order[static_cast<std::size_t>(slot)] - 1);
        p.firing[at] = c == 0 ? 0.0f : static_cast<float>((720.0 - a.firingDeg[static_cast<std::size_t>(slot)]) / 720.0);
        const int head = a.heads == 2 ? a.head[number] : 0;
        p.bank[at] = head;
        const float spread = kCylinderSpread[at % kCylinderSpread.size()];
        const float headerSpread = kHeaderSpread[at % kHeaderSpread.size()];
        // Une culasse : comme en ligne. Deux : comme en V, la seconde respire un peu moins bien et a son collecteur plus loin.
        p.firingGain[at] = a.heads == 2 ? spread * (head == near ? 1.0f : 0.96f) : spread;
        p.headerM[at] = a.heads == 2 ? (head == near ? kNearHeadHeaderM : kFarHeadHeaderM) + 0.04f * headerSpread : kOneHeadHeaderM + 0.05f * headerSpread;
        if (a.rowAngleDeg > 0.0) {
            // L'échappement sort du côté opposé à l'admission : à droite d'une culasse seule, à l'extérieur d'un W.
            const int exhaustSide = a.heads == 2 ? (head == 0 ? -1 : 1) : 1;
            const int rowSide = a.row[number] == 0 ? -1 : 1;
            if (rowSide != exhaustSide) p.headerM[at] += rowGapM;
        }
    }
    for (int c = n; c < kMaxCylinders; ++c) {
        const std::size_t at = static_cast<std::size_t>(c);
        p.firing[at] = 0.0f;
        p.firingGain[at] = 0.0f;
        p.headerM[at] = 0.0f;
        p.bank[at] = 0;
    }
    p.twoBanks = a.heads == 2 && n >= 4 && e.routing != ExhaustRouting::Single;
}

/**
 * Ce qui change sur un deux-temps, une fois le moteur rempli comme un quatre-temps : voir `EngineProfile::twoStroke`. Chaque cylindre
 * allume deux fois en deux tours, à 360° d'écart ; ses lumières remplacent les soupapes ; son cycle intégré donne ce que le carter
 * fait entrer et ce que le cylindre garde.
 */
void applyTwoStroke(const EngineConfig& e, EngineProfile& p) {
    const int pistons = e.pistons();
    const int firings = 2 * pistons;
    const TwoStrokePorts ports = twoStrokePortsOf(e);
    // Ce que chaque cylindre avait en quatre temps : sa force, son collecteur, sa rangée. Il les garde à ses deux explosions.
    const std::array<float, kMaxCylinders> gain = p.firingGain;
    const std::array<float, kMaxCylinders> header = p.headerM;
    const std::array<int, kMaxCylinders> bank = p.bank;
    const float release = static_cast<float>(twoStrokeReleaseShare(e));
    p.twoStroke = true;
    p.pistons = pistons;
    p.cylinders = firings;
    p.firingCount = firings;
    for (int i = 0; i < kMaxCylinders; ++i) {
        p.firing[static_cast<std::size_t>(i)] = 0.0f;
        p.firingGain[static_cast<std::size_t>(i)] = 0.0f;
        p.headerM[static_cast<std::size_t>(i)] = 0.0f;
        p.bank[static_cast<std::size_t>(i)] = 0;
    }
    for (int i = 0; i < firings; ++i) {
        // À intervalles égaux, 360°/cylindres de vilebrequin : l'explosion i et i + pistons sont celles du même cylindre, un tour plus tard.
        const std::size_t at = static_cast<std::size_t>(i);
        const std::size_t piston = static_cast<std::size_t>(i % pistons);
        p.firing[at] = static_cast<float>(i) / static_cast<float>(firings);
        p.firingGain[at] = gain[piston] * release;
        p.headerM[at] = header[piston];
        p.bank[at] = bank[piston];
    }
    // Le cycle de 720° du son, compté depuis l'explosion : les lumières d'un tour, symétriques autour du point mort bas, et l'admission
    // dans le carter autour du point mort haut suivant.
    p.portEvo = static_cast<float>(ports.exhaustOpenDeg / 720.0);
    p.portEvc = static_cast<float>((360.0 - ports.exhaustOpenDeg) / 720.0);
    p.portTo = static_cast<float>(ports.transferOpenDeg / 720.0);
    p.portTc = static_cast<float>((360.0 - ports.transferOpenDeg) / 720.0);
    // Des clapets s'ouvrent peu après le point mort bas et se ferment après le point mort haut, tant que l'air lancé les tient (de 140° avant à 70° après,
    // supposé) ; la jupe du piston, symétriquement.
    p.portIo = static_cast<float>((360.0 - (ports.reed ? 140.0 : ports.inletOpenBtdcDeg)) / 720.0);
    p.portIc = static_cast<float>((360.0 + (ports.reed ? 70.0 : ports.inletOpenBtdcDeg)) / 720.0);
    p.rodOverStroke = static_cast<float>(ports.rodOverStroke);
    for (int k = 0; k < kTwoStrokePoints; ++k) {
        const TwoStrokeCharge charge = twoStrokeFullLoad(e, twoStrokeTableRpm(e, k));
        p.delivery[static_cast<std::size_t>(k)] = static_cast<float>(charge.delivery);
        p.purity[static_cast<std::size_t>(k)] = static_cast<float>(charge.scavenging);
    }
    p.scavengeDisplacement = static_cast<float>(ports.scavengeDisplacement);
    p.scavengeShortCircuit = static_cast<float>(ports.scavengeShortCircuit);
    // La bouffée : le volume du cylindre à l'ouverture, face à la section de la lumière, rapportés au cylindre de référence du son.
    const double sweptCc = static_cast<double>(e.displacementCc) / pistons;
    const double strokeCm = static_cast<double>(e.strokeMm()) / 10.0;
    const double boreCm = static_cast<double>(e.boreMm) / 10.0;
    const double openCc = sweptCc * (1.0 / (ports.geometricCompression - 1.0) + (1.0 - ports.exhaustHeight));
    const double portCm2 = ports.exhaustWidth * boreCm * ports.exhaustHeight * strokeCm;
    p.blowdownS = static_cast<float>(kPistonBlowdownS * (openCc / portCm2) / kPistonVolumeOverAreaCm);
    // Le démarreur ne comprime que ce que la lumière d'échappement enferme.
    p.starter.compressionRatio = static_cast<float>(ports.trappedCompression);
}

/** En dessous, un moteur n'a plus les accessoires d'une voiture. */
constexpr double kSmallEngineCc = 500.0;

}  // namespace

RotaryGeometry rotaryGeometry(double chamberCc) {
    RotaryGeometry g;
    g.radiusMm = cubeRoot(chamberCc * 1000.0 / (3.0 * kSqrtThree * kRotaryEccentricityShare * kRotaryWidthShare));
    g.eccentricityMm = g.radiusMm * kRotaryEccentricityShare;
    g.widthMm = g.radiusMm * kRotaryWidthShare;
    return g;
}

double rotorPortM2(double chamberM3) {
    const RotaryGeometry shape = rotaryGeometry(chamberM3 * 1e6);
    return kExhaustPortShare * shape.radiusMm * shape.widthMm * 1e-6;
}

float rotaryCompressionRatio(Aspiration aspiration) {
    return static_cast<float>(compressionOf(aspiration, kRotaryCompressionNatural, kRotaryCompressionBoosted));
}

double rotaryWallRatio(float compressionRatio) {
    // Sans dimension : à proportions égales, le rapport ne dépend pas de la taille. On le calcule à R = 1.
    const double ratio = static_cast<double>(compressionRatio);
    const double volume = 3.0 * kSqrtThree * kRotaryEccentricityShare * kRotaryWidthShare;
    const double clearance = volume / (ratio - 1.0);
    // Au point mort haut, la chambre est une longue lame : la corde entre deux sommets, sur la largeur du rotor.
    const double length = kSqrtThree;
    const double height = clearance / (length * kRotaryWidthShare);
    const double rotarySurface = 2.0 * length * kRotaryWidthShare + 2.0 * length * height;
    // Le cylindre carré de même volume : deux disques et le peu de chemise découverte.
    const double side = cubeRoot(volume * 1e9 / 0.7854) / 1000.0;
    const double disc = 0.7854 * side * side;
    const double pistonSurface = 2.0 * disc + 3.141592653589793 * side * (clearance / disc);
    return rotarySurface / pistonSurface;
}

double rotaryEfficiencyShare(Aspiration aspiration) {
    const double compression = compressionOf(aspiration, kRotaryCompressionNatural, kRotaryCompressionBoosted);
    const double pistonCompression = compressionOf(aspiration, kPistonCompressionNatural, kPistonCompressionBoosted);
    const double wall = rotaryWallRatio(static_cast<float>(compression));
    return ottoEfficiency(compression) / ottoEfficiency(pistonCompression) * (1.0 - kWallLossPerRatio * (wall - 1.0)) * (1.0 - kApexLeakLoss);
}

double rotaryCycleEfficiency(double compressionRatio) {
    return ottoEfficiency(compressionRatio) * (1.0 - kWallLossPerRatio * (rotaryWallRatio(static_cast<float>(compressionRatio)) - 1.0));
}

const ExhaustSpec& exhaustSpec(Exhaust exhaust) {
    static const ExhaustSpec stock{2.6f, 0.45f, 0.45f, 700.0f, 0.05f, 1.0f, 1.0f};
    static const ExhaustSpec sport{2.2f, 0.85f, 1.0f, 1500.0f, 0.04f, 0.35f, 2.0f};
    static const ExhaustSpec straight{1.8f, 1.3f, 1.5f, 2400.0f, 0.045f, 0.15f, 3.0f};
    static const ExhaustSpec noMuffler{2.0f, 1.15f, 1.4f, 2000.0f, 0.045f, 0.25f, 2.5f};
    static const ExhaustSpec noResonator{2.4f, 0.5f, 0.6f, 800.0f, 0.05f, 1.0f, 1.1f};
    static const ExhaustSpec quiet{2.8f, 0.3f, 0.3f, 500.0f, 0.055f, 0.6f, 0.6f};
    // La chambre de détente : un long tube (collecteur, cônes et pointe, de l'ordre de 2 m) qui résonne grave, une pointe étroite et
    // un petit silencieux garni, entre la ligne sport et la directe pour le souffle de sortie (supposé, comme les autres lignes).
    static const ExhaustSpec expansion{2.2f, 1.0f, 1.2f, 1800.0f, 0.045f, 0.3f, 2.5f};
    // La sortie courte : la ligne directe, dans un tube d'un mètre.
    static const ExhaustSpec shortPipe{1.0f, 1.3f, 1.5f, 2400.0f, 0.045f, 0.15f, 3.0f};
    // Clapets ouverts : entre la ligne sport et la directe, à mi-chemin (supposé).
    static const ExhaustSpec valved{2.0f, 1.1f, 1.25f, 2000.0f, 0.042f, 0.25f, 2.5f};
    switch (exhaust) {
        case Exhaust::Sport: return sport;
        case Exhaust::Straight: return straight;
        case Exhaust::Short: return shortPipe;
        case Exhaust::Valved: return valved;
        case Exhaust::Expansion: return expansion;
        case Exhaust::MufflerDelete: return noMuffler;
        case Exhaust::ResonatorDelete: return noResonator;
        case Exhaust::Quiet: return quiet;
        case Exhaust::Stock: break;
    }
    return stock;
}

float popsPerSecond(PopLevel level) {
    switch (level) {
        case PopLevel::Light: return 1.5f;
        case PopLevel::Strong: return 7.0f;
        case PopLevel::Off: break;
    }
    return 0.0f;
}

float fullRangeMultiplier(float idle, float redline) {
    return (redline - idle) / (kCarRedlineRpm - kCarIdleRpm);
}

float EngineProfile::fromCarRpm(float carRpm) const {
    if (carRpm < kMinCarRpm) return 0.0f;
    if (carRpm < kCarIdleRpm) return idleRpm * carRpm / kCarIdleRpm;
    const float above = (carRpm - kCarIdleRpm) * revMultiplier;
    const float room = km::max(redlineRpm - idleRpm, 1.0f);
    const float knee = room * kSoftCeilingFrom;
    const float rest = room - knee;
    const float climbed = above <= knee ? above : knee + rest * km::tanh((above - knee) / rest);
    return idleRpm + climbed;
}

float EngineConfig::cylinderCc() const {
    return static_cast<float>(displacementCc) / static_cast<float>(cylinders);
}

double EngineConfig::effectiveBoreMm() const {
    if (layout != Layout::Rotary) return static_cast<double>(boreMm);
    return cubeRoot(static_cast<double>(displacementCc) / rotors() * 1000.0 / 0.7854);
}

float EngineConfig::strokeMm() const {
    // Un rotatif n'a pas de course : le cylindre carré de sa chambre, celui que son profil donne déjà à la ligne.
    if (layout == Layout::Rotary) return static_cast<float>(effectiveBoreMm());
    const float boreCm = static_cast<float>(boreMm) / 10.0f;
    return cylinderCc() / (static_cast<float>(km::kPi) / 4.0f * boreCm * boreCm) * 10.0f;
}

float EngineConfig::idleSpeedRpm() const {
    if (idleRpm > 0) return km::coerceIn(static_cast<float>(idleRpm), static_cast<float>(kIdleLeastRpm), static_cast<float>(kIdleMostRpm));
    return km::coerceAtLeast(900.0f - 0.25f * cylinderCc(), 600.0f) + (burnsDiesel() ? 80.0f : 0.0f);
}

EngineProfile EngineConfig::toProfile() const {
    const bool isDiesel = burnsDiesel();
    const float cc = cylinderCc();
    const float idle = idleSpeedRpm();
    const float redline = static_cast<float>(redlineRpm);
    const ExhaustSpec& spec = exhaustSpec(exhaust);

    // Au-delà des tableaux, rien ne s'écrit : la CLI refuse ce nombre, et le site ne le propose pas.
    const int count = cylinders < 1 ? 1 : (cylinders > kMaxCylinders ? kMaxCylinders : cylinders);
    EngineProfile p;
    p.cylinders = count;
    p.firingCount = count;
    p.idleRpm = idle;
    p.redlineRpm = redline;
    p.revMultiplier = revMultiplier > 0.0f ? revMultiplier : fullRangeMultiplier(idle, redline);

    // Un moteur en ligne à deux turbos, en parallèle ou en séquence : la moitié avant et la moitié arrière ont chacune leur turbine.
    const bool splitInline = layout == Layout::Inline && cylinders >= 4 && aspiration == Aspiration::Turbo && (turboLayout == TurboLayout::TwinParallel || turboLayout == TurboLayout::TwinSequential);
    const Architecture groups = splitInline ? architectureOf(Layout::Inline, count) : Architecture{};
    // Les tubes de série d'un moteur à plat, l'un court et l'autre long : les bouffées arrivent par paires. Un autre collecteur les remet à leur place.
    const bool unevenBoxer = layout == Layout::Boxer && headers == Headers::Stock;
    for (int i = 0; i < count; ++i) {
        const float even = static_cast<float>(i) / static_cast<float>(cylinders);
        // Temps d'allumage
        if (unevenBoxer && cylinders % 2 == 0) {
            // Collecteur à longueurs inégales : les impulsions arrivent par paires.
            p.firing[i] = even + (i % 2 == 1 ? 0.14f / static_cast<float>(cylinders) : 0.0f);
        } else {
            p.firing[i] = even;
        }
        // Force de chaque explosion
        const float spread = kCylinderSpread[i % kCylinderSpread.size()];
        switch (layout) {
            case Layout::Inline: p.firingGain[i] = spread; break;
            case Layout::V: p.firingGain[i] = spread * (i % 2 == 0 ? 1.0f : 0.96f); break;
            case Layout::Boxer: p.firingGain[i] = spread * (i % 2 == 0 ? 1.0f : (unevenBoxer ? 0.76f : 0.96f)); break;
            // Deux explosions de suite sur une même rangée : le « glouglou ».
            case Layout::CrossPlane: p.firingGain[i] = spread * kCrossPlaneCrowded[i % kCrossPlaneCrowded.size()]; break;
            case Layout::Vr:
            case Layout::W: break;  // voir `applyArchitecture`
            case Layout::Rotary: break;  // voir `applyRotary`
        }
        // Longueurs réalistes : égales en ligne, par rangée en V, très inégales sur un boxer.
        const float headerSpread = kHeaderSpread[i % kHeaderSpread.size()];
        switch (layout) {
            case Layout::Inline:
                p.headerM[i] = 0.62f + 0.05f * headerSpread;
                if (splitInline && groups.order[static_cast<std::size_t>(i)] > count / 2) p.headerM[i] += kRearGroupHeaderM;
                break;
            case Layout::V: p.headerM[i] = (i % 2 == 0 ? 0.55f : 0.72f) + 0.04f * headerSpread; break;
            case Layout::CrossPlane: p.headerM[i] = (kCrossPlaneLeft[i % kCrossPlaneLeft.size()] ? 0.5f : 0.86f) + 0.04f * headerSpread; break;
            case Layout::Boxer: p.headerM[i] = i % 2 == 0 ? 0.48f : 1.05f; break;
            case Layout::Vr:
            case Layout::W: break;  // voir `applyArchitecture`
            case Layout::Rotary: break;
        }
        // La rangée de ce cylindre : en ligne, il n'y en a qu'une. Les petits moteurs rejoignent vite une seule ligne.
        switch (layout) {
            case Layout::Inline: p.bank[i] = 0; break;
            case Layout::CrossPlane: p.bank[i] = kCrossPlaneLeft[i % kCrossPlaneLeft.size()] ? 0 : 1; break;
            default: p.bank[i] = i % 2; break;
        }
    }
    p.routing = routing;
    p.twoBanks = layout != Layout::Inline && cylinders >= 4 && routing != ExhaustRouting::Single;

    p.boreM = static_cast<float>(boreMm) / 1000.0f;
    p.strokeM = strokeMm() / 1000.0f;
    p.exhaust = exhaust;
    p.mufflerSize = mufflerSize();
    p.diesel = isDiesel;
    p.turbo = aspiration == Aspiration::Turbo;
    p.supercharged = aspiration == Aspiration::Supercharger;
    if (p.supercharged) {
        // La respiration n'est connue que du groupe : à 1 ici, ce qui ne sert qu'au son sans modèle de conduite.
        const SuperchargerSpec charger = superchargerSpecFor(*this, 1.0, 1.0);
        p.superchargerKind = superchargerKind;
        p.superchargerRatio = static_cast<float>(charger.driveRatio);
        p.superchargerPocketM3 = static_cast<float>(charger.rotorVolumeM3 / charger.pulsesPerTurn);
        p.superchargerInnerPressure = static_cast<float>(charger.innerPressure);
    }
    p.pops = isDiesel ? PopLevel::Off : pops;
    // Grosse cylindrée : plus de carburant imbrûlé. La turbine absorbe une partie de l'onde.
    p.popForce = km::pow(km::coerceIn(cc / 500.0f, 0.4f, 3.0f), 0.3f) * (aspiration == Aspiration::Turbo ? 0.72f : 1.0f);
    // Le tube résonne selon sa longueur ; un gros cylindre pousse plus d'air, plus grave.
    p.popBodyHz = 520.0f / (2.0f * spec.pipeM) * km::pow(km::coerceIn(500.0f / cc, 0.3f, 2.5f), 0.2f);
    p.turboRelease = turboRelease;
    // Des aubes règlent la pression sans wastegate : il n'y a rien à mettre à l'air libre.
    p.openWastegate = openWastegate && p.turbo && !variableGeometry;
    p.turbines = p.turbo && (turboLayout == TurboLayout::TwinParallel || turboLayout == TurboLayout::TwinSequential) ? 2 : 1;
    p.turbineEntries = p.turbo && twinScroll ? 2 : 1;
    p.boostBar = boostBar;
    p.airFilter = airFilter;
    if (airFilter == AirFilter::Stacks) {
        p.stackM = static_cast<float>(stackLengthM(*this));
        p.stackRadiusM = static_cast<float>(revforge::stackRadiusM(*this));
    }
    p.camshaft = valvetrain();
    // L'affolement des soupapes et les poussoirs : rien sans soupapes (rotatif, deux-temps).
    p.valves = valvetrainProfileOf(*this);

    // Le démarreur dépend de ce qu'il doit lancer : la puissance suit la cylindrée et la compression.
    // Un rotatif se lance comme le quatre temps de deux fois sa cylindrée : il comprime autant à chaque tour.
    const float litres = static_cast<float>(sweptCcPerTwoTurns()) / 1000.0f;
    StarterSpec& s = p.starter;
    s.kind = (cylinders >= 8 || litres > 4.5f) ? StarterKind::Direct : StarterKind::Reduction;
    // Un moteur suralimenté comprime moins pour ne pas détoner, quelle que soit la façon dont il l'est.
    s.compressionRatio = isDiesel ? 18.0f : (aspiration != Aspiration::Natural ? 9.5f : 10.5f);
    if (compressionRatio > 0.0f) {
        // Un autre taux : le démarreur comprime autre chose, et la soupape d'échappement s'ouvre sur un gaz plus ou moins détendu.
        const float stock = s.compressionRatio;
        s.compressionRatio = compressionRatioOf(*this);
        const float release = static_cast<float>(releasePressureShare(static_cast<double>(s.compressionRatio), static_cast<double>(stock)));
        for (int i = 0; i < cylinders; ++i) p.firingGain[i] *= release;
        p.dieselKnockScale = revforge::dieselKnockScale(*this);
    }
    s.powerKw = (0.75f + 0.38f * litres) * (isDiesel ? 1.15f : 1.0f);
    s.ringTeeth = static_cast<int>(km::coerceIn(105.0f + 9.0f * litres, 110.0f, 170.0f));
    if (s.kind == StarterKind::Direct) {
        s.pinionTeeth = 9;
        s.helixDeg = 0.0f;
        s.reduction = 1.0f;
        s.commutatorBars = 31;
        s.motorFreeRpm = 4000.0f;
        s.motorInertia = 0.0009f + 0.0001f * litres;
    } else {
        s.pinionTeeth = 10;
        s.helixDeg = isDiesel ? 8.0f : 14.0f;
        // Un diesel se lance plus lentement : réduction plus forte, pour vaincre sa compression.
        s.reduction = isDiesel ? 4.4f : 3.6f;
        s.commutatorBars = 23;
        s.motorFreeRpm = 16500.0f;
        s.motorInertia = 0.00008f + 0.00001f * litres;
    }
    // Sous un demi-litre, un démarreur de voiture serait bien trop gros : son induit, vu à travers sa réduction, pèserait trente fois le vilebrequin d'un 50,
    // et ses explosions se perdraient à l'entraîner. La puissance suit alors la cylindrée comme une surface (0,35 kW pour un 125, 0,2 pour un 50), et
    // l'induit garde ses proportions : la puissance en cube de sa taille, l'inertie en puissance cinq (supposé).
    if (smallEngineShare() < 1.0) {
        const double share = smallEngineShare();
        s.powerKw *= static_cast<float>(share);
        s.motorInertia *= static_cast<float>(portable::exp(portable::log(share) * 5.0 / 3.0));
    }
    if (layout == Layout::Rotary) applyRotary(*this, p);
    else if (twoStroke()) applyTwoStroke(*this, p);
    // Un VR, un W, ou plus de douze cylindres : l'ordre d'allumage réel, ses intervalles et ses culasses (quatre temps seulement).
    else if (ownArchitecture(*this)) applyArchitecture(*this, p);
    if (headers != Headers::Stock && layout != Layout::Rotary && !twoStroke()) applyHeaders(*this, p, splitInline);
    // La chambre de détente, accordée sur ce moteur : sur un quatre-temps (CLI seulement), sur l'ouverture de sa soupape.
    if (exhaust == Exhaust::Expansion) p.chamber = expansionChamberFor(*this);
    // Après le rotatif : les explosions inégales d'une pipe commune se posent sur les siennes.
    if (hasCarburetor(*this)) applyCarburetor(*this, p);
    if (directInjected(*this) || particulateFiltered(*this) || commonRailed(*this) || recirculated(*this)) applyInjection(*this, p);
    // La came, si ce n'est pas celle d'origine : son calage, sa bouffée, ses gaz résiduels.
    if (!camIsStock(*this)) applyCam(*this, p);
    return p;
}

double EngineConfig::smallEngineShare() const {
    if (displacementCc >= kSmallEngineCc) return 1.0;
    return portable::exp(portable::log(std::max(static_cast<double>(displacementCc), 1.0) / kSmallEngineCc) * 2.0 / 3.0);
}

EngineProfile electricProfile() {
    EngineProfile p;
    p.cylinders = 2;  // virtuel
    p.firingCount = 0;
    p.idleRpm = kElectricIdleRpm;
    p.redlineRpm = 12000.0f;
    p.revMultiplier = fullRangeMultiplier(p.idleRpm, p.redlineRpm);
    p.electric = true;
    return p;
}

int displacementForStroke(int boreMm, int cylinders, double strokeMm) {
    const double boreCm = static_cast<double>(boreMm) / 10.0;
    const double cc = km::kPi / 4.0 * boreCm * boreCm * (strokeMm / 10.0) * static_cast<double>(cylinders);
    return static_cast<int>(std::floor(cc + 0.5));
}

}  // namespace revforge
