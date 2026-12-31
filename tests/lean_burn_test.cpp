#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "revforge/charge_air.hpp"
#include "revforge/combustion.hpp"
#include "revforge/consumption.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/lean_burn.hpp"
#include "revforge/presets.hpp"
#include "test_support.hpp"

// Le mélange pauvre, la préchambre et le débit limité (« Le mélange pauvre et la préchambre » dans docs/modele.md).

using namespace revforge;

namespace {

Powertrain preset(const char* id) { return test::withMemo(findPreset(id)->powertrain()); }

/** La consommation d'un trajet tenu à cette allure (g/s), et ce que le moteur y a fait. */
struct Cruise { double gps = 0.0, kmh = 0.0, rpm = 0.0; };
Cruise cruise(const Powertrain& p, double kmh) {
    DrivingModel m(p);
    m.crank();
    Cruise out;
    double held = 0.0;
    int n = 0;
    for (int i = 0; i < 60000; ++i) {
        const double error = kmh - m.speedKmh();
        held = std::clamp(held + 0.00002 * error, 0.0, 1.0);
        m.stepPedal(0.001, std::clamp(0.05 * error + held, 0.0, 1.0), 0.0);
        if (i >= 45000) {
            out.gps += m.consumption().fuelGps();
            out.kmh += m.speedKmh();
            out.rpm += m.rpm();
            ++n;
        }
    }
    out.gps /= n;
    out.kmh /= n;
    out.rpm /= n;
    return out;
}

}  // namespace

TEST_CASE("mélange pauvre : sans réglage, aucune carte n'est active, et aucun débit n'est limité") {
    std::size_t count = 0;
    const Preset* all = presets(count);
    for (std::size_t i = 0; i < count; ++i) {
        const EngineConfig e = all[i].powertrain().engine;
        if (e.leanLambda > 0.0f || e.fullLoadLambda > 1.0f || e.prechamber != Prechamber::None || e.fuelFlowKgH > 0) continue;
        CAPTURE(std::string(all[i].id));
        CHECK_FALSE(mixtureMapOf(e).active);
        CHECK(fuelFlowLimitGps(e, 5000.0) == 0.0);
    }
}

TEST_CASE("mélange pauvre : chaque gramme d'essence travaille mieux, chaque gramme d'air moins") {
    double before = 1.0;
    for (double lambda = 1.0; lambda <= 2.3; lambda += 0.1) {
        CAPTURE(lambda);
        const double share = leanEfficiencyShare(12.0, lambda);
        CHECK(share >= before - 1e-12);
        // Plus d'air pour la même essence : le couple par gramme d'air suit η/λ, et baisse toujours.
        if (lambda > 1.05) CHECK(share / lambda < before / (lambda - 0.1));
        before = share;
    }
    CHECK(leanEfficiencyShare(12.0, 0.85) == 1.0);
    // Un cycle air-carburant gagne de 10 à 25 % à λ = 2 (docs/modele.md) : ni plus, ni rien.
    CHECK(leanEfficiencyShare(12.0, 2.0) > 1.10);
    CHECK(leanEfficiencyShare(12.0, 2.0) < 1.25);
}

TEST_CASE("mélange pauvre : l'allumage dit jusqu'où l'on va, et une combustion plus courte perd moins") {
    CHECK(leanLimitLambda(Prechamber::None) < leanLimitLambda(Prechamber::Passive));
    CHECK(leanLimitLambda(Prechamber::Passive) < leanLimitLambda(Prechamber::Active));
    for (const double lambda : {1.0, 1.15, 1.3}) {
        CHECK(leanBurnDeg(Prechamber::Passive, lambda) < leanBurnDeg(Prechamber::None, lambda));
        CHECK(leanBurnDeg(Prechamber::None, lambda + 0.1) > leanBurnDeg(Prechamber::None, lambda));
    }
    CHECK(burnWorkShare(30.0) > burnWorkShare(60.0));
    EngineConfig e = preset("hot_hatch_na").engine;
    e.leanLambda = 2.2f;
    CHECK(mixtureMapOf(e).partLambda == doctest::Approx(leanLimitLambda(Prechamber::None)));
    e.prechamber = Prechamber::Active;
    CHECK(mixtureMapOf(e).partLambda == doctest::Approx(2.2));
}

TEST_CASE("mélange pauvre : ni un diesel, ni un carburateur, ni un deux-temps ; un rotatif n'a pas de préchambre") {
    EngineConfig e = preset("hot_hatch_na").engine;
    e.leanLambda = 1.4f;
    e.prechamber = Prechamber::Active;
    CHECK(mixtureMapOf(e).active);
    EngineConfig diesel = e;
    diesel.fuel = Fuel::Diesel;
    CHECK_FALSE(mixtureMapOf(diesel).active);
    EngineConfig carb = e;
    carb.fuelSystem = FuelSystem::Carburetor;
    CHECK_FALSE(mixtureMapOf(carb).active);
    EngineConfig stroke = e;
    stroke.cycle = EngineCycle::TwoStroke;
    CHECK_FALSE(mixtureMapOf(stroke).active);
    EngineConfig rotary = preset("twin_rotor_13").engine;
    rotary.leanLambda = 2.0f;
    rotary.prechamber = Prechamber::Active;
    CHECK(mixtureMapOf(rotary).prechamber == Prechamber::None);
    CHECK(mixtureMapOf(rotary).partLambda == doctest::Approx(leanLimitLambda(Prechamber::None)));
}

TEST_CASE("mélange pauvre : la carte passe sans marche de la charge partielle au plancher") {
    EngineConfig e = preset("hot_hatch_na").engine;
    e.leanLambda = 1.4f;
    const MixtureMap map = mixtureMapOf(e);
    CHECK(map.lean);
    CHECK(1.0 / map.richness(0.2) == doctest::Approx(1.4));
    CHECK(1.0 / map.richness(1.0) == doctest::Approx(map.fullLambda));
    double before = map.richness(0.0);
    for (double load = 0.0; load <= 1.0; load += 0.01) {
        CHECK(map.richness(load) >= before - 1e-12);
        CHECK(map.richness(load) - before < 0.06);
        before = map.richness(load);
    }
}

TEST_CASE("mélange pauvre : à la même allure, la voiture boit moins, et garde sa puissance") {
    const Powertrain stock = preset("hot_hatch_na");
    Powertrain lean = stock;
    lean.engine.leanLambda = 1.4f;
    Powertrain active = stock;
    active.engine.leanLambda = 2.2f;
    active.engine.prechamber = Prechamber::Active;
    for (const double kmh : {50.0, 90.0}) {
        const Cruise a = cruise(stock, kmh), b = cruise(lean, kmh), c = cruise(active, kmh);
        MESSAGE(kmh << " km/h : " << a.gps << " g/s d'origine, " << b.gps << " à λ 1,4, " << c.gps << " à λ 2,2 en préchambre alimentée");
        REQUIRE(a.kmh == doctest::Approx(kmh).epsilon(0.02));
        CHECK(b.kmh == doctest::Approx(a.kmh).epsilon(0.02));
        CHECK(c.kmh == doctest::Approx(a.kmh).epsilon(0.02));
        CHECK(b.gps < 0.97 * a.gps);
        CHECK(b.gps > 0.75 * a.gps);
        CHECK(c.gps < b.gps);
        CHECK(c.gps > 0.6 * a.gps);
    }
    CHECK(powerSummary(lean).peakPowerKw == doctest::Approx(powerSummary(stock).peakPowerKw).epsilon(1e-6));
}

TEST_CASE("mélange pauvre : la pédale pousse toujours plus fort quand on l'enfonce, au régime tenu") {
    Powertrain p = preset("hot_hatch_na");
    p.engine.leanLambda = 1.4f;
    double before = -1e9;
    for (double pedal = 0.05; pedal <= 1.001; pedal += 0.05) {
        DrivingModel m(p);
        m.crank();
        // Un départ, puis la même pédale à la même allure : la vitesse gagnée en une seconde.
        while (m.speedKmh() < 80.0) m.stepPedal(0.001, 1.0, 0.0);
        for (int i = 0; i < 1500; ++i) m.stepPedal(0.001, pedal, 0.0);
        CAPTURE(pedal);
        CHECK(m.speedKmh() > before - 0.35);
        before = std::max(before, m.speedKmh());
    }
}

TEST_CASE("débit limité : le débitmètre ne lit jamais plus, passages compris, et il laisse moins à bas régime") {
    EngineConfig e = preset("formula_v6").engine;
    REQUIRE(e.fuelFlowKgH == 100);
    // Règlement technique 2022, article 5.2.4 : sous 10 500 tr/min, Q = 0,009 N + 5,5 (kg/h).
    CHECK(3.6 * fuelFlowLimitGps(e, 12000.0) == doctest::Approx(100.0));
    CHECK(3.6 * fuelFlowLimitGps(e, 6000.0) == doctest::Approx(0.009 * 6000.0 + 5.5).epsilon(0.01));
    const Powertrain p = preset("formula_v6");
    for (const ShiftMode mode : {ShiftMode::Normal, ShiftMode::Sport}) {
        DrivingModel m(p);
        m.setShiftMode(mode);
        m.crank();
        double most = 0.0, over = 0.0;
        for (int i = 0; i < 25000; ++i) {
            m.stepPedal(0.001, i < 2000 ? 0.0 : 1.0, 0.0);
            const double now = m.consumption().fuelGps();
            most = std::max(most, now);
            over = std::max(over, now / fuelFlowLimitGps(p.engine, m.rpm()));
        }
        MESSAGE("au plus " << 3.6 * most << " kg/h, " << 100.0 * over << " % de ce que ce régime permet, à " << m.speedKmh() << " km/h");
        CHECK(3.6 * most < 101.0);
        CHECK(3.6 * most > 95.0);
        CHECK(m.speedKmh() > 260.0);
    }
}

TEST_CASE("débit limité : une fois au plafond, plus de pression n'ajoute rien, et un meilleur rendement si") {
    Powertrain p = preset("formula_v6");
    p.engine.fuelFlowRpm = 0;
    const double base = powerSummary(p).peakPowerKw;
    Powertrain boosted = p;
    boosted.engine.boostBar = 4.0f;
    CHECK(powerSummary(boosted).peakPowerKw == doctest::Approx(base).epsilon(0.03));
    Powertrain rich = p;
    rich.engine.fullLoadLambda = 0.9f;
    rich.engine.leanLambda = 0.0f;
    // Borné par son débit, un moteur réglé riche tourne à λ 1 : il lui reste de l'air. Le mélange pauvre gagne encore sur lui.
    MESSAGE("à 100 kg/h : " << base << " kW à λ 1,4, " << powerSummary(rich).peakPowerKw << " sans mélange pauvre");
    CHECK(powerSummary(rich).peakPowerKw < 0.98 * base);
    Powertrain open = p;
    open.engine.fuelFlowKgH = 0;
    CHECK(powerSummary(open).peakPowerKw > 1.1 * base);
    // Sans rien d'autre, un moteur de série que son débit ne gêne pas ne change pas d'un bit.
    const Powertrain stock = preset("hot_hatch_na");
    Powertrain wide = stock;
    wide.engine.fuelFlowKgH = 300;
    for (double rpm = 1000.0; rpm <= 7000.0; rpm += 500.0) CHECK(torqueCurveNm(wide, rpm) == torqueCurveNm(stock, rpm));
}

TEST_CASE("mélange pauvre : un moteur à injection directe a son capteur de cliquetis, un carburateur non") {
    for (const FuelSystem system : {FuelSystem::Injection, FuelSystem::Direct, FuelSystem::Carburetor}) {
        Powertrain p = preset("hot_hatch_na");
        p.engine.fuelSystem = system;
        p.engine.compressionRatio = 14.0f;
        KnockMap map;
        map.build(p, knockInputsOf(p));
        REQUIRE(map.valid());
        const KnockPoint point = map.at(2000.0, 1.0);
        REQUIRE(point.limitDeg < point.stockDeg);
        if (system == FuelSystem::Carburetor) CHECK(map.steadyAdvanceDeg(2000.0) == doctest::Approx(point.stockDeg));
        else CHECK(map.steadyAdvanceDeg(2000.0) < point.stockDeg);
    }
}

TEST_CASE("mélange pauvre : l'injection d'eau se dose sur le mélange qui brûle, pas sur celui qu'on demande") {
    // λ 2 à la bougie, qui n'enflamme pas au-delà de 1,4 : l'eau suit 1,4, et 2 quand une préchambre alimentée le permet.
    Powertrain p = preset("hot_hatch_turbo");
    p.engine.waterInjection = true;
    p.engine.fullLoadLambda = 2.0f;
    CHECK(chargeAirSetupOf(p).fuel.fullLoadLambda == doctest::Approx(leanLimitLambda(Prechamber::None)));
    p.engine.prechamber = Prechamber::Active;
    CHECK(chargeAirSetupOf(p).fuel.fullLoadLambda == doctest::Approx(2.0));
}
