#include "tyre_sound.hpp"

#include <cmath>

#include "kotlin_math.hpp"

namespace revforge {

namespace {

constexpr float kPi = static_cast<float>(km::kPi);
// Valeur efficace inverse d'un bruit uniforme dans [-1, 1[ : un bruit d'écart type 1.
constexpr float kNoiseRms = 1.7320508f;
constexpr float kQuiet = 1e-7f;

// ── Les sols ──
// L'enrobé : la pente du frottement et la vitesse où elle commence sont calées entre les mesures publiées (Sakai 1994 sur toile
// abrasive, Senda 1984 sur tambour : de 260 à 770 /s par m/s, à partir de 0,45 à 0,65 m/s, calculé sur leurs seuils) et ce que Senda
// observe en vrai, une voiture qui ne crie que « quand les quatre pneus commencent à déraper » : la macrotexture d'une route met
// l'hystérésis à la place de l'adhésion, donc un frottement qui dépend moins de la vitesse (supposé). Un sol lisse (béton peint ou
// lissé d'un parking) ne laisse que l'adhésion, dont le sommet est à quelques centimètres par seconde (Grosch, Savkoor : de 1 à
// 1000 mm/s) : il crie à petite vitesse. Un vibreur est du béton peint, entre les deux (supposé). Herbe et gravier ne crient pas.
// Le roulement d'un béton : +2,5 dB (CNOSSOS, béton brossé : +2,7 à 500 Hz, +2,5 à 1 kHz, +0,8 à 2 kHz). Un sol lisse n'a pas de
// texture à frapper : −3 dB (supposé). L'herbe : −6 dB, sans aigus (supposé).
constexpr TyreGround kTyreGrounds[kGrounds] = {
    {1.0f, 0.0f, 1.0f, 160.0f, 0.65f, 1.8f, 1.0f},      // enrobé
    {1.0f, 0.0f, 1.0f, 160.0f, 0.65f, 1.8f, 1.0f},      // bandes rugueuses : de l'enrobé entre les rainures
    {1.33f, 0.0f, 0.8f, 420.0f, 0.40f, 1.0f, 0.6f},     // vibreur
    {0.5f, 900.0f, 0.0f, 0.0f, 0.70f, 1.6f, 1.0f},      // herbe
    {1.0f, 0.0f, 0.0f, 0.0f, 0.70f, 1.6f, 1.0f},        // gravier
    {1.0f, 0.0f, 0.0f, 0.0f, 0.70f, 1.6f, 1.0f},        // bac à graviers
    {0.7f, 0.0f, 0.45f, 1500.0f, 0.10f, 0.25f, 0.25f},  // sol lisse
};

// ── Le roulement ──
// CNOSSOS, catégorie 1, les octaves de 125 Hz à 4 kHz (directive 2015/996 modifiée, via RIVM 2019-0023, § 16.29.2) : A_R et B_R,
// L = A_R + B_R·lg(v/70). Chaque octave a sa pente : le timbre bouge avec la vitesse.
constexpr std::array<float, 6> kBandHz{125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f};
constexpr std::array<float, 6> kBandDb{89.2f, 87.7f, 93.1f, 100.1f, 96.7f, 86.8f};
constexpr std::array<float, 6> kBandSlope{41.5f, 38.9f, 25.7f, 32.5f, 37.2f, 39.0f};
constexpr float kBandQ = 1.41f;
constexpr float kRoadTopHz = 2800.0f;
constexpr float kRefMs = 70.0f / 3.6f;
// Le niveau de l'octave de 1 kHz à 70 km/h, à 1 m d'un pneu : calé pour que les quatre donnent 72 dB(A) à 7,5 m sur le revêtement
// d'essai, la loi d'avant (CNOSSOS moins 2,3 dB).
constexpr float kRollingPa = 0.13f;
// La charge : 1,1 dB par doublement, pression de gonflage inchangée (0,7 à 1,5 ; Taryma, cité par Sandberg et Ejsmont).
constexpr float kLoadExponent = 0.18f;
constexpr float kRefLoadN = 3500.0f;
// Les pains de gomme qui frappent la route : leur cadence est v / pas, un pas de 29 mm (supposé, une soixantaine de pains par tour),
// mêlée par les pas inégaux d'un pneu (d'où une bande, pas une raie). À −9 dB de l'octave de 1 kHz (supposé).
constexpr float kPitchM = 0.029f;
constexpr float kPatternQ = 2.5f;
constexpr float kPatternShare = 0.35f;
constexpr float kPatternTopHz = 2500.0f;
// La route change au fil des mètres : le niveau d'une prise à vitesse tenue bouge de 0,5 à 0,9 dB de plus que son bruit (125 ms, par
// octave ; docs/modele.md). Deux échelles de longueur (supposées) : un raccord d'enrobé, une portion de chaussée.
constexpr float kShortM = 1.8f;
constexpr float kLongM = 14.0f;
constexpr float kShortDb = 1.4f;
constexpr float kLongDb = 1.6f;

// Ce que la route fait passer au moyeu à 25 m/s (N, efficace) : la caisse en fait le bruit solidien (chassis_sound.cpp).
constexpr float kStructureN = 3.2f;

// ── Le frottement ──
// 0,28 Pa à 1 m à 1 m/s de glissement. Calé sur un passage à 30 km/h sous 3500 N de traction (Stalter et Gauterin 2014 : +6 dB, +3 à
// +5 dB à 1500 N, jusqu'à +10 dB près du pneu, surtout au-dessus de 1,5 kHz) et sur Sakai (+5 à +7 dB dans l'octave de 700 Hz entre 0° et
// 4°) ; Senda en donne plus (82 à 85 dB à 1,2 m d'un tambour à 0,5 m/s). Il monte presque comme la vitesse de glissement, puis s'aplatit.
constexpr float kSlidePa = 0.28f;
constexpr float kSlideExponent = 0.85f;
constexpr float kSlideFlatMs = 16.0f;
constexpr float kSlideQ = 0.45f;
constexpr float kSlideTopHz = 4200.0f;
// Sous quelques centimètres par seconde, les pains adhèrent : rien ne frotte.
constexpr float kRubFromMs = 0.03f;
constexpr float kRubFullMs = 0.18f;
// La bande suit v/λ, la texture qui défile sous un pain, de λ ≈ 1 à 2 mm, entre ces bornes (supposées).
constexpr float kSlideLowHz = 750.0f;
constexpr float kSlideHighHz = 2400.0f;
constexpr float kSlideTextureM = 0.0016f;

// ── Le cri ──
// Un pain de gomme en cisaillement (Senda et al., 1984, éq. 1) : module de la gomme, masse volumique.
constexpr double kRubberModulusPa = 5.88e6;
constexpr double kRubberDensity = 1050.0;
// La largeur d'un pain, en travers et en long : une nervure est plus longue que large, donc un peu plus raide en long (supposé).
constexpr float kRibMm = 25.0f;
constexpr float kRibLengthMm = 60.0f;
constexpr float kRefPressurePa = 1.5e5f;
// Ce que la gomme amortit d'elle-même (1/s ; petit face au reste, comme nC/N chez Senda).
constexpr float kOwnLoss = 10.0f;
// La saturation : le taux de croissance qui donne une amplitude de 1 (1/s).
constexpr float kSaturation = 260.0f;
// Le niveau d'un cri franc à 1 m : 1,2 à 1,7 Pa à 1,1 à 1,75 m/s (Sakai, 107 dB(A) à 27 cm ; Senda, 97 dB à 1,2 m), puis il suit la
// vitesse du pain, qui ne dépasse pas celle du glissement, et s'aplatit (au-delà de 2 m/s : supposé).
constexpr float kSquealTopPa = 3.2f;
constexpr float kSquealFlatMs = 1.7f;
// La charge : plus de pains, mais Senda ne voit pas le niveau en dépendre ; faible (supposé).
constexpr float kSquealLoadExponent = 0.25f;
constexpr float kSquealFullLoadN = 800.0f;
// Les harmoniques naissent de l'amplitude, 2f comme son carré, 3f comme son cube : sinusoïdal au seuil (Senda, fig. 2), riche ensuite.
// À l'amplitude 0,9, 2f vers −10 dB, 3f vers −18, 4f vers −22 (médianes des prises, docs/modele.md).
constexpr std::array<float, 3> kHarmonic{0.36f, 0.16f, 0.11f};
// Trois groupes de pains, d'épaule en épaule : chacun sa note et son poids (supposé ; les prises montrent des raies larges de 60 à
// 200 Hz, qui battent).
constexpr std::array<float, TyreSound::kVoices> kVoiceNote{1.0f, 1.045f, 0.955f};
constexpr std::array<float, TyreSound::kVoices> kVoiceLevel{0.80f, 0.45f, 0.40f};
// Leur pente diffère un peu : l'épaule chargée crie la première (supposé).
constexpr std::array<float, TyreSound::kVoices> kVoiceGrowth{0.0f, -25.0f, -45.0f};
// Le bruit qui entretient la vibration sous le seuil (1/s), et la part de la cadence de renouvellement des pains qui brouille la phase.
constexpr float kForcing = 0.4f;
// Plus loin du seuil que cela (1/s), il n'y a rien à entretenir : le bruit coloré serait 30 dB sous le frottement.
constexpr float kFarPerS = -200.0f;
constexpr float kSmear = 0.24f;
// La texture qui défile sous un pain qui glisse le dérange aussi : une cadence v/ℓ, ℓ la taille de ce que voit un pain (m, supposé).
constexpr float kTextureM = 0.06f;
constexpr float kRenewal = 0.05f;
// Sous ce carré d'amplitude, ce n'est que le bruit coloré du frottement : pas un cri (pour l'affichage et les essais).
constexpr float kCryFrom = 0.04f;
// Les modulations mesurées : la note bouge de 1,3 à 2,9 % (écart type), de 5 à 20 Hz, dont une part à chaque tour de roue.
constexpr float kFmDepth = 0.02f;
// Et la route qui change sous le pneu la déplace aussi, plus lentement (supposé).
constexpr float kRoadFm = 0.02f;
constexpr float kAmDepth = 0.22f;
constexpr float kFlickerPerS = 25.0f;
constexpr float kRotationAm = 0.25f;
constexpr float kRotationFm = 0.01f;
constexpr float kModulationHz = 9.0f;
constexpr float kModulationQ = 0.6f;
// Adhérer une partie du cycle l'allonge : la note est plus basse quand le glissement est lent (supposé, de l'ordre des montées de 5 à
// 15 % au début des prises de parking).
constexpr float kStickPull = 0.20f;
constexpr float kStickMs = 1.0f;

// ── La température ──
// La gomme qui frotte : une part de la puissance du frottement chauffe une couche d'un demi-millimètre, sur toute la bande quand la
// roue tourne, sur la seule aire de contact quand elle est bloquée ; elle se refroidit dans la masse (δ²/α = 2,5 s). Au-delà de 170 K
// la gomme s'abrade et fume. Le module perd 0,4 % par kelvin (ordre de grandeur d'une gomme chargée, de 20 à 100 °C) et la note avec
// sa racine ; la mesure de Senda, trois minutes après le début du cri, est à 45 K (supposé).
constexpr float kFrictionMu = 0.9f;
constexpr float kHeatShare = 0.35f;
constexpr float kLayerJPerM2K = 2.1e6f * 0.0005f;
constexpr float kHeatWidthM = 0.18f;
constexpr float kHeatCoolS = 2.5f;
constexpr float kHeatTopK = 170.0f;
constexpr float kModulusPerK = 0.004f;
constexpr float kReferenceK = 45.0f;

float smoothstep(float x) {
    const float t = km::coerceIn(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/** Écart type d'un bruit uniforme dans [-1, 1[ passé dans un passe-bande d'état ramené à un gain de 1 au sommet. */
float bandNoiseStd(float hz, float q, float rate) { return km::sqrt(kPi * hz / (3.0f * q * rate)); }

void settle(dsp::Svf& f) {
    f.ic1 = f.ic2 = f.bp = f.lp = 0.0f;
}

/** Une route qui change le long du chemin : une valeur par tronçon de `lengthM`, dans [-1, 1[, reliées en douceur. */
float alongRoad(double pathM, float lengthM, std::uint32_t seed) {
    const double at = pathM / static_cast<double>(lengthM);
    const double whole = std::floor(at);
    const auto value = [seed](std::uint32_t index) {
        // Un mélange d'entiers : la même route au même endroit, pour la roue avant puis pour la roue arrière.
        std::uint32_t x = index * 0x9E3779B9u ^ seed;
        x ^= x >> 16;
        x *= 0x7FEB352Du;
        x ^= x >> 15;
        x *= 0x846CA68Bu;
        x ^= x >> 16;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    };
    const std::uint32_t index = static_cast<std::uint32_t>(static_cast<std::int64_t>(whole));
    const float a = value(index);
    const float b = value(index + 1u);
    return a + (b - a) * smoothstep(static_cast<float>(at - whole));
}

bool ringing(const dsp::Svf& f) { return km::abs(f.ic1) + km::abs(f.ic2) >= kQuiet; }

}  // namespace

const TyreGround& tyreGroundOf(Ground ground) {
    const int i = static_cast<int>(ground);
    return kTyreGrounds[i >= 0 && i < kGrounds ? i : 0];
}

float TyreSound::fundamentalHz(float treadMm, float blockMm) {
    // L'épaisseur qui vibre : la gomme moins 2 mm (Senda).
    const double t = static_cast<double>(km::max(treadMm - 2.0f, 1.0f)) / 1000.0;
    const double b = static_cast<double>(blockMm) / 1000.0;
    return static_cast<float>(std::sqrt(kRubberModulusPa / (kRubberDensity * t * t * (4.5 + 4.0 * t * t / (b * b)))) / (2.0 * km::kPi));
}

float TyreSound::slidingShare(float saturation) { return km::coerceIn(saturation, 0.0f, 1.0f); }

float TyreSound::contactLengthM(float loadN, float radiusM, float tyreNPerM) {
    return 2.0f * km::sqrt(km::max(radiusM, 0.1f) * km::max(loadN, 0.0f) / km::max(tyreNPerM, 1e4f));
}

float TyreSound::growthPerS(const TyreGround& ground, float slideMs, float rollMs, float slidingShare, float contactM) {
    if (ground.squealGain <= 0.0f) return -1000.0f;
    // La branche descendante du frottement : elle commence au sommet (avant, la pente amortit), et s'aplatit plus loin.
    const float past = slideMs - ground.squealFromMs;
    const float slope = past < 0.0f ? ground.squealGain * past : ground.squealGain * ground.squealWidthMs * (1.0f - km::exp(-past / ground.squealWidthMs));
    // Un pain ne vibre que le temps de la zone qui glisse : plus la roue roule vite, plus il emporte de vibration en sortant. Une roue
    // bloquée garde les siens.
    const float leaving = km::abs(rollMs) / km::max(slidingShare * contactM, 0.004f);
    return km::max(slope - leaving - kOwnLoss, -2000.0f);
}

float TyreSound::estimatedSaturation(const ChassisWheel& in) {
    // Les glissements de TMeasy à leur sommet pour un pneu de tourisme chargé de 4 kN (docs/vehicule.md, § 2).
    const float roll = km::abs(in.rollMs) + 0.01f;
    const float sx = in.slipLongMs / roll / 0.12f;
    const float sy = in.slipLatMs / roll / 0.16f;
    return km::min(km::sqrt(sx * sx + sy * sy), 10.0f);
}

void TyreSound::init(float sampleRate, std::uint32_t salt, float note) {
    sr_ = sampleRate;
    dt_ = 1.0f / sampleRate;
    note_ = note;
    const float controlRate = sampleRate / static_cast<float>(kControlSamples);
    // Un générateur par son : le roulement ne décale pas le cri.
    roadNoise_.state = 0x7B1D3F59u ^ salt;
    salt_ = salt;
    squealNoise_.state = 0x2545F491u ^ salt;
    for (int b = 0; b < kBands; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        bands_[i].set(kBandHz[i], kBandQ, sampleRate);
        bandNorm_[i] = 1.0f / bandNoiseStd(kBandHz[i], kBandQ, sampleRate);
    }
    patternBand_.set(500.0f, kPatternQ, sampleRate);
    roadTop_.set(kRoadTopHz, 0.707f, sampleRate);
    dull_.set(900.0f, 0.707f, sampleRate);
    dullHz_ = 900.0f;
    slideHz_ = kSlideLowHz;
    slideBand_.set(slideHz_, kSlideQ, sampleRate);
    slideNorm_ = 1.0f / bandNoiseStd(slideHz_, kSlideQ, sampleRate);
    // Un bruit large ne doit pas finir en souffle blanc : il perd ses aigus au-dessus de sa bande (CLAUDE.md, `kNoiseTopHz`).
    slideTop_.set(kSlideTopHz, 0.707f, sampleRate);
    fmBand_.set(kModulationHz, kModulationQ, controlRate);
    amBand_.set(kModulationHz, kModulationQ, controlRate);
    flickerBand_.set(kModulationHz, kModulationQ, controlRate);
    fmNorm_ = 1.0f / bandNoiseStd(kModulationHz, kModulationQ, controlRate);
    // Des phases propres à chaque pneu, fixes : la forme d'onde reste la même, les roues ne chantent pas à l'unisson.
    for (std::size_t h = 0; h < kHarmonic.size(); ++h) {
        const float turns = 0.5f * (squealNoise_.next() + 1.0f);
        harmonicCos_[h] = dsp::sinTurns(turns + 0.25f);
        harmonicSin_[h] = dsp::sinTurns(turns);
    }
}

void TyreSound::control(const ChassisWheel& in, bool rolling) {
    const float n = static_cast<float>(kControlSamples);
    const float dt = n * dt_;
    const TyreGround& ground = tyreGroundOf(in.ground);
    const bool touching = in.loadN > 1.0f;
    const float roll = km::abs(in.rollMs);

    // ── Le roulement ──
    const bool rolls = rolling && touching && roll > 0.3f;
    if (rolls) path_ += static_cast<double>(roll * dt);
    // Chaque roue a ses raccords ; une portion de chaussée, elle, passe sous les quatre, l'essieu arrière après l'avant.
    const double here = path_ + static_cast<double>(in.at.x) + 64.0;
    const float road = kShortDb * alongRoad(here, kShortM, salt_) + kLongDb * alongRoad(here, kLongM, 0x1B873593u);
    // 10^(dB/20) = exp(0,115129·dB).
    const float rough = km::exp(0.11512925f * road);
    const float load = touching ? km::pow(in.loadN / kRefLoadN, kLoadExponent) : 0.0f;
    const float logV = rolls ? km::log10(roll / kRefMs) : -10.0f;
    // Tout au ralenti, le roulement s'efface (CNOSSOS ne dit rien sous 20 km/h ; supposé).
    const float creeping = smoothstep((roll - 0.3f) / 2.0f);
    const float base = rolls ? kRollingPa * load * rough * ground.rolling * creeping : 0.0f;
    float power = 0.0f;
    for (int b = 0; b < kBands; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        const float db = kBandDb[i] - kBandDb[3] + kBandSlope[i] * logV;
        const float pa = rolls ? base * km::exp(0.11512925f * db) : 0.0f;
        bandGain_[i].aim(pa * bandNorm_[i], n);
        power += pa * pa;
    }
    const float patternHz = km::coerceIn(roll / kPitchM, 40.0f, kPatternTopHz);
    if (rolls) {
        patternBand_.set(patternHz, kPatternQ, sr_);
        patternNorm_ = 1.0f / bandNoiseStd(patternHz, kPatternQ, sr_);
    }
    const float pattern = rolls ? base * kPatternShare * km::exp(0.11512925f * kBandSlope[3] * logV) : 0.0f;
    patternGain_.aim(pattern * patternNorm_, n);
    rollingPa_ = km::sqrt(power + pattern * pattern);
    if (ground.dullHz > 0.0f && ground.dullHz != dullHz_) {
        dullHz_ = ground.dullHz;
        dull_.set(dullHz_, 0.707f, sr_);
    }
    dullMix_.aim(ground.dullHz > 0.0f ? 1.0f : 0.0f, n);
    // Par le moyeu : la force suit la vitesse (la pente d'une route, dont le spectre est en 1/n², fait une vitesse blanche en √v), et
    // la résonance de l'air du pneu sa taille.
    structureN_ = rolls ? kStructureN * rough * ground.rolling * creeping * roll / 25.0f : 0.0f;
    // Immobile : des zéros exacts, une fois le passe-bas de l'herbe vidé.
    rollingIdle_ = !rolls && patternGain_.idle() && !ringing(dull_) && !ringing(roadTop_);
    for (const Ramp& g : bandGain_) rollingIdle_ = rollingIdle_ && g.idle();
    if (rollingIdle_) {
        settle(dull_);
        settle(roadTop_);
    }

    // ── Le glissement ──
    const float slideNow = touching ? km::sqrt(in.slipLongMs * in.slipLongMs + in.slipLatMs * in.slipLatMs) : 0.0f;
    const float saturation = in.saturation >= 0.0f ? in.saturation : estimatedSaturation(in);
    // L'aire de contact met quelques millisecondes à suivre : le temps de s'y renouveler, 5 ms au moins.
    const float follow = 1.0f - km::exp(-dt / 0.006f);
    slideMs_ += (slideNow - slideMs_) * follow;
    sliding_ += ((touching ? slidingShare(saturation) : 0.0f) - sliding_) * follow;
    if (slideNow == 0.0f && slideMs_ < 1e-4f) slideMs_ = 0.0f;
    if (!touching && sliding_ < 1e-4f) sliding_ = 0.0f;
    const float pressed = km::coerceIn(in.loadN / kSquealFullLoadN, 0.0f, 1.0f);

    // ── Le frottement ──
    const float rubbing = smoothstep((slideMs_ - kRubFromMs) / (kRubFullMs - kRubFromMs)) * pressed;
    const float slidePa = rubbing * ground.friction > 0.0f ? kSlidePa * km::pow(slideMs_, kSlideExponent) / (1.0f + slideMs_ / kSlideFlatMs) * km::sqrt(in.loadN / kRefLoadN) * rubbing * ground.friction * rough : 0.0f;
    if (slidePa > 0.0f) {
        const float hz = km::coerceIn(slideMs_ / kSlideTextureM, kSlideLowHz, kSlideHighHz);
        slideBand_.set(hz, kSlideQ, sr_);
        slideNorm_ = 1.0f / bandNoiseStd(hz, kSlideQ, sr_);
    }
    slide_.aim(slidePa * slideNorm_, n);

    // ── La température ──
    const float frictionN = kFrictionMu * in.loadN * sliding_;
    const float patch = contactLengthM(in.loadN, in.radiusM, in.tyreNPerM);
    const float around = 2.0f * kPi * km::max(in.radiusM, 0.1f);
    // Ce que la bande présente à la route pendant le temps où elle chauffe (0,3 s).
    const float exposed = km::min(patch + roll * 0.3f, around) * kHeatWidthM;
    const float warming = kHeatShare * frictionN * slideMs_ / (kLayerJPerM2K * km::max(exposed, 0.01f)) * km::max(1.0f - heatK_ / kHeatTopK, 0.0f);
    heatK_ += dt * (warming - heatK_ / kHeatCoolS);
    heatK_ = km::coerceIn(heatK_, 0.0f, kHeatTopK);
    if (warming == 0.0f && heatK_ < 1e-3f) heatK_ = 0.0f;

    // ── Le cri ──
    growth_ = pressed > 0.0f ? growthPerS(ground, slideMs_, roll, sliding_, patch) : -1000.0f;
    float strongest = 0.0f;
    for (const Voice& v : voices_) strongest = km::max(strongest, v.re * v.re + v.im * v.im);
    // Rien à entretenir : le pneu ne frotte pas, ou son taux de croissance est trop loin du seuil pour que son bruit coloré s'entende.
    const bool far = slidePa <= 0.0f || growth_ < kFarPerS;
    squealIdle_ = strongest < 1e-7f && far;
    const float along = slideNow > 1e-6f ? in.slipLongMs * in.slipLongMs / (slideNow * slideNow) : 0.0f;
    const float modulus = 1.0f - kModulusPerK * (heatK_ - kReferenceK);
    const float stick = 1.0f - kStickPull / (1.0f + slideMs_ / kStickMs);
    // Un pain écrasé est plus court, donc plus aigu : la pression d'une épaule est à peu près le double de la moyenne (supposé).
    const float squeezed = 1.0f + 2.0f * (in.loadN / km::max(patch * kHeatWidthM, 0.005f) - kRefPressurePa) / static_cast<float>(kRubberModulusPa);
    const float block = (fundamentalHz(in.treadMm, kRibMm) * (1.0f - along) + fundamentalHz(in.treadMm, kRibLengthMm) * along) * squeezed;
    const float wander = 1.0f + kRoadFm * road / kShortDb * ground.roughness;
    squealHz_ = km::min(block * note_ * km::sqrt(km::max(modulus, 0.3f)) * stick * wander, 0.45f * sr_);
    if (squealIdle_) {
        for (Voice& v : voices_) v.re = v.im = 0.0f;
        growthRamp_ = Ramp{growth_, 0.0f, growth_};
        pitch_ = Ramp{squealHz_, 0.0f, squealHz_};
        level_ = Ramp{};
        fm_ = Ramp{};
        am_ = Ramp{};
        add_ = smear_ = 0.0f;
        squealNow_ = 0.0f;
    } else {
        fmBand_.process(squealNoise_.next());
        amBand_.process(squealNoise_.next());
        flickerBand_.process(squealNoise_.next());
        const float unit = fmBand_.k * fmNorm_;
        fm_.aim(fmBand_.bp * unit * kFmDepth, n);
        am_.aim(amBand_.bp * unit * kAmDepth, n);
        // La route et le pneu ne sont pas les mêmes d'un instant à l'autre : près du seuil, le cri va et vient.
        growthRamp_.aim(growth_ + flickerBand_.bp * unit * kFlickerPerS * ground.roughness, n);
        pitch_.aim(squealHz_, n);
        const float top = kSquealTopPa * slideMs_ / (slideMs_ + kSquealFlatMs) * km::pow(km::max(in.loadN, 1.0f) / kRefLoadN, kSquealLoadExponent) * rubbing;
        level_.aim(1.4142136f * top, n);
        // Sous le seuil, il n'y a que le bruit coloré du frottement : pas un cri.
        const float cry = top * km::sqrt(strongest);
        squealNow_ = strongest > kCryFrom ? cry / km::sqrt(cry * cry + rollingPa_ * rollingPa_ + slidePa * slidePa + 1e-12f) : 0.0f;
        // Le bruit qui entretient la vibration, et la phase que brouillent les pains qui se renouvellent dans la zone qui glisse.
        const float renewing = km::min(roll / km::max(sliding_ * patch, 0.02f) + slideMs_ / kTextureM * ground.roughness, 900.0f);
        add_ = far ? 0.0f : km::sqrt((kForcing * ground.roughness + kRenewal * renewing * strongest) * dt_) * 0.70710678f * kNoiseRms;
        smear_ = km::sqrt(2.0f * kSmear * (renewing * (0.35f + 0.65f * ground.roughness)) * dt_) * kNoiseRms;
    }
    rotationRate_ = in.rollMs / (2.0f * kPi * km::max(in.radiusM, 0.1f)) * dt_;
}

void TyreSound::gatherRolling(const std::array<TyreSound*, kWheels>& tyres) {
    const float n = static_cast<float>(kControlSamples);
    TyreSound& first = *tyres[0];
    const auto total = [&tyres](auto&& gainOf) {
        float power = 0.0f;
        for (const TyreSound* tyre : tyres) {
            const float gain = gainOf(*tyre);
            power += gain * gain;
        }
        return km::sqrt(power);
    };
    for (std::size_t b = 0; b < kBands; ++b) first.bandGain_[b].turn(total([b](const TyreSound& t) { return t.bandGain_[b].goal; }), n);
    first.patternGain_.turn(total([](const TyreSound& t) { return t.patternGain_.goal / t.patternNorm_; }) * first.patternNorm_, n);
    for (TyreSound* tyre : tyres) {
        bool idle = true;
        if (tyre != &first) {
            for (Ramp& gain : tyre->bandGain_) gain.turn(0.0f, n);
            tyre->patternGain_.turn(0.0f, n);
        }
        for (const Ramp& gain : tyre->bandGain_) idle = idle && gain.idle();
        tyre->rollingIdle_ = idle && tyre->patternGain_.idle() && !ringing(tyre->dull_) && !ringing(tyre->roadTop_);
        if (tyre->rollingIdle_) {
            settle(tyre->dull_);
            settle(tyre->roadTop_);
        }
    }
}

float TyreSound::roadSample() {
    const float noise = roadNoise_.next();
    float out = 0.0f;
    for (int b = 0; b < kBands; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        bands_[i].process(noise);
        out += bands_[i].bp * bands_[i].k * bandGain_[i].now;
        bandGain_[i].next();
    }
    patternBand_.process(noise);
    out += patternBand_.bp * patternBand_.k * patternGain_.now;
    patternGain_.next();
    // Au-dessus, CNOSSOS perd 13 dB à 4 kHz et 24 à 8 kHz : un passe-bas, que les flancs des bandes ne font pas.
    roadTop_.process(out);
    out = roadTop_.lp;
    // L'herbe : sans aigus.
    if (!dullMix_.idle()) {
        dull_.process(out);
        out += (dull_.lp - out) * dullMix_.now;
        dullMix_.next();
    }
    return out;
}

float TyreSound::squealSample() {
    rotation_ += static_cast<double>(rotationRate_);
    rotation_ -= std::floor(rotation_);
    const float turn = static_cast<float>(rotation_);
    // Ce qui revient à chaque tour : seulement si la roue tourne (une roue bloquée n'en a pas).
    const float spinning = km::coerceIn(km::abs(rotationRate_) * sr_ / 2.0f, 0.0f, 1.0f);
    const float fm = fm_.now + kRotationFm * spinning * dsp::sinTurns(turn);
    const float am = km::max(1.0f + am_.now + kRotationAm * spinning * dsp::sinTurns(turn + 0.25f), 0.0f);
    float out = 0.0f;
    for (int k = 0; k < kVoices; ++k) {
        const std::size_t i = static_cast<std::size_t>(k);
        Voice& v = voices_[i];
        // La forme normale : ȧ = (σ − s·|a|²)·a + bruit, et la phase qui diffuse.
        const float m = v.re * v.re + v.im * v.im;
        const float g = (growthRamp_.now + kVoiceGrowth[i] - kSaturation * m) * dt_;
        const float turnBy = smear_ * squealNoise_.next();
        const float re = v.re + g * v.re - turnBy * v.im + add_ * squealNoise_.next();
        const float im = v.im + g * v.im + turnBy * v.re + add_ * squealNoise_.next();
        // Le pas d'Euler allonge un peu ce qu'il fait tourner : on le ramène (au premier ordre).
        const float keep = 1.0f - 0.5f * turnBy * turnBy;
        v.re = re * keep;
        v.im = im * keep;
        const float hz = pitch_.now * kVoiceNote[i];
        v.phase += static_cast<double>(hz * (1.0f + fm) * dt_);
        v.phase -= std::floor(v.phase);
        const float phase = static_cast<float>(v.phase);
        const float c = dsp::sinTurns(phase + 0.25f);
        const float s = dsp::sinTurns(phase);
        const float zr = v.re * c - v.im * s;
        const float zi = v.re * s + v.im * c;
        float wave = zr;
        // Les harmoniques : les puissances de la vibration.
        float pr = zr, pi = zi;
        for (std::size_t h = 0; h < kHarmonic.size(); ++h) {
            const float nr = pr * zr - pi * zi;
            const float ni = pr * zi + pi * zr;
            pr = nr;
            pi = ni;
            if (hz * static_cast<float>(h + 2) > 0.42f * sr_) break;
            wave += kHarmonic[h] * (pr * harmonicCos_[h] - pi * harmonicSin_[h]);
        }
        out += kVoiceLevel[i] * wave;
    }
    out *= level_.now * am;
    growthRamp_.next();
    level_.next();
    pitch_.next();
    fm_.next();
    am_.next();
    return out;
}

float TyreSound::sample() {
    float out = 0.0f;
    if (!rollingIdle_) out += roadSample();
    if (!slide_.idle()) {
        slideBand_.process(squealNoise_.next());
        slideTop_.process(slideBand_.bp * slideBand_.k);
        out += slideTop_.lp * slide_.now;
        slide_.next();
    }
    if (!squealIdle_) out += squealSample();
    return out;
}

}  // namespace revforge
