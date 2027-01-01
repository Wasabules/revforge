// Le levier d'une grille en H et l'embrayage tout au pied : ce que demande un vrai volant, son pédalier et son levier.
#include <cmath>
#include <initializer_list>
#include <string>

#include "doctest.h"
#include "revforge/driving_model.hpp"
#include "revforge/line_host.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"

using namespace revforge;

namespace {

Powertrain preset(const char* id) {
    const Preset* p = findPreset(id);
    REQUIRE(p != nullptr);
    return p->powertrain();
}

/** Une manuelle sur les roues d'un hôte, à 240 pas par seconde, moteur en marche. */
struct Manual {
    DrivingModel model;
    LineHost host;
    WheelControls controls;

    explicit Manual(const Powertrain& p, bool foot = false) : model(p), host(p) {
        model.attachWheels(WheelLink::Tyre);
        model.setManual(true);
        model.setClutchFoot(foot);
    }
    template <typename Foot>
    void run(double seconds, Foot&& foot) {
        constexpr double dt = 1.0 / 240.0;
        const int n = static_cast<int>(seconds / dt + 0.5);
        for (int i = 0; i < n; ++i) {
            foot(i * dt);
            model.stepWheels(dt, controls, host.body(), host.contacts(model.wheelOutputs()));
            host.advance(dt, model.bodyOutput());
        }
    }
    void run(double seconds) {
        run(seconds, [](double) {});
    }
    std::string said() const {
        return "rapport " + std::to_string(model.gear()) + ", " + std::to_string(static_cast<int>(model.rpm())) + " tr/min, " + std::to_string(host.speedMs() * 3.6) + " km/h" + (model.stalled() ? ", calé" : "");
    }
};

/** En première, pédale enfoncée, puis lâchée en `seconds` avec `gas`. */
Manual setOff(const Powertrain& p, double gas, double seconds) {
    Manual d(p, true);
    d.model.setClutchPedal(1.0);
    d.run(0.5);
    d.model.requestGear(1);
    d.run(0.5);
    REQUIRE(d.model.gear() == 1);
    REQUIRE(!d.model.stalled());
    d.controls.pedal = gas;
    d.run(0.3);
    d.run(std::max(seconds, 0.01), [&](double t) { d.model.setClutchPedal(seconds > 0.0 ? 1.0 - t / seconds : 0.0); });
    d.model.setClutchPedal(0.0);
    d.run(1.5);
    return d;
}

}  // namespace

TEST_CASE("levier : il va droit au rapport demandé, sans passer par ceux d'entre") {
    for (const char* id : {"city_14", "iron_six_warhorse", "flat_six"}) {
        CAPTURE(id);
        Manual d(preset(id));
        d.model.requestGear(1);
        d.controls.pedal = 0.6;
        d.run(4.0);
        REQUIRE(d.model.gear() == 1);
        // De la première à la quatrième : aucun autre rapport n'est vu en route, sinon le point mort.
        d.model.requestGear(4);
        bool between = false;
        d.run(1.5, [&](double) { between = between || d.model.gear() == 2 || d.model.gear() == 3; });
        MESSAGE(id << " : " << d.said());
        CHECK(!between);
        CHECK(d.model.gear() == 4);
        // Le point mort, puis un rapport qui n'existe pas.
        d.model.requestGear(0);
        d.run(0.6);
        CHECK(d.model.gear() == 0);
        d.model.requestGear(12);
        d.run(0.3);
        CHECK(d.model.gear() == 0);
        // En roulant, ni la marche arrière, ni un rapport qui ferait sur-régimer le moteur.
        d.model.requestGear(-1);
        d.run(0.3);
        CHECK(d.model.gear() == 0);
    }
}

TEST_CASE("levier : un rapport trop court est refusé, et le dernier demandé l'emporte") {
    Manual d(preset("city_14"));
    d.model.requestGear(1);
    d.controls.pedal = 1.0;
    d.run(2.5);
    d.model.requestGear(2);
    d.run(5.0);
    d.model.requestGear(3);
    d.run(6.0);
    const double kmh = d.host.speedMs() * 3.6;
    MESSAGE("en troisième : " << d.said());
    REQUIRE(kmh > 70.0);
    d.model.requestGear(1);
    d.run(0.8);
    CHECK(d.model.gear() == 3);
    // Un levier qui traverse la grille : seule compte sa place à la fin.
    d.model.requestGear(4);
    d.run(0.02);
    d.model.requestGear(2);
    d.model.requestGear(5);
    d.run(1.5);
    CHECK(d.model.gear() == 5);
    CHECK(!d.model.stalled());
}

TEST_CASE("levier : la marche arrière à l'arrêt, et rien du tout sur une électrique ou un variateur à galets") {
    Manual d(preset("city_14"));
    d.model.requestGear(-1);
    d.controls.pedal = 0.3;
    d.run(3.0);
    CHECK(d.model.gear() == -1);
    CHECK(d.host.speedMs() < -1.0);
    for (const char* id : {"electric", "scooter_50"}) {
        Manual other(preset(id));
        other.run(0.5);
        const int was = other.model.gear();
        other.model.requestGear(2);
        other.run(0.5);
        CHECK(other.model.gear() == was);
    }
}

TEST_CASE("embrayage au pied : lâché d'un coup il cale, dosé il part") {
    for (const char* id : {"city_14", "hot_hatch_turbo", "v8_cross_plane", "diesel_four", "formula_v6"}) {
        CAPTURE(id);
        const Powertrain p = preset(id);
        const Manual dropped = setOff(p, 0.0, 0.0);
        // Un moteur de course n'a rien en bas : il part haut dans les tours, et l'embrayage patine longtemps.
        const bool race = std::string(id) == "formula_v6";
        const Manual eased = race ? setOff(p, 0.95, 5.0) : setOff(p, 0.45, 1.5);
        MESSAGE(id << " : lâché d'un coup sans gaz, " << dropped.said() << " ; dosé avec du gaz, " << eased.said());
        CHECK(dropped.model.stalled());
        CHECK(!eased.model.stalled());
        CHECK(eased.host.speedMs() > 2.0);
    }
    // Contre-épreuve : sans ce réglage, le robot du départ rattrape le pied, et rien ne cale.
    Manual assisted(preset("city_14"));
    assisted.model.setClutchAssist(false);
    assisted.model.setClutchPedal(1.0);
    assisted.run(0.5);
    assisted.model.requestGear(1);
    assisted.run(0.5);
    assisted.model.setClutchPedal(0.0);
    assisted.run(1.5);
    CHECK(!assisted.model.stalled());
}

TEST_CASE("embrayage au pied : sans l'enfoncer, le rapport gratte ; enfoncé, il passe ; une séquentielle n'en a pas besoin") {
    Manual d = setOff(preset("city_14"), 0.45, 1.5);
    d.run(1.5);
    REQUIRE(d.model.gear() == 1);
    d.model.setClutchPedal(1.0);
    d.run(0.2);
    d.model.requestGear(3);
    d.run(0.8);
    REQUIRE(d.model.gear() == 3);
    d.controls.pedal = 0.0;
    d.run(0.4, [&](double t) { d.model.setClutchPedal(1.0 - t / 0.4); });
    d.model.setClutchPedal(0.0);
    d.run(0.3);
    // Descendre sans débrayer : le moteur devrait monter, et rien ne l'y aide. Le rapport sort, et le suivant ne rentre pas.
    d.model.requestGear(2);
    double grind = 0.0;
    d.run(1.5, [&](double) { grind = std::max(grind, d.model.grinding()); });
    MESSAGE("sans débrayer : " << d.said() << ", accroc " << grind << " rad/s");
    CHECK(d.model.gear() == 0);
    CHECK(grind > 1.0);
    d.model.setClutchPedal(1.0);
    d.run(0.2);
    d.model.requestGear(2);
    d.run(0.8);
    CHECK(d.model.gear() == 2);
    d.controls.pedal = 0.4;
    d.run(0.8, [&](double t) { d.model.setClutchPedal(1.0 - t / 0.8); });
    d.model.setClutchPedal(0.0);
    d.run(0.5);
    CHECK(!d.model.stalled());

    Manual race = setOff(preset("formula_v6"), 0.95, 5.0);
    race.controls.pedal = 0.8;
    REQUIRE(race.model.gear() == 1);
    race.model.requestShift(1);
    race.run(0.4);
    CHECK(race.model.gear() == 2);
}

TEST_CASE("embrayage au pied : une boîte sans pédale n'en change pas") {
    for (const char* id : {"flat_six", "w12_continental"}) {
        CAPTURE(id);
        const auto ride = [&](bool foot) {
            Manual d(preset(id), foot);
            d.model.requestGear(1);
            d.controls.pedal = 0.5;
            d.run(4.0);
            return d.host.speedMs();
        };
        CHECK(ride(true) == ride(false));
    }
}
