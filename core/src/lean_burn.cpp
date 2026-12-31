#include "revforge/lean_burn.hpp"

#include <algorithm>
#include <limits>

#include "memo_access.hpp"
#include "portable_math.hpp"
#include "revforge/carburetor.hpp"
#include "revforge/combustion.hpp"
#include "revforge/consumption.hpp"
#include "revforge/ecu.hpp"

namespace revforge {

namespace {

// ── Le cycle air-carburant, refait par tools/lean_fits.py ──
// Isooctane et air, 4 % de gaz brûlés, compression isentropique, combustion à volume constant puis détente à l'équilibre. Le gain à 12:1, et
// sa part aux autres taux : (r/12)^−0,295, à 2 % près de 8 à 18:1. Un moteur qui comprime peu a plus à y gagner.
constexpr int kLeanPoints = 11;
constexpr double kLeanLambda[kLeanPoints] = {1.0, 1.1, 1.2, 1.3, 1.4, 1.5, 1.6, 1.8, 2.0, 2.3, 2.6};
constexpr double kLeanGain[kLeanPoints] = {0.0, 0.0252, 0.0414, 0.0545, 0.0657, 0.0757, 0.0845, 0.0997, 0.1123, 0.1278, 0.1402};
constexpr double kLeanGainRatio = 12.0;
constexpr double kLeanGainExponent = -0.295;

// ── Jusqu'où la flamme prend ──
// Sens et Binder, cités par energies 16(3):1236 : une préchambre passive tient λ 1,4 avec 5 % d'irrégularité, 1,5 au plus ; alimentée, 2,3.
// La bougie seule : 1,4, à peu près ce que tient une préchambre passive à faible charge (Benajes et al.).
constexpr double kPlugLimit = 1.4;
constexpr double kPassiveLimit = 1.5;
constexpr double kActiveLimit = 2.3;

// ── La durée de la combustion (supposée) ──
// Une flamme laminaire d'essence ralentit d'environ moitié de λ 1 à λ 1,4. Les jets d'une préchambre allument la chambre partout à la fois : la
// combustion est plus courte à λ 1, et au plus pauvre qu'elle tienne, pas plus longue qu'à la bougie à λ 1 (PMC9909796, λ 2,2).
constexpr double kPlugLeanestDeg = 65.0;
constexpr double kPrechamberDeg = 32.0;
// Le travail perdu ou gagné autour de 45°, ajusté sur `endGasCycle` de 30 à 70°, de 2000 à 18 000 tr/min, à 0,3 point près.
constexpr double kBurnSlope = -8.33e-4;
constexpr double kBurnCurve = -8.9e-6;

// L'enrichissement de pleine charge commence là, comme dans ecu.cpp et consumption.cpp.
constexpr double kEnrichFromShare = 0.85;

// ── Le débit de carburant ──
// Sous le régime de référence, la part fixe et la part proportionnelle de la règle de la Formule 1 (2022, art. 5.2.4) : 5,5 et 94,5 sur 100 kg/h.
constexpr double kFlowFixedShare = 0.055;

double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

struct FlowEntry {
    bool used = false;
    EngineConfig engine;
    CarConfig car;
    FuelFlowCap cap;
};

/** Quelques moteurs à la fois, comme les cartes du cliquetis : la fiche et ses courbes demandent toujours le même. */
struct FlowMemo {
    static constexpr int kSlot = kMemoFuelFlow;
    static constexpr int kCached = 4;
    FlowEntry entries[kCached]{};
    int next = 0;
};

}  // namespace

double leanLimitLambda(Prechamber prechamber) {
    switch (prechamber) {
        case Prechamber::Passive: return kPassiveLimit;
        case Prechamber::Active: return kActiveLimit;
        case Prechamber::None: break;
    }
    return kPlugLimit;
}

double leanEfficiencyShare(double compressionRatio, double lambda) {
    if (lambda <= 1.0) return 1.0;
    double gain = kLeanGain[kLeanPoints - 1];
    for (int i = 1; i < kLeanPoints; ++i) {
        if (lambda <= kLeanLambda[i]) {
            gain = kLeanGain[i - 1] + (kLeanGain[i] - kLeanGain[i - 1]) * (lambda - kLeanLambda[i - 1]) / (kLeanLambda[i] - kLeanLambda[i - 1]);
            break;
        }
    }
    return 1.0 + gain * portable::pow(std::max(compressionRatio, 4.0) / kLeanGainRatio, kLeanGainExponent);
}

double leanBurnDeg(Prechamber prechamber, double lambda) {
    const double shortest = prechamber == Prechamber::None ? kReferenceBurnDeg : kPrechamberDeg;
    const double longest = prechamber == Prechamber::None ? kPlugLeanestDeg : kReferenceBurnDeg;
    const double lean = clamp((lambda - 1.0) / (leanLimitLambda(prechamber) - 1.0), 0.0, 1.0);
    return shortest + (longest - shortest) * lean;
}

double burnWorkShare(double burnDeg) {
    const double more = burnDeg - kReferenceBurnDeg;
    return 1.0 + kBurnSlope * more + kBurnCurve * more * more;
}

double MixtureMap::richness(double load) const {
    const double full = 1.0 / fullLambda;
    const double part = 1.0 / partLambda;
    if (partLambda <= 1.0) return 1.0 + (full - 1.0) * clamp((load - kEnrichFromShare) / (1.0 - kEnrichFromShare), 0.0, 1.0);
    if (load <= leanLoad) return part;
    // Pauvre jusqu'au plancher : une seule pente, de l'un à l'autre.
    if (full <= 1.0) return part + (full - part) * clamp((load - leanLoad) / (1.0 - leanLoad), 0.0, 1.0);
    if (load <= kEnrichFromShare) return part + (1.0 - part) * (load - leanLoad) / (kEnrichFromShare - leanLoad);
    return 1.0 + (full - 1.0) * clamp((load - kEnrichFromShare) / (1.0 - kEnrichFromShare), 0.0, 1.0);
}

double MixtureMap::torqueShare(double lambda) const {
    // Riche ou juste : la courbe du calculateur. Pauvre : tout le carburant brûle, il y en a 1/λ, et chaque gramme donne plus.
    const double mixture = lambda <= 1.0 ? lambdaTorqueShare(lambda) : leanEfficiencyShare(compressionRatio, lambda) / lambda;
    return mixture * burnWorkShare(leanBurnDeg(prechamber, lambda));
}

double MixtureMap::torqueAtLoad(double load) const {
    // La carte d'origine compte son enrichissement dans le couple de pleine charge : il revient avec elle, sur la même rampe.
    const double stock = 1.0 + (lambdaTorqueShare(stockLambda) - 1.0) * clamp((load - kEnrichFromShare) / (1.0 - kEnrichFromShare), 0.0, 1.0);
    return torqueShare(1.0 / richness(load)) / stock;
}

double MixtureMap::airAtLoad(double load) const { return lean ? torqueAtLoad(1.0) / torqueAtLoad(load) : 1.0; }

double MixtureMap::partHeatRatio() const { return partLambda > 1.0 ? lambdaHeatShare(partLambda) : 1.0; }

MixtureMap mixtureMapOf(const EngineConfig& e) {
    MixtureMap map;
    map.stockLambda = stockFullLoadLambda(e);
    map.fullLambda = map.stockLambda;
    if (e.burnsDiesel() || e.twoStroke() || hasCarburetor(e)) return map;
    // Une préchambre se visse dans une culasse : un rotatif n'en a pas.
    if (e.layout != Layout::Rotary) map.prechamber = e.prechamber;
    map.fullLambda = fullLoadLambdaOf(e);
    // Un moteur réglé pauvre au plancher l'est aussi au-dessous : il n'y manque jamais d'air.
    const double wanted = std::max(static_cast<double>(e.leanLambda), map.fullLambda);
    map.partLambda = clamp(wanted, 1.0, leanLimitLambda(map.prechamber));
    map.lean = map.partLambda > 1.0;
    map.active = map.lean || map.prechamber != Prechamber::None;
    if (!map.active) return map;
    map.compressionRatio = static_cast<double>(compressionRatioOf(e));
    // L'air de la pleine charge, brûlé pauvre, ne donne que cette part de son couple.
    if (map.lean) map.leanLoad = std::min(map.torqueShare(map.partLambda) / map.torqueShare(map.fullLambda), 1.0) * kEnrichFromShare;
    return map;
}

double fuelFlowLimitGps(const EngineConfig& e, double rpm) {
    // Un carburateur ne compte pas ce qu'il verse.
    if (e.fuelFlowKgH <= 0 || hasCarburetor(e)) return 0.0;
    const double most = static_cast<double>(e.fuelFlowKgH) / 3.6;
    const double from = static_cast<double>(e.fuelFlowRpm);
    if (from <= 0.0 || rpm >= from) return most;
    return most * (kFlowFixedShare + (1.0 - kFlowFixedShare) * std::max(rpm, 0.0) / from);
}

void FuelFlowCap::configure(const Powertrain& p, const ConsumptionModel& consumption) {
    active_ = !p.electric && fuelFlowLimitGps(p.engine, 1.0) > 0.0;
    if (!active_) return;
    redline_ = redlineRpmOf(p);
    for (int i = 0; i < kPoints; ++i) {
        const double rpm = std::max(redline_ * i / (kPoints - 1), 300.0);
        const double friction = frictionTorqueNm(p, rpm);
        const double full = fullLoadTorqueNm(p, rpm, steadyBoost(p, rpm)) + friction;
        const double limit = fuelFlowLimitGps(p.engine, rpm);
        // Le débit croît avec le travail demandé : une dichotomie retrouve celui qui le remplit juste.
        double low = 0.0, high = 1.5 * std::max(full, 1.0);
        if (consumption.fuelGps(rpm, high - friction, friction, full) <= limit) {
            low = high;
        } else {
            for (int n = 0; n < 40; ++n) {
                const double middle = 0.5 * (low + high);
                (consumption.fuelGps(rpm, middle - friction, friction, full) > limit ? high : low) = middle;
            }
        }
        gross_[static_cast<std::size_t>(i)] = low;
    }
}

double FuelFlowCap::grossNm(double rpm) const {
    const double at = clamp(rpm / redline_, 0.0, 1.0) * (kPoints - 1);
    const int low = std::min(static_cast<int>(at), kPoints - 2);
    const double a = gross_[static_cast<std::size_t>(low)];
    return a + (gross_[static_cast<std::size_t>(low + 1)] - a) * (at - low);
}

double fuelFlowGrossNm(const Powertrain& p, double rpm) {
    if (p.electric || fuelFlowLimitGps(p.engine, 1.0) <= 0.0) return std::numeric_limits<double>::infinity();
    MemoOr<FlowMemo> memo(p.engine.memo.memo);
    for (FlowEntry& entry : memo->entries) {
        if (entry.used && entry.car == p.car && entry.engine == p.engine) return entry.cap.grossNm(rpm);
    }
    FlowEntry& entry = memo->entries[memo->next];
    memo->next = (memo->next + 1) % FlowMemo::kCached;
    ConsumptionModel consumption;
    consumption.configure(p);
    entry.used = true;
    entry.engine = p.engine;
    entry.car = p.car;
    entry.cap.configure(p, consumption);
    return entry.cap.grossNm(rpm);
}

}  // namespace revforge
