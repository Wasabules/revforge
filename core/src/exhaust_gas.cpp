#include "exhaust_gas.hpp"

#include "exhaust_line.hpp"
#include "portable_math.hpp"
#include "revforge/two_stroke.hpp"
#include "revforge/valvetrain.hpp"

namespace revforge {

namespace {

constexpr float kPiF = static_cast<float>(km::kPi);
// Le calage se donne à 1 mm de levée ; la soupape quitte son siège 25° plus tôt, et y revient 25° plus tard (rampes d'une came de série).
constexpr float kSeatDeg = 25.0f;
// La levée : 12 % de l'alésage, en puissance 1,6 d'un sinus, donc douce aux deux bouts.
constexpr float kLiftPerBore = 0.12f;
constexpr double kLiftShape = 1.6;
// Le calage d'origine, d'un millimètre à l'autre : 240° de vilebrequin.
constexpr float kStockSpan = 240.0f / 720.0f;
// Une soupape : le rideau qu'elle découvre, puis son col, 90 % du diamètre de tête (80 % de sa section, tige déduite), au débit que donne `valveTrainOf`.
constexpr float kThroatShare = 0.8f;
constexpr float kDischarge = 0.7f;
// Le gaz pris dans une soupape et au bord de son jet a une masse, sur huit millimètres : une levée et la largeur d'un siège (supposé). Quand les pressions se
// croisent, il lui faut un dixième de milliseconde pour repartir dans l'autre sens. Sans elle, il s'inversait d'un coup sec : jusqu'à 10 dB de trop à 4 kHz au ralenti.
constexpr float kMouthM = 0.008f;
// Le sommet du rotor balaye la lumière en 33° d'arbre : la seule largeur qui donne ce calage, (588 - 195 - 360)/3 en degrés de rotor.
constexpr float kPortSweep = 33.0f / 720.0f;
// Une lumière a des coins arrondis, de 0,4 fois sa hauteur ; celle d'un rotor est une fois et demie plus large que haute (supposés). Une arête droite
// la découvre donc doucement, puis franchement. À 0,7 de débit, comme deux soupapes.
constexpr double kPortCorner = 0.4;
constexpr double kRotorPortWidth = 1.5;
// L'air des transferts s'est réchauffé dans le carter : 335 K au lieu de 293, à la pression de l'air.
constexpr float kScavengeBar = 1.16f;
// Un tube de collecteur : la moitié de l'alésage, 42 mm sur un deux litres (de 38 à 42 dans le commerce). Le gaz y est à 1 000 K : 622 m/s, et
// 0,353 kg/m³ sous une atmosphère. Réglé, comme tout ce qui suit et n'a pas de source, sur 22 vraies montées en régime et 18 vraies retombées.
constexpr float kRunnerPerBore = 0.5f;
constexpr float kRunnerSoundMs = 622.0f;
constexpr float kRunnerDensity = 0.353f;
// Jusqu'au premier confluent, à la vitesse moyenne de l'aller : `headerM` va de la soupape à la fin du collecteur, où les tubes se sont déjà rejoints ;
// celui d'un turbo est moitié plus court, pour ne pas perdre la chaleur du gaz.
constexpr float kRunnerShare = 0.85f;
constexpr float kTurboRunnerShare = 0.5f;
constexpr float kRunnerMeanMs = 560.0f;
// Parois et coudes : l'onde y perd ses aigus.
constexpr float kRunnerTopHz = 6000.0f;
// La volute, où le gaz entre dans la roue tout le long, ne compte que pour 5 % de la cylindrée qui s'y vide : les bouffées arrivent entières à la roue. Un
// gros volume les étalerait, et rien ne sortirait de la turbine que du souffle : c'était le rugissement sourd des gros turbos.
constexpr float kPlenumShare = 0.05f;
// La turbine et sa wastegate, ouvertes comme au régime nominal : le débit de ce régime (88 % de remplissage, un gaz 3,6 fois plus dilaté que l'air
// admis) y passe à une pression un peu sous celle de l'admission, comme sur un turbo de série : un col 1,75 fois plus grand que celui qui les
// rendrait égales. `setPassage` en donne la part ouverte.
constexpr float kTurbineSize = 5.5f;
// Le gaz qui passe son col y a une masse, sur un centimètre et demi : le débit ne s'y retourne pas d'un coup. Sans elle, une turbine que presque rien ne
// traverse, pied levé, laissait passer tout l'aigu : 10 dB de trop vers 4 kHz sur huit vraies retombées de turbos.
constexpr float kVoluteM = 0.015f;
constexpr float kSettleS = 0.05f;
// Au confluent d'un atmosphérique, les tubes inégaux étalent l'écho sur une ou deux millisecondes : en désordre au-dessus de cette fréquence, il revient
// entier au-dessous. Sans cela, l'onde perdait ses graves au passage, et un atmosphérique, 2,5 dB sur les 27 que le registre néerlandais a mesurés.
constexpr float kMergeHz = 150.0f;
// Ce qu'il faut d'échappement ouvert pour que le gaz d'un tube ait la chaleur de ce qu'on y pousse.
constexpr float kWarmS = 0.02f;

}  // namespace

ExhaustGas::ExhaustGas(float sampleRate) : sr_(sampleRate) {
    // Le plus long collecteur (1,2 m), une onde deux fois plus lente que le son, et de quoi interpoler.
    const int longest = static_cast<int>(1.2f * kRunnerShare / kRunnerMeanMs * 2.0f * sampleRate) + 4;
    while (size_ < longest) size_ *= 2;
    ahead_.assign(static_cast<std::size_t>(size_ * kMaxCylinders), 0.0f);
    back_.assign(static_cast<std::size_t>(size_ * kMaxCylinders), 0.0f);
    damping_ = 1.0f - km::exp(-2.0f * kPiF * kRunnerTopHz / sr_);
    mouth_ = kMouthM * kRunnerDensity * sr_ / 1e5f;
    settling_ = 1.0f - km::exp(-1.0f / (kSettleS * sr_));
    merging_ = 1.0f - km::exp(-2.0f * kPiF * kMergeHz / sr_);
    warming_ = 1.0f - km::exp(-1.0f / (kWarmS * sr_));
    longest_ = static_cast<float>(size_ - 4);
    plenum_.fill(kLineBar);
    mean_.fill(kLineBar);
}

namespace {

/** Ce qu'une arête droite a découvert d'une lumière aux coins arrondis, une fois parcourue cette part de sa hauteur : en part de sa section. */
double uncovered(double travelled, double widthOverHeight) {
    const auto corners = [](double depth) {
        const double r = kPortCorner, z = std::clamp(depth, 0.0, r) - r;
        return 2.0 * (r * (z + r) - 0.5 * (z * std::sqrt(std::max(r * r - z * z, 0.0)) + r * r * portable::asin(z / r)) - 0.25 * km::kPi * r * r);
    };
    const double x = std::clamp(travelled, 0.0, 1.0), whole = corners(1.0);
    return (widthOverHeight * x - corners(x) - whole + corners(1.0 - x)) / (widthOverHeight - 2.0 * whole);
}

}  // namespace

void ExhaustGas::setTiming(float evo, float evc, float opening) {
    opens_ = evo - kSeatDeg / 720.0f;
    closes_ = evc + kSeatDeg / 720.0f;
    const float span = closes_ - opens_;
    liftScale_ = static_cast<float>(kSteps) / span;
    // Une came plus longue s'ouvre moins vite en degrés, ce que l'étirement de la levée compte déjà : le reste est sa levée.
    lift_ = opening == 1.0f ? 1.0f : opening * static_cast<float>(portable::pow(static_cast<double>(span / (kStockSpan + 2.0f * kSeatDeg / 720.0f)), kLiftShape));
}

void ExhaustGas::setProfile(const EngineProfile& p) {
    const float bore = km::max(p.boreM, 0.01f), piston = 0.25f * kPiF * bore * bore, displaced = piston * p.strokeM;
    // ── La chambre : son volume et ce que sa course balaie. Le démarreur connaît le taux de compression.
    const float ratio = km::max(p.starter.compressionRatio, 4.0f);
    strokeFrom_ = p.rotary ? kRotaryOrigin / 720.0f : 0.0f;
    strokes_ = p.rotary ? 720.0f / 540.0f : 2.0f;
    scavenged_ = p.twoStroke;
    const double rod = static_cast<double>(p.rodOverStroke);
    // Celui d'un deux-temps ne compte que ce que sa lumière enferme.
    const double enclosed = p.twoStroke ? pistonTravelShare(static_cast<double>(p.portEvo) * 720.0, rod) : 1.0;
    const float dead = static_cast<float>(enclosed) / (ratio - 1.0f);
    for (int i = 0; i <= kSteps; ++i) {
        const std::size_t at = static_cast<std::size_t>(i);
        const double angle = 2.0 * km::kPi * static_cast<double>(i) / kSteps, sine = portable::sin(angle), cosine = portable::cos(angle);
        // Un piston suit sa bielle ; la chambre d'un rotor, un sinus pur.
        const double lever = p.rotary ? 0.0 : 0.5 * sine / rod, slant = std::sqrt(1.0 - lever * lever);
        volume_[at] = displaced * (dead + static_cast<float>(0.5 * (1.0 - cosine) + (p.rotary ? 0.0 : rod * (1.0 - slant))));
        // Par cycle de 720°, comme `phaseStep`.
        sweep_[at] = displaced * static_cast<float>(2.0 * km::kPi * static_cast<double>(strokes_) * (0.5 * sine + 0.5 * lever * cosine / slant));
    }

    // ── L'orifice.
    if (p.rotary) openRotorPort(displaced);
    else if (p.twoStroke) openCylinderPort(p, displaced);
    else openValves(p, bore);

    // ── Le tube, et ce qui l'attend.
    apart_ = p.exhaust == Exhaust::Expansion;
    const float runner = apart_ ? p.chamber.headerDiameterM : kRunnerPerBore * bore, runnerArea = 0.25f * kPiF * runner * runner;
    impedance_ = kRunnerDensity * kRunnerSoundMs / runnerArea / 1e5f;
    const int banks = p.twoBanks ? 2 : 1;
    const float pipe = static_cast<float>(exhaustPipeM(p, banks));
    runnerShare_ = runner * runner / (pipe * pipe);
    lineBar_ = impedance_ * kLineBar * runnerShare_ / kSourceShare;
    turbo_ = p.turbo;
    chambers_ = p.firingCount;
    tubes_ = p.rotary ? p.rotors : (p.twoStroke ? p.pistons : chambers_);
    // Un atmosphérique a une jonction par ligne. Un turbo, une par entrée de turbine : celles de chaque turbo, qu'un moteur trop petit ne remplit pas toutes.
    const int groups = turbo_ ? std::clamp(p.turbines, 1, std::min(tubes_, 2)) : banks;
    const int entries = turbo_ ? std::clamp(p.turbineEntries, 1, std::min(tubes_ / groups, 2)) : 1;
    junctions_ = groups * entries;
    shared_ = groups < banks;
    const float swept = displaced * static_cast<float>(p.cylinders) / static_cast<float>(junctions_);
    plenumRate_ = kGamma / (kPlenumShare * swept * sr_);
    turbine_ = kTurbineSize * swept * p.redlineRpm / 120.0f;
    throat_ = turbine_;
    volute_ = kGamma * kVoluteM * sr_ * kThroatMs / (kRunnerSoundMs * kRunnerSoundMs);
    // Un tube devant une onde : ρc/S. Une turbine qui en remplit deux pousse contre la moitié.
    load_ = impedance_ * runnerShare_ * (shared_ ? 0.5f : 1.0f);

    int heads = 1;
    for (int c = 0; c < tubes_; ++c) heads = std::max(heads, p.bank[static_cast<std::size_t>(c)] + 1);
    count_ = {};
    for (int j = 0; j < junctions_; ++j) line_[static_cast<std::size_t>(j)] = banks > 1 ? j / entries : 0;
    std::array<int, 2> seen{};
    for (int c = 0; c < tubes_; ++c) {
        const std::size_t at = static_cast<std::size_t>(c);
        // Chaque culasse a son collecteur ; un moteur en ligne à deux turbos se coupe en deux. Les tubes d'une turbine vont ensuite à tour de rôle à
        // chacune de ses entrées, dans l'ordre d'allumage : 1-2-3 et 4-5-6 sur un six en ligne, 1-4 et 2-3 sur un quatre. Les bouffées s'y suivent le plus
        // loin possible, et n'en rencontrent aucune autre avant la roue.
        const int group = groups < 2 ? 0 : (heads > 1 ? p.bank[at] : c % 2);
        meets_[at] = group * entries + seen[static_cast<std::size_t>(group)]++ % entries;
        count_[static_cast<std::size_t>(meets_[at])] += 1.0f;
        // Le collecteur d'une chambre de détente en fait partie : la réponse de la ligne le compte déjà.
        const float length = apart_ ? 0.0f : p.headerM[at] * (p.turbo ? kTurboRunnerShare : kRunnerShare);
        tube_[at].delay = km::coerceIn(length / kRunnerMeanMs * sr_, 2.0f, static_cast<float>(size_ / 2 - 2));
    }
}

/** Des soupapes : le rideau que découvre la came, puis le col. */
void ExhaustGas::openValves(const EngineProfile& p, float bore) {
    const ValveTrainGeometry train = valveTrainOf(p.camshaft, static_cast<double>(bore) * 1000.0);
    const float valves = static_cast<float>(train.perCylinder / 2), head = static_cast<float>(train.exhaustMm) * 1e-3f;
    const float throat = kThroatShare * 0.25f * kPiF * head * head * valves;
    for (int i = 0; i <= kSteps; ++i) {
        const double share = static_cast<double>(i) / kSteps;
        const float lift = i == 0 || i == kSteps ? 0.0f : kLiftPerBore * bore * static_cast<float>(portable::pow(portable::sin(km::kPi * share), kLiftShape));
        const float curtain = kPiF * head * lift * valves, crowded = curtain / throat;
        area_[static_cast<std::size_t>(i)] = static_cast<float>(train.exhaustDischarge) * curtain / km::sqrt(1.0f + crowded * crowded);
    }
}

/** La lumière d'un rotor : son sommet la découvre d'un bord à l'autre, sans came ; le sommet suivant la recouvre de même. */
void ExhaustGas::openRotorPort(float displaced) {
    openBetween(kPortEvo, kPortEvc);
    const float port = static_cast<float>(rotorPortM2(static_cast<double>(displaced)));
    for (int i = 0; i <= kSteps; ++i) {
        const float share = static_cast<float>(i) / static_cast<float>(kSteps);
        const float side = km::min(share, 1.0f - share) * (kPortEvc - kPortEvo) / kPortSweep;
        area_[static_cast<std::size_t>(i)] = kDischarge * port * static_cast<float>(uncovered(static_cast<double>(side), kRotorPortWidth));
    }
}

/** Celles d'un deux-temps : le piston découvre l'échappement, puis les transferts, et les recouvre en remontant. */
void ExhaustGas::openCylinderPort(const EngineProfile& p, float displaced) {
    openBetween(p.portEvo, p.portEvc);
    const double rod = static_cast<double>(p.rodOverStroke), from = pistonTravelShare(static_cast<double>(p.portEvo) * 720.0, rod);
    const double transfer = pistonTravelShare(static_cast<double>(p.portTo) * 720.0, rod), height = (1.0 - from) * static_cast<double>(p.strokeM);
    const double width = kTwoStrokeExhaustWidth * static_cast<double>(p.boreM);
    double entered = 0.0;
    for (int i = 0; i <= kSteps; ++i) {
        const std::size_t at = static_cast<std::size_t>(i);
        const double theta = static_cast<double>(p.portEvo) + static_cast<double>(p.portEvc - p.portEvo) * static_cast<double>(i) / kSteps;
        const double travel = pistonTravelShare(theta * 720.0, rod);
        area_[at] = kDischarge * static_cast<float>(width * height * uncovered((travel - from) / (1.0 - from), width / height));
        feed_[at] = static_cast<float>(std::max(travel - transfer, 0.0));
        entered += static_cast<double>(feed_[at]);
    }
    // Une cylindrée d'air par tour, pour un débit de 1.
    const float whole = kScavengeBar * displaced * static_cast<float>(kSteps) / (static_cast<float>(entered) * (p.portEvc - p.portEvo));
    for (float& f : feed_) f *= whole;
}

/** Des lumières s'ouvrent et se ferment franchement à ces instants, sans la rampe d'une came. */
void ExhaustGas::openBetween(float from, float to) {
    opens_ = from;
    closes_ = to;
    liftScale_ = static_cast<float>(kSteps) / (to - from);
    lift_ = 1.0f;
}

void ExhaustGas::clear() {
    std::fill(ahead_.begin(), ahead_.end(), 0.0f);
    std::fill(back_.begin(), back_.end(), 0.0f);
    at_ = 0;
    for (Tube& t : tube_) {
        t.lag = t.delay;
        t.arriving = 0.0f;
        t.damped = 0.0f;
        t.echo = 0.0f;
        t.warmth = 1.0f;
        t.pushed = 0.0f;
        t.pushing = 0.0f;
    }
    cylinder_.fill(1.0f);
    warmth_.fill(1.0f);
    wave_.fill(0.0f);
    moving_.fill(0.0f);
    port_.fill(kLineBar);
    incident_ = {};
    welcome_ = {};
    junction_ = {};
    flow_ = {};
    plenum_.fill(kLineBar);
    mean_.fill(kLineBar);
    through_ = {};
    rushing_ = {};
    filling_ = {};
    filled_ = {};
}

}  // namespace revforge
