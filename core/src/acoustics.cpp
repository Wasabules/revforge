#include "acoustics.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

#include "kotlin_math.hpp"
#include "revforge/atmosphere.hpp"

namespace revforge::acoustics {

namespace {

// ── Le champ extérieur ──
constexpr float kMaxDelayS = 0.33f;  // la même mémoire qu'à 0,2 s, arrondie à une puissance de deux
constexpr float kMaxDistanceM = 110.0f;  // au-delà, le retard ne grandit plus : plus de Doppler
constexpr float kMinDelaySamples = 1.0f;
constexpr float kSmoothS = 0.12f;
// Résistivité d'un enrobé : le sol renvoie presque tout (de l'ordre de 2·10⁷ Pa·s/m²).
constexpr double kAsphaltSigma = 2.0e7;
// Au-delà, une fuite de la caisse perd 12 dB par octave (supposé, calé sur sept vraies cabines : docs/modele.md, « Le souffle à haute vitesse »).
constexpr double kLeakTopHz = 2000.0;
// Le compartiment est garni (capot, tablier, cache-moteur) : au-delà, il retient 12 dB par octave de plus de ce que le bloc envoie vers l'habitacle. Sans
// cela, un moteur central y soufflait 10 dB trop fort à 2 et 4 kHz, face à une vraie voiture à moteur arrière (supposé, calé sur elle).
constexpr double kBayLiningHz = 1000.0;
// La réverbération d'un lieu ouvert : sa pression ne dépend pas de la distance. Distance critique d'environ 18 m.
constexpr float kAmbientGain = 1.0f / 18.0f;
// La caméra d'un jeu s'éloigne bien plus, et à la vitesse de la voiture : là, cet écho sans distance ni Doppler couvrait la voiture dès 18 m. Il part
// alors d'elle comme le reste : en retard, de plus en plus faible, à la note qu'elle a pour cette tête. À `kEchoReachM`, il vaut `kAmbientGain`, soit
// 10 dB sous la voiture ; au loin, 6,5 dB sous elle (supposé : un lieu dégagé).
constexpr float kEchoReachM = 6.0f;
constexpr float kEchoGlideS = 0.03f;

// ── La bouche du tube : un pôle et un zéro par angle, ajustés sur la fonction de gain de Levine et Schwinger (1948) ──
// En 1/ka : le gain monte au-delà du zéro et descend au-delà du pôle. Ajustement à moins de 2 dB jusqu'à ka = 3.
constexpr std::array<float, 9> kOutletAngles{0.0f, 30.0f, 45.0f, 60.0f, 90.0f, 120.0f, 135.0f, 150.0f, 180.0f};
constexpr std::array<float, 9> kOutletInversePole{0.15f, 0.313f, 0.68f, 0.85f, 0.667f, 0.97f, 0.98f, 0.89f, 0.54f};
constexpr std::array<float, 9> kOutletInverseZero{0.99f, 0.926f, 1.09f, 0.85f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

// ── Le jet chaud ── Le gaz chaud porte le son plus vite que l'air : il le courbe hors de son axe, et derrière une sortie s'ouvre un « cône de silence ».
// Masovic et al. (DAGA 2017), d'après leurs mesures d'un tube à 300 °C et Mach 0,25 : la pression y perd x = ((T_j − T)/T_j + M)·L(θ)·ka/(4π²·a), avec
// L(θ) = 100·a·e^(−4,5θ), le trajet dans le jet. La même loi donne ce que Gorazd et al. (2012) mesurent dans l'axe d'un tube froid à Mach 0,036 : 10 dB de
// moins à ka = 6 et au-delà, et rien à 26 et 45°. Une étagère suit 1 − x à 1 dB près jusqu'à −6 dB si son pôle est à x = 0,25.
constexpr float kShadowReach = 100.0f / (4.0f * static_cast<float>(kPi) * static_cast<float>(kPi));
constexpr float kShadowPerRadian = 4.5f;
constexpr float kShadowPole = 0.25f;
// Le plus fort creux mesuré, 10 dB : au-delà, le son diffracté par le bord du tube et la turbulence comblent le cône.
constexpr float kShadowFloor = 0.316f;
// Plus lent, le gaz chaud monte au lieu de faire un jet (supposé).
constexpr float kShadowJetMs = 2.0f;

constexpr float kUnderCarHeight = 0.7f;
// Le dessous du capot, au-dessus du milieu du bloc (m).
constexpr float kBonnetM = 0.32f;
constexpr float kInsideGlideS = 0.2f;
// Le temps que met l'ombre de la caisse à s'effacer ou à venir, quand la tête en franchit le bord.
constexpr float kMaskGlideS = 0.015f;
constexpr float kOutletTopKa = 5.0f;
constexpr float kMirrorCoherentHz = 250.0f;
// Le compartiment moteur, capot fermé : presque tout ce qui est aigu reste dedans.
constexpr float kBayClosedHigh = 0.32f;
constexpr float kBayClosedPoleHz = 500.0f;
constexpr float kBayTopHz = 3000.0f;
constexpr float kBayClosedLevel = 0.7f;

float interpolate(const std::array<float, 9>& xs, const std::array<float, 9>& ys, float x) {
    if (x <= xs[0]) return ys[0];
    for (std::size_t i = 1; i < xs.size(); ++i) {
        if (x <= xs[i]) return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
    }
    return ys[xs.size() - 1];
}

float length3(float x, float y, float z) { return km::sqrt(x * x + y * y + z * z); }

float acosClamped(float c) { return static_cast<float>(std::acos(static_cast<double>(km::coerceIn(c, -1.0f, 1.0f)))); }

/** Coefficient d'un pôle : e^(-2πf/fs). Vaut 0, donc rien, quand `hz` dépasse largement Nyquist. */
float poleOf(float hz, float rate) { return km::exp(-2.0f * static_cast<float>(kPi) * hz / rate); }

struct Point2 {
    float t, h;
};

/** Longueur de la chaîne tendue au-dessus de ces points, triés selon t : le plus court chemin qui les contourne. */
template <std::size_t N>
float tautLength(const std::array<Point2, N>& points, int count) {
    std::array<Point2, N> hull{};
    int size = 0;
    for (int i = 0; i < count; ++i) {
        const Point2 p = points[static_cast<std::size_t>(i)];
        while (size >= 2) {
            const Point2 a = hull[static_cast<std::size_t>(size - 2)];
            const Point2 b = hull[static_cast<std::size_t>(size - 1)];
            if ((b.t - a.t) * (p.h - a.h) - (b.h - a.h) * (p.t - a.t) < 0.0f) break;
            --size;
        }
        hull[static_cast<std::size_t>(size++)] = p;
    }
    float total = 0.0f;
    for (int i = 1; i < size; ++i) {
        const Point2 a = hull[static_cast<std::size_t>(i - 1)];
        const Point2 b = hull[static_cast<std::size_t>(i)];
        total += km::sqrt((b.t - a.t) * (b.t - a.t) + (b.h - a.h) * (b.h - a.h));
    }
    return total;
}

}  // namespace

double airAbsorptionDbPerM(double hz, double celsius, double humidityPercent, double kilopascal) {
    const double T = celsius + 273.15;
    constexpr double T0 = 293.15;
    constexpr double T01 = 273.16;
    const double pa = kilopascal / 101.325;
    const double saturation = std::pow(10.0, -6.8346 * std::pow(T01 / T, 1.261) + 4.6151);
    const double h = humidityPercent * saturation / pa;
    const double oxygen = pa * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h));
    const double ratio = T / T0;
    const double nitrogen = pa * std::pow(ratio, -0.5) * (9.0 + 280.0 * h * std::exp(-4.170 * (std::pow(ratio, -1.0 / 3.0) - 1.0)));
    const double f2 = hz * hz;
    return 8.686 * f2 * (1.84e-11 / pa * std::sqrt(ratio) +
                         std::pow(ratio, -2.5) * (0.01275 * std::exp(-2239.1 / T) / (oxygen + f2 / oxygen) +
                                                  0.1068 * std::exp(-3352.0 / T) / (nitrogen + f2 / nitrogen)));
}

double aWeightingDb(double hz) {
    const double f2 = hz * hz;
    const double top = 12194.217 * 12194.217 * f2 * f2;
    const double bottom = (f2 + 20.598997 * 20.598997) * std::sqrt((f2 + 107.65265 * 107.65265) * (f2 + 737.86223 * 737.86223)) * (f2 + 12194.217 * 12194.217);
    return 20.0 * std::log10(top / bottom) + 2.0;
}

void groundReflection(double hz, double sigma, double cosIncidence, double& magnitude, double& phase) {
    const double x = hz / (sigma / 1000.0);
    const std::complex<double> z(1.0 + 9.08 * std::pow(x, -0.75), -11.9 * std::pow(x, -0.73));
    const std::complex<double> r = (z * cosIncidence - 1.0) / (z * cosIncidence + 1.0);
    magnitude = std::abs(r);
    phase = std::arg(r);
}

double barrierLossDb(double fresnel) { return fresnel <= 0.0 ? 0.0 : std::min(10.0 * std::log10(1.0 + 20.0 * fresnel), 24.0); }

float pathExcessM(const Point3& s, const Point3& r, const CarAcoustics& car) {
    const float hx = car.lengthM * 0.5f;
    const float hy = car.widthM * 0.5f;
    const float top = car.heightM;
    const float dx = r.x - s.x;
    const float dy = r.y - s.y;
    const float dz = r.z - s.z;
    const float plan = km::sqrt(dx * dx + dy * dy);
    if (plan < 1e-4f) return 0.0f;

    // Où le segment traverse le plan de la voiture.
    float from = 0.0f, to = 1.0f;
    const auto clip = [&from, &to](float start, float delta, float limit) {
        if (km::abs(delta) < 1e-6f) return km::abs(start) <= limit;
        float a = (-limit - start) / delta;
        float b = (limit - start) / delta;
        if (a > b) std::swap(a, b);
        from = km::max(from, a);
        to = km::min(to, b);
        return from < to;
    };
    if (!clip(s.x, dx, hx) || !clip(s.y, dy, hy)) return 0.0f;

    const bool sInside = km::abs(s.x) < hx && km::abs(s.y) < hy;
    const bool rInside = km::abs(r.x) < hx && km::abs(r.y) < hy;
    if (sInside && rInside) return 0.0f;
    const float straight = km::sqrt(plan * plan + dz * dz);

    // Par le toit, dans le plan vertical qui contient les deux points.
    std::array<Point2, 4> over{};
    int count = 0;
    over[static_cast<std::size_t>(count++)] = {0.0f, s.z};
    if (!sInside) over[static_cast<std::size_t>(count++)] = {from * plan, top};
    if (!rInside) over[static_cast<std::size_t>(count++)] = {to * plan, top};
    over[static_cast<std::size_t>(count++)] = {plan, r.z};
    float best = tautLength(over, count) - straight;

    // Par les côtés : on tourne autour du rectangle, d'une tangente à l'autre, dans les deux sens.
    if (!sInside && !rInside) {
        const std::array<Point2, 4> corners{{{-hx, -hy}, {hx, -hy}, {hx, hy}, {-hx, hy}}};
        // Le coin le plus à droite (ou à gauche) vu depuis un point : tous les autres sont du même côté de son rayon.
        const auto tangent = [&corners](float px, float py, float side) {
            int found = 0;
            for (int i = 0; i < 4; ++i) {
                const float ax = corners[static_cast<std::size_t>(i)].t - px;
                const float ay = corners[static_cast<std::size_t>(i)].h - py;
                bool extreme = true;
                for (int j = 0; j < 4 && extreme; ++j) {
                    const float bx = corners[static_cast<std::size_t>(j)].t - px;
                    const float by = corners[static_cast<std::size_t>(j)].h - py;
                    if ((ax * by - ay * bx) * side < -1e-6f) extreme = false;
                }
                if (extreme) found = i;
            }
            return found;
        };
        const float widths[4] = {2.0f * hx, 2.0f * hy, 2.0f * hx, 2.0f * hy};
        for (const float side : {1.0f, -1.0f}) {
            // Sens direct (la voiture à gauche du trajet) : tangente droite au départ, gauche à l'arrivée. L'inverse sinon.
            const int first = tangent(s.x, s.y, side);
            const int last = tangent(r.x, r.y, -side);
            const auto distance = [&corners](float px, float py, int corner) {
                const float cx = corners[static_cast<std::size_t>(corner)].t - px;
                const float cy = corners[static_cast<std::size_t>(corner)].h - py;
                return km::sqrt(cx * cx + cy * cy);
            };
            float around = distance(s.x, s.y, first) + distance(r.x, r.y, last);
            const int step = side > 0.0f ? 1 : 3;
            for (int corner = first; corner != last; corner = (corner + step) % 4) {
                // Le côté i relie les coins i et i + 1.
                around += widths[side > 0.0f ? corner : (corner + 3) % 4];
            }
            best = km::min(best, km::sqrt(around * around + dz * dz) - straight);
        }
    }
    return km::max(best, 0.0f);
}

float earPathM(float r, float theta, float a) {
    const float distance = km::max(r, a * 1.001f);
    const float tangent = acosClamped(a / distance);
    if (theta <= tangent) {
        return km::sqrt(km::max(distance * distance + a * a - 2.0f * a * distance * static_cast<float>(std::cos(static_cast<double>(theta))), 0.0f));
    }
    return km::sqrt(distance * distance - a * a) + a * (theta - tangent);
}

float headShadowAlpha(float theta) {
    constexpr float kMinAlpha = 0.1f;
    constexpr float kMinAngle = 150.0f / 180.0f * static_cast<float>(kPi);
    return (1.0f + kMinAlpha / 2.0f) + (1.0f - kMinAlpha / 2.0f) * static_cast<float>(std::cos(static_cast<double>(theta / kMinAngle) * kPi));
}

double outletFilterDb(double ka, double theta) {
    const float degrees = static_cast<float>(theta * 180.0 / kPi);
    const double zero = ka * static_cast<double>(interpolate(kOutletAngles, kOutletInverseZero, degrees));
    const double pole = ka * static_cast<double>(interpolate(kOutletAngles, kOutletInversePole, degrees));
    const double top = ka / static_cast<double>(kOutletTopKa);
    return 10.0 * std::log10((1.0 + zero * zero) / ((1.0 + pole * pole) * (1.0 + top * top)));
}

double jetShadowDb(double ka, double theta, double pull) {
    const double along = pull * static_cast<double>(kShadowReach) * std::exp(-static_cast<double>(kShadowPerRadian) * theta) * ka / static_cast<double>(kShadowPole);
    const double held = along * static_cast<double>(kShadowFloor);
    return 10.0 * std::log10((1.0 + held * held) / (1.0 + along * along));
}

double panelLossDb(double hz, double surfaceMass, double coincidenceHz, double dampingDb, double trimFromHz, double trimCapDb, double leak) {
    const auto massLaw = [surfaceMass](double f) { return 20.0 * std::log10(f * surfaceMass) - 47.2; };
    double loss;
    const double plateauFrom = coincidenceHz * 0.5;
    if (hz < plateauFrom) loss = massLaw(hz);
    else if (hz < coincidenceHz) loss = massLaw(plateauFrom) - 3.0 + dampingDb;
    else loss = massLaw(plateauFrom) - 3.0 + dampingDb + 33.0 * std::log10(hz / coincidenceHz);
    if (hz > trimFromHz && trimCapDb > 0.0) loss += std::min(40.0 * std::log10(hz / trimFromHz), trimCapDb);
    loss = std::max(loss, 3.0);
    const double through = (1.0 - leak) * std::pow(10.0, -loss / 10.0) + leak;
    return -10.0 * std::log10(through);
}

const CabinSpec& cabinSpec(Insulation insulation) {
    // Voir docs/modele.md : tôle de 0,8 mm (6,3 kg/m²), vitre de 4 mm (10 kg/m²), barrière de plancher et de cloison.
    static const CabinSpec stripped{4.0, 4.8, 10900.0, 6.5, 100000.0, 0.0, 3e-3, 0.08, 5.0f};
    static const CabinSpec light{5.5, 8.0, 3800.0, 9.0, 800.0, 8.0, 8e-4, 0.3, 2.0f};
    static const CabinSpec standard{7.0, 10.0, 3100.0, 12.0, 400.0, 14.0, 2.5e-4, 0.55, 1.0f};
    static const CabinSpec comfort{10.0, 13.0, 3100.0, 17.0, 350.0, 18.0, 8e-5, 0.6, 0.6f};
    static const CabinSpec luxury{15.0, 20.0, 3500.0, 26.0, 300.0, 24.0, 2e-5, 0.65, 0.35f};
    switch (insulation) {
        case Insulation::Stripped: return stripped;
        case Insulation::Light: return light;
        case Insulation::Comfort: return comfort;
        case Insulation::Luxury: return luxury;
        case Insulation::Standard: break;
    }
    return standard;
}

double cabinTransfer(double hz, const CarAcoustics& car, Source source) {
    const CabinSpec& spec = cabinSpec(car.insulation);
    const SourcePlace& place = car.sources[static_cast<std::size_t>(source)];
    // Le bloc lui-même : c'est la cloison qui le voit, pas l'ouverture du compartiment.
    const Point3 from = source == Source::Bay ? car.engine : place.at;
    // Les pneus sont répartis autour de la voiture, mais chacun est tout près du plancher.
    const double extent = source == Source::Road ? 0.4 : static_cast<double>(place.extentM);

    const double x1 = static_cast<double>(car.seat.x) - static_cast<double>(car.cabinBackM);
    const double x2 = static_cast<double>(car.seat.x) + static_cast<double>(car.cabinFrontM);
    const double length = x2 - x1;
    const double middle = (x1 + x2) * 0.5;
    const double width = static_cast<double>(car.widthM);
    const double height = static_cast<double>(car.heightM);
    const bool engineBehind = car.placement != EnginePlacement::Front;

    struct Panel {
        double x, y, z, nx, ny, nz, area, mass, coincidence, damping;
        bool trimmed, glass, side;
    };
    const double steel = spec.steelKgM2;
    const double wall = spec.firewallKgM2;
    const double glass = spec.glassKgM2;
    const double glassAt = spec.glassCoincidenceHz;
    const std::array<Panel, 10> panels{{
        {middle, 0.0, 0.2, 0.0, 0.0, -1.0, length * width * 0.9, wall, 15000.0, 6.0, true, false, false},
        {middle, 0.0, height, 0.0, 0.0, 1.0, length * width * 0.75, steel, 15000.0, 6.0, true, false, false},
        {middle, width / 2.0, 0.6, 0.0, 1.0, 0.0, length * 0.5, steel, 15000.0, 6.0, true, false, false},
        {middle, -width / 2.0, 0.6, 0.0, -1.0, 0.0, length * 0.5, steel, 15000.0, 6.0, true, false, false},
        {middle, width / 2.0, height - 0.25, 0.0, 1.0, 0.0, length * 0.38, glass, glassAt, 3.0, false, true, true},
        {middle, -width / 2.0, height - 0.25, 0.0, -1.0, 0.0, length * 0.38, glass, glassAt, 3.0, false, true, true},
        {x2, 0.0, 0.55, 1.0, 0.0, 0.0, width * 0.5, engineBehind ? steel : wall, 15000.0, 6.0, true, false, false},
        {x2, 0.0, height - 0.28, 1.0, 0.0, 0.0, width * 0.62, glass * 1.2, glassAt, 6.0, false, true, false},
        {x1, 0.0, 0.6, -1.0, 0.0, 0.0, width * 0.6, engineBehind ? wall : steel, 15000.0, 6.0, true, false, false},
        {x1, 0.0, height - 0.28, -1.0, 0.0, 0.0, width * 0.42, glass, glassAt, 3.0, false, true, false},
    }};

    // Aux basses fréquences, l'onde contourne : toutes les parois reçoivent. Plus haut, seules celles qui font face à la source.
    const double spread = hz / (hz + 400.0);
    double sum = 0.0;
    double surface = 0.0;
    std::array<double, panels.size()> heard{};
    std::array<double, panels.size()> closeness{};
    int count = 0;
    for (const Panel& panel : panels) {
        const double dx = static_cast<double>(from.x) - panel.x;
        const double dy = static_cast<double>(from.y) - panel.y;
        const double dz = static_cast<double>(from.z) - panel.z;
        const double r2 = dx * dx + dy * dy + dz * dz;
        const double r = std::sqrt(r2);
        const double facing = r > 1e-3 ? std::max((dx * panel.nx + dy * panel.ny + dz * panel.nz) / r, 0.0) : 0.5;
        const double exposure = (1.0 - spread) + spread * (0.04 + 0.96 * facing * facing);
        // Une vitre ouverte : celle du conducteur. Ce qui passe par ce trou n'a plus rien à traverser.
        // Une fuite (joint, passage de câble) débouche derrière les garnitures : elle y perd ses aigus. Une vitre ouverte, non.
        const double leak = car.windowsOpen && panel.side && panel.y > 0.0 ? 0.3 : spec.leak / (1.0 + (hz / kLeakTopHz) * (hz / kLeakTopHz));
        const double trimFrom = panel.trimmed ? spec.trimFromHz : 1e9;
        const double loss = panelLossDb(hz, panel.mass, panel.coincidence, panel.damping, trimFrom, spec.trimCapDb, leak);
        // Tout près d'une paroi, on en reçoit aussi le champ direct : c'est ce qui fait un moteur derrière la nuque.
        const double hx = static_cast<double>(car.seat.x) - panel.x;
        const double hy = static_cast<double>(car.seat.y) - panel.y;
        const double hz2 = static_cast<double>(car.seat.z) - panel.z;
        const double toHead2 = std::max(hx * hx + hy * hy + hz2 * hz2, 0.0625);
        heard[static_cast<std::size_t>(count)] = panel.area * std::pow(10.0, -loss / 10.0) * exposure / (r2 + extent * extent);
        closeness[static_cast<std::size_t>(count)] = toHead2;
        ++count;
        surface += panel.area;
    }
    // Absorption de l'habitacle : les tissus et mousses travaillent surtout au-dessus de 500 Hz.
    const double shape = std::min(0.22 + 0.78 * std::sqrt(hz / 1000.0), 1.15);
    const double absorption = surface * spec.absorption * shape;
    // p² = 4·W/A dans le champ diffus, plus W/(2π·d²) près de la paroi, avec W = τ·S·p²/(2ρc) pour une paroi vue sous tous les angles.
    for (int i = 0; i < count; ++i) {
        const double direct = absorption / (8.0 * kPi * closeness[static_cast<std::size_t>(i)]);
        sum += heard[static_cast<std::size_t>(i)] * (1.0 + direct);
    }
    // Les pneus entrent aussi par les passages de roues, bien moins lourds que le plancher : 4 dB de plus.
    const double wheelArches = source == Source::Road ? 2.5 : 1.0;
    // Une voiture de course n'a pas de garnitures.
    if (source == Source::Bay && spec.trimCapDb > 0.0) sum /= 1.0 + (hz / kBayLiningHz) * (hz / kBayLiningHz);
    return std::sqrt(2.0 * wheelArches * sum / absorption);
}

// ── Filtres ──

void Shelf::set(float poleHz, float gainHigh, float rate) {
    const float pole = poleOf(poleHz, rate);
    const float zero = poleOf(poleHz / gainHigh, rate);
    b0 = (1.0f - pole) / (1.0f - zero);
    b1 = -b0 * zero;
    a1 = pole;
}

void Shelf::setPoleZero(float poleHz, float zeroHz, float rate) {
    const float pole = poleOf(poleHz, rate);
    const float zero = poleOf(zeroHz, rate);
    b0 = (1.0f - pole) / (1.0f - zero);
    b1 = -b0 * zero;
    a1 = pole;
}

void AWeighting::init(float rate) {
    rate_ = rate;
    const double fs = static_cast<double>(rate);
    // Pôles analogiques de la norme, en hertz. Le plus aigu est prédéformé pour rester juste jusqu'à 12 kHz.
    constexpr double f1 = 20.598997, f2 = 107.65265, f3 = 737.86223, f4 = 12194.217;
    const double warp = 2.0 * fs;
    const double w1 = 2.0 * kPi * f1, w2 = 2.0 * kPi * f2, w3 = 2.0 * kPi * f3;
    // À demi-cadence, ce pôle est au-delà de ce qu'elle représente, et prédéformé il ferait diverger le filtre : juste au quart de la cadence, à la place.
    const double w4 = rate < dsp::kReducedBelow ? 8.0 * f4 : warp * std::tan(kPi * f4 / fs);
    // Bilinéaire d'une paire de pôles réels (s + a)(s + b), avec un numérateur donné.
    const auto section = [warp](double a, double b, bool highPass) {
        Section s;
        const double a0 = (warp + a) * (warp + b);
        s.a1 = 2.0 * (a * b - warp * warp) / a0;
        s.a2 = (warp - a) * (warp - b) / a0;
        if (highPass) {
            const double k = warp * warp / a0;
            s.b0 = k;
            s.b1 = -2.0 * k;
            s.b2 = k;
        } else {
            const double k = 1.0 / a0;
            s.b0 = k;
            s.b1 = 2.0 * k;
            s.b2 = k;
        }
        return s;
    };
    sections_[0] = section(w1, w1, true);
    sections_[1] = section(w2, w3, true);
    sections_[2] = section(w4, w4, false);
    // Le gain : 0 dB à 1 kHz, exactement.
    double gain = w4 * w4;
    sections_[2].b0 *= gain;
    sections_[2].b1 *= gain;
    sections_[2].b2 *= gain;
    gain = std::pow(10.0, -responseDb(1000.0) / 20.0);
    sections_[2].b0 *= gain;
    sections_[2].b1 *= gain;
    sections_[2].b2 *= gain;
}

double AWeighting::process(double x) {
    for (Section& s : sections_) {
        const double y = s.b0 * x + s.z1;
        s.z1 = s.b1 * x - s.a1 * y + s.z2;
        s.z2 = s.b2 * x - s.a2 * y;
        x = y;
    }
    return x;
}

double AWeighting::responseDb(double hz) const {
    const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * hz / static_cast<double>(rate_));
    const std::complex<double> z2 = z1 * z1;
    std::complex<double> total(1.0, 0.0);
    for (const Section& s : sections_) total *= (s.b0 + s.b1 * z1 + s.b2 * z2) / (1.0 + s.a1 * z1 + s.a2 * z2);
    return 20.0 * std::log10(std::abs(total));
}

void LevelMeter::init(float rate) {
    left_.init(rate);
    right_.init(rate);
    coefficient_ = 1.0 - std::exp(-1.0 / (0.125 * static_cast<double>(rate)));
}

void LevelMeter::add(float left, float right) {
    const double l = left_.process(static_cast<double>(left));
    const double r = right_.process(static_cast<double>(right));
    energy_ += (0.5 * (l * l + r * r) - energy_) * coefficient_;
}

void LevelMeter::addMono(float mono) {
    const double x = left_.process(static_cast<double>(mono));
    energy_ += (x * x - energy_) * coefficient_;
}

float LevelMeter::db() const {
    return static_cast<float>(10.0 * std::log10(std::max(energy_, 1e-12) / (kReferencePressure * kReferencePressure)));
}

// ── Le champ extérieur ──

SoundField::SoundField(float rate) : rate_(rate) {
    int size = 2;
    while (static_cast<float>(size) < kMaxDelayS * rate + 8.0f) size *= 2;
    mask_ = size - 1;
    for (Emitter& emitter : emitters_) emitter.ring.assign(static_cast<std::size_t>(size), 0.0f);
    echoRing_.assign(static_cast<std::size_t>(size), 0.0f);
    aroundRing_.assign(static_cast<std::size_t>(size), 0.0f);
    airPerMetre8k_ = static_cast<float>(airAbsorptionDbPerM(8000.0));
    // Mêmes retards que l'ancienne pièce à gauche, d'autres à droite : les deux oreilles ne se ressemblent plus.
    ambientLeft_[0].init(rate, 0.0031f, 0.55f);
    ambientLeft_[1].init(rate, 0.0073f, 0.5f);
    ambientLeft_[2].init(rate, 0.0127f, 0.45f);
    ambientRight_[0].init(rate, 0.0037f, 0.55f);
    ambientRight_[1].init(rate, 0.0083f, 0.5f);
    ambientRight_[2].init(rate, 0.0113f, 0.45f);
    ambient_ = kAmbientGain;
}

void SoundField::setCar(const CarAcoustics& car, bool hasExhaust) {
    car_ = car;
    // L'air du jour porte le son : sa vitesse fait les retards et la bouche du tube, sa température et sa pression l'absorption.
    // Dans l'air de référence, exactement les valeurs du constructeur.
    soundSpeed_ = car.air.soundSpeedMs;
    airPerMetre8k_ = static_cast<float>(airAbsorptionDbPerM(8000.0, car.air.celsius, kReferenceHumidityPercent, car.air.kilopascal));
    // Ce qui part tout autour : en moyenne sur toutes les directions, la bouche d'un tube (Levine et Schwinger) rend à 1 dB près ce qu'elle reçoit, jusqu'à
    // ce que le jet en diffuse les aigus ; le compartiment moteur, lui, garde les siens.
    mouthCoef_ = 1.0f - poleOf(kOutletTopKa * soundSpeed_ / (2.0f * static_cast<float>(kPi) * km::max(car.outletRadiusM, 1e-3f)), rate_);
    const bool open = openAir(car);
    bayLevel_ = open ? 1.0f : kBayClosedLevel;
    bayShut_.set(kBayClosedPoleHz, open ? 1.0f : kBayClosedHigh, rate_);
    bayTop_.set(kBayTopHz, open ? 1.0f : kBayClosedHigh, rate_);
    for (int i = 0; i < kSources; ++i) {
        Emitter& emitter = emitters_[static_cast<std::size_t>(i)];
        emitter.place = car.sources[static_cast<std::size_t>(i)];
        const Source source = static_cast<Source>(i);
        emitter.enabled = hasExhaust || (source != Source::ExhaustA && source != Source::ExhaustB && source != Source::Intake);
    }
    dirty_ = true;
    snap_ = true;
}

void SoundField::setTarget(const Point3& at, float facing, float maxSpeed) {
    target_ = at;
    tracking_ = false;
    posed_ = false;
    earGiven_ = false;
    cutPending_ = false;
    facesCar_ = std::isnan(facing);
    if (!facesCar_) facingWanted_ = facing;
    maxSpeed_ = maxSpeed;
    dirty_ = true;
}

void SoundField::setPose(const Point3& at, const Point3& leftEar, float seconds) {
    const float norm = length3(leftEar.x, leftEar.y, leftEar.z);
    const bool given = norm > 1e-6f;
    const Point3 ear = given ? Point3{leftEar.x / norm, leftEar.y / norm, leftEar.z / norm} : Point3{};
    // D'où partent les oreilles : l'axe donné jusqu'ici, ou celui du regard vers la voiture.
    const float sine = static_cast<float>(std::sin(static_cast<double>(facing_)));
    const float cosine = static_cast<float>(std::cos(static_cast<double>(facing_)));
    earFrom_ = earGiven_ ? ear_ : Point3{-sine, cosine, 0.0f};
    earTo_ = given ? ear : earFrom_;
    if (given && !earGiven_) ear_ = earFrom_;
    posed_ = true;
    earGiven_ = given;
    facesCar_ = !given;
    target_ = at;
    dirty_ = true;
    if (seconds <= 0.0f || snap_) {
        // Un saut, au prochain contrôle. Rien encore à l'écoute : la tête y est d'emblée.
        tracking_ = false;
        cutPending_ = !snap_;
        if (given) ear_ = ear;
        return;
    }
    cutPending_ = false;
    tracking_ = true;
    trackFrom_ = head_;
    trackTo_ = at;
    trackDone_ = 0.0f;
    trackTotal_ = seconds * rate_;
}

void SoundField::cut(int controlSamples) {
    cutPending_ = false;
    tracking_ = false;
    // L'ancien point d'écoute reste tel quel le temps du fondu : ses retards et ses gains figés.
    for (Emitter& emitter : emitters_) {
        for (Ear& ear : emitter.ears) {
            ear.oldDirect = ear.direct;
            ear.oldDirect.delayStep = 0.0f;
            ear.oldDirect.gainStep = 0.0f;
            ear.oldMirror = ear.mirror;
            ear.oldMirror.delayStep = 0.0f;
            ear.oldMirror.gainStep = 0.0f;
            ear.oldMirrorDamp = ear.mirrorDamp;
            ear.oldHead = ear.head;
        }
    }
    for (auto& outlet : jetGain_) {
        for (JetGain& gain : outlet) gain.old = gain.value;
    }
    oldEcho_ = echo_;
    oldEcho_.delayStep = 0.0f;
    oldEcho_.gainStep = 0.0f;
    head_ = target_;
    if (earGiven_) ear_ = earTo_;
    fadeLeft_ = std::max(1, static_cast<int>(kCutFadeS * rate_ + 0.5f));
    updateGeometry(controlSamples, true, true);
    snap_ = false;
    dirty_ = true;
    fadeShare_ = 0.0f;
    fadeStep_ = 1.0f / static_cast<float>(fadeLeft_);
}

void SoundField::setStereo(bool stereo) {
    if (stereo == stereo_) return;
    stereo_ = stereo;
    dirty_ = true;
    snap_ = true;
}

void SoundField::control(int controlSamples) {
    if (cutPending_) {
        cut(controlSamples);
        return;
    }
    if (tracking_) {
        // En ligne droite, à vitesse constante : le retard varie comme la distance, et le Doppler est le vrai.
        trackDone_ += static_cast<float>(controlSamples);
        const float share = trackDone_ >= trackTotal_ ? 1.0f : trackDone_ / trackTotal_;
        head_.x = trackFrom_.x + (trackTo_.x - trackFrom_.x) * share;
        head_.y = trackFrom_.y + (trackTo_.y - trackFrom_.y) * share;
        head_.z = trackFrom_.z + (trackTo_.z - trackFrom_.z) * share;
        if (earGiven_) {
            const Point3 mixed{earFrom_.x + (earTo_.x - earFrom_.x) * share, earFrom_.y + (earTo_.y - earFrom_.y) * share,
                               earFrom_.z + (earTo_.z - earFrom_.z) * share};
            const float norm = length3(mixed.x, mixed.y, mixed.z);
            ear_ = norm > 1e-6f ? Point3{mixed.x / norm, mixed.y / norm, mixed.z / norm} : earTo_;
        }
        if (share >= 1.0f) tracking_ = false;
        updateGeometry(controlSamples, false);
        snap_ = false;
        dirty_ = true;
        return;
    }
    const float dt = static_cast<float>(controlSamples) / rate_;
    bool moving = dirty_;
    if (dirty_) {
        const float dx = target_.x - head_.x;
        const float dy = target_.y - head_.y;
        const float dz = target_.z - head_.z;
        const float distance = length3(dx, dy, dz);
        if (snap_) {
            head_ = target_;
        } else if (distance > 1e-4f) {
            // Exponentielle, plafonnée : la tête ne se téléporte pas, et le retard ne saute jamais.
            const float glide = distance * (1.0f - km::exp(-dt / kSmoothS));
            const float step = km::min(glide, maxSpeed_ * dt);
            const float share = step / distance;
            head_.x += dx * share;
            head_.y += dy * share;
            head_.z += dz * share;
        } else {
            head_ = target_;
        }
        // À l'arrivée, plus rien ne change : on arrête les calculs de géométrie, une fois les rampes finies.
        dirty_ = distance > 1e-4f;
    }
    if (moving) {
        updateGeometry(controlSamples, snap_);
        snap_ = false;
    } else {
        for (Emitter& emitter : emitters_) {
            for (Ear& ear : emitter.ears) {
                ear.direct.delayStep = 0.0f;
                ear.direct.gainStep = 0.0f;
                ear.mirror.delayStep = 0.0f;
                ear.mirror.gainStep = 0.0f;
            }
        }
        for (auto& outlet : jetGain_) {
            for (JetGain& gain : outlet) gain.step = 0.0f;
        }
        echo_.delayStep = 0.0f;
        echo_.gainStep = 0.0f;
        outsideStep_ = 0.0f;
    }
    // Une source déplacée (une roue que l'hôte place) : seule sa géométrie se refait si la tête n'a pas bougé ; sinon, c'est fait.
    if (movedAny_) {
        for (int i = 0; i < kSources; ++i) {
            Emitter& emitter = emitters_[static_cast<std::size_t>(i)];
            if (!emitter.moved) continue;
            emitter.moved = false;
            if (!moving) updateEmitter(emitter, i, controlSamples, false);
        }
        movedAny_ = false;
    }
}

void SoundField::movePlace(Source source, const Point3& at) {
    Emitter& emitter = emitters_[static_cast<std::size_t>(source)];
    if (emitter.place.at == at) return;
    emitter.place.at = at;
    emitter.moved = true;
    movedAny_ = true;
}

void SoundField::updateGeometry(int controlSamples, bool snap, bool cut) {
    // Dans l'habitacle ? Une courte transition à la traversée de la caisse.
    const float x1 = car_.seat.x - car_.cabinBackM;
    const float x2 = car_.seat.x + car_.cabinFrontM;
    const float halfWidth = car_.widthM * 0.5f - 0.05f;
    const float beyond = km::max(km::max(km::max(x1 - head_.x, head_.x - x2), km::abs(head_.y) - halfWidth), km::max(0.35f - head_.z, head_.z - (car_.heightM - 0.03f)));
    const float t = km::coerceIn((0.05f - beyond) / 0.15f, 0.0f, 1.0f);
    const float wantedInside = openAir(car_) ? 0.0f : t * t * (3.0f - 2.0f * t);
    // On ne traverse pas une portière en un instant : le passage prend au moins ce temps, même à toute vitesse.
    // Un saut de caméra traverse la caisse le temps de son fondu, pas plus.
    const float insideGlide = cut || fadeLeft_ > 0 ? kCutFadeS / 3.0f : kInsideGlideS;
    if (snap && !cut) inside_ = wantedInside;
    else inside_ += (wantedInside - inside_) * (1.0f - km::exp(-static_cast<float>(controlSamples) / rate_ / insideGlide));
    if (km::abs(wantedInside - inside_) > 0.001f) dirty_ = true;
    else inside_ = wantedInside;

    // Tout près du bloc, on est sous le capot : la source n'est plus l'ouverture, mais le moteur.
    const float toEngine = length3(head_.x - car_.engine.x, head_.y - car_.engine.y, head_.z - car_.engine.z);
    float open = km::coerceIn((1.05f - toEngine) / 0.45f, 0.0f, 1.0f);
    // La position toute prête est au-dessus du moteur, capot levé. La caméra d'un jeu, elle, roule capot fermé : posée dessus, elle est dehors.
    if (posed_) open = km::min(open, km::coerceIn((car_.engine.z + kBonnetM - head_.z) / 0.1f, 0.0f, 1.0f));
    bayOpen_ = openAir(car_) ? 1.0f : open * open * (3.0f - 2.0f * open);

    // La tête regarde la voiture, ou la route depuis son siège. Un jeu peut aussi donner l'axe de ses oreilles (`setPose`).
    if (facesCar_ && !earGiven_) {
        facingWanted_ = static_cast<float>(std::atan2(-static_cast<double>(head_.y), -static_cast<double>(head_.x)));
        if (inside_ > 0.5f) facingWanted_ = 0.0f;
    }
    if (snap) {
        facing_ = facingWanted_;
    } else {
        float turn = facingWanted_ - facing_;
        const float full = 2.0f * static_cast<float>(kPi);
        if (turn > static_cast<float>(kPi)) turn -= full;
        if (turn < -static_cast<float>(kPi)) turn += full;
        facing_ += turn * (1.0f - km::exp(-static_cast<float>(controlSamples) / rate_ / 0.12f));
    }

    for (int i = 0; i < kSources; ++i) updateEmitter(emitters_[static_cast<std::size_t>(i)], i, controlSamples, snap);
    updateEcho(controlSamples, snap);
    jetExposed_ = false;
    for (const auto& outlet : jetGain_) {
        for (const JetGain& gain : outlet) jetExposed_ = jetExposed_ || gain.value > 1e-4f || gain.step > 0.0f || (fadeLeft_ > 0 && gain.old > 1e-4f);
    }

    const float outside = km::sqrt(km::max(1.0f - inside_, 0.0f));
    outsideStep_ = snap && !cut ? 0.0f : (outside - outsideGain_) / static_cast<float>(controlSamples);
    if (snap && !cut) outsideGain_ = outside;
}

void SoundField::updateEmitter(Emitter& e, int index, int controlSamples, bool snap) {
    const Source source = static_cast<Source>(index);
    Point3 from = e.place.at;
    float level = 1.0f;
    if (source == Source::Bay) {
        from.x += (car_.engine.x - from.x) * bayOpen_;
        from.y += (car_.engine.y - from.y) * bayOpen_;
        from.z += (car_.engine.z - from.z) * bayOpen_;
        level = kBayClosedLevel + (1.0f - kBayClosedLevel) * bayOpen_;
        e.directivity.set(kBayClosedPoleHz, kBayClosedHigh + (1.0f - kBayClosedHigh) * bayOpen_, rate_);
    }

    const float tx = from.x - head_.x;
    const float ty = from.y - head_.y;
    const float tz = from.z - head_.z;
    const float centre = km::max(length3(tx, ty, tz), 1e-3f);

    if (source == Source::ExhaustA || source == Source::ExhaustB) {
        // L'angle entre l'axe de la sortie et la tête.
        const Point3& axis = car_.outletAxis[static_cast<std::size_t>(index)];
        const float along = -(axis.x * tx + axis.y * ty + axis.z * tz);
        const float degrees = acosClamped(along / centre) * 180.0f / static_cast<float>(kPi);
        const float ka1 = soundSpeed_ / (2.0f * static_cast<float>(kPi) * car_.outletRadiusM);
        e.directivity.setPoleZero(ka1 / km::max(interpolate(kOutletAngles, kOutletInversePole, degrees), 1e-3f),
                                  ka1 / km::max(interpolate(kOutletAngles, kOutletInverseZero, degrees), 1e-3f), rate_);
        e.flowCos = along / centre;
        e.shadowReach = kShadowReach / kShadowPole * km::exp(-kShadowPerRadian * acosClamped(along / centre)) / ka1;
        updateShadow(e);
    }

    // Le masquage par la caisse : 10·log10(1 + f/fc), soit 3 dB par octave au-delà de fc, avec fc = c/(40·excès).
    // Les pneus sont aux quatre coins, et le plancher rayonne par ses côtés : la caisse ne les cache pas.
    const float detour = source == Source::Road || source == Source::Underfloor || isWheelSource(source) ? 0.0f : pathExcessM(from, head_, car_);
    // Au ras de la caisse, ce détour tombe de deux mètres à rien d'un pas à l'autre : une ombre, elle, s'efface sur son bord. Sans quoi passer de
    // l'habitacle à la sortie claque.
    if (snap || e.idle > mask_) e.excess = detour;
    else e.excess += (detour - e.excess) * (1.0f - km::exp(-static_cast<float>(controlSamples) / rate_ / kMaskGlideS));
    if (km::abs(detour - e.excess) > 1e-3f) dirty_ = true;
    else e.excess = detour;
    const float excess = e.excess;
    if (excess > 1e-3f) {
        const float fc = soundSpeed_ / (40.0f * excess);
        e.maskLow.set(fc * 1.2f, 0.32f, rate_);
        // Une source basse passe aussi sous la voiture : le masquage plafonne.
        if (from.z < kUnderCarHeight) e.maskHigh.bypass();
        else e.maskHigh.set(fc * 14.0f, 0.32f, rate_);
    } else {
        e.maskLow.bypass();
        e.maskHigh.bypass();
    }
    // Capot fermé, les aigus du bloc restent dans le compartiment : garnissage, et trop peu d'ouverture pour eux.
    if (source == Source::Bay) e.maskHigh.set(kBayTopHz, kBayClosedHigh + (1.0f - kBayClosedHigh) * bayOpen_, rate_);

    // L'air : presque rien de près, mais à 50 m il prend 6 dB à 8 kHz. Un pôle suffit : la loi est en f².
    const float airDb = airPerMetre8k_ * centre;
    const float excessPower = km::max(km::pow(10.0f, airDb / 10.0f) - 1.0f, 1e-6f);
    float airHz = 8000.0f / km::sqrt(excessPower);
    // Au-delà du mode plan (ka ≈ 3,8), le jet chaud et la couche de mélange diffusent les aigus : la bouche ne concentre plus rien.
    if (source == Source::ExhaustA || source == Source::ExhaustB) airHz = km::min(airHz, kOutletTopKa * soundSpeed_ / (2.0f * static_cast<float>(kPi) * car_.outletRadiusM));
    e.airCoef = 1.0f - poleOf(airHz, rate_);

    const float mirrorZ = -from.z;
    const float extent2 = e.place.extentM * e.place.extentM;
    const float mx = tx;
    const float my = ty;
    const float mz = mirrorZ - head_.z;
    const float mirrorCentre = km::max(length3(mx, my, mz), 1e-3f);
    // Sous 250 Hz, le trajet et son écho restent en phase, quoi qu'il arrive. Au-dessus, seule une part reste cohérente.
    const float mirrorCoef = 1.0f - poleOf(kMirrorCoherentHz, rate_);
    e.mirrorCoherence = e.place.groundCoherence;

    // Une source muette ne suit pas ses rampes : ses valeurs sautent directement, sans que rien ne s'entende.
    const bool jump = snap || e.idle > mask_;
    const auto setPath = [&](Path& path, float metres, float gain) {
        const float delay = km::coerceIn(km::min(metres, kMaxDistanceM) / soundSpeed_ * rate_, kMinDelaySamples, kMaxDelayS * rate_);
        if (jump) {
            path.delay = delay;
            path.gain = gain;
            path.delayStep = 0.0f;
            path.gainStep = 0.0f;
        } else {
            path.delayStep = (delay - path.delay) / static_cast<float>(controlSamples);
            path.gainStep = (gain - path.gain) / static_cast<float>(controlSamples);
        }
    };

    double reflectMagnitude = 1.0, reflectPhase = 0.0;
    groundReflection(1000.0, kAsphaltSigma, static_cast<double>(km::max((from.z + head_.z) / mirrorCentre, 0.05f)), reflectMagnitude, reflectPhase);
    const float reflect = static_cast<float>(reflectMagnitude);

    // Dans le jet ? Le gaz sort le long de l'axe de la sortie. Sa vitesse tombe en 6·D/z, sur un cône d'un demi-angle de 5,4° à mi-vitesse.
    const auto jetAt = [&](const Point3& ear) {
        if (source != Source::ExhaustA && source != Source::ExhaustB) return 0.0f;
        const Point3& axis = car_.outletAxis[static_cast<std::size_t>(index)];
        const float dx = ear.x - from.x, dy = ear.y - from.y, dz = ear.z - from.z;
        const float along = axis.x * dx + axis.y * dy + axis.z * dz;
        if (along <= 0.0f) return 0.0f;
        const float ox = dx - along * axis.x, oy = dy - along * axis.y, oz = dz - along * axis.z;
        const float across2 = ox * ox + (oy * oy + oz * oz);
        const float radius = km::max(car_.outletRadiusM, 0.094f * along);
        const float diameter = 2.0f * car_.outletRadiusM;
        const float centreline = km::min(6.0f * diameter / km::max(along, 1e-3f), 1.0f);
        // La pression dynamique suit le carré de la vitesse ; profil gaussien.
        return centreline * centreline * km::exp(-2.0f * 0.693f * across2 / (radius * radius));
    };
    const int jetIndex = source == Source::ExhaustA ? 0 : (source == Source::ExhaustB ? 1 : -1);
    const auto setJetGain = [&](int side, const Point3& ear) {
        if (jetIndex < 0) return;
        JetGain& gain = jetGain_[static_cast<std::size_t>(jetIndex)][static_cast<std::size_t>(side)];
        const float goal = jetAt(ear);
        gain.step = snap ? 0.0f : (goal - gain.value) / static_cast<float>(controlSamples);
        if (snap) gain.value = goal;
    };

    if (!stereo_) {
        Ear& ear = e.ears[0];
        ear.mirrorCoef = mirrorCoef;
        setPath(ear.direct, centre, level / km::sqrt(centre * centre + extent2));
        setPath(ear.mirror, mirrorCentre, level * reflect / km::sqrt(mirrorCentre * mirrorCentre + extent2));
        setJetGain(0, head_);
        return;
    }

    const float sine = static_cast<float>(std::sin(static_cast<double>(facing_)));
    const float cosine = static_cast<float>(std::cos(static_cast<double>(facing_)));
    // L'axe des oreilles : à gauche du regard. Le regard vaut (cos, sin), donc la gauche (-sin, cos). Un jeu peut le donner
    // en entier (`setPose`), hors du plan de la voiture.
    const float axisX = earGiven_ ? ear_.x : -sine;
    const float axisY = earGiven_ ? ear_.y : cosine;
    const float axisZ = earGiven_ ? ear_.z : 0.0f;
    for (int side = 0; side < 2; ++side) {
        Ear& ear = e.ears[static_cast<std::size_t>(side)];
        const float sign = side == 0 ? 1.0f : -1.0f;
        const float along = earGiven_ ? tx * axisX + ty * axisY + tz * axisZ : tx * axisX + ty * axisY;
        const float cosAngle = km::coerceIn(along * sign / centre, -1.0f, 1.0f);
        const float theta = acosClamped(cosAngle);
        const float path = earPathM(centre, theta);
        const float alongMirror = earGiven_ ? mx * axisX + my * axisY + mz * axisZ : mx * axisX + my * axisY;
        const float cosMirror = km::coerceIn(alongMirror * sign / mirrorCentre, -1.0f, 1.0f);
        const float pathMirror = earPathM(mirrorCentre, acosClamped(cosMirror));
        ear.mirrorCoef = mirrorCoef;
        setPath(ear.direct, path, level / km::sqrt(path * path + extent2));
        setPath(ear.mirror, pathMirror, level * reflect / km::sqrt(pathMirror * pathMirror + extent2));
        ear.head.set(1248.0f, headShadowAlpha(theta), rate_);
        setJetGain(side, {head_.x + axisX * sign * kHeadRadius, head_.y + axisY * sign * kHeadRadius, earGiven_ ? head_.z + axisZ * sign * kHeadRadius : head_.z});
    }
}

void SoundField::updateEcho(int controlSamples, bool snap) {
    const float metres = length3(head_.x, head_.y, head_.z), far = metres / kEchoReachM;
    const float delay = km::coerceIn(km::min(metres, kMaxDistanceM) / soundSpeed_ * rate_, kMinDelaySamples, kMaxDelayS * rate_);
    const float gain = km::sqrt(2.0f / (1.0f + far * far));
    echo_.delayStep = snap ? 0.0f : (delay - echo_.delay) / static_cast<float>(controlSamples);
    echo_.gainStep = snap ? 0.0f : (gain - echo_.gain) / static_cast<float>(controlSamples);
    if (!snap) return;
    echo_.delay = delay;
    echo_.gain = gain;
    // Rien encore à l'écoute : l'écho est d'emblée celui de cette façon d'écouter. En route, il y glisse.
    if (fadeLeft_ == 0) echoShare_ = posed_ ? 1.0f : 0.0f;
}

/** Une ligne à retard lue `delay` échantillons plus tôt : Lagrange d'ordre 3. */
static float readBack(const std::vector<float>& ring, int at, int mask, float delay) {
    const int whole = static_cast<int>(delay);
    const float t = delay - static_cast<float>(whole);
    const int newest = at - whole + 1;
    const float xm1 = ring[static_cast<std::size_t>(newest & mask)];
    const float x0 = ring[static_cast<std::size_t>((newest - 1) & mask)];
    const float x1 = ring[static_cast<std::size_t>((newest - 2) & mask)];
    const float x2 = ring[static_cast<std::size_t>((newest - 3) & mask)];
    const float a = t - 1.0f, b = t - 2.0f, c = t + 1.0f;
    return (-t * a * b / 6.0f) * xm1 + (c * a * b / 2.0f) * x0 + (-c * t * b / 2.0f) * x1 + (c * t * a / 6.0f) * x2;
}

void SoundField::setAround(bool on) {
    if (on == aroundOn_) return;
    aroundOn_ = on;
    around_ = mouth_ = 0.0f;
    std::fill(aroundRing_.begin(), aroundRing_.end(), 0.0f);
}

float SoundField::spread(const std::array<float, kSources>& in, float fade) {
    float all = 0.0f, mouths = 0.0f;
    for (int i = 0; i < kSources; ++i) {
        if (!emitters_[static_cast<std::size_t>(i)].enabled) continue;
        const float raw = in[static_cast<std::size_t>(i)];
        if (i <= static_cast<int>(Source::ExhaustB)) mouths += raw;
        else if (i == static_cast<int>(Source::Bay)) all += bayTop_.process(bayShut_.process(raw)) * bayLevel_;
        else all += raw;
    }
    mouth_ += (mouths - mouth_) * mouthCoef_;
    all += mouth_;
    aroundAt_ = (aroundAt_ + 1) & mask_;
    aroundRing_[static_cast<std::size_t>(aroundAt_)] = all;
    // Sans caméra (`setPose`), pas de trajet : comme l'écho du lieu, dont il suit le retard.
    if (echoShare_ == 0.0f) return all;
    float y = readBack(aroundRing_, aroundAt_, mask_, echo_.delay);
    if (fade < 1.0f) {
        const float old = readBack(aroundRing_, aroundAt_, mask_, oldEcho_.delay);
        y = old + (y - old) * fade;
    }
    return all + (y - all) * echoShare_;
}

float SoundField::placeEcho(float sent, float fade) {
    echoAt_ = (echoAt_ + 1) & mask_;
    echoRing_[static_cast<std::size_t>(echoAt_)] = sent;
    const float wanted = posed_ ? 1.0f : 0.0f;
    if (echoShare_ == 0.0f && !posed_) return sent * ambient_;
    if (echoShare_ != wanted) echoShare_ = km::coerceIn(echoShare_ + (posed_ ? 1.0f : -1.0f) / (kEchoGlideS * rate_), 0.0f, 1.0f);
    const auto tap = [this](float delay) { return readBack(echoRing_, echoAt_, mask_, delay); };
    float y = tap(echo_.delay) * echo_.gain;
    if (fade < 1.0f) {
        const float old = tap(oldEcho_.delay) * oldEcho_.gain;
        y = old + (y - old) * fade;
    }
    echo_.delay += echo_.delayStep;
    echo_.gain += echo_.gainStep;
    return (sent + (y - sent) * echoShare_) * ambient_;
}

void SoundField::setJet(float metresPerSecond, float hot) {
    jetSpeed_ = metresPerSecond;
    jetPull_ = (1.0f - 1.0f / hot) * km::min(metresPerSecond / kShadowJetMs, 1.0f) + metresPerSecond / (soundSpeed_ * km::sqrt(hot));
    if (jetPull_ == jetPullUsed_) return;
    jetPullUsed_ = jetPull_;
    for (Source source : {Source::ExhaustA, Source::ExhaustB}) updateShadow(emitters_[static_cast<std::size_t>(source)]);
}

void SoundField::updateShadow(Emitter& e) {
    const float perHz = jetPull_ * e.shadowReach;
    if (perHz > 0.0f) e.shadow.setPoleZero(1.0f / perHz, 1.0f / (perHz * kShadowFloor), rate_);
    else e.shadow.bypass();
}

float SoundField::jetWind(int side, float share) {
    float wind = 0.0f;
    for (std::size_t outlet = 0; outlet < 2; ++outlet) {
        JetGain& gain = jetGain_[outlet][static_cast<std::size_t>(side)];
        wind += jetSignal_[outlet] * (gain.old + (gain.value - gain.old) * share);
        gain.value += gain.step;
    }
    return wind;
}

const std::array<float, kSources>& SoundField::gathered(const std::array<float, kSources>& in) {
    const float wanted = gathers_ ? 1.0f : 0.0f;
    if (gather_ != wanted) gather_ = km::coerceIn(gather_ + (gathers_ ? 1.0f : -1.0f) / (kGatherS * rate_), 0.0f, 1.0f);
    merged_ = in;
    const float keep = 1.0f - gather_;
    const auto move = [this, keep](Source from, Source to) {
        float& x = merged_[static_cast<std::size_t>(from)];
        merged_[static_cast<std::size_t>(to)] += x * gather_;
        x *= keep;
    };
    move(Source::Underfloor, Source::Road);
    for (int wheel = 0; wheel < kWheelSources; ++wheel) move(wheelSource(wheel), Source::Road);
    return merged_;
}

void SoundField::follow(const SoundField& o) {
    const float samples = rate_ / o.rate_;
    head_ = o.head_;
    target_ = o.target_;
    facing_ = o.facing_;
    facingWanted_ = o.facingWanted_;
    facesCar_ = o.facesCar_;
    maxSpeed_ = o.maxSpeed_;
    inside_ = o.inside_;
    bayOpen_ = o.bayOpen_;
    ambient_ = o.ambient_;
    echoShare_ = o.echoShare_;
    outsideGain_ = o.outsideGain_;
    outsideStep_ = 0.0f;
    tracking_ = o.tracking_;
    trackFrom_ = o.trackFrom_;
    trackTo_ = o.trackTo_;
    trackDone_ = o.trackDone_ * samples;
    trackTotal_ = o.trackTotal_ * samples;
    posed_ = o.posed_;
    earGiven_ = o.earGiven_;
    ear_ = o.ear_;
    earFrom_ = o.earFrom_;
    earTo_ = o.earTo_;
    cutPending_ = o.cutPending_;
    fadeLeft_ = 0;
    fadeShare_ = 1.0f;
    fadeStep_ = 0.0f;
    snap_ = o.snap_;
    dirty_ = true;
}

void SoundField::process(const std::array<float, kSources>& given, float& left, float& right) {
    if (fadeLeft_ > 0) {
        processFading(given, left, right);
        return;
    }
    if (aroundOn_) around_ = spread(given, 1.0f);
    const std::array<float, kSources>& in = gathers_ || gather_ > 0.0f ? gathered(given) : given;
    float outL = 0.0f, outR = 0.0f, send = 0.0f;
    const int ears = stereo_ ? 2 : 1;
    for (int i = 0; i < kSources; ++i) {
        Emitter& e = emitters_[static_cast<std::size_t>(i)];
        if (!e.enabled) continue;
        float raw = in[static_cast<std::size_t>(i)];
        // L'écoulement porte le son vers l'aval : un dipôle s'ajoute au monopôle, en M·cos θ (Masovic et al., 2017).
        if (i <= static_cast<int>(Source::ExhaustB)) raw *= 1.0f + jetSpeed_ / soundSpeed_ * e.flowCos;
        // Une source muette depuis longtemps ne coûte rien : tout son état est à zéro.
        if (raw == 0.0f) {
            if (e.idle > mask_) continue;
            ++e.idle;
        } else {
            e.idle = 0;
        }
        const float shaped = e.maskHigh.process(e.maskLow.process(e.directivity.process(raw)));
        e.air += (shaped - e.air) * e.airCoef;
        if (e.idle > 0) {
            // Elle se tait : ses filtres s'éteignent, puis son trajet se vide.
            if (km::abs(e.air) < Shelf::kNothing) e.air = 0.0f;
            for (Shelf* filter : {&e.directivity, &e.maskLow, &e.maskHigh, &e.shadow}) filter->settle();
            for (Ear& ear : e.ears) {
                if (km::abs(ear.mirrorDamp) < Shelf::kNothing) ear.mirrorDamp = 0.0f;
                ear.head.settle();
            }
        }
        const float x = e.air;
        // Le lieu renvoie ce qui part de tous les côtés : le jet n'en retient rien.
        send += x;
        e.at = (e.at + 1) & mask_;
        e.ring[static_cast<std::size_t>(e.at)] = i <= static_cast<int>(Source::ExhaustB) ? e.shadow.process(x) : x;
        if (outsideGain_ <= 0.0f && outsideStep_ == 0.0f) continue;
        for (int side = 0; side < ears; ++side) {
            Ear& ear = e.ears[static_cast<std::size_t>(side)];
            const auto tap = [&e, this](float delay) {
                const int whole = static_cast<int>(delay);
                const float t = delay - static_cast<float>(whole);
                const int newest = e.at - whole + 1;
                const float xm1 = e.ring[static_cast<std::size_t>(newest & mask_)];
                const float x0 = e.ring[static_cast<std::size_t>((newest - 1) & mask_)];
                const float x1 = e.ring[static_cast<std::size_t>((newest - 2) & mask_)];
                const float x2 = e.ring[static_cast<std::size_t>((newest - 3) & mask_)];
                // Interpolation de Lagrange d'ordre 3 : plate jusqu'aux aigus, sans clic quand le retard glisse.
                const float a = t - 1.0f;
                const float b = t - 2.0f;
                const float c = t + 1.0f;
                return (-t * a * b / 6.0f) * xm1 + (c * a * b / 2.0f) * x0 + (-c * t * b / 2.0f) * x1 + (c * t * a / 6.0f) * x2;
            };
            float y = tap(ear.direct.delay) * ear.direct.gain;
            const float echo = tap(ear.mirror.delay);
            ear.mirrorDamp += (echo - ear.mirrorDamp) * ear.mirrorCoef;
            y += (ear.mirrorDamp + (echo - ear.mirrorDamp) * e.mirrorCoherence) * ear.mirror.gain;
            ear.direct.delay += ear.direct.delayStep;
            ear.direct.gain += ear.direct.gainStep;
            ear.mirror.delay += ear.mirror.delayStep;
            ear.mirror.gain += ear.mirror.gainStep;
            if (stereo_) y = ear.head.process(y);
            if (side == 0) outL += y;
            else outR += y;
        }
    }
    send = placeEcho(send, 1.0f);
    float wetL = send;
    for (auto& room : ambientLeft_) wetL = room.process(wetL);
    outL += wetL;
    if (stereo_) {
        float wetR = send;
        for (auto& room : ambientRight_) wetR = room.process(wetR);
        outR += wetR;
    } else {
        outR = outL;
    }
    // Le vent du jet n'a pas de trajet : c'est une pression sur place.
    if (jetExposed_) {
        outL += jetWind(0, 1.0f);
        if (stereo_) outR += jetWind(1, 1.0f);
        else outR = outL;
    }
    left = outL * outsideGain_;
    right = outR * outsideGain_;
    outsideGain_ += outsideStep_;
}

void SoundField::processFading(const std::array<float, kSources>& given, float& left, float& right) {
    float outL = 0.0f, outR = 0.0f, send = 0.0f;
    const int ears = stereo_ ? 2 : 1;
    const float share = fadeShare_;
    if (aroundOn_) around_ = spread(given, share);
    const std::array<float, kSources>& in = gathers_ || gather_ > 0.0f ? gathered(given) : given;
    for (int i = 0; i < kSources; ++i) {
        Emitter& e = emitters_[static_cast<std::size_t>(i)];
        if (!e.enabled) continue;
        float raw = in[static_cast<std::size_t>(i)];
        if (i <= static_cast<int>(Source::ExhaustB)) raw *= 1.0f + jetSpeed_ / soundSpeed_ * e.flowCos;
        if (raw == 0.0f) {
            if (e.idle > mask_) continue;
            ++e.idle;
        } else {
            e.idle = 0;
        }
        const float shaped = e.maskHigh.process(e.maskLow.process(e.directivity.process(raw)));
        e.air += (shaped - e.air) * e.airCoef;
        const float x = e.air;
        send += x;
        e.at = (e.at + 1) & mask_;
        e.ring[static_cast<std::size_t>(e.at)] = i <= static_cast<int>(Source::ExhaustB) ? e.shadow.process(x) : x;
        for (int side = 0; side < ears; ++side) {
            Ear& ear = e.ears[static_cast<std::size_t>(side)];
            const auto tap = [&e, this](float delay) {
                const int whole = static_cast<int>(delay);
                const float t = delay - static_cast<float>(whole);
                const int newest = e.at - whole + 1;
                const float xm1 = e.ring[static_cast<std::size_t>(newest & mask_)];
                const float x0 = e.ring[static_cast<std::size_t>((newest - 1) & mask_)];
                const float x1 = e.ring[static_cast<std::size_t>((newest - 2) & mask_)];
                const float x2 = e.ring[static_cast<std::size_t>((newest - 3) & mask_)];
                const float a = t - 1.0f;
                const float b = t - 2.0f;
                const float c = t + 1.0f;
                return (-t * a * b / 6.0f) * xm1 + (c * a * b / 2.0f) * x0 + (-c * t * b / 2.0f) * x1 + (c * t * a / 6.0f) * x2;
            };
            // Le nouveau point d'écoute, comme dans `process`.
            float y = tap(ear.direct.delay) * ear.direct.gain;
            const float echo = tap(ear.mirror.delay);
            ear.mirrorDamp += (echo - ear.mirrorDamp) * ear.mirrorCoef;
            y += (ear.mirrorDamp + (echo - ear.mirrorDamp) * e.mirrorCoherence) * ear.mirror.gain;
            ear.direct.delay += ear.direct.delayStep;
            ear.direct.gain += ear.direct.gainStep;
            ear.mirror.delay += ear.mirror.delayStep;
            ear.mirror.gain += ear.mirror.gainStep;
            if (stereo_) y = ear.head.process(y);
            // L'ancien, figé, qui s'efface.
            float old = tap(ear.oldDirect.delay) * ear.oldDirect.gain;
            const float oldEcho = tap(ear.oldMirror.delay);
            ear.oldMirrorDamp += (oldEcho - ear.oldMirrorDamp) * ear.mirrorCoef;
            old += (ear.oldMirrorDamp + (oldEcho - ear.oldMirrorDamp) * e.mirrorCoherence) * ear.oldMirror.gain;
            if (stereo_) old = ear.oldHead.process(old);
            y = old + (y - old) * share;
            if (side == 0) outL += y;
            else outR += y;
        }
    }
    send = placeEcho(send, share);
    float wetL = send;
    for (auto& room : ambientLeft_) wetL = room.process(wetL);
    outL += wetL;
    if (stereo_) {
        float wetR = send;
        for (auto& room : ambientRight_) wetR = room.process(wetR);
        outR += wetR;
    } else {
        outR = outL;
    }
    if (jetExposed_) {
        outL += jetWind(0, share);
        if (stereo_) outR += jetWind(1, share);
        else outR = outL;
    }
    left = outL * outsideGain_;
    right = outR * outsideGain_;
    outsideGain_ += outsideStep_;
    fadeShare_ += fadeStep_;
    if (--fadeLeft_ <= 0) fadeShare_ = 1.0f;
}

// ── L'habitacle ──

int CabinPath::firLengthFor(float rate) {
    // La réponse doit garder sa durée, donc sa résolution en fréquence (23 Hz) : à 192 kHz, 1024 points n'en font plus que 5 ms, et
    // tout ce qui se passe sous 200 Hz (la caisse, le plancher) se perd entre deux points.
    int length = dsp::sameTime(kFirLength, rate);
    while (static_cast<double>(length) * 48000.0 < static_cast<double>(kFirLength) * static_cast<double>(rate)) length *= 2;
    return length;
}

CabinPath::CabinPath(float rate) : rate_(rate), firLength_(firLengthFor(rate)) {
    fft_.init(firLength_ * 2);
    re_.assign(static_cast<std::size_t>(firLength_) * 2, 0.0f);
    im_.assign(static_cast<std::size_t>(firLength_) * 2, 0.0f);
    fir_.assign(static_cast<std::size_t>(firLength_), 0.0f);
    const int partition = dsp::sameTime(128, rate);
    for (dsp::Convolver& filter : filters_) filter.init(partition, firLength_ / partition);
    roomLeft_[0].init(rate, 0.0031f, 0.55f);
    roomLeft_[1].init(rate, 0.0073f, 0.5f);
    roomLeft_[2].init(rate, 0.0127f, 0.45f);
    roomRight_[0].init(rate, 0.0041f, 0.55f);
    roomRight_[1].init(rate, 0.0067f, 0.5f);
    roomRight_[2].init(rate, 0.0139f, 0.45f);
    boomBody_.set(36.0f, 3.0f, rate);
    boomFloor_.set(85.0f, 4.0f, rate);
}

int CabinPath::groupOf(Source source) {
    switch (source) {
        case Source::ExhaustA:
        case Source::ExhaustB: return 0;
        case Source::Intake:
        case Source::Bay: return 1;
        default: return 2;
    }
}

void CabinPath::design(int group, const CarAcoustics& car) {
    const Source source = group == 0 ? Source::ExhaustA : (group == 1 ? Source::Bay : Source::Road);
    const int size = firLength_ * 2;
    const int half = firLength_;
    // Module voulu, en log : le filtre à phase minimale s'en déduit par le cepstre réel.
    for (int k = 0; k <= half; ++k) {
        const double hz = std::max(static_cast<double>(k) * static_cast<double>(rate_) / size, 15.0);
        const float value = static_cast<float>(std::log(std::max(cabinTransfer(hz, car, source), 1e-7)));
        re_[static_cast<std::size_t>(k)] = value;
        im_[static_cast<std::size_t>(k)] = 0.0f;
        if (k > 0 && k < half) {
            re_[static_cast<std::size_t>(size - k)] = value;
            im_[static_cast<std::size_t>(size - k)] = 0.0f;
        }
    }
    fft_.transform(re_.data(), im_.data(), true);
    const float scale = 1.0f / static_cast<float>(size);
    for (int n = 0; n < size; ++n) {
        const float folded = n == 0 || n == half ? 1.0f : (n < half ? 2.0f : 0.0f);
        re_[static_cast<std::size_t>(n)] *= scale * folded;
        im_[static_cast<std::size_t>(n)] = 0.0f;
    }
    fft_.transform(re_.data(), im_.data(), false);
    for (int k = 0; k < size; ++k) {
        const double magnitude = std::exp(static_cast<double>(re_[static_cast<std::size_t>(k)]));
        const double angle = static_cast<double>(im_[static_cast<std::size_t>(k)]);
        re_[static_cast<std::size_t>(k)] = static_cast<float>(magnitude * std::cos(angle));
        im_[static_cast<std::size_t>(k)] = static_cast<float>(magnitude * std::sin(angle));
    }
    fft_.transform(re_.data(), im_.data(), true);
    for (int n = 0; n < firLength_; ++n) {
        const float rest = static_cast<float>(firLength_ - n) / (static_cast<float>(firLength_) * 0.25f);
        const float fade = rest < 1.0f ? rest * rest * (3.0f - 2.0f * rest) : 1.0f;
        fir_[static_cast<std::size_t>(n)] = re_[static_cast<std::size_t>(n)] * scale * fade;
    }
    filters_[static_cast<std::size_t>(group)].setImpulse(fir_.data(), firLength_);
}

void CabinPath::setCar(const CarAcoustics& car) {
    // Pas de parois, donc rien à calculer : la tête n'y entre jamais.
    if (openAir(car)) {
        reset();
        return;
    }
    for (int group = 0; group < kGroups; ++group) design(group, car);
    const CabinSpec& spec = cabinSpec(car.insulation);
    // Les modes de la caisse : c/2L dans chaque direction, plus francs quand rien n'absorbe.
    const float depth = car.cabinBackM + car.cabinFrontM;
    const float q = spec.absorption < 0.1 ? 14.0f : (spec.absorption < 0.3 ? 9.0f : 6.0f);
    modes_[0].set(car.air.soundSpeedMs / (2.0f * depth), q, rate_);
    modes_[1].set(car.air.soundSpeedMs / (2.0f * (car.widthM - 0.3f)), q, rate_);
    modes_[2].set(car.air.soundSpeedMs / (2.0f * (car.heightM - 0.45f)), q, rate_);
    const float strength = spec.absorption < 0.1 ? 0.5f : (spec.absorption < 0.3 ? 0.35f : 0.22f);
    modeGain_ = {strength, strength * 0.6f, strength * 0.4f};
    roomMix_ = spec.absorption < 0.1 ? 0.6f : (spec.absorption < 0.3 ? 0.45f : 0.35f);
    structureGain_ = spec.structureGain;
    reset();
}

void CabinPath::reset() {
    for (dsp::Convolver& filter : filters_) filter.reset();
}

void CabinPath::process(const std::array<float, kSources>& in, float structure, float& left, float& right, bool stereo, float chassis) {
    const auto at = [&in](Source source) { return in[static_cast<std::size_t>(source)]; };
    float sum = filters_[0].process(at(Source::ExhaustA) + at(Source::ExhaustB));
    sum += filters_[1].process(at(Source::Bay) + at(Source::Intake));
    // Les roues entrent comme la route, par le plancher et les passages de roues. Muettes, elles n'ajoutent que des zéros.
    const float wheels = (at(Source::WheelFrontLeft) + at(Source::WheelFrontRight)) + (at(Source::WheelRearLeft) + at(Source::WheelRearRight));
    sum += filters_[2].process(at(Source::Road) + at(Source::Underfloor) + wheels);
    // Ce que les suspensions font entrer par la caisse : déjà la pression à la tête, il ne traverse aucune paroi.
    sum += chassis;
    // Les modes s'ajoutent à ce qui entre : c'est le bourdonnement quand un ordre moteur tombe dessus.
    float modal = 0.0f;
    for (std::size_t i = 0; i < modes_.size(); ++i) {
        modes_[i].process(sum);
        modal += modes_[i].bp * modeGain_[i];
    }
    sum += modal;
    // Les supports moteur et les attaches de ligne : la caisse vibre, surtout dans les bas ordres.
    boomBody_.process(structure);
    boomFloor_.process(structure);
    sum += (boomBody_.bp + boomFloor_.bp) * structureGain_;

    float wet = sum;
    for (auto& room : roomLeft_) wet = room.process(wet);
    left = sum * (1.0f - roomMix_) + wet * roomMix_;
    if (stereo) {
        wet = sum;
        for (auto& room : roomRight_) wet = room.process(wet);
        right = sum * (1.0f - roomMix_) + wet * roomMix_;
    } else {
        right = left;
    }
}

}  // namespace revforge::acoustics
