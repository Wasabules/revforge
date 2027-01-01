#include "chassis_sound.hpp"

#include <cmath>

#include "kotlin_math.hpp"

namespace revforge {

namespace {

constexpr float kTwoPi = 2.0f * static_cast<float>(km::kPi);

// ── Le relief des sols : une seule table, pour la physique et pour le son ──
// Bandes fraisées des États-Unis : 178 mm de long, 13 mm de profondeur, au pas de 305 mm (NCHRP 641, cité par NCHRP 1107).
// Vibreur de circuit : aucun profil publié (FIA, annexe O) ; une vague au pas et à la hauteur d'une bande sinusoïdale, supposé.
constexpr Relief kReliefs[kGrounds] = {
    {ReliefShape::Flat, 0.0f, 0.0f, 0.0f},        // enrobé
    {ReliefShape::Grooves, 0.305f, 0.013f, 0.178f},  // bandes rugueuses
    {ReliefShape::Waves, 0.30f, 0.013f, 0.0f},    // vibreur
    {ReliefShape::Flat, 0.0f, 0.0f, 0.0f},        // herbe
    {ReliefShape::Flat, 0.0f, 0.0f, 0.0f},        // gravier
    {ReliefShape::Flat, 0.0f, 0.0f, 0.0f},        // bac à graviers
    {ReliefShape::Flat, 0.0f, 0.0f, 0.0f},        // sol lisse
};

// ── Le relief ──
// L'aire de contact : la charge sur la pression de gonflage et la largeur de bande (2,2 bar, 0,2 m), et la ceinture qui ponte
// encore la moitié de cette longueur (supposé) : c'est ce que la roue voit du relief.
constexpr float kInflationPa = 2.2e5f;
constexpr float kTreadWidthM = 0.2f;
constexpr float kBeltBridging = 1.5f;
// Un relief commence et finit sur trois pas (un vibreur a ses extrémités en pente ; supposé).
constexpr float kReliefFadePitches = 3.0f;
// Un pain de gomme, lui, voit les arêtes de près : 30 mm (supposé).
constexpr float kTreadBlockM = 0.03f;
// Les pains qui frappent une arête rayonnent dans la bande du pneu, 630 à 1600 Hz dehors (NCHRP 1107) ; un choc direct et un
// claquement bruité, à parts égales (supposé). Calé sur les bandes sinusoïdales de NCHRP 1107 (vagues de 0,30 m et 13 mm, notre
// vibreur) : 83 à 89 dB(A) à 7,6 m à 97 km/h pour un côté de la voiture, soit 1,5 Pa(A) à 1 m d'une roue. Des rainures fraisées
// en sortent bien plus fortes, comme le disent les études qui ont mené aux bandes sinusoïdales.
constexpr float kSlapHz = 900.0f;
constexpr float kSlapQ = 0.6f;
constexpr float kSlapLowHz = 500.0f;
constexpr float kSlapTopHz = 2500.0f;
// Le choc d'une arête de rainure, par mètre par seconde de passage, pour 13 mm de profondeur (s, en part de `kSlapPaPerMs`) :
// calé pour que, dans l'habitacle, les harmoniques des bandes fraisées tombent comme sur l'enregistrement d'une sortie
// d'autoroute (de −20 à −25 dB pour la troisième et la quatrième).
constexpr float kEdgeArea = 4e-5f;
constexpr float kEdgeDepthM = 0.013f;
constexpr float kSlapPaPerMs = 3.2f;
constexpr float kSlapNoise = 1.0f;
// Ce qui descend dans un creux claque moins que ce qui en remonte (supposé).
constexpr float kSlapDrop = 0.35f;
constexpr float kReferenceLoadN = 3500.0f;

// ── La caisse : ce que les suspensions font entendre dans l'habitacle ──
// Quelques modes entre 30 et 300 Hz : le bruit solidien de route va de 30 à 300 Hz, un berceau arrière a des modes de 150 à
// 250 Hz (docs/vehicule.md, § 8). Leur place et leur amortissement sont supposés.
constexpr std::array<float, 7> kBodyModeHz{31.0f, 44.0f, 62.0f, 88.0f, 125.0f, 177.0f, 250.0f};
constexpr std::array<float, 7> kBodyModeQ{3.5f, 4.0f, 4.5f, 5.0f, 5.0f, 5.0f, 5.0f};
constexpr std::array<float, 7> kBodyModeGain{1.0f, -0.9f, 0.85f, -0.8f, 0.7f, -0.6f, 0.5f};
constexpr float kBodyHighPassHz = 25.0f;
// La pression à la tête pour un newton entrant par une suspension, sur les modes : calée sur les bandes rugueuses, 73 à 85 dB(A)
// dans l'habitacle (Asano 2003, NCHRP 1107). De l'ordre des fonctions de transfert de caisse usuelles (de mémoire).
constexpr float kBodyNtfPaPerN = 0.015f;
// En roulant, la route secoue la roue : le bruit solidien, de 30 à 300 Hz (docs/vehicule.md, § 8). La carcasse et la roue sur elle (85 Hz),
// l'air dans le pneu (c / 2π·r, 218 Hz), la ceinture (320 Hz). Calé sur dix prises d'habitacle à vitesse tenue (docs/modele.md) : le bruit
// aérien y donne déjà 125 Hz, il manquait surtout de 250 à 500 Hz.
constexpr float kCarcassHz = 85.0f;
constexpr float kCarcassQ = 0.9f;
constexpr float kCavityHz = 218.0f;
constexpr float kCavityQ = 9.0f;
constexpr float kBeltHz = 320.0f;
constexpr float kBeltQ = 0.8f;
constexpr float kCarcassShare = 0.45f;
constexpr float kCavityShare = 0.5f;
constexpr float kBeltShare = 1.5f;
// Dehors, la caisse secouée rayonne comme un dipôle : p ≈ ρ·S·ka·(F/m)/(4π·r), une caisse de 4 m² vue de dessus, ka ≈ 0,8 à
// 30 Hz, un quart de masse suspendue de 300 kg : de l'ordre de 0,001 Pa à 1 m par newton (calculé, ordre de grandeur).
constexpr float kBodyRadiationPaPerN = 0.001f;

// ── Le gravier (Kebig 2013 ; docs/modele.md) ──
// Le crépitement de la bande sur les cailloux : des grains serrés, d'un spectre plat de 250 Hz à 1 kHz, qui tombe au-dessus.
constexpr float kGrainsPerM = 2000.0f;
constexpr float kTrapGrainsPerM = 700.0f;
constexpr float kCrunchPa = 0.5f;
constexpr float kCrunchRefMs = 14.0f;
constexpr float kCrunchTopHz = 2000.0f;
constexpr float kCrunchLowHz = 150.0f;
// Les projections : peu sous 30 km/h, stables au-delà de 50 km/h (Kebig). 25 chocs par seconde et par roue (mesurés : 13 à 26 à
// un micro près du pneu) ; leur force varie de 4 dB (écart type, mesuré : 15 dB médians et 19 dB au 9e décile sur le fond aigu).
constexpr float kThrowsPerS = 15.0f;
constexpr float kThrowPa = 2.3f;
constexpr float kThrowSpreadLn = 0.35f;  // 3 dB
constexpr float kThrowFromMs = 4.0f;
constexpr float kThrowFullMs = 14.0f;
// Un caillou frappe une tôle : quelques résonances aiguës, et une note creuse vers 1 kHz pour les plus gros (Kebig).
constexpr float kPingHz = 3600.0f;
constexpr float kPingQ = 5.0f;
constexpr float kHollowHz = 1000.0f;
constexpr float kHollowQ = 4.0f;
// Ce que rend une résonance de tôle pour un choc d'une unité, face au choc direct (supposé : de quoi faire tinter, sans
// noyer le claquement).
constexpr float kPingGain = 2.5f;
constexpr float kClickTopHz = 6000.0f;
constexpr float kHollowGain = 3.0f;
// Ce que la tôle frappée fait entendre à la tête, pour ce qu'elle rayonne à 1 m dehors : surtout sa note creuse, le tintement
// restant dans le garnissage (Wyerman : le « ping » devient un « thud »). Calé sur Kebig dans l'habitacle à 60 km/h : 63 à
// 66 dB(A) dans la bande de 1 kHz, 51 à 53 dans celle de 4 kHz.
constexpr float kPingInside = 0.12f;
constexpr float kHollowInside = 1.6f;
constexpr float kLn10 = 2.302585f;
// Valeur efficace inverse d'un bruit uniforme dans [-1, 1[ : un bruit d'écart type 1.
constexpr float kNoiseRms = 1.732f;

// ── L'herbe : aucune référence, supposé ──
constexpr float kGrassPa = 0.12f;
constexpr float kGrassHz = 700.0f;
constexpr float kGrassQ = 0.6f;
constexpr float kGrassTopHz = 2500.0f;
constexpr float kGrassRefMs = 20.0f;

constexpr float kQuiet = 1e-7f;

float smoothstep(float x) {
    const float t = km::coerceIn(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/** Écart type d'un bruit uniforme dans [-1, 1[ passé dans un passe-bande d'état ramené à un gain de 1 au sommet. */
float bandNoiseStd(float hz, float q, float rate) {
    return km::sqrt(static_cast<float>(km::kPi) * hz / (3.0f * q * rate));
}

/** La sortie passe-haut d'un filtre d'état, dont `process` vient d'être appelé sur `x`. */
float highOf(const dsp::Svf& f, float x) { return x - f.k * f.bp - f.lp; }

float frac(double x) { return static_cast<float>(x - std::floor(x)); }

/** L'intégrale du relief depuis l'origine (m²) : la moyenne sur une fenêtre en découle exactement, sans pas de calcul. */
double reliefIntegral(const Relief& r, double s) {
    if (r.shape == ReliefShape::Grooves) {
        const double p = static_cast<double>(r.pitchM);
        const double g = static_cast<double>(r.grooveM);
        const double whole = std::floor(s / p);
        const double inside = s - whole * p;
        return -static_cast<double>(r.depthM) * (whole * g + (inside < g ? inside : g));
    }
    return 0.0;
}

/** Le relief moyen sous une fenêtre de `width` mètres centrée en `x` : ce qu'une aire de contact, ou un pain de gomme, en voit. */
float reliefSeen(const Relief& r, double x, float width) {
    if (r.shape == ReliefShape::Flat) return 0.0f;
    if (r.shape == ReliefShape::Waves) {
        // −d/2·(1 − cos 2πs/p), moyennée sur la fenêtre : le cosinus perd sin(πW/p)/(πW/p).
        const float u = km::coerceIn(width / r.pitchM, 1e-4f, 0.999f);
        const float keep = dsp::sinTurns(0.5f * u) / (static_cast<float>(km::kPi) * u);
        return -0.5f * r.depthM * (1.0f - keep * dsp::sinTurns(frac(x / static_cast<double>(r.pitchM)) + 0.25f));
    }
    const double half = 0.5 * static_cast<double>(width);
    return static_cast<float>((reliefIntegral(r, x + half) - reliefIntegral(r, x - half)) / static_cast<double>(width));
}

/** La hauteur moyenne d'un relief (m) : une roue qui y entre ne doit pas descendre d'autant d'un coup. */
float reliefMean(const Relief& r) {
    if (r.shape == ReliefShape::Waves) return -0.5f * r.depthM;
    if (r.shape == ReliefShape::Grooves && r.pitchM > 0.0f) return -r.depthM * r.grooveM / r.pitchM;
    return 0.0f;
}

}  // namespace

const Relief& reliefOf(Ground ground) {
    const int i = static_cast<int>(ground);
    return kReliefs[i >= 0 && i < kGrounds ? i : 0];
}

float reliefHeightM(const Relief& relief, double positionM) {
    if (relief.shape == ReliefShape::Flat || relief.pitchM <= 0.0f) return 0.0f;
    const float u = frac(positionM / static_cast<double>(relief.pitchM));
    if (relief.shape == ReliefShape::Waves) return -0.5f * relief.depthM * (1.0f - dsp::sinTurns(u + 0.25f));
    return u * relief.pitchM < relief.grooveM ? -relief.depthM : 0.0f;
}

ChassisDrive restingChassis(const CarAcoustics& car, float loadN) {
    ChassisDrive d;
    for (int k = 0; k < kWheels; ++k) {
        ChassisWheel& w = d.wheels[static_cast<std::size_t>(k)];
        const Point3& at = car.sources[static_cast<std::size_t>(wheelSource(k))].at;
        w.at = {at.x, at.y, at.z - kWheelSourceHeightM};
        w.loadN = loadN;
    }
    return d;
}

ChassisSound::ChassisSound(float sampleRate) : sr_(sampleRate), noiseShare_(dsp::noiseShare(sampleRate)), dt_(1.0f / sampleRate) {
    grassNorm_ = 1.0f / bandNoiseStd(kGrassHz, kGrassQ, sampleRate);
    carcassBand_.set(kCarcassHz, kCarcassQ, sampleRate);
    cavityBand_.set(kCavityHz, kCavityQ, sampleRate);
    beltBand_.set(kBeltHz, kBeltQ, sampleRate);
    carcassNorm_ = 1.0f / bandNoiseStd(kCarcassHz, kCarcassQ, sampleRate);
    cavityNorm_ = 1.0f / bandNoiseStd(kCavityHz, kCavityQ, sampleRate);
    beltNorm_ = 1.0f / bandNoiseStd(kBeltHz, kBeltQ, sampleRate);
    for (int k = 0; k < kWheels; ++k) {
        Wheel& w = wheels_[static_cast<std::size_t>(k)];
        // Un générateur par son et par roue : rien ne dépend de ce que font les autres.
        const std::uint32_t salt = 0x9E3779B9u * static_cast<std::uint32_t>(k + 1);
        w.tyre.init(sampleRate, salt, TyreSound::kWheelNote[static_cast<std::size_t>(k)]);
        w.reliefNoise.state = 0x6C8E9CF5u ^ salt;
        w.gravelNoise.state = 0x1D872B41u ^ salt;
        w.grassNoise.state = 0x5851F42Du ^ salt;
        // Un bruit large ne doit pas finir en souffle blanc (CLAUDE.md, `kNoiseTopHz`) : chacun perd ses aigus au-dessus de sa
        // bande, comme sur les prises (8 à 16 kHz de 17 à 44 dB sous 500 à 2000 Hz).
        w.slapTop.set(kSlapTopHz, 0.707f, sampleRate);
        w.clickTop.set(kClickTopHz, 0.707f, sampleRate);
        w.grassTop.set(kGrassTopHz, 0.707f, sampleRate);
        w.slapBand.set(kSlapHz, kSlapQ, sampleRate);
        w.slapNoiseBand.set(kSlapHz, kSlapQ, sampleRate);
        w.slapHigh.set(kSlapLowHz, 0.707f, sampleRate);
        w.crunchLow.set(kCrunchTopHz, 0.6f, sampleRate);
        w.crunchHigh.set(kCrunchLowHz, 0.7f, sampleRate);
        w.pingBand.set(kPingHz, kPingQ, sampleRate);
        w.hollowBand.set(kHollowHz, kHollowQ, sampleRate);
        w.grassBand.set(kGrassHz, kGrassQ, sampleRate);
    }
    bodyHigh_.set(kBodyHighPassHz, 0.707f, sampleRate);
    bodyHigher_.set(kBodyHighPassHz, 0.707f, sampleRate);
    for (int m = 0; m < kBodyModes; ++m) bodyModes_[static_cast<std::size_t>(m)].set(kBodyModeHz[static_cast<std::size_t>(m)], kBodyModeQ[static_cast<std::size_t>(m)], sampleRate);
}

void ChassisSound::setDrive(const ChassisDrive& drive) {
    drive_ = drive;
    fed_ = true;
    for (int k = 0; k < kWheels; ++k) {
        Wheel& w = wheels_[static_cast<std::size_t>(k)];
        const ChassisWheel& in = drive.wheels[static_cast<std::size_t>(k)];
        // Un repère n'est qu'un point de passage : la vitesse le long du relief se mesure entre deux repères
        // séparés par du son rendu. Plusieurs reçus d'un coup (un bloc de son plus long que le pas de la physique) n'en font qu'un,
        // le dernier.
        if (!w.known) {
            w.reliefDatum = w.reliefPrev = w.reliefAt = in.reliefM;
            w.known = true;
        } else if (w.since > 0) {
            w.reliefPrev = w.reliefDatum;
            w.window = w.since;
            w.since = 0;
            w.reliefDatum = in.reliefM;
            w.fresh = true;
        } else {
            w.reliefDatum = in.reliefM;
            w.fresh = w.window > 0;
        }
        w.in = in;
    }
}

void ChassisSound::follow(const ChassisSound& o) {
    fed_ = o.fed_;
    if (!fed_) return;
    for (std::size_t k = 0; k < wheels_.size(); ++k) {
        wheels_[k].known = false;
        wheels_[k].tyre.follow(o.wheels_[k].tyre);
    }
    setDrive(o.drive_);
}

float ChassisSound::reliefHz(int wheel) const {
    const Wheel& w = wheels_[static_cast<std::size_t>(wheel)];
    const Relief& r = reliefOf(w.in.ground);
    return r.shape == ReliefShape::Flat || r.pitchM <= 0.0f ? 0.0f : km::abs(w.reliefSpeed) / r.pitchM;
}

void ChassisSound::control() {
    float structure = 0.0f;
    for (Wheel& w : wheels_) {
        controlWheel(w);
        structure += w.tyre.structureN() * w.tyre.structureN();
    }
    if (gathers_) TyreSound::gatherRolling({&wheels_[0].tyre, &wheels_[1].tyre, &wheels_[2].tyre, &wheels_[3].tyre});
    // Les quatre roues ne secouent pas la caisse ensemble : leurs puissances s'ajoutent, dans un seul bruit.
    structure_.aim(km::sqrt(structure), static_cast<float>(kControlSamples));
}

float ChassisSound::rollingForce() {
    if (structure_.idle()) return 0.0f;
    const float noise = structureNoise_.next();
    carcassBand_.process(noise);
    cavityBand_.process(noise);
    beltBand_.process(noise);
    const float out = structure_.now * (kCarcassShare * carcassBand_.bp * carcassBand_.k * carcassNorm_ + kCavityShare * cavityBand_.bp * cavityBand_.k * cavityNorm_ + kBeltShare * beltBand_.bp * beltBand_.k * beltNorm_);
    structure_.next();
    return out;
}

void ChassisSound::controlWheel(Wheel& w) {
    const ChassisWheel& in = w.in;
    const float dt = static_cast<float>(kControlSamples) * dt_;
    const float n = static_cast<float>(kControlSamples);

    // ── Le pneu : roulement, frottement, cri ──
    const float sliding = km::sqrt(in.slipLongMs * in.slipLongMs + in.slipLatMs * in.slipLatMs);
    w.tyre.control(in, true);

    // ── Le relief ──
    // Un relief commence et finit sur un pas : on n'y entre pas d'une marche, quelle que soit la phase où l'on arrive. Le relief
    // quitté reste celui qu'on entend s'effacer.
    const Relief& underfoot = reliefOf(in.ground);
    if (underfoot.shape != ReliefShape::Flat) w.relief = static_cast<int>(in.ground);
    const Relief& relief = reliefOf(static_cast<Ground>(w.relief));
    if (relief.pitchM > 0.0f) {
        const float travelled = km::abs(w.reliefSpeed) * dt / (kReliefFadePitches * relief.pitchM);
        const float was = w.reliefShare.goal;
        const float share = underfoot.shape != ReliefShape::Flat ? km::min(was + travelled, 1.0f) : km::max(was - travelled, 0.0f);
        w.reliefShare.aim(share, n);
        // Effacé : on n'entend plus rien de ce relief.
        if (share == 0.0f && was == 0.0f && underfoot.shape == ReliefShape::Flat) w.relief = static_cast<int>(Ground::Asphalt);
    }
    if (w.fresh) {
        const float window = static_cast<float>(w.window) * dt_;
        w.reliefSpeed = static_cast<float>(w.reliefDatum - w.reliefPrev) / window;
        w.fresh = false;
    }
    // Là où le repère serait maintenant, à la vitesse mesurée ; la position suivie le rejoint en 20 ms, sans saut. Trop loin
    // (un hôte qui téléporte la voiture), elle y saute.
    const double target = w.reliefDatum + static_cast<double>(w.reliefSpeed) * static_cast<double>(w.since) * static_cast<double>(dt_);
    const double error = target - w.reliefAt;
    if (std::fabs(error) > (relief.pitchM > 0.0f ? 0.5 * static_cast<double>(relief.pitchM) : 0.5)) {
        w.reliefAt = target;
        w.reliefVel = w.reliefSpeed * dt_;
    } else {
        w.reliefVel = (w.reliefSpeed + static_cast<float>(error) / 0.02f) * dt_;
    }
    w.envelopeM = km::coerceIn(kBeltBridging * in.loadN / (kInflationPa * kTreadWidthM), 0.06f, 0.25f);
    w.slapGain = kSlapPaPerMs * km::sqrt(km::coerceIn(in.loadN / kReferenceLoadN, 0.0f, 2.0f));

    // ── La caisse : l'amortisseur sur une bosse (sauf sur un relief, que le son refait lui-même), et la butée ──
    w.damper.aim(relief.shape == ReliefShape::Flat ? in.damperN : 0.0f, n);
    w.bump.aim(in.bumpStopN, n);

    // ── Le gravier ──
    const bool trap = in.ground == Ground::GravelTrap;
    const float rolling = km::abs(in.rollMs);
    if ((in.ground == Ground::Gravel || trap) && in.loadN > 50.0f) {
        const float crunchSpeed = rolling + 0.5f * sliding;
        w.grainChance = km::min((trap ? kTrapGrainsPerM : kGrainsPerM) * crunchSpeed * dt_, 1.0f);
        // L'amplitude d'un grain pour que le crépitement ait son niveau : la puissance d'un train d'impulsions est sa cadence
        // fois le carré moyen d'une impulsion, 2 pour une loi exponentielle de moyenne 1.
        const float wanted = kCrunchPa * crunchSpeed / kCrunchRefMs * (trap ? 1.4f : 1.0f);
        w.crunch.aim(w.grainChance > 0.0f ? wanted * noiseShare_ / km::sqrt(2.0f * w.grainChance) : 0.0f, n);
        const float throwing = smoothstep((rolling - kThrowFromMs) / (kThrowFullMs - kThrowFromMs));
        w.throwChance = kThrowsPerS * (trap ? 0.3f : 1.0f) * throwing * dt_;
        // Les gros cailloux d'un bac (16 à 32 mm) volent moins, mais frappent plus fort, et plus creux (supposé).
        // L'impulsion tient en un échantillon : à demi-cadence, il dure deux fois plus longtemps.
        w.throwGain = kThrowPa * (trap ? 2.0f : 1.0f) * noiseShare_ * noiseShare_;
        w.hollowShare = trap ? 1.6f : 1.0f;
    } else {
        w.grainChance = 0.0f;
        w.crunch.aim(0.0f, n);
        w.throwChance = 0.0f;
    }

    // ── L'herbe ──
    w.grass.aim(in.ground == Ground::Grass && in.loadN > 50.0f ? kGrassPa * km::min(rolling + 0.5f * sliding, 40.0f) / kGrassRefMs : 0.0f, n);
}

float ChassisSound::reliefSample(Wheel& w, float& bodyForce) {
    const ChassisWheel& in = w.in;
    const double before = w.reliefAt;
    w.reliefAt += static_cast<double>(w.reliefVel);
    ++w.since;
    const Relief& relief = reliefOf(static_cast<Ground>(w.relief));
    const float share = w.reliefShare.now;
    w.reliefShare.next();
    const bool shaped = relief.shape != ReliefShape::Flat && relief.pitchM > 0.0f && (share > 0.0f || w.reliefShare.goal > 0.0f);
    if (!shaped) {
        const float ringing = km::abs(w.slapBand.ic1) + km::abs(w.slapBand.ic2) + km::abs(w.slapNoiseBand.ic1) + km::abs(w.slapNoiseBand.ic2) + km::abs(w.slapHigh.ic1) + km::abs(w.slapHigh.ic2) + km::abs(w.slapTop.ic1) + km::abs(w.slapTop.ic2);
        if (km::abs(w.hubX) < kQuiet && km::abs(w.hubV) < 1e-5f && ringing < kQuiet) {
            w.hubX = w.hubV = w.treadPrev = 0.0f;
            w.slapBand.ic1 = w.slapBand.ic2 = w.slapNoiseBand.ic1 = w.slapNoiseBand.ic2 = w.slapHigh.ic1 = w.slapHigh.ic2 = w.slapTop.ic1 = w.slapTop.ic2 = 0.0f;
            return 0.0f;
        }
    }
    // La roue suit le relief que voit l'aire de contact : pneu, ressort et amortisseur, intégrés à chaque échantillon.
    const bool touching = in.loadN > 50.0f;
    // Autour de sa moyenne : ce qui s'entend, ce sont les bosses, pas la hauteur du sol.
    const float mean = reliefMean(relief);
    const float road = shaped ? share * (reliefSeen(relief, w.reliefAt, w.envelopeM) - mean) : 0.0f;
    const float tyre = touching ? in.tyreNPerM * (road - w.hubX) : 0.0f;
    const float suspension = in.damperNsPerM * w.hubV + in.springNPerM * w.hubX;
    w.hubV += (tyre - suspension) / km::max(in.unsprungKg, 5.0f) * dt_;
    w.hubX += w.hubV * dt_;
    bodyForce += in.damperNsPerM * w.hubV + in.springNPerM * w.hubX;
    // Les pains de gomme : la vitesse verticale qu'une arête leur impose. Celle qui remonte frappe ; celle qui descend, moins.
    const float tread = shaped && touching ? share * (reliefSeen(relief, w.reliefAt, kTreadBlockM) - mean) : 0.0f;
    const float lift = (tread - w.treadPrev) * sr_;
    w.treadPrev = tread;
    const float strike = lift > 0.0f ? lift : -kSlapDrop * lift;
    // Une arête franche (une rainure fraisée) : les pains la heurtent d'un coup, un choc par arête franchie. L'impulsion a
    // une aire, pas une hauteur : le même choc à toute fréquence d'échantillonnage.
    float edge = 0.0f;
    if (shaped && relief.shape == ReliefShape::Grooves && touching) {
        const double p = static_cast<double>(relief.pitchM);
        const double g = static_cast<double>(relief.grooveM);
        const double climbs = std::floor((w.reliefAt - g) / p) - std::floor((before - g) / p);
        const double drops = std::floor(w.reliefAt / p) - std::floor(before / p);
        // En marche avant, on sort de la rainure à son bout et on y tombe à son début ; en arrière, l'inverse.
        const float up = static_cast<float>(climbs > 0.0 ? climbs : -drops);
        const float down = static_cast<float>(drops > 0.0 ? drops : -climbs);
        const float speed = km::abs(w.reliefVel) * sr_;
        edge = (km::max(up, 0.0f) + kSlapDrop * km::max(down, 0.0f)) * kEdgeArea * speed * share * relief.depthM / kEdgeDepthM * sr_;
    }
    w.slapBand.process(edge);
    w.slapNoiseBand.process(strike * w.reliefNoise.next() * noiseShare_ * kNoiseRms);
    // Sous 400 Hz, le pneu ne rayonne plus (NCHRP 1107) : ce qui reste là passe par la caisse.
    const float slap = w.slapBand.bp * w.slapBand.k + kSlapNoise * w.slapNoiseBand.bp * w.slapNoiseBand.k;
    w.slapHigh.process(slap);
    w.slapTop.process(highOf(w.slapHigh, slap));
    return w.slapTop.lp * w.slapGain;
}

float ChassisSound::gravelSample(Wheel& w, float& inside) {
    const bool feeding = w.grainChance > 0.0f || !w.crunch.idle() || w.throwChance > 0.0f;
    if (!feeding) {
        const float ringing = km::abs(w.crunchLow.ic1) + km::abs(w.crunchLow.ic2) + km::abs(w.crunchHigh.ic1) + km::abs(w.crunchHigh.ic2) +
                              km::abs(w.pingBand.ic1) + km::abs(w.pingBand.ic2) + km::abs(w.hollowBand.ic1) + km::abs(w.hollowBand.ic2) + km::abs(w.clickPrev) + km::abs(w.clickTop.ic1) + km::abs(w.clickTop.ic2);
        if (ringing < kQuiet) {
            w.crunchLow.ic1 = w.crunchLow.ic2 = w.crunchHigh.ic1 = w.crunchHigh.ic2 = 0.0f;
            w.pingBand.ic1 = w.pingBand.ic2 = w.hollowBand.ic1 = w.hollowBand.ic2 = w.clickTop.ic1 = w.clickTop.ic2 = 0.0f;
            w.clickPrev = 0.0f;
            return 0.0f;
        }
    }
    float grain = 0.0f;
    float click = 0.0f;
    float hollow = 0.0f;
    if (w.grainChance > 0.0f && 0.5f * (w.gravelNoise.next() + 1.0f) < w.grainChance) {
        // Un grain : sa force suit une loi exponentielle de moyenne 1, son signe est au hasard.
        const float u = km::max(0.5f * (w.gravelNoise.next() + 1.0f), 1e-6f);
        const float size = -kLn10 * km::log10(u);
        grain = w.gravelNoise.next() < 0.0f ? -size : size;
    }
    if (w.throwChance > 0.0f && 0.5f * (w.gravelNoise.next() + 1.0f) < w.throwChance) {
        // Une projection : une force log-normale (quatre tirages uniformes approchent une gaussienne d'écart type 1).
        const float gauss = (w.gravelNoise.next() + w.gravelNoise.next() + w.gravelNoise.next() + w.gravelNoise.next()) * 0.866f;
        click = w.throwGain * km::exp(kThrowSpreadLn * gauss);
        // Un caillou sur deux frappe une tôle qui sonne creux ; tous font tinter le bas de caisse.
        hollow = w.gravelNoise.next() < 0.0f ? click * w.hollowShare : 0.0f;
        ++stones_;
    }
    w.crunchLow.process(grain);
    w.crunchHigh.process(w.crunchLow.lp);
    const float crunch = highOf(w.crunchHigh, w.crunchLow.lp) * w.crunch.now;
    w.pingBand.process(click);
    w.hollowBand.process(hollow);
    // Le choc lui-même, très bref : un doublet, sans continu.
    w.clickTop.process(0.5f * (click - w.clickPrev));
    const float direct = w.clickTop.lp;
    w.clickPrev = click;
    w.crunch.next();
    const float ping = kPingGain * w.pingBand.bp * w.pingBand.k;
    const float knock = kHollowGain * w.hollowBand.bp * w.hollowBand.k;
    // La tôle que frappe un caillou est aussi une paroi de l'habitacle : elle y rayonne sans rien traverser (Kebig).
    inside += kPingInside * ping + kHollowInside * knock;
    return crunch + direct + ping + knock;
}

float ChassisSound::grassSample(Wheel& w) {
    if (w.grass.idle()) {
        if (km::abs(w.grassBand.ic1) + km::abs(w.grassBand.ic2) + km::abs(w.grassTop.ic1) + km::abs(w.grassTop.ic2) < kQuiet) {
            w.grassBand.ic1 = w.grassBand.ic2 = w.grassTop.ic1 = w.grassTop.ic2 = 0.0f;
            return 0.0f;
        }
    }
    w.grassBand.process(w.grassNoise.next());
    w.grassTop.process(w.grassBand.bp * w.grassBand.k * grassNorm_);
    const float out = w.grassTop.lp * w.grass.now;
    w.grass.next();
    return out;
}

float ChassisSound::body(float force) {
    if (force == 0.0f) {
        float ringing = km::abs(bodyHigh_.ic1) + km::abs(bodyHigh_.ic2) + km::abs(bodyHigher_.ic1) + km::abs(bodyHigher_.ic2);
        for (const dsp::Svf& m : bodyModes_) ringing += km::abs(m.ic1) + km::abs(m.ic2);
        if (ringing < kQuiet) {
            bodyHigh_.ic1 = bodyHigh_.ic2 = bodyHigher_.ic1 = bodyHigher_.ic2 = 0.0f;
            for (dsp::Svf& m : bodyModes_) m.ic1 = m.ic2 = 0.0f;
            return 0.0f;
        }
    }
    bodyHigh_.process(force);
    const float once = highOf(bodyHigh_, force);
    bodyHigher_.process(once);
    const float twice = highOf(bodyHigher_, once);
    float out = 0.0f;
    for (int m = 0; m < kBodyModes; ++m) {
        dsp::Svf& mode = bodyModes_[static_cast<std::size_t>(m)];
        mode.process(twice);
        out += mode.bp * mode.k * kBodyModeGain[static_cast<std::size_t>(m)];
    }
    return out;
}

void ChassisSound::sample(std::array<float, kWheels>& out, float& cabin) {
    if (!fed_) {
        out.fill(0.0f);
        cabin = 0.0f;
        return;
    }
    if (controlLeft_ == 0) {
        control();
        controlLeft_ = kControlSamples;
    }
    --controlLeft_;
    float force = rollingForce();
    float stonesInside = 0.0f;
    for (int k = 0; k < kWheels; ++k) {
        Wheel& w = wheels_[static_cast<std::size_t>(k)];
        float wheelForce = 0.0f;
        float y = w.tyre.sample();
        y += reliefSample(w, wheelForce);
        y += gravelSample(w, stonesInside);
        y += grassSample(w);
        // La caisse : l'amortisseur sur une bosse et la butée, avec ce que la roue fait sur un relief.
        wheelForce += w.damper.now + w.bump.now;
        w.damper.next();
        w.bump.next();
        force += wheelForce;
        out[static_cast<std::size_t>(k)] = y;
    }
    const float shaken = body(force);
    cabin = shaken * kBodyNtfPaPerN + stonesInside;
    // Dehors, la caisse rayonne aussi, près des roues (supposé : à parts égales entre elles).
    if (shaken != 0.0f) {
        const float outside = 0.25f * shaken * kBodyRadiationPaPerN;
        for (float& y : out) y += outside;
    }
}

}  // namespace revforge
