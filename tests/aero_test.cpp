#include <cmath>
#include <string>

#include "doctest.h"
#include "revforge/powertrain.hpp"
#include "revforge/preset_reader.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/vehicle.hpp"

using namespace revforge;

// La traînée et l'appui d'une voiture, réglables (CarConfig::dragArea, downforceArea) : 0 garde ceux de sa carrosserie.

namespace {

Powertrain preset(const char* id) {
    const Preset* p = findPreset(id);
    REQUIRE(p != nullptr);
    return p->powertrain();
}

/** Pleins gaz sur du plat, depuis l'arrêt ou cette vitesse, pendant ce temps : la vitesse atteinte (km/h), et la route. */
struct Run {
    double kmh = 0.0, metres = 0.0, drift = 0.0;
};
Run flatOut(Vehicle& car, double seconds, double fromMs = 0.0) {
    FlatGround ground(0.0);
    RigidState s;
    s.position = {0.0, 0.0, car.rideHeightM()};
    s.velocity = {fromMs, 0.0, 0.0};
    car.place(s);
    VehicleControls c;
    c.throttle = 1.0f;
    Run r;
    for (int i = 0; i < static_cast<int>(seconds * 1000.0); ++i) {
        car.stepAlone(0.001, c, ground);
        r.kmh = std::fmax(r.kmh, 3.6 * car.state().velocity.x);
        r.drift = std::fmax(r.drift, std::fabs(car.state().position.y));
    }
    r.metres = car.state().position.x;
    return r;
}

}  // namespace

TEST_CASE("aérodynamique : sans réglage, la voiture garde la traînée et l'appui de sa carrosserie") {
    for (const char* id : {"city_14", "v12", "formula_v6", "bike_four", "sedan_16v"}) {
        CAPTURE(id);
        const Powertrain p = preset(id);
        CHECK(p.car.dragArea == 0.0f);
        CHECK(p.car.downforceArea == 0.0f);
        CHECK(dragAreaOf(p.car) == bodySpec(p.car.body).dragArea);
        CHECK(downforceAreaOf(p.car) == bodySpec(p.car.body).downforceArea);
        CHECK(chassisSpecOf(p).dragArea == bodySpec(p.car.body).dragArea);
    }
}

TEST_CASE("aérodynamique : l'effort de l'air suit la traînée réglée, et l'appui charge les deux trains") {
    Powertrain p = preset("sedan_16v");
    const double stock = roadLoadN(p, 50.0) - roadLoadN(p, 0.0);
    p.car.dragArea = static_cast<float>(0.5 * bodySpec(Body::Sedan).dragArea);
    const double half = roadLoadN(p, 50.0) - roadLoadN(p, 0.0);
    CHECK(half < 0.62 * stock);
    CHECK(half > 0.4 * stock);

    p.car.downforceArea = 0.6f;
    const ChassisSpec c = chassisSpecOf(p);
    CHECK(c.dragArea == doctest::Approx(p.car.dragArea));
    CHECK(c.front.liftArea < 0.0);
    CHECK(c.rear.liftArea < 0.0);
    CHECK(-(c.front.liftArea + c.rear.liftArea) == doctest::Approx(0.6).epsilon(1e-6));
}

TEST_CASE("aérodynamique : un préréglage lu à l'exécution les donne à sa voiture") {
    const Powertrain p = preset("sedan_record");
    CHECK(p.car.dragArea == doctest::Approx(0.46));
    CHECK(p.car.downforceArea == doctest::Approx(0.3));
}

TEST_CASE("aérodynamique : la berline de record dépasse 500 km/h en moins de trois kilomètres, tout droit") {
    Vehicle car(preset("sedan_record"));
    const Run r = flatOut(car, 30.0);
    MESSAGE("berline de record : " << r.kmh << " km/h en " << r.metres << " m");
    CHECK(r.kmh > 500.0);
    CHECK(r.metres < 3000.0);
    CHECK(r.drift < 0.5);

    // Contre-épreuve : avec la carrosserie de série, le même moteur n'y arrive pas.
    Powertrain plain = preset("sedan_record");
    plain.car.dragArea = plain.car.downforceArea = 0.0f;
    Vehicle stock(plain);
    CHECK(flatOut(stock, 30.0).kmh < 500.0);
}
