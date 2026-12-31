#include "revforge/consumption.hpp"

#include <algorithm>

#include "memo_access.hpp"
#include "revforge/atmosphere.hpp"
#include "revforge/cam.hpp"
#include "revforge/combustion.hpp"
#include "revforge/ecu.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/two_stroke.hpp"

namespace revforge {

namespace {

constexpr double kPi = 3.141592653589793;
constexpr double kAtmosphere = 1e5;

// Carburants du commerce (voir docs/modele.md pour les sources).
constexpr FuelSpec kPetrol{0.745, 42900.0, 3.17, 14.7};
constexpr FuelSpec kDiesel{0.832, 43100.0, 3.15, 14.5};

// Rendement indiqué brut, de la combustion au piston, au meilleur de la plage : un moteur suralimenté comprime moins.
constexpr double kEfficiencyPetrol = 0.405;
constexpr double kEfficiencyPetrolTurbo = 0.375;
constexpr double kEfficiencyDiesel = 0.46;
// À bas régime, le gaz a plus de temps pour céder sa chaleur aux parois.
constexpr double kHeatLossShare = 0.08;
constexpr double kHeatLossBelowRpm = 2000.0;
// À faible remplissage, les gaz résiduels ralentissent la combustion ; un diesel n'en souffre presque pas.
constexpr double kLowFillLossPetrol = 0.22;
constexpr double kLowFillLossDiesel = 0.10;
// Écart de pression de part et d'autre d'un papillon fermé : jamais plus d'une atmosphère.
constexpr double kThrottlingBar = 1.0;
// À pleine charge, l'essence enrichit : pour le couple, puis pour protéger l'échappement. Le diesel reste pauvre.
constexpr double kFullLoadLambda = 0.88;
constexpr double kFullLoadLambdaTurbo = 0.82;
constexpr double kEnrichFromShare = 0.85;
constexpr double kEnrichAtAnyPower = 0.4;
// Air par litre de cylindrée à la pression atmosphérique, et remplissage au pic de couple.
constexpr double kAirGPerL = 1.2;
constexpr double kPeakVolumetric = 0.9;
// Le point nominal, pour l'air du jour : c'est là que le compartiment moteur chauffe ce qu'aspire un filtre sous le capot.
constexpr double kRatedShare = 0.88;
// L'excès d'air d'un diesel à pleine charge : l'oxygène que la recirculation ramène dépend de lui.
constexpr double kSmokeLambda = 1.43;

// Huile. Évaporation et projection sur la chemise, qui suivent le régime, et passage aux segments, qui suit la charge.
// Un ordre de grandeur, à un facteur trois près : voir docs/modele.md.
constexpr double kOilGPerHPerLitreKrpm = 0.6;
constexpr double kOilGPerKwh = 0.1;
constexpr double kOilTurbo = 1.3;
constexpr double kOilDiesel = 1.2;
constexpr double kOilDensityKgPerL = 0.85;
// Un rotatif dose de l'huile dans le carburant, pour graisser ses segments d'apex : une pompe de dosage donne de l'ordre de 25 mL/h à
// 2000 tr/min sur un birotor de 1,3 L, soit environ 8 g/h par litre et par 1000 tr/min. À un facteur trois près, comme le reste.
constexpr double kOilMeteredGPerHPerLitreKrpm = 8.0;

// Machine et onduleur, de la batterie à l'arbre, dans les deux sens.
constexpr double kElectricChainEfficiency = 0.90;

// Sous cette vitesse, un chiffre par 100 km n'a pas de sens.
constexpr double kMovingMs = 1.4;
constexpr double kMovingForAverageM = 100.0;

double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

}  // namespace

const FuelSpec& fuelSpecOf(Fuel fuel) { return fuel == Fuel::Diesel ? kDiesel : kPetrol; }

const FuelSpec& fuelSpecOf(const EngineConfig& engine) {
    if (engine.burnsDiesel()) return kDiesel;
    // Le Super 98 et l'essence de course ont les chiffres du 95 : seul leur octane change. L'E85 et le méthanol, ceux de combustion.cpp.
    const auto from = [](FuelGrade grade) {
        const FuelProperties& f = fuelProperties(grade);
        return FuelSpec{f.densityKgPerL, f.lowerHeatingJPerG, f.co2GPerG, f.stoichiometricAfr};
    };
    static const FuelSpec ethanol = from(FuelGrade::E85);
    static const FuelSpec methanol = from(FuelGrade::Methanol);
    switch (engine.fuelGrade) {
        case FuelGrade::E85: return ethanol;
        case FuelGrade::Methanol: return methanol;
        default: break;
    }
    return kPetrol;
}

void ConsumptionModel::configure(const Powertrain& p) {
    electric_ = p.electric;
    diesel_ = p.engine.burnsDiesel();
    turbo_ = p.engine.aspiration == Aspiration::Turbo;
    // Suralimenté, quelle que soit la façon : moins de compression, et plus d'enrichissement à pleine charge. L'huile des paliers, elle, ne concerne que le turbo.
    const bool boosted = p.engine.aspiration != Aspiration::Natural;
    fuel_ = &fuelSpecOf(p.engine);
    // Le volume avalé en deux tours d'arbre : c'est lui qui remplit, et que le papillon étrangle.
    litres_ = p.engine.sweptCcPerTwoTurns() / 1000.0;
    oilPerKrpm_ = isRotary(p.engine) ? kOilMeteredGPerHPerLitreKrpm * static_cast<double>(p.engine.displacementCc) / 1000.0 : kOilGPerHPerLitreKrpm * litres_;
    redline_ = redlineRpmOf(p);
    baseEfficiency_ = diesel_ ? kEfficiencyDiesel : (boosted ? kEfficiencyPetrolTurbo : kEfficiencyPetrol);
    if (isRotary(p.engine)) baseEfficiency_ *= rotaryEfficiencyShare(p.engine.aspiration);
    // Un autre taux de compression : le rendement que le couple a déjà reçu, pour que le carburant par kilogramme d'air ne change pas.
    if (!electric_ && p.engine.compressionRatio > 0.0f) baseEfficiency_ *= compressionEfficiencyShare(p.engine);
    // Un deux-temps ne comprime que ce que la lumière d'échappement enferme : le même rendement de cycle que son couple.
    twoStroke_ = !p.electric && isTwoStroke(p.engine);
    injectedInCylinder_ = p.engine.fuelSystem == FuelSystem::Direct;
    engine_ = p.engine;
    if (twoStroke_) baseEfficiency_ *= twoStrokeEfficiencyShare(p.engine);
    fullRichness_ = diesel_ ? 1.0 : 1.0 / (boosted ? kFullLoadLambdaTurbo : kFullLoadLambda);
    // Le papillon fermé retient au plus l'atmosphère du jour : en altitude, moins de pompage à charge partielle.
    throttlingNm_ = diesel_ ? 0.0 : kThrottlingBar * kAtmosphere * ambientAirOf(p.engine).pressureRatio * litres_ * 1e-3 / (4.0 * kPi);
    // La carte du calculateur : la richesse réglée, et ce que l'avance et la richesse font du carburant (ecu.cpp).
    ecuMap_ = !electric_ && ecuMapTuned(p.engine);
    sparkEfficiency_ = 1.0;
    lambdaRatio_ = 1.0;
    if (ecuMap_) {
        fullRichness_ = 1.0 / fullLoadLambdaOf(p.engine);
        // Sur un quatre-temps à étincelle, le décalage d'avance passe par la carte du cliquetis, après l'air (`stepKnock`) : le couple
        // que l'air paie ici ne l'a pas encore vu, et le carburant suit cet air. Le compter aussi au rendement le paierait deux fois.
        sparkEfficiency_ = ecuAdvanceInKnockMap(p.engine) ? 1.0 : sparkTorqueShare(mapRetardDeg(p.engine));
        lambdaRatio_ = lambdaFullLoadRatio(p.engine);
    }
    mixture_ = electric_ ? MixtureMap{} : mixtureMapOf(p.engine);
    peakNaturalNm_ = 1.0;
    peakGrossW_ = 1.0;
    ambientAirShare_ = 1.0;
    commonRail_ = !electric_ && commonRailed(p.engine);
    egr_ = !electric_ && recirculated(p.engine);
    if (commonRail_) dieselPoint_ = dieselPointOf(p, 0.6 * redline_, 1.0, 0.0);
    if (electric_) return;
    // Un litre de cylindrée avale l'air du jour : les courbes ci-dessous en sont déjà diminuées, pas leur rapport.
    ambientAirShare_ = ambientChargeShare(p, kRatedShare * redline_, 0.0);
    // Calculer ce qui vaut pour tout le régime une fois par réglage : `fullLoadTorqueNm` est trop lent pour chaque pas.
    for (int i = 0; i < kCurvePoints; ++i) {
        const double rpm = redline_ * i / (kCurvePoints - 1);
        const double gross = fullLoadTorqueNm(p, rpm, 0.0) + frictionTorqueNm(p, rpm);
        naturalCurve_[static_cast<std::size_t>(i)] = gross;
        peakNaturalNm_ = std::max(peakNaturalNm_, gross);
        const double fullGross = fullLoadTorqueNm(p, rpm, steadyBoost(p, rpm)) + frictionTorqueNm(p, rpm);
        peakGrossW_ = std::max(peakGrossW_, fullGross * rpm * 2.0 * kPi / 60.0);
    }
    cam_ = !camIsStock(p.engine);
    if (cam_) {
        // Le couple suit déjà la came ; il reste à savoir combien d'air il a demandé, et ce que chaque calage du déphaseur sait faire.
        double stockPeak = 1.0;
        camPhases_ = camPhaseCount(p.engine);
        for (int k = 0; k < camPhases_; ++k) camPhaseDeg_[static_cast<std::size_t>(k)] = camPhases_ > 1 ? camPhaseDeg(p.engine, k) : 0.0;
        for (int i = 0; i < kCurvePoints; ++i) {
            const std::size_t at = static_cast<std::size_t>(i);
            const double rpm = redline_ * i / (kCurvePoints - 1);
            CamEffect best = camEffect(p.engine, rpm, false);
            if (camTwoStep(p.engine)) {
                const CamEffect high = camEffect(p.engine, rpm, true);
                if (high.torque > best.torque) best = high;
            }
            CamPoint& c = camCurve_[at];
            c.stockGrossNm = naturalCurve_[at] / std::max(best.torque, 0.05);
            for (int k = 0; k <= camPhases_; ++k) {
                const CamEffect effect = k == camPhases_ ? best : camPhaseEffect(p.engine, rpm, k);
                c.grossNm[static_cast<std::size_t>(k)] = c.stockGrossNm * effect.torque;
                c.workPerAir[static_cast<std::size_t>(k)] = effect.torque / std::max(effect.filling, 0.05);
            }
            stockPeak = std::max(stockPeak, c.stockGrossNm);
        }
        // L'air se compte depuis la came d'origine : c'est elle que valent les 0,9 de remplissage.
        peakNaturalNm_ = stockPeak;
    }
    carburetor_ = hasCarburetor(p.engine);
    if (!carburetor_) return;
    carbSpec_ = carburetorSpecOf(p.engine);
    // Le remplissage de 0,9 vaut pour le moteur à injection : le venturi retire ce qu'il retire au couple.
    Powertrain injected = p;
    injected.engine.fuelSystem = FuelSystem::Injection;
    double injectedPeak = 1.0;
    for (int i = 0; i < kCurvePoints; ++i) {
        const double rpm = redline_ * i / (kCurvePoints - 1);
        injectedPeak = std::max(injectedPeak, fullLoadTorqueNm(injected, rpm, 0.0) + frictionTorqueNm(injected, rpm));
    }
    carbAirShare_ = peakNaturalNm_ / injectedPeak;
    // Le circuit de ralenti a un gicleur fixe : ce qu'il donne au ralenti, il le donne aussi pied levé, à tout régime.
    idleCircuitGps_ = 0.0;
    idleRpm_ = idleRpmOf(p);
    const double friction = frictionTorqueNm(p, idleRpm_);
    idleCircuitGps_ = fuelGps(idleRpm_, 0.0, friction, fullLoadTorqueNm(p, idleRpm_, 0.0) + friction);
}

double ConsumptionModel::naturalGrossNm(double rpm) const {
    const double at = clamp(rpm / redline_, 0.0, 1.0) * (kCurvePoints - 1);
    const int low = std::min(static_cast<int>(at), kCurvePoints - 2);
    const double share = at - low;
    const double a = naturalCurve_[static_cast<std::size_t>(low)];
    const double b = naturalCurve_[static_cast<std::size_t>(low + 1)];
    return a + (b - a) * share;
}

ConsumptionModel::CamPoint ConsumptionModel::camAt(double rpm) const {
    const double at = clamp(rpm / redline_, 0.0, 1.0) * (kCurvePoints - 1);
    const int low = std::min(static_cast<int>(at), kCurvePoints - 2);
    const double share = at - low;
    const CamPoint& a = camCurve_[static_cast<std::size_t>(low)];
    const CamPoint& b = camCurve_[static_cast<std::size_t>(low + 1)];
    CamPoint c;
    c.stockGrossNm = a.stockGrossNm + (b.stockGrossNm - a.stockGrossNm) * share;
    for (int k = 0; k <= camPhases_; ++k) {
        const std::size_t i = static_cast<std::size_t>(k);
        c.grossNm[i] = a.grossNm[i] + (b.grossNm[i] - a.grossNm[i]) * share;
        c.workPerAir[i] = a.workPerAir[i] + (b.workPerAir[i] - a.workPerAir[i]) * share;
    }
    return c;
}

ConsumptionModel::CamChoice ConsumptionModel::chooseCam(const CamPoint& cam, double rpm, double onPistonsNm, double fullGrossNm) const {
    const std::size_t last = static_cast<std::size_t>(camPhases_);
    const CamChoice best{std::max(cam.grossNm[last], 1.0), cam.workPerAir[last], 0.0, true};
    if (camPhases_ == 1) return best;
    // La suralimentation pousse autant d'air en plus à chaque calage : c'est ce que chacun peut donner à cette pression.
    const double boosted = std::max(fullGrossNm / best.unthrottledNm, 1.0);
    // Ce que coûte ce travail à chaque calage, au même rendement près : ce qu'il reste à étrangler, sur ce que rend l'air.
    const auto cost = [&](double unthrottled, double workPerAir) {
        const double gross = onPistonsNm + throttlingNm_ > unthrottled ? onPistonsNm : (onPistonsNm + throttlingNm_) / (1.0 + throttlingNm_ / unthrottled);
        return gross / (workPerAir * partLoadShare(rpm, std::min(gross / std::max(cam.stockGrossNm, 1.0), 1.0)));
    };
    std::array<double, kCamPhases> costs{};
    int chosen = -1;
    for (int k = 0; k < camPhases_; ++k) {
        const std::size_t i = static_cast<std::size_t>(k);
        // Un calage qui ne laisse pas entrer assez d'air ne compte pas.
        costs[i] = cam.grossNm[i] * boosted >= onPistonsNm ? cost(std::max(cam.grossNm[i], 1.0), cam.workPerAir[i]) : 1e30;
        if (costs[i] < 1e30 && (chosen < 0 || costs[i] < costs[static_cast<std::size_t>(chosen)])) chosen = k;
    }
    // La pleine charge : le meilleur couple, entre deux calages essayés.
    if (chosen < 0) return best;
    // Entre les calages voisins, le sommet de la parabole ; au bord de ce qui suffit, le point où l'air suffit juste.
    const std::size_t c = static_cast<std::size_t>(chosen);
    double offset = 0.0;
    if (chosen > 0 && chosen < camPhases_ - 1 && costs[c - 1] < 1e30 && costs[c + 1] < 1e30) {
        const double curvature = costs[c - 1] - 2.0 * costs[c] + costs[c + 1];
        if (curvature > 0.0) offset = clamp(0.5 * (costs[c - 1] - costs[c + 1]) / curvature, -0.5, 0.5);
    } else if (chosen > 0 && costs[c - 1] >= 1e30) {
        const double span = cam.grossNm[c] - cam.grossNm[c - 1];
        if (span > 1e-6) offset = -clamp((cam.grossNm[c] - onPistonsNm / boosted) / span, 0.0, 1.0);
        // Sans papillon, mais plus détendu qu'il ne faut : ce n'est pas toujours le plus sobre.
        if (cost(std::max(cam.grossNm[c] + offset * span, 1.0), cam.workPerAir[c] + offset * (cam.workPerAir[c] - cam.workPerAir[c - 1])) > costs[c]) offset = 0.0;
    }
    const std::size_t other = offset < 0.0 ? c - 1 : std::min(c + 1, last - 1);
    const double share = offset < 0.0 ? -offset : offset;
    CamChoice out;
    out.unthrottledNm = std::max(cam.grossNm[c] + (cam.grossNm[other] - cam.grossNm[c]) * share, 1.0);
    out.workPerAir = cam.workPerAir[c] + (cam.workPerAir[other] - cam.workPerAir[c]) * share;
    out.phaserDeg = camPhaseDeg_[c] + (camPhaseDeg_[other] - camPhaseDeg_[c]) * share;
    return out;
}

double ConsumptionModel::phaserDeg(double rpm, double brakeNm, double frictionNm, double fullGrossNm) const {
    if (!cam_ || camPhases_ == 1) return 0.0;
    const double onPistons = std::max(brakeNm + frictionNm, 0.0);
    const CamChoice choice = chooseCam(camAt(rpm), rpm, onPistons, fullGrossNm);
    return choice.full ? camPhaserTargetDeg(engine_, rpm, false) : choice.phaserDeg;
}

/** Ce que les parois et les gaz résiduels laissent du rendement à ce régime et à ce remplissage. */
double ConsumptionModel::partLoadShare(double rpm, double fill) const {
    const double slow = 1.0 - std::min(rpm / kHeatLossBelowRpm, 1.0);
    const double lowFill = (1.0 - fill) * (1.0 - fill);
    return (1.0 - kHeatLossShare * slow * slow) * (1.0 - (diesel_ ? kLowFillLossDiesel : kLowFillLossPetrol) * lowFill);
}

double ConsumptionModel::fuelGps(double rpm, double brakeNm, double frictionNm, double fullGrossNm) const {
    if (electric_) return 0.0;
    const double natural = std::max(naturalGrossNm(rpm), 1.0);
    const double onPistons = brakeNm + frictionNm;
    // Ce que le moteur donne papillon grand ouvert, avant que la came ne doive laisser entrer plus d'air : au-dessous seulement, le papillon étrangle.
    CamPoint cam;
    CamChoice choice;
    double unthrottled = natural;
    if (cam_) {
        cam = camAt(rpm);
        choice = chooseCam(cam, rpm, onPistons, fullGrossNm);
        unthrottled = std::min(choice.unthrottledNm, natural);
    }
    // Le pompage dépend de la pression du collecteur, elle-même de ce travail : au-dessus de la pleine charge
    // atmosphérique, plus de papillon ; en dessous, une droite, donc une solution directe.
    double gross = onPistons + throttlingNm_ > unthrottled ? onPistons : (onPistons + throttlingNm_) / (1.0 + throttlingNm_ / unthrottled);
    // La recirculation : pour le même air frais, le collecteur est plus plein de 1/(1 − x). Le papillon s'ouvre, le pompage baisse.
    double egrShare = 0.0;
    if (egr_ && gross > 0.0) {
        egrShare = egrRate(diesel_, std::min(gross / natural, 1.0), rpm, redline_);
        const double diluted = unthrottled * (1.0 - egrShare);
        if (!diesel_ && onPistons + throttlingNm_ <= diluted) gross = (onPistons + throttlingNm_) / (1.0 + throttlingNm_ / diluted);
        else if (!diesel_) gross = onPistons;
    }
    // Un mélange pauvre : le même travail demande plus d'air, donc un papillon plus ouvert, comme la recirculation.
    // Ce que rend chaque gramme d'air, à toute charge face à λ = 1 : la carte d'origine, elle, compte l'enrichissement de pleine charge dans son couple.
    double leanAir = 1.0;
    if (mixture_.lean && gross > 0.0) {
        leanAir = mixture_.torqueShare(1.0 / mixture_.richness(std::min(gross / std::max(fullGrossNm, 1.0), 1.0)));
        const double thin = unthrottled * std::min(leanAir, 1.0);
        gross = onPistons + throttlingNm_ > thin ? onPistons : (onPistons + throttlingNm_) / (1.0 + throttlingNm_ / thin);
    }
    // Pas de coupure sur un carburateur : le circuit de ralenti débite tant que le moteur aspire.
    const double idleCircuit = carburetor_ ? idleCircuitGps_ * std::min(rpm / idleRpm_, 1.0) : 0.0;
    // Le moteur retient autant qu'un moteur entraîné : rien ne brûle.
    if (gross <= 0.0) return idleCircuit;
    // Ce que perd une petite charge aux parois et aux gaz résiduels suit la masse enfermée, face à celle de la came d'origine, quel que soit ce qui la limite.
    double pressure = std::min(gross / (cam_ ? std::max(cam.stockGrossNm, 1.0) : natural), 1.0);
    if (leanAir < 1.0) pressure = std::min(pressure / leanAir, 1.0);
    const double fullGross = std::max(fullGrossNm, 1.0);
    // Un diesel n'a pas de papillon : ce qui compte est la part du carburant maximal, pas la pression.
    const double fill = diesel_ ? std::min(gross / fullGross, 1.0) : pressure;

    const double slow = 1.0 - std::min(rpm / kHeatLossBelowRpm, 1.0);
    const double lowFill = (1.0 - fill) * (1.0 - fill);
    double efficiency = baseEfficiency_ * (1.0 - kHeatLossShare * slow * slow) * (1.0 - (diesel_ ? kLowFillLossDiesel : kLowFillLossPetrol) * lowFill);
    // La même essence par gramme d'air, mais pas le même travail : l'admission fermée tard ou tôt comprime moins qu'elle ne détend, une came de course
    // garde du gaz brûlé et ouvre l'échappement avant la fin de la détente.
    if (cam_) efficiency *= choice.workPerAir;
    // Le couple qui arrive ici suit déjà la carte : l'étincelle décalée tire moins de chaque gramme, la richesse plus ou moins
    // de chaque gramme d'air. C'est l'air, donc le carburant, qui ne change pas.
    if (ecuMap_) {
        const double enriched = clamp((gross / std::max(fullGrossNm, 1.0) - kEnrichFromShare) / (1.0 - kEnrichFromShare), 0.0, 1.0);
        efficiency *= sparkEfficiency_ * (mixture_.lean ? leanAir : mixture_.active ? mixture_.torqueAtLoad(std::min(gross / std::max(fullGrossNm, 1.0), 1.0)) : 1.0 + (lambdaRatio_ - 1.0) * enriched);
    }
    // Une rampe commune brûle plus vite, au même point : ce que gagne le dégagement de chaleur, face à la pompe mécanique.
    if (commonRail_) {
        DieselPoint point = dieselPoint_;
        point.rpm = rpm;
        point.load = fill;
        DieselPoint mechanical = point;
        mechanical.commonRail = false;
        efficiency *= dieselBurn(point).efficiency / dieselBurn(mechanical).efficiency;
    }
    // Une flamme diluée perd moins aux parois, mais brûle plus lentement.
    if (egrShare > 0.0) efficiency *= egrEfficiencyShare(diesel_, egrShare, diesel_ ? kSmokeLambda / std::max(fill, 0.05) : 1.0);

    const double omega = rpm * 2.0 * kPi / 60.0;
    double richness = 1.0;
    // Un deux-temps : une part du mélange file droit à l'échappement, et une charge qui rate repart en partie au balayage suivant.
    // Injectée dans le cylindre, l'essence arrive après la fermeture de la lumière : seuls les ratés coûtent.
    double lost = 1.0;
    if (twoStroke_) {
        const TwoStrokePartLoad part = twoStrokePartLoad(engine_, rpm, pressure);
        lost = (injectedInCylinder_ ? 1.0 : part.trapping) * part.burnt;
    }
    if (carburetor_) {
        const double mixture = carburetorRichness(carbSpec_, gross / fullGross, rpm);
        return std::max(gross * omega / efficiency * mixture / fuel_->lowerHeatingJPerG / lost, idleCircuit);
    }
    // Une carte réglée pauvre à pleine charge (λ au-dessus de 1) suit la même rampe, dans l'autre sens.
    if (mixture_.lean) {
        richness = mixture_.richness(std::min(gross / fullGross, 1.0));
    } else if (fullRichness_ != 1.0) {
        const double nearFull = clamp((gross / fullGross - kEnrichFromShare) / (1.0 - kEnrichFromShare), 0.0, 1.0);
        const double heat = clamp(gross * omega / peakGrossW_, 0.0, 1.0);
        richness = 1.0 + (fullRichness_ - 1.0) * nearFull * (kEnrichAtAnyPower + (1.0 - kEnrichAtAnyPower) * heat);
    }
    const double burnt = gross * omega / efficiency * richness / fuel_->lowerHeatingJPerG;
    return twoStroke_ ? burnt / lost : burnt;
}

double ConsumptionModel::airGps(double rpm, double load, double fullGrossNm) const {
    if (electric_) return 0.0;
    // Le couple à pleine charge suit l'air que le moteur avale : sa courbe donne le remplissage, et son rapport à la
    // courbe atmosphérique la pression du turbo. Un diesel n'est pas étranglé : il avale tout, quelle que soit la charge.
    const double admitted = (diesel_ ? 1.0 : clamp(load, 0.0, 1.0)) * std::max(fullGrossNm, 0.0) / peakNaturalNm_;
    double air = kAirGPerL * ambientAirShare_ * litres_ * rpm / 120.0 * kPeakVolumetric * admitted;
    // La charge est ici une part du couple : pauvre, il a fallu plus d'air pour la donner.
    if (mixture_.lean) air *= mixture_.airAtLoad(clamp(load, 0.0, 1.0));
    if (cam_) air /= std::max(camAt(rpm).workPerAir[static_cast<std::size_t>(camPhases_)], 0.1);
    return carburetor_ ? air * carbAirShare_ : air;
}

double ConsumptionModel::oilGps(double rpm, double brakeNm) const {
    if (electric_ || rpm <= 0.0) return 0.0;
    const double kw = std::max(brakeNm, 0.0) * rpm * 2.0 * kPi / 60.0 / 1000.0;
    const double perHour = oilPerKrpm_ * rpm / 1000.0 + kOilGPerKwh * kw;
    return perHour * (turbo_ ? kOilTurbo : 1.0) * (diesel_ ? kOilDiesel : 1.0) / 3600.0;
}

double ConsumptionModel::premixOilGps(double fuelGps) const {
    // Un volume d'huile pour `kPremixRatio` d'essence : en masse, le rapport des densités.
    return fuelGps / kPremixRatio * kOilDensityKgPerL / fuel_->densityKgPerL;
}

double ConsumptionModel::batteryW(double motorNm, double omega) const {
    const double shaft = motorNm * omega;
    return shaft >= 0.0 ? shaft / kElectricChainEfficiency : shaft * kElectricChainEfficiency;
}

void ConsumptionMeter::resetTrip() {
    fuelG_ = 0.0;
    airG_ = 0.0;
    oilG_ = 0.0;
    energyJ_ = 0.0;
    distanceM_ = 0.0;
}

void ConsumptionMeter::step(const ConsumptionInput& in, double dt) {
    speedMs_ = in.speedMs;
    distanceM_ += in.speedMs * dt;
    if (model_.electric()) {
        fuelGps_ = 0.0;
        airGps_ = 0.0;
        oilGps_ = 0.0;
        batteryW_ = model_.batteryW(in.motorNm, in.omega);
        energyJ_ += batteryW_ * dt;
        return;
    }
    batteryW_ = 0.0;
    fuelGps_ = in.burning ? model_.fuelGps(in.rpm, in.brakeNm, in.frictionNm, in.fullGrossNm) : 0.0;
    // Moteur froid : ce que le calculateur ou le starter ajoute ne donne aucun couple, mais il se paie.
    if (in.enrichment > 0.0) fuelGps_ *= 1.0 + in.enrichment;
    if (in.pumpGps > 0.0 && in.burning) fuelGps_ += in.pumpGps;
    // Le calculateur coupe l'injection de certains cylindres : leur air passe, leur carburant non.
    if (in.fuelShare != 1.0) fuelGps_ *= in.fuelShare;
    // L'air ne compte que là où quelque chose brûle : c'est ce qu'on compare au carburant.
    airGps_ = fuelGps_ > 0.0 ? model_.airGps(in.rpm, in.load, in.fullGrossNm) : 0.0;
    // Tant que le moteur tourne, l'huile passe, même pied levé : c'est la seule chose qui ne se coupe pas.
    // L'anti-lag brûle hors du cylindre : ce carburant-là ne donne aucun couple, mais il compte, et l'air qu'il trouve aussi.
    if (in.extraFuelGps > 0.0 || in.extraAirGps > 0.0) {
        fuelGps_ += in.extraFuelGps;
        airGps_ += in.extraAirGps;
    }
    // Le deux-temps brûle son huile avec son essence : sans mélange qui passe, pas d'huile non plus.
    oilGps_ = model_.twoStroke() ? model_.premixOilGps(fuelGps_) : model_.oilGps(in.rpm, in.burning ? in.brakeNm : 0.0);
    fuelG_ += fuelGps_ * dt;
    airG_ += airGps_ * dt;
    oilG_ += oilGps_ * dt;
}

double ConsumptionMeter::fuelLph() const {
    return model_.electric() ? 0.0 : fuelGps_ * 3.6 / model_.fuel().densityKgPerL;
}

double ConsumptionMeter::fuelLper100km() const {
    if (speedMs_ < kMovingMs) return 0.0;
    return fuelLph() / (speedMs_ * 3.6) * 100.0;
}

double ConsumptionMeter::fuelTripL() const {
    return model_.electric() ? 0.0 : fuelG_ / 1000.0 / model_.fuel().densityKgPerL;
}

double ConsumptionMeter::fuelAvgLper100km() const {
    if (distanceM_ < kMovingForAverageM) return 0.0;
    return fuelTripL() / tripKm() * 100.0;
}

double ConsumptionMeter::co2GPerKm() const {
    if (distanceM_ < kMovingForAverageM || model_.electric()) return 0.0;
    return fuelG_ * model_.fuel().co2GPerG / tripKm();
}

double ConsumptionMeter::oilTripMl() const { return oilG_ / kOilDensityKgPerL; }

double ConsumptionMeter::oilMlPer1000km() const {
    if (distanceM_ < kMovingForAverageM) return 0.0;
    return oilTripMl() / tripKm() * 1000.0;
}

double ConsumptionMeter::energyKwhPer100km() const {
    if (speedMs_ < kMovingMs) return 0.0;
    return batteryW_ / speedMs_ / 36.0;
}

double ConsumptionMeter::energyAvgKwhPer100km() const {
    if (distanceM_ < kMovingForAverageM) return 0.0;
    return energyTripKwh() / tripKm() * 100.0;
}

double ConsumptionMeter::lambdaAverage() const {
    if (fuelG_ <= 0.0 || model_.electric()) return 0.0;
    return airG_ / fuelG_ / model_.fuel().stoichiometricAfr;
}

double ConsumptionMeter::lambdaNow() const {
    if (fuelGps_ <= 0.0 || model_.electric()) return 0.0;
    return airGps_ / fuelGps_ / model_.fuel().stoichiometricAfr;
}

namespace {

/**
 * Le décalage d'avance d'un quatre-temps à étincelle passe par la carte du cliquetis, après l'air : à ce couple au frein, l'air (donc
 * le carburant) est celui d'un couple plus grand, de la part que l'étincelle décalée n'a pas tirée. 1 sans décalage.
 */
double advanceShareOf(const Powertrain& p, double rpm) {
    if (p.electric || !ecuAdvanceInKnockMap(p.engine)) return 1.0;
    const KnockMapRef map = knockMapOf(p);
    return map ? std::max(map->steadyTorqueShare(rpm), 0.05) : 1.0;
}

}  // namespace

double brakeSpecificFuel(const Powertrain& p, double rpm, double brakeNm) {
    if (p.electric || brakeNm <= 0.0) return 0.0;
    ConsumptionModel model;
    model.configure(p);
    const double friction = frictionTorqueNm(p, rpm);
    // Le carburant suit l'air : le couple que cet air donnerait à l'avance d'origine. La puissance, elle, reste celle demandée.
    const double airBrakeNm = (brakeNm + friction) / advanceShareOf(p, rpm) - friction;
    const double fullGross = fullLoadTorqueNm(p, rpm, steadyBoost(p, rpm)) + friction;
    const double kw = brakeNm * rpm * 2.0 * kPi / 60.0 / 1000.0;
    // Le compresseur prend sa part aux pistons avant le frein : à cette charge, soupape ouverte ou non.
    double charger = p.engine.aspiration == Aspiration::Supercharger ? superchargerDriveNm(p, rpm, (airBrakeNm + friction + superchargerDriveNm(p, rpm, 1.0)) / fullGross) : 0.0;
    // La pompe haute pression et le filtre à particules, à sa suie moyenne : la combustion les paie aussi.
    if (directInjected(p.engine) || particulateFiltered(p.engine)) {
        const double share = std::min((airBrakeNm + friction) / fullGross, 1.0);
        const double boost = steadyBoost(p, rpm);
        charger += directPumpTorqueNm(p, rpm, share, boost) + filterPumpingTorqueNm(p, rpm, share, boost, meanSootG(p));
    }
    return model.fuelGps(rpm, airBrakeNm, friction + charger, fullGross) * 3600.0 / kw;
}

FuelMapSummary fuelMapSummary(const Powertrain& given) {
    const LinkedPowertrain linked(given);
    const Powertrain& p = *linked;
    FuelMapSummary out;
    if (p.electric) return out;
    ConsumptionModel model;
    model.configure(p);
    const double idle = idleRpmOf(p);
    const double redline = redlineRpmOf(p);
    const double perBar = kAtmosphere * p.engine.sweptCcPerTwoTurns() * 1e-6 / (4.0 * kPi);
    for (double rpm = idle; rpm <= redline; rpm += 100.0) {
        const double friction = frictionTorqueNm(p, rpm);
        const double full = fullLoadTorqueNm(p, rpm, steadyBoost(p, rpm));
        const double kw = rpm * 2.0 * kPi / 60.0 / 1000.0;
        // `full` suit l'air : le décalage d'avance de la carte du cliquetis n'y est pas, il retire sa part au frein, pas à l'air.
        const double advance = advanceShareOf(p, rpm);
        for (double share = 0.05; share <= 1.0001; share += 0.05) {
            const double charger = p.engine.aspiration == Aspiration::Supercharger ? superchargerDriveNm(p, rpm, share) : 0.0;
            const double brake = share * full - charger;
            if (brake <= 0.0) continue;
            const double delivered = advance == 1.0 ? brake : (brake + charger + friction) * advance - friction - charger;
            if (delivered <= 0.0) continue;
            const double gPerKwh = model.fuelGps(rpm, brake, friction + charger, full + friction) * 3600.0 / (delivered * kw);
            if (out.bestGPerKwh == 0.0 || gPerKwh < out.bestGPerKwh) {
                out.bestGPerKwh = gPerKwh;
                out.bestRpm = rpm;
                out.bestBmepBar = delivered / perBar;
            }
        }
    }
    const PowerSummary peak = powerSummary(p);
    out.peakPowerGPerKwh = brakeSpecificFuel(p, peak.peakPowerRpm, peak.peakTorqueRpm == peak.peakPowerRpm ? peak.peakTorqueNm : torqueCurveNm(p, peak.peakPowerRpm));
    return out;
}

}  // namespace revforge
