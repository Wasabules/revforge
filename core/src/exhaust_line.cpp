#include "exhaust_line.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "portable_math.hpp"

namespace revforge {

/**
 * Un tronçon : longueur (m), section par rapport au tube, pertes aux parois et absorption. Ou, si `branchLitres` n'est
 * pas nul, un résonateur de Helmholtz greffé sur le côté, accordé sur le bourdonnement (voir `compute`).
 */
struct ExhaustSection {
    double length;
    double area;
    double wallLoss;    // néper/m/√Hz : une paroi nue, ou les canaux d'un catalyseur
    double absorption;  // néper/m/Hz : chambre garnie, tant que la garniture n'a pas tout pris (`kLiningHz`)
    bool stretches;     // les tubes suivent la longueur de la voiture, pas les volumes
    double fibre = 0.0;  // néper/m à 1 kHz, en f^0,45 : tube perforé dans la laine, qui laisse passer les graves, et l'aigu dans son axe
    double branchLitres = 0.0;  // pour un tube de `kBranchTubeM`
    double scatter = 0.0;  // part des aigus qui ne traverse pas la chambre en ligne droite, et s'y diffuse
    double can = 0.0;      // section de la caisse autour d'un tube perforé, par rapport au tube (0 : celle du tronçon)
};

namespace {

using Section = ExhaustSection;

constexpr std::size_t kMaxDiffusers = 4;

constexpr double kPi = 3.141592653589793;
constexpr double kSoundSpeed = 500.0;  // m/s, gaz chaud
constexpr double kAirDensity = 0.6;    // kg/m³, gaz chaud
// Le débit et la température font bouger les résonances d'un instant à l'autre. Vers les aigus, les allers-retours
// se brouillent donc en moyenne, et il reste le trajet direct. Sans cela, la ligne forme un peigne de bosses
// régulières et fixes, qui sonne comme une canette, et que de vrais moteurs n'ont pas.
constexpr double kBlurFromHz = 700.0;
constexpr double kBlurPerKhz2 = 1.0;  // néper/m, au carré des kHz au-dessus de kBlurFromHz
constexpr double kBlurMax = 8.0;      // néper/m : les allers-retours sont déjà éteints, et l'exponentielle reste calculable

constexpr double kWall = 0.008;
// Laine de 100 kg/m³ dans le gaz chaud, autour d'un tube perforé : environ 52 dB/m à 1 kHz (Lee, 2005, et dispersion calculée).
constexpr double kWool = 6.0;
// Le nid d'abeille d'un catalyseur : des canaux d'un millimètre (400 par pouce carré, r = 0,55 mm), où le son s'use par viscosité et
// conduction, en √f comme dans le filtre à particules ci-dessous. Dans un gaz à 900 K (ν = 1e-4 m²/s), 0,08 Np/m/√Hz ; le monolithe tient un peu
// plus de la moitié de la longueur du catalyseur, ses cônes font le reste. En proportion de f, comme avant, il ôtait 23 dB à 10 kHz au lieu de 10.
constexpr double kHoneycomb = 0.046;
// Une garniture prend d'autant plus que la fréquence monte, jusqu'à tout prendre de ce qui la touche : au-delà, elle ne peut pas faire mieux.
constexpr double kLiningHz = 3000.0;
// Un tube perforé dans la laine laisse en plus passer l'aigu dans son axe : dès que l'onde est plus courte que deux diamètres, elle file droit sans la
// toucher. Calculé (modes de révolution, laine à 100 kg/m³ qui réagit en volume, gaz chaud, tubes de 55 à 100 mm) : la perte culmine vers
// f·D/c = 0,45, n'est plus que de 3,2 Np/m à 1,1, et tombe ensuite à peu près en f^-1,6.
constexpr double kBeamLoss = 3.2;
constexpr double kBeamAt = 1.1;
constexpr double kBeamSlope = 1.6;
constexpr double kBranchQ = 8.0;
// Un résonateur suit le moteur, comme le tube : le même volume pour tous étouffait les petites voitures, de 3 à 5 dB au registre néerlandais.
constexpr double kBranchTubeM = 0.05;
// Au-dessus de sa première fréquence transversale (Bessel : j'₁₁ = 1,841), une chambre n'est plus un tube : l'aigu y rebondit en tous
// sens, et n'en sort que par ses ouvertures. C'est l'acoustique d'une salle, à l'échelle du silencieux : une énergie qui décroît en
// 4V/(c·A), A comptant les ouvertures et ce que prend la tôle (0,08, supposé, avec ses cloisons perforées).
constexpr double kFirstCrossMode = 1.841;
constexpr double kShellAbsorption = 0.08;
// La garniture d'une chambre prend selon la fréquence : comptée au milieu des aigus.
constexpr double kScatterHz = 3000.0;
// Impédance de source, en ρc/S : un multicylindre tend vers 1, à un facteur 2 près. Elle amortit les résonances du tube.
constexpr double kSourceImpedance = 2.0;
// Entrée et sortie décalées, l'aigu n'a pas de chemin droit ; un tube perforé en garde une part, qui file dans son axe (supposé).
constexpr double kOffset = 1.0;
constexpr double kPerforated = 0.85;
// Le gaz d'une chambre change sans cesse de température et de débit : ses modes bougent de plusieurs fois leur largeur, et aucun ne reste marqué. Une
// traînée tirée au hasard, elle, garde les siens : des raies fixes de 4,5 dB d'écart type autour de 4 kHz, comme dans un tube, quand dix-neuf vraies montées
// en ont 0,8 (1,8 au plus). La chambre étale donc l'aigu dans le temps sans toucher à son spectre : on lui ôte ses creux et ses bosses, jusqu'à celui-ci.
constexpr double kDeepestNotch = 0.05;
// Le filtre à particules : un monolithe de 15 cm, dont le son ne passe que par les canaux d'entrée, un tiers de la section
// frontale (2,5 fois le tube, à 1,25 fois la cylindrée). Ses canaux de 1,1 mm perdent par viscosité et conduction :
// α = (1/(r·c))·√(νω/2)·(1 + (γ − 1)/√Pr), soit 0,0675 Np/m/√Hz à r = 0,55 mm et ν = 5e-5 m²/s (Kirchhoff).
constexpr double kFilterLengthM = 0.15;
constexpr double kFilterAreaShare = 2.5;
constexpr double kFilterWallLoss = 0.0675;

// Origine : un catalyseur, un résonateur accordé, et un silencieux à deux chambres (une fois replié, c'est un 3 passes). La section de ses chambres
// tient en moyenne le niveau à l'arrêt d'une quarantaine de voitures de série du registre néerlandais, de la 106 à la Viper (−2,3 dB, écart type 4,6).
constexpr std::array<Section, 10> kStock{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.26, 3.5, kHoneycomb, 0.0, false},  // catalyseur
    {1.15, 1.0, kWall, 0.0, true},
    {0.0, 1.0, 0.0, 0.0, false, 0.0, 4.0},  // résonateur, et sa chambre
    {0.30, 2.5, kWall, 0.0004, false, 0.0, 0.0, kPerforated},
    {0.90, 1.0, kWall, 0.0, true},
    {0.20, 4.5, kWall, 0.0006, false, 0.0, 0.0, kOffset},
    {0.12, 0.9, kWall, 0.0, false},
    {0.24, 4.5, kWall, 0.0012, false, 0.0, 0.0, kOffset},
    {0.45, 1.0, kWall, 0.0, false},        // sortie
}};
// Sport : un catalyseur plus libre, un tube plus gros, et un silencieux droit garni, de la taille de ceux du commerce (trois fois la cylindrée,
// contre dix à douze pour un silencieux de série) : il retient surtout les médiums.
constexpr std::array<Section, 5> kSport{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.20, 3.0, kHoneycomb * 0.85, 0.0, false},
    {2.65, 1.2, kWall, 0.0, true},
    {0.40, 8.0, kWall, 0.0, false, kWool * 0.2, 0.0, kPerforated},
    {0.35, 1.2, kWall, 0.0, false},
}};
constexpr std::array<Section, 2> kStraight{{
    {0.40, 1.0, kWall, 0.0, false},
    {3.55, 1.3, kWall, 0.0, true},
}};
// Clapets ouverts, la ligne d'une sportive moderne : un catalyseur métallique, un gros tube, et un silencieux que le gaz traverse par un
// tube perforé, sans détour. Les graves n'y voient qu'un tube ; les aigus s'échappent par les trous dans la caisse vide et y rebondissent.
constexpr std::array<Section, 5> kValved{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.12, 3.0, kHoneycomb, 0.0, false},
    {2.65, 1.3, kWall, 0.0, true},
    {0.30, 1.3, kWall, 0.0, false, 0.0, 0.0, kPerforated, 12.0},
    {0.35, 1.3, kWall, 0.0, false},
}};
// La sortie courte : une descente de turbine, ou un collecteur, et soixante centimètres de tube. Elle ne suit pas la longueur de la voiture.
constexpr std::array<Section, 2> kShort{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.60, 1.3, kWall, 0.0, false},
}};
// Silencieux arrière retiré, un tube à la place : le catalyseur et le résonateur restent.
constexpr std::array<Section, 6> kNoMuffler{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.26, 3.5, kHoneycomb, 0.0, false},
    {1.15, 1.0, kWall, 0.0, true},
    {0.0, 1.0, 0.0, 0.0, false, 0.0, 4.0},
    {0.30, 2.5, kWall, 0.0004, false, 0.0, 0.0, kPerforated},
    {1.90, 1.0, kWall, 0.0, true},
}};
// Résonateur retiré : tout le reste de la ligne d'origine. Il change peu le niveau, mais le bourdonnement revient.
constexpr std::array<Section, 7> kNoResonator{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.26, 3.5, kHoneycomb, 0.0, false},
    {2.35, 1.0, kWall, 0.0, true},
    {0.20, 4.5, kWall, 0.0006, false, 0.0, 0.0, kOffset},
    {0.12, 0.9, kWall, 0.0, false},
    {0.24, 4.5, kWall, 0.0012, false, 0.0, 0.0, kOffset},
    {0.45, 1.0, kWall, 0.0, false},
}};
// Berline très insonorisée : un résonateur plus gros, un silencieux central, et un arrière plus volumineux.
constexpr std::array<Section, 11> kQuiet{{
    {0.40, 1.0, kWall, 0.0, false},
    {0.28, 3.5, kHoneycomb, 0.0, false},
    {0.90, 1.0, kWall, 0.0, true},
    {0.0, 1.0, 0.0, 0.0, false, 0.0, 6.0},
    {0.30, 3.0, kWall, 0.0006, false, 0.0, 0.0, kPerforated},
    {0.95, 1.0, kWall, 0.0, true},
    {0.22, 9.0, kWall, 0.0008, false, 0.0, 0.0, kOffset},
    {0.12, 0.9, kWall, 0.0, false},
    {0.26, 9.0, kWall, 0.0012, false, 0.0, 0.0, kOffset},
    {0.12, 1.0, kWall, 0.0, false},
    {0.45, 1.0, kWall, 0.0, false},
}};

// ── La chambre de détente d'un deux-temps : voir « Le deux-temps » dans docs/modele.md ──
// Un cône se calcule par marches de section constante : huit dans le diffuseur, six dans le cône de retour, assez fines pour que
// l'onde y voie une pente, et non une marche (chacune fait de 4 à 9 cm sur la chambre de la Saab).
constexpr int kDiffuserSteps = 8;
constexpr int kBaffleSteps = 6;
// Derrière la pointe, un silencieux droit garni, de dix fois sa section (supposé : celui d'une moto de route ; sa garniture pèse sur
// l'accord, donc sur le couple), puis une sortie un peu plus large que la pointe, qui suit la longueur de la voiture.
constexpr double kChamberSilencerM = 0.40;
constexpr double kChamberSilencerArea = 10.0;
constexpr double kChamberTailM = 0.50;
constexpr double kChamberTailArea = 1.3;
constexpr int kMaxChamberSections = 6 + kDiffuserSteps + kBaffleSteps;

/** Les tronçons d'une chambre, en part de `baseArea`, pour `chambers` chambres en parallèle. Renvoie leur nombre. */
int expansionSections(const ExpansionChamber& c, int chambers, double baseArea, std::array<ExhaustSection, kMaxChamberSections>& out) {
    const double count = static_cast<double>(chambers < 1 ? 1 : chambers);
    const auto share = [&](double diameter) { return count * kPi * diameter * diameter / 4.0 / baseArea; };
    const double header = static_cast<double>(c.headerDiameterM);
    const double belly = static_cast<double>(c.bellyDiameterM);
    const double stinger = static_cast<double>(c.stingerDiameterM);
    int n = 0;
    out[static_cast<std::size_t>(n++)] = {static_cast<double>(c.headerM), share(header), kWall, 0.0, false};
    // Un cône : le diamètre varie linéairement, la marche prend celui de son milieu.
    for (int k = 0; k < kDiffuserSteps; ++k) {
        const double d = header + (belly - header) * (static_cast<double>(k) + 0.5) / kDiffuserSteps;
        out[static_cast<std::size_t>(n++)] = {static_cast<double>(c.diffuserM) / kDiffuserSteps, share(d), kWall, 0.0, false};
    }
    out[static_cast<std::size_t>(n++)] = {static_cast<double>(c.bellyM), share(belly), kWall, 0.0, false};
    for (int k = 0; k < kBaffleSteps; ++k) {
        const double d = belly + (stinger - belly) * (static_cast<double>(k) + 0.5) / kBaffleSteps;
        out[static_cast<std::size_t>(n++)] = {static_cast<double>(c.baffleM) / kBaffleSteps, share(d), kWall, 0.0, false};
    }
    out[static_cast<std::size_t>(n++)] = {static_cast<double>(c.stingerM), share(stinger), kWall, 0.0, false};
    out[static_cast<std::size_t>(n++)] = {kChamberSilencerM, share(stinger) * kChamberSilencerArea, kWall, 0.0006, false, kWool * 0.32};
    out[static_cast<std::size_t>(n++)] = {kChamberTailM, share(stinger) * kChamberTailArea, kWall, 0.0, true};
    return n;
}

/**
 * La perte d'un tronçon pour une onde qui le parcourt dans le temps, évaluée à 300 Hz, l'essentiel d'une bouffée. Aux parois, la couche
 * limite de Kirchhoff (de l'ordre de 0,012 Np/m dans un tube de 4 cm de gaz chaud) et le frottement turbulent d'un écoulement de
 * 100 m/s (Fanning 0,005 : environ 0,04 Np/m) ; la réponse du son, elle, compte plus large (`kWall`), brouillage compris.
 */
double lossAt300Hz(const ExhaustSection& s) {
    constexpr double kHz = 300.0;
    constexpr double kWallTimeDomain = 0.05;
    constexpr double kRootHz = 17.320508075688775;
    return kWallTimeDomain + (s.wallLoss - kWall) * kRootHz + s.absorption * kHz + (s.fibre > 0.0 ? s.fibre * portable::pow(kHz / 1000.0, 0.45) : 0.0);
}

/** Ce que la garniture d'une chambre prend à cette fréquence, en néper/m. `tubeM` : le diamètre du tube qui en ressort. */
double liningLoss(const ExhaustSection& s, double hz, double tubeM) {
    const double over = hz / kLiningHz;
    const double lining = s.absorption * hz / std::sqrt(1.0 + over * over);
    if (s.fibre <= 0.0 || hz <= 0.0) return lining;
    const double wool = lining + s.fibre * std::pow(hz / 1000.0, 0.45);
    const double beam = kBeamLoss * std::pow(kBeamAt * kSoundSpeed / (hz * tubeM), kBeamSlope);
    return wool * beam / std::sqrt(wool * wool + beam * beam);
}

/** Le tube qui ressort de ce tronçon : celui du suivant (m). */
double tubeAfterM(const ExhaustSection* sections, std::size_t count, std::size_t i, double baseArea) {
    return std::sqrt(4.0 * baseArea * sections[std::min(i + 1, count - 1)].area / kPi);
}

/** Une chambre qui diffuse : la part des aigus qu'elle prend, sa première fréquence (Hz) et la décroissance de son énergie (s). */
struct Diffuser {
    double share, fromHz, decayS;
};

/** La chambre de ce tronçon, pour un tube de `baseArea` ; `share` nul s'il n'en a pas. */
Diffuser diffuserOf(const ExhaustSection& s, double baseArea, double tubeM) {
    if (s.scatter <= 0.0) return {0.0, 1.0, 0.0};
    const double shell = baseArea * (s.can > 0.0 ? s.can : s.area);
    const double diameter = std::sqrt(4.0 * shell / kPi);
    const double volume = shell * s.length;
    // Deux ouvertures, de la section du tube qui la traverse, ou du tube nu.
    const double openings = 2.0 * baseArea * (s.can > 0.0 ? s.area : 1.0);
    const double walls = kPi * diameter * s.length + 2.0 * shell;
    const double lining = 2.0 * liningLoss(s, kScatterHz, tubeM);
    const double perSecond = kSoundSpeed * ((openings + kShellAbsorption * walls) / (4.0 * volume) + lining);
    return {s.scatter, kFirstCrossMode * kSoundSpeed / (kPi * diameter), 1.0 / perSecond};
}

struct Complex {
    double re, im;
};

inline Complex operator*(Complex a, Complex b) { return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re}; }
inline Complex operator+(Complex a, Complex b) { return {a.re + b.re, a.im + b.im}; }
inline Complex scaled(Complex a, double k) { return {a.re * k, a.im * k}; }

inline Complex inverse(Complex a) {
    const double d = a.re * a.re + a.im * a.im;
    return {a.re / d, -a.im / d};
}

/** Matrice de transfert d'une ligne : (pression, débit) d'entrée en fonction de ceux de sortie. */
struct Matrix {
    Complex a, b, c, d;
};

inline Matrix operator*(const Matrix& x, const Matrix& y) {
    return {x.a * y.a + x.b * y.c, x.a * y.b + x.b * y.d, x.c * y.a + x.d * y.c, x.c * y.b + x.d * y.d};
}

/** Tube à pertes : κ = ω/c - jα, donc cos(κL) et sin(κL) d'un argument complexe. */
inline Matrix tube(double omega, double alpha, double length, double impedance) {
    const double phase = omega / kSoundSpeed * length;
    const double decay = alpha * length;
    const double cosPhase = std::cos(phase), sinPhase = std::sin(phase);
    const double up = std::exp(decay), down = 1.0 / up;
    const double ch = 0.5 * (up + down), sh = 0.5 * (up - down);
    // cos(a - jb) = cos a · ch b + j sin a · sh b ;  sin(a - jb) = sin a · ch b - j cos a · sh b.
    const Complex cosine{cosPhase * ch, sinPhase * sh};
    const Complex sine{sinPhase * ch, -cosPhase * sh};
    const Complex jSine{-sine.im, sine.re};
    return {cosine, scaled(jSine, impedance), scaled(jSine, 1.0 / impedance), cosine};
}

/** Levine et Schwinger, par l'ajustement de Silva, Guillemain, Kergomard, Mallaroni et Norris (2009) : |R| et l/a. */
void outletReflection(double ka, double& magnitude, double& lengthOverRadius) {
    const double x2 = ka * ka;
    const double x4 = x2 * x2;
    const double x6 = x4 * x2;
    magnitude = (1.0 + 0.800 * x2) / (1.0 + 1.300 * x2 + 0.266 * x4 + 0.0263 * x6);
    lengthOverRadius = 0.6133 * (1.0 + 0.0599 * x2) / (1.0 + 0.238 * x2 - 0.0153 * x4 + 0.00150 * x6);
}

/** Impédance de la bouche, normalisée par ρc/S : R = -|R|·exp(-2j·k·l), et Z = (1 + R) / (1 - R). */
Complex outletImpedance(double ka) {
    double magnitude = 0.0, length = 0.0;
    outletReflection(ka, magnitude, length);
    const double angle = 2.0 * ka * length;
    const Complex r{-magnitude * std::cos(angle), magnitude * std::sin(angle)};
    return Complex{1.0 + r.re, r.im} * inverse(Complex{1.0 - r.re, -r.im});
}

}  // namespace

double ExhaustLine::outletReflectionMagnitude(double ka) {
    double magnitude = 0.0, length = 0.0;
    outletReflection(ka, magnitude, length);
    return magnitude;
}

double ExhaustLine::outletEndCorrection(double ka) {
    double magnitude = 0.0, length = 0.0;
    outletReflection(ka, magnitude, length);
    return length;
}

double ExhaustLine::chamberLossDb(double hz, double length, double areaRatio) {
    const double omega = 2.0 * kPi * hz;
    const double pipeArea = 1e-3;
    const double z0 = kAirDensity * kSoundSpeed / pipeArea;
    const Matrix chamber = tube(omega, 0.0, length, z0 / areaRatio);
    // Sortie anéchoïque : A + B/Z0 + C·Z0 + D, définition de la perte par transmission à sections égales.
    const Complex sum = chamber.a + scaled(chamber.b, 1.0 / z0) + scaled(chamber.c, z0) + chamber.d;
    return 20.0 * std::log10(0.5 * std::sqrt(sum.re * sum.re + sum.im * sum.im));
}

double ExhaustLine::lossDb(double fromHz, double toHz) const {
    double sum = 0.0;
    int count = 0;
    for (int k = 1; k <= kFftSize / 2; ++k) {
        const double hz = static_cast<double>(k) * static_cast<double>(sr_) / kFftSize;
        if (hz < fromHz || hz >= toHz) continue;
        const double value = static_cast<double>(outlet_[static_cast<std::size_t>(k)]);
        sum += value * value;
        ++count;
    }
    return count == 0 ? 0.0 : -10.0 * std::log10(std::max(sum / count, 1e-20));
}

namespace {

/** La loi d'origine, la cylindrée seule : 50 mm pour deux litres. */
double pipeForDisplacement(double displacementM3) { return std::clamp(0.05 * std::sqrt(displacementM3 / 0.002), 0.032, 0.09); }

/** Les tronçons d'une ligne, hors chambre de détente. */
struct Sections {
    const Section* data;
    std::size_t count;
};
Sections sectionsOf(Exhaust exhaust) {
    switch (exhaust) {
        case Exhaust::Sport: return {kSport.data(), kSport.size()};
        case Exhaust::Straight: return {kStraight.data(), kStraight.size()};
        case Exhaust::MufflerDelete: return {kNoMuffler.data(), kNoMuffler.size()};
        case Exhaust::ResonatorDelete: return {kNoResonator.data(), kNoResonator.size()};
        case Exhaust::Quiet: return {kQuiet.data(), kQuiet.size()};
        case Exhaust::Short: return {kShort.data(), kShort.size()};
        case Exhaust::Valved: return {kValved.data(), kValved.size()};
        case Exhaust::Stock:
        case Exhaust::Expansion: break;
    }
    return {kStock.data(), kStock.size()};
}

/** Assez pour la plus longue des lignes, hors chambre de détente. */
constexpr std::size_t kMostSections = 12;

/**
 * La même ligne avec un silencieux de ce volume, en part du sien : des chambres plus larges, une garniture plus longue. C'est tout ce qui vient
 * après le dernier tube qui suit la voiture ; le résonateur, au milieu, ne change pas. `out` : où l'écrire.
 */
Sections withMuffler(Sections line, double size, std::array<Section, kMostSections>& out) {
    if (size == 1.0) return line;
    std::size_t rear = line.count;
    for (std::size_t i = 0; i < line.count; ++i) {
        out[i] = line.data[i];
        if (line.data[i].stretches) rear = i + 1;
    }
    for (std::size_t i = rear; i < line.count; ++i) {
        Section& s = out[i];
        if (s.scatter > 0.0) (s.fibre > 0.0 || s.can > 0.0 ? s.length : s.area) *= size;
    }
    return {out.data(), line.count};
}

}  // namespace

double exhaustPipeM(const EngineProfile& p, int lines) {
    const double displacement = 0.7854 * static_cast<double>(p.boreM) * p.boreM * p.strokeM * p.cylinders / (lines > 1 ? 2.0 : 1.0);
    if (p.rotary || p.twoStroke) return pipeForDisplacement(displacement);
    // Un tube suit surtout la pleine charge : trois quarts de la pression de suralimentation, que le gaz refroidi rend en partie.
    const double charge = p.turbo || p.supercharged ? 1.0 + 0.75 * std::max(static_cast<double>(p.boostBar), 0.0) : 1.0;
    const double asked = 0.05 * std::sqrt(displacement / 0.002 * charge * static_cast<double>(p.redlineRpm) / 6500.0);
    constexpr double kRoomy = 0.075;
    return std::clamp(asked > kRoomy ? kRoomy * portable::pow(asked / kRoomy, 0.75) : asked, 0.032, 0.14);
}

double exhaustOutletRadiusM(const EngineProfile& p) {
    if (p.exhaust == Exhaust::Expansion || p.rotary || p.twoStroke) return 0.5 * exhaustPipeM(p);
    const Sections line = sectionsOf(p.exhaust);
    return 0.5 * exhaustPipeM(p, p.twoBanks || p.routing != ExhaustRouting::Single ? 2 : 1) * std::sqrt(line.data[line.count - 1].area);
}

double plainRunM(Exhaust exhaust, float scale) {
    const Sections line = sectionsOf(exhaust);
    double longest = 0.0, run = 0.0;
    for (std::size_t i = 0; i < line.count; ++i) {
        const Section& s = line.data[i];
        // Un nid d'abeille, une chambre ou un résonateur défont le front ; un tube un peu plus large, non.
        const bool plain = s.wallLoss <= kWall && s.absorption == 0.0 && s.fibre == 0.0 && s.branchLitres == 0.0 && s.area < 2.0;
        run = plain ? run + s.length * (s.stretches ? static_cast<double>(scale) : 1.0) : 0.0;
        longest = std::max(longest, run);
    }
    return longest;
}

struct ExhaustLine::Work {
    std::array<Section, std::max<std::size_t>(kMostSections, static_cast<std::size_t>(kMaxChamberSections))> sections{};
    std::size_t count = 0;
    float scale = 1.0f;
    double baseArea = 0.0, branchOmega = 0.0;
    /** Le filtre à particules après ce tronçon (0 : pas de filtre, voir `compute`). */
    double filterResistance = 0.0;
    std::size_t filterAfter = 0;
    /** Les chambres où l'aigu se brouille. */
    std::array<Diffuser, kMaxDiffusers> rooms{};
    std::size_t roomCount = 0;
    double spreadGain = 0.0;
    enum class Stage { None, Scatter, Flatten, Gather, Transfer, ToTime, Done } stage = Stage::None;
    int bin = 0;
    /** Le moteur préparé d'avance. */
    bool ahead = false;
    EngineProfile profile;

    void start() {
        roomCount = 0;
        for (std::size_t i = 0; i < count && roomCount < rooms.size(); ++i) {
            const Diffuser room = diffuserOf(sections[i], baseArea, tubeAfterM(sections.data(), count, i, baseArea));
            if (room.share > 0.0) rooms[roomCount++] = room;
        }
        bin = 0;
        stage = roomCount > 0 ? Stage::Scatter : Stage::Transfer;
        ahead = false;
    }
};

ExhaustLine::ExhaustLine(float sampleRate) : sr_(sampleRate), work_(std::make_unique<Work>()) {
    fft_.init(kFftSize);
    re_.assign(kFftSize, 0.0f);
    im_.assign(kFftSize, 0.0f);
    // À demi-cadence, la même durée tient en moitié moins de points.
    impulse_.assign(static_cast<std::size_t>(dsp::sameTime(kImpulseLength, sampleRate)), 0.0f);
    outlet_.assign(kFftSize / 2 + 1, 0.0f);
    roomRe_.assign(kFftSize / 2 + 1, 0.0f);
    roomIm_.assign(kFftSize / 2 + 1, 0.0f);
}

ExhaustLine::~ExhaustLine() = default;

const std::vector<float>& ExhaustLine::compute(Exhaust exhaust, float scale, double pipeM, int cylinders, double filterResistance, double mufflerSize) {
    beginLine(exhaust, scale, pipeM, cylinders, filterResistance, mufflerSize);
    return finish();
}

const std::vector<float>& ExhaustLine::computeExpansion(const ExpansionChamber& chamber, int chambers, float scale, double displacementM3) {
    beginExpansion(chamber, chambers, scale, displacementM3);
    return finish();
}

const std::vector<float>& ExhaustLine::compute(const EngineProfile& p) {
    if (!work_->ahead || !(work_->profile == p)) begin(p);
    return finish();
}

const std::vector<float>& ExhaustLine::finish() {
    while (!prepare(kFftSize)) {}
    work_->stage = Work::Stage::None;
    work_->ahead = false;
    startS_ = -1.0f;
    return impulse_;
}

bool ExhaustLine::prepare(int bins) {
    Work& w = *work_;
    switch (w.stage) {
        case Work::Stage::Scatter: scatterRooms(); w.stage = Work::Stage::Flatten; break;
        case Work::Stage::Flatten: flattenRooms(); w.stage = Work::Stage::Gather; break;
        case Work::Stage::Gather: gatherRooms(); w.stage = Work::Stage::Transfer; break;
        case Work::Stage::Transfer:
            transfer(bins);
            if (w.bin > kFftSize / 2) w.stage = Work::Stage::ToTime;
            break;
        case Work::Stage::ToTime: toTime(); w.stage = Work::Stage::Done; break;
        case Work::Stage::None:
        case Work::Stage::Done: break;
    }
    return w.stage == Work::Stage::Done || w.stage == Work::Stage::None;
}

void ExhaustLine::beginLine(Exhaust exhaust, float scale, double pipeM, int cylinders, double filterResistance, double mufflerSize) {
    Work& w = *work_;
    std::array<Section, kMostSections> resized{};
    const auto [sections, count] = withMuffler(sectionsOf(exhaust), mufflerSize, resized);
    std::copy(sections, sections + count, w.sections.begin());
    w.count = count;
    w.scale = scale;
    w.baseArea = kPi * pipeM * pipeM / 4.0;
    // Un résonateur vise le bourdonnement de la croisière : la cadence d'allumage à 2500 tr/min.
    const double branchHz = std::clamp(static_cast<double>(cylinders) / 2.0 * 2500.0 / 60.0, 60.0, 260.0);
    w.branchOmega = 2.0 * kPi * branchHz;
    // Le filtre suit le catalyseur ; sans catalyseur, le premier tube.
    w.filterAfter = count > 1 && sections[1].wallLoss > kWall ? 1 : 0;
    w.filterResistance = filterResistance;
    w.start();
}

void ExhaustLine::begin(const EngineProfile& p) {
    // Deux rangées séparées : chacune son tube, de section moitié.
    const int lines = p.twoBanks ? 2 : 1;
    if (p.exhaust != Exhaust::Expansion) {
        beginLine(p.exhaust, p.exhaustScale, exhaustPipeM(p, lines), p.cylinders / lines, p.filterResistance, p.mufflerSize);
    } else {
        // La chambre de détente a ses propres pièces, accordées sur ce moteur : une par cylindre, en parallèle.
        const double displacement = 0.7854 * static_cast<double>(p.boreM) * p.boreM * p.strokeM * p.cylinders;
        beginExpansion(p.chamber, (p.twoStroke ? p.pistons : p.cylinders) / lines, p.exhaustScale, displacement / lines);
    }
    work_->profile = p;
    work_->ahead = true;
}

void ExhaustLine::beginExpansion(const ExpansionChamber& chamber, int chambers, float scale, double displacementM3) {
    Work& w = *work_;
    const double diameter = pipeForDisplacement(displacementM3);
    w.baseArea = kPi * diameter * diameter / 4.0;
    std::array<ExhaustSection, kMaxChamberSections> sections{};
    const int count = expansionSections(chamber, chambers, w.baseArea, sections);
    std::copy(sections.begin(), sections.begin() + count, w.sections.begin());
    w.count = static_cast<std::size_t>(count);
    w.scale = scale;
    // Pas de résonateur greffé : la pulsation de la branche ne sert à rien.
    w.branchOmega = 2.0 * kPi * 100.0;
    w.filterResistance = 0.0;
    w.filterAfter = 0;
    w.start();
}

int lineStretches(Exhaust exhaust, float scale, double displacementM3, const ExpansionChamber& chamber, int chambers, double mufflerSize, LineStretch* out, int capacity) {
    const double diameter = pipeForDisplacement(displacementM3);
    const double baseArea = kPi * diameter * diameter / 4.0;
    std::array<ExhaustSection, kMaxChamberSections> built{};
    std::array<Section, kMostSections> resized{};
    auto [sections, count] = withMuffler(sectionsOf(exhaust), mufflerSize, resized);
    if (exhaust == Exhaust::Expansion) {
        count = static_cast<std::size_t>(expansionSections(chamber, chambers, baseArea, built));
        sections = built.data();
    }
    int written = 0;
    for (std::size_t i = 0; i < count && written < capacity; ++i) {
        const ExhaustSection& s = sections[i];
        if (s.branchLitres > 0.0) continue;
        LineStretch& stretch = out[written++];
        stretch.lengthM = s.length * (s.stretches ? static_cast<double>(scale) : 1.0);
        stretch.areaM2 = baseArea * s.area;
        stretch.lossPerM = lossAt300Hz(s);
    }
    return written;
}

// Les aigus dans les chambres. Leur énergie décroît d'une chambre à l'autre, et leurs phases sont celles d'une salle : tirées au
// hasard, une fois pour toutes. Puis le filtre à phase minimale qui en aplatit le spectre (`kDeepestNotch`) : causal, il n'avance rien.
void ExhaustLine::scatterRooms() {
    const std::array<Diffuser, kMaxDiffusers>& rooms = work_->rooms;
    const std::size_t roomCount = work_->roomCount;
    std::array<double, kMaxDiffusers> held{};
    std::uint32_t seed = 0x2545F491u;
    double sum = 0.0;
    for (int i = 0; i < kFftSize; ++i) {
        double value = 0.0;
        if (i < kImpulseLength) {
            double energy = i == 0 ? 1.0 : 0.0, direct = energy;
            for (std::size_t r = 0; r < roomCount; ++r) {
                held[r] += (energy - held[r]) * (1.0 - std::exp(-1.0 / (rooms[r].decayS * static_cast<double>(sr_))));
                energy = energy * (1.0 - rooms[r].share) + held[r] * rooms[r].share;
                direct *= 1.0 - rooms[r].share;
            }
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            value = static_cast<double>(static_cast<std::int32_t>(seed)) * 4.656612873077393e-10 * std::sqrt(std::max(energy - direct, 0.0));
        }
        re_[static_cast<std::size_t>(i)] = static_cast<float>(value);
        im_[static_cast<std::size_t>(i)] = 0.0f;
        sum += value * value;
    }
    fft_.transform(re_.data(), im_.data(), false);
    work_->spreadGain = 1.0 / std::sqrt(std::max(sum, 1e-20));
}

void ExhaustLine::flattenRooms() {
    const int half = kFftSize / 2;
    const std::array<Diffuser, kMaxDiffusers>& rooms = work_->rooms;
    const std::size_t roomCount = work_->roomCount;
    const double spreadGain = work_->spreadGain;
    for (int k = 0; k <= half; ++k) {
        const std::size_t at = static_cast<std::size_t>(k);
        const double hz = static_cast<double>(k) * static_cast<double>(sr_) / kFftSize;
        // Ce qui file droit garde sa forme ; le reste prend celle de la traînée, à la même énergie.
        double straight = 1.0;
        for (std::size_t r = 0; r < roomCount; ++r) {
            const double y = hz / rooms[r].fromHz, y4 = y * y * y * y;
            straight *= 1.0 - rooms[r].share * y4 / (1.0 + y4);
        }
        const double spread = std::sqrt(1.0 - straight) * spreadGain;
        const double re = std::sqrt(straight) + spread * static_cast<double>(re_[at]), im = spread * static_cast<double>(im_[at]);
        roomRe_[at] = static_cast<float>(re);
        roomIm_[at] = static_cast<float>(im);
        const float flatten = static_cast<float>(-std::log(std::max(std::sqrt(re * re + im * im), kDeepestNotch)));
        re_[at] = flatten;
        if (k > 0 && k < half) re_[static_cast<std::size_t>(kFftSize - k)] = flatten;
    }
    std::fill(im_.begin(), im_.end(), 0.0f);
    fft_.transform(re_.data(), im_.data(), true);
}

void ExhaustLine::gatherRooms() {
    const int half = kFftSize / 2;
    // Le cepstre replié sur les temps positifs : de ce seul module, sa phase minimale.
    const float share = 1.0f / static_cast<float>(kFftSize);
    for (int i = 0; i < kFftSize; ++i) {
        const std::size_t at = static_cast<std::size_t>(i);
        re_[at] *= i == 0 || i == half ? share : (i < half ? 2.0f * share : 0.0f);
        im_[at] = 0.0f;
    }
    fft_.transform(re_.data(), im_.data(), false);
    for (int k = 0; k <= half; ++k) {
        const std::size_t at = static_cast<std::size_t>(k);
        const double gain = std::exp(static_cast<double>(re_[at])), turn = static_cast<double>(im_[at]);
        const Complex flat = Complex{static_cast<double>(roomRe_[at]), static_cast<double>(roomIm_[at])} * Complex{gain * std::cos(turn), gain * std::sin(turn)};
        roomRe_[at] = static_cast<float>(flat.re);
        roomIm_[at] = static_cast<float>(flat.im);
    }
}

void ExhaustLine::transfer(int bins) {
    Work& w = *work_;
    const int half = kFftSize / 2;
    const Section* const sections = w.sections.data();
    const std::size_t count = w.count, roomCount = w.roomCount, filterAfter = w.filterAfter;
    const float scale = w.scale;
    const double baseArea = w.baseArea, branchOmega = w.branchOmega, filterResistance = w.filterResistance;
    for (const int end = std::min(w.bin + bins, half + 1); w.bin < end; ++w.bin) {
        const int k = w.bin;
        const double hz = static_cast<double>(k) * static_cast<double>(sr_) / kFftSize;
        const double omega = 2.0 * kPi * hz;
        const double root = std::sqrt(hz);
        const double over = std::max(hz - kBlurFromHz, 0.0) / 1000.0;
        const double blur = std::min(kBlurPerKhz2 * over * over, kBlurMax);
        double blurred = 0.0;
        Matrix total{{1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}};
        for (std::size_t i = 0; i < count; ++i) {
            const Section& s = sections[i];
            if (s.branchLitres > 0.0) {
                // En parallèle sur le tube : compliance du volume, masse du col accordée sur la bonne fréquence, et des pertes.
                const double litres = s.branchLitres * baseArea / (kPi * kBranchTubeM * kBranchTubeM / 4.0);
                const double compliance = litres * 1e-3 / (kAirDensity * kSoundSpeed * kSoundSpeed);
                const double reactance = omega > 0.0 ? (omega / branchOmega - branchOmega / omega) / (branchOmega * compliance) : 0.0;
                const double resistance = 1.0 / (branchOmega * compliance * kBranchQ);
                const Complex admittance = omega > 0.0 ? inverse(Complex{resistance, reactance}) : Complex{0.0, 0.0};
                total = total * Matrix{{1.0, 0.0}, {0.0, 0.0}, admittance, {1.0, 0.0}};
                continue;
            }
            const double length = s.length * (s.stretches ? static_cast<double>(scale) : 1.0);
            const double area = baseArea * s.area;
            const double alpha = s.wallLoss * root + liningLoss(s, hz, tubeAfterM(sections, count, i, baseArea)) + blur;
            blurred += blur * length;
            total = total * tube(omega, alpha, length, kAirDensity * kSoundSpeed / area);
            if (filterResistance > 0.0 && i == filterAfter) {
                // Le monolithe : ses canaux, et au milieu ses parois poreuses, une résistance en série (Darcy) qui ne dépend pas
                // de la fréquence.
                const double piece = 0.5 * kFilterLengthM;
                const double channels = kAirDensity * kSoundSpeed / (baseArea * kFilterAreaShare);
                const double lossy = kFilterWallLoss * root + blur;
                blurred += blur * kFilterLengthM;
                const Matrix wall{{1.0, 0.0}, {filterResistance * kAirDensity * kSoundSpeed / baseArea, 0.0}, {0.0, 0.0}, {1.0, 0.0}};
                total = total * tube(omega, lossy, piece, channels) * wall * tube(omega, lossy, piece, channels);
            }
        }
        // Sortie à l'air libre : tube non bafflé, Levine et Schwinger par l'ajustement de Silva et al. (2009).
        const double outletArea = baseArea * sections[count - 1].area;
        const double radius = std::sqrt(outletArea / kPi);
        const double ka = omega / kSoundSpeed * radius;
        const double z0 = kAirDensity * kSoundSpeed / outletArea;
        const Complex normalized = outletImpedance(ka);
        const Complex radiation = scaled(normalized, z0);
        // Débit de sortie pour un débit d'entrée, puis rayonnement : la pression suit sa dérivée.
        Complex denominator = total.c * radiation + total.d;
        double sourceRatio = kSourceImpedance;
        // Le moteur n'impose pas son débit : vu de la ligne, c'est une impédance de l'ordre de ρc/S (Prasad et Crocker, 1983).
        if (sourceRatio > 0.0) denominator = denominator + scaled(total.a * radiation + total.b, baseArea / (sourceRatio * kAirDensity * kSoundSpeed));
        const Complex transfer = inverse(denominator);
        // Le trajet direct retrouve ce que le brouillage lui a pris : seuls les allers-retours y perdent.
        const double restored = std::exp(blurred);
        outlet_[static_cast<std::size_t>(k)] = static_cast<float>(restored * std::sqrt(transfer.re * transfer.re + transfer.im * transfer.im));
        // La pression à 1 m suit la dérivée du débit, celle d'un monopôle, tant que ka reste petit. Au-delà, la bouche
        // ne rayonne plus en (ka)² : toute l'énergie passe, et pas plus. La directivité est ailleurs (acoustics).
        const double low = 0.25 * ka * ka;
        const double saturation = k > 0 ? std::sqrt(normalized.re / std::max(low, 1e-12)) : 1.0;
        Complex radiated{-transfer.im * omega * restored * saturation, transfer.re * omega * restored * saturation};
        if (roomCount > 0) radiated = radiated * Complex{static_cast<double>(roomRe_[static_cast<std::size_t>(k)]), static_cast<double>(roomIm_[static_cast<std::size_t>(k)])};
        re_[static_cast<std::size_t>(k)] = static_cast<float>(radiated.re);
        im_[static_cast<std::size_t>(k)] = static_cast<float>(radiated.im);
        if (k > 0 && k < half) {
            re_[static_cast<std::size_t>(kFftSize - k)] = static_cast<float>(radiated.re);
            im_[static_cast<std::size_t>(kFftSize - k)] = static_cast<float>(-radiated.im);
        }
    }
}

void ExhaustLine::toTime() {
    const int half = kFftSize / 2;
    im_[0] = 0.0f;
    im_[static_cast<std::size_t>(half)] = 0.0f;
    fft_.transform(re_.data(), im_.data(), true);

    // Le trajet jusqu'à la sortie n'apporte qu'un retard : on commence au premier front.
    float top = 0.0f;
    for (int i = 0; i < kFftSize; ++i) top = std::max(top, std::fabs(re_[static_cast<std::size_t>(i)]));
    int start = 0;
    while (start < kFftSize - kImpulseLength && std::fabs(re_[static_cast<std::size_t>(start)]) < top * 0.002f) ++start;
    start = std::max(start - 8, 0);
    if (startS_ >= 0.0f) start = std::min(static_cast<int>(std::lround(startS_ * sr_)), kFftSize - kImpulseLength);
    skippedS_ = static_cast<float>(start) / sr_;

    double energy = 0.0;
    const float unscale = 1.0f / static_cast<float>(kFftSize);
    const int length = static_cast<int>(impulse_.size());
    for (int i = 0; i < length; ++i) {
        // Une fin en fondu : la réponse s'éteint sans couper net.
        const float rest = static_cast<float>(length - i) / (static_cast<float>(length) * 0.3f);
        const float fade = rest < 1.0f ? rest * rest * (3.0f - 2.0f * rest) : 1.0f;
        const float value = re_[static_cast<std::size_t>(start + i)] * fade * unscale;
        impulse_[static_cast<std::size_t>(i)] = value;
        energy += static_cast<double>(value) * value;
    }
    // Deux fois moins de points portent chacun deux fois plus : le même gain à un bruit de même densité.
    gain_ = static_cast<float>(std::sqrt(energy)) * dsp::noiseShare(sr_);
}

}  // namespace revforge
