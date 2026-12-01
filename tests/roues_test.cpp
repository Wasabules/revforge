#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <string>

#include "doctest.h"
#include "revforge/driveline.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/line_host.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"
#include "revforge/tyre.hpp"

extern std::atomic<long> g_allocations;

using namespace revforge;

namespace {

Powertrain preset(const char* id) {
    const Preset* p = findPreset(id);
    REQUIRE(p != nullptr);
    return p->powertrain();
}

/** Les roues du modèle interne : ses roues motrices, des roues libres sans inertie, et pour une intégrale un central bloqué. */
DrivelineSpec asInternal(const Powertrain& p) {
    DrivelineSpec spec = drivelineSpecOf(p);
    for (int i = 0; i < kWheels; ++i) {
        if (!drivenWheel(spec.drive, i)) spec.inertia[static_cast<std::size_t>(i)] = 0.0;
    }
    if (spec.drive == Drive::All) spec.center.kind = Differential::Locked;
    return spec;
}

/** Un essai : le modèle aux roues branchées, sur la caisse à une dimension de `LineHost`, au pas de l'hôte `dt`. */
struct Trial {
    DrivingModel model;
    LineHost host;
    WheelControls controls;
    double dt;
    double t = 0.0;
    /** La copie de la caisse dans Revforge : sans elle, la vitesse des contacts reste celle du début du pas. */
    bool copy = true;

    Trial(const Powertrain& p, double step, const DrivelineSpec* spec = nullptr, WheelLink link = WheelLink::Tyre) : model(p), host(p), dt(step) {
        if (spec != nullptr) model.setDriveline(*spec);
        model.attachWheels(link);
    }
    void step() {
        // L'ordre d'un jeu : Revforge d'abord, puis le pas physique de l'hôte, qui applique les forces rendues dans ce même pas.
        HostBody body = host.body();
        if (!copy) body.massKg = 0.0;
        model.stepWheels(dt, controls, body, host.contacts(model.wheelOutputs()));
        host.advance(dt, model.bodyOutput());
        t += dt;
    }
    void run(double seconds) {
        const int n = static_cast<int>(seconds / dt + 0.5);
        for (int i = 0; i < n; ++i) step();
    }
    const WheelOutput& wheel(int i) const { return model.wheelOutputs()[static_cast<std::size_t>(i)]; }
    double totalForceN() const {
        double sum = 0.0;
        for (int i = 0; i < kWheels; ++i) sum += wheel(i).forceN;
        return sum;
    }
};

struct Measure {
    double zeroTo100S = 0.0;
    double topKmh = 0.0;
};

/** Le même conducteur pour les deux modèles, boîte manuelle : il monte un rapport au bout du régime, comme le mode normal. */
void shiftByHand(DrivingModel& model) {
    if (model.gear() > 0 && model.gear() < model.gears() && !model.shifting() && model.rpm() > 0.965 * model.redlineRpm()) model.requestShift(1);
}

/** Le modèle interne, pied au plancher depuis le ralenti : le 0 à 100, puis la vitesse de pointe, une fois qu'elle ne monte plus. */
Measure internalRun(const Powertrain& p, bool top, bool byHand = false) {
    Measure m;
    DrivingModel model(p);
    if (byHand) {
        model.setManual(true);
        model.requestShift(1);
    }
    double t = 0.0;
    for (int i = 0; i < 40000 && m.zeroTo100S == 0.0; ++i) {
        if (byHand) shiftByHand(model);
        const double before = model.speedKmh();
        model.stepPedal(0.001, 1.0, 0.0);
        t += 0.001;
        const double now = model.speedKmh();
        if (now >= 100.0) m.zeroTo100S = t - 0.001 * (now - 100.0) / std::max(now - before, 1e-9);
    }
    if (!top) return m;
    double last = 0.0;
    for (int chunk = 0; chunk < 40; ++chunk) {
        for (int i = 0; i < 1000; ++i) model.stepPedal(0.01, 1.0, 0.0);
        const double now = model.speedKmh();
        m.topKmh = std::max(m.topKmh, now);
        if (now - last < 0.05 && chunk > 2) break;
        last = now;
    }
    return m;
}

/** Les mêmes mesures, roues branchées, l'hôte au pas `dt`. */
Measure hostRun(const Powertrain& p, double dt, bool top, const DrivelineSpec* spec = nullptr, WheelLink link = WheelLink::Tyre, bool derivative = true, bool byHand = false) {
    Measure m;
    Trial trial(p, dt, spec, link);
    if (link == WheelLink::Torque) trial.host.useOwnTyres(derivative);
    if (byHand) {
        trial.model.setManual(true);
        trial.model.requestShift(1);
    }
    trial.controls.pedal = 1.0;
    while (trial.t < 40.0 && m.zeroTo100S == 0.0) {
        if (byHand) shiftByHand(trial.model);
        const double before = trial.host.speedMs() * 3.6;
        trial.step();
        const double now = trial.host.speedMs() * 3.6;
        if (now >= 100.0) m.zeroTo100S = trial.t - dt * (now - 100.0) / std::max(now - before, 1e-9);
    }
    if (!top) return m;
    double last = 0.0;
    for (int chunk = 0; chunk < 40; ++chunk) {
        trial.run(10.0);
        const double now = trial.host.speedMs() * 3.6;
        m.topKmh = std::max(m.topKmh, now);
        if (now - last < 0.05 && chunk > 2) break;
        last = now;
    }
    return m;
}

/** La citadine en première, tenue à la main, la roue avant gauche sur la glace : de quoi lire ce que fait le différentiel. */
struct IceStart {
    double forceLeft = 0.0, forceRight = 0.0;
    double driveLeft = 0.0, driveRight = 0.0;
    double slipLeft = 0.0, slipRight = 0.0;
    double transfer = 0.0;
    double omegaGap = 0.0;
    double speedMs = 0.0;
};

IceStart iceStart(Differential kind, double leftGrip) {
    Powertrain p = preset("city_14");
    p.car.frontDiff = kind;
    Trial trial(p, 1.0 / 120.0);
    trial.model.setManual(true);
    trial.model.requestShift(1);
    // La glace : 0,1 au sommet face à 0,8 à 0,9 sur l'asphalte sec (Wong, Theory of Ground Vehicles, tableau 1.2).
    trial.host.setGrip(kFrontLeft, leftGrip);
    trial.controls.pedal = 0.6;
    trial.run(2.0);
    IceStart s;
    const int n = 120;
    for (int i = 0; i < n; ++i) {
        trial.step();
        s.forceLeft += trial.wheel(kFrontLeft).forceN / n;
        s.forceRight += trial.wheel(kFrontRight).forceN / n;
        s.driveLeft += trial.wheel(kFrontLeft).driveNm / n;
        s.driveRight += trial.wheel(kFrontRight).driveNm / n;
        s.slipLeft += trial.wheel(kFrontLeft).slipRatio / n;
        s.slipRight += trial.wheel(kFrontRight).slipRatio / n;
    }
    s.transfer = trial.model.drivelineState().transferNm(0);
    s.omegaGap = trial.model.drivelineState().omega(kFrontRight) - trial.model.drivelineState().omega(kFrontLeft);
    s.speedMs = trial.host.speedMs();
    return s;
}

}  // namespace

TEST_CASE("roues : le 0 à 100 et la vitesse de pointe de l'hôte restent à 1 % du modèle interne") {
    // Les mêmes roues que le modèle interne (`asInternal`) : ce qui reste d'écart vient du contrat, des sous-pas et de l'hôte.
    for (const char* id : {"city_14", "inline_six", "hot_hatch_turbo", "electric", "w12_continental", "flat_six"}) {
        const Powertrain p = preset(id);
        const Measure in = internalRun(p, true);
        const DrivelineSpec spec = asInternal(p);
        for (const double dt : {1.0 / 60.0, 1.0 / 120.0, 1.0 / 240.0}) {
            const Measure out = hostRun(p, dt, true, &spec);
            const double launch = out.zeroTo100S / in.zeroTo100S - 1.0;
            const double top = out.topKmh / in.topKmh - 1.0;
            MESSAGE(std::string(id) << ", pas de 1/" << static_cast<int>(1.0 / dt + 0.5) << " s : 0 à 100 " << out.zeroTo100S << " s (interne " << in.zeroTo100S << ", "
                                    << launch * 100.0 << " %), pointe " << out.topKmh << " km/h (interne " << in.topKmh << ", " << top * 100.0 << " %)");
            // Celles qui patinent au départ, sans antipatinage : le modèle interne monte pendant qu'elles patinent, les roues d'un hôte
            // non (« La boîte sur les roues d'un hôte », docs/modele.md). Le même conducteur les rejoint, plus bas.
            const bool spins = std::string(id) == "city_14" || std::string(id) == "inline_six" || std::string(id) == "flat_six";
            if (spins) CHECK(launch < -0.01);
            else CHECK(std::fabs(launch) < 0.01);
            CHECK(std::fabs(top) < 0.01);
        }
    }
}

TEST_CASE("roues : un même conducteur passe les mêmes rapports, et le 0 à 100 de l'hôte reste à 1 % du modèle interne") {
    // Les rapports à la main, au même régime des deux côtés : il ne reste que le contrat, les sous-pas et l'embrayage, ce que l'automatique
    // cache quand elle attend la fin du patinage.
    for (const char* id : {"city_14", "inline_six", "hot_hatch_turbo", "flat_six"}) {
        const Powertrain p = preset(id);
        const Measure in = internalRun(p, false, true);
        const DrivelineSpec spec = asInternal(p);
        for (const double dt : {1.0 / 60.0, 1.0 / 240.0}) {
            const Measure out = hostRun(p, dt, false, &spec, WheelLink::Tyre, true, true);
            const double launch = out.zeroTo100S / in.zeroTo100S - 1.0;
            MESSAGE(std::string(id) << " à la main, pas de 1/" << static_cast<int>(1.0 / dt + 0.5) << " s : 0 à 100 " << out.zeroTo100S << " s (interne " << in.zeroTo100S << ", " << launch * 100.0 << " %)");
            CHECK(std::fabs(launch) < 0.01);
        }
    }
}

TEST_CASE("roues : les roues libres ont leur inertie, que le modèle interne ne compte pas") {
    // Deux roues libres de 0,774 kg·m² pèsent I/r² chacune sur la caisse : le 0 à 100 de la citadine en perd à peu près autant.
    const Powertrain p = preset("city_14");
    const DrivelineSpec same = asInternal(p);
    const Measure without = hostRun(p, 1.0 / 60.0, false, &same);
    const Measure with = hostRun(p, 1.0 / 60.0, false);
    const double r = wheelRadiusM(p.car);
    const double equivalent = 2.0 * 0.774 / (r * r) / static_cast<double>(p.car.massKg);
    const double lost = with.zeroTo100S / without.zeroTo100S - 1.0;
    MESSAGE("0 à 100 : " << without.zeroTo100S << " s sans, " << with.zeroTo100S << " s avec (" << lost * 100.0 << " %, masse équivalente " << equivalent * 100.0 << " %)");
    CHECK(lost > 0.5 * equivalent);
    CHECK(lost < 1.1 * equivalent);
}

TEST_CASE("roues : chaque roue suit son pneu sans osciller d'un sous-pas à l'autre") {
    // À basse vitesse, la raideur du pneu se compte en dizaines de kN par m/s : intégrée telle quelle, une roue de 0,8 kg·m² battrait
    // d'un sous-pas au suivant. L'hôte va ici au pas de 1 ms pour voir chaque sous-pas : un départ à fond qui patine (la propulsion
    // sans antipatinage), puis un freinage. On compte les changements de sens de la vitesse de chaque roue motrice.
    Trial trial(preset("inline_six"), 0.001);
    std::array<int, kWheels> flips{};
    std::array<double, kWheels> previous{}, previousDelta{};
    const int steps = 6000;
    for (int i = 0; i < steps; ++i) {
        trial.controls.pedal = i < 4000 ? 1.0 : 0.0;
        trial.controls.brake = i < 4000 ? 0.0 : 0.3;
        trial.step();
        for (int w = kRearLeft; w <= kRearRight; ++w) {
            const std::size_t k = static_cast<std::size_t>(w);
            const double now = trial.wheel(w).omega;
            const double delta = now - previous[k];
            if (i > 1 && std::fabs(delta) > 1e-6 && std::fabs(previousDelta[k]) > 1e-6 && (delta > 0.0) != (previousDelta[k] > 0.0)) ++flips[k];
            if (std::fabs(delta) > 1e-6) previousDelta[k] = delta;
            previous[k] = now;
        }
    }
    MESSAGE("changements de sens : " << flips[kRearLeft] << " et " << flips[kRearRight] << " sur " << steps << " sous-pas, à " << trial.host.speedMs() * 3.6 << " km/h");
    // Les à-coups de la transmission (2 à 3 Hz) et le rupteur en donnent quelques dizaines ; une roue qui bat, des milliers.
    CHECK(flips[kRearLeft] < 300);
    CHECK(flips[kRearRight] < 300);
    CHECK(trial.host.speedMs() * 3.6 > 10.0);
}

TEST_CASE("roues : groupe motopropulseur seul, la pente de la réaction tient la roue") {
    // L'hôte a ses pneus : il donne leur couple de réaction au début de son pas, sa pente et sa borne. Avec elles, la roue est
    // intégrée implicitement comme avec le pneu de Revforge ; sans elles, la réaction reste figée tout le pas, et la roue bat d'un
    // pas à l'autre.
    const Powertrain p = preset("city_14");
    const DrivelineSpec spec = asInternal(p);
    for (const double dt : {1.0 / 60.0, 1.0 / 120.0, 1.0 / 240.0}) {
        const Measure tyre = hostRun(p, dt, false, &spec);
        const Measure torque = hostRun(p, dt, false, &spec, WheelLink::Torque, true);
        MESSAGE("pas de 1/" << static_cast<int>(1.0 / dt + 0.5) << " s, 0 à 100 : pneu de Revforge " << tyre.zeroTo100S << " s, pneus de l'hôte " << torque.zeroTo100S << " s");
        CHECK(torque.zeroTo100S > 0.0);
        CHECK(std::fabs(torque.zeroTo100S / tyre.zeroTo100S - 1.0) < 0.01);
    }

    auto flipsOf = [&p, &spec](bool derivative) {
        Trial trial(p, 1.0 / 60.0, &spec, WheelLink::Torque);
        trial.host.useOwnTyres(derivative);
        trial.controls.pedal = 1.0;
        int flips = 0;
        double previous = 0.0, previousDelta = 0.0;
        for (int i = 0; i < 300; ++i) {
            trial.step();
            const double now = trial.wheel(kFrontLeft).omega;
            const double delta = now - previous;
            if (i > 1 && std::fabs(delta) > 1e-6 && std::fabs(previousDelta) > 1e-6 && (delta > 0.0) != (previousDelta > 0.0)) ++flips;
            if (std::fabs(delta) > 1e-6) previousDelta = delta;
            previous = now;
        }
        return flips;
    };
    const int held = flipsOf(true);
    const int loose = flipsOf(false);
    MESSAGE("changements de sens de la roue sur 300 pas de 1/60 s : " << held << " avec la pente, " << loose << " sans");
    CHECK(held < 30);
    CHECK(loose > 100);
}

TEST_CASE("roues : différentiel libre, une roue sur la glace patine et l'autre ne reçoit presque rien") {
    const IceStart dry = iceStart(Differential::Open, 1.0);
    const IceStart ice = iceStart(Differential::Open, 0.12);
    MESSAGE("glace : forces " << ice.forceLeft << " / " << ice.forceRight << " N, couples " << ice.driveLeft << " / " << ice.driveRight << " Nm, κ " << ice.slipLeft << " / "
                               << ice.slipRight << " ; sec : " << dry.forceLeft << " / " << dry.forceRight << " N");
    // Les satellites partagent le couple moitié-moitié : la roue qui tient n'a que ce que la glace laisse à l'autre.
    CHECK(std::fabs(ice.driveLeft - ice.driveRight) < 0.02 * std::fabs(ice.driveLeft) + 1.0);
    CHECK(ice.slipLeft > 0.5);
    CHECK(ice.slipRight < tyrePeakSlip());
    CHECK(ice.forceRight < 0.25 * dry.forceRight);
    CHECK(ice.forceRight < 1.3 * ice.forceLeft);
}

TEST_CASE("roues : l'autobloquant à disques renvoie du couple vers la roue qui tient") {
    const IceStart open = iceStart(Differential::Open, 0.12);
    const IceStart clutch = iceStart(Differential::ClutchPack, 0.12);
    const DiffSpec spec = diffSpecOf(Differential::ClutchPack);
    const double input = clutch.driveLeft + clutch.driveRight;
    MESSAGE("disques : couples " << clutch.driveLeft << " / " << clutch.driveRight << " Nm, transfert " << clutch.transfer << " Nm, forces " << clutch.forceLeft << " / "
                                 << clutch.forceRight << " N ; libre : " << open.forceRight << " N à droite");
    // Il glisse : le transfert vaut ce que portent les disques, précharge et rampes, vers la roue de droite, la plus lente.
    CHECK(clutch.transfer < 0.0);
    CHECK(std::fabs(clutch.driveRight - clutch.driveLeft) == doctest::Approx(2.0 * diffTransferLimit(spec, input, false)).epsilon(0.1));
    CHECK(clutch.forceRight > 2.0 * open.forceRight);
    CHECK(clutch.speedMs > open.speedMs);
}

TEST_CASE("roues : le Torsen tient son rapport de couples") {
    const IceStart torsen = iceStart(Differential::Torsen, 0.12);
    const double ratio = torsen.driveRight / torsen.driveLeft;
    MESSAGE("Torsen : couples " << torsen.driveLeft << " / " << torsen.driveRight << " Nm, rapport " << ratio);
    // La roue sur la glace patine : le rapport des couples est à sa borne, 3 (type 1).
    CHECK(ratio == doctest::Approx(diffSpecOf(Differential::Torsen).biasRatio).epsilon(0.03));
    // Sa borne au central d'Audi : 40:60, jusqu'à 70 % à l'avant et 85 % à l'arrière (audi-technology-portal) ; un rapport de 3,5.
    DiffSpec crown = diffSpecOf(Differential::Torsen);
    crown.firstShare = 0.4;
    crown.biasRatio = 3.5;
    CHECK(0.4 + diffTransferLimit(crown, 1.0, true) == doctest::Approx(0.70).epsilon(0.005));
    CHECK(0.6 + diffTransferLimit(crown, 1.0, false) == doctest::Approx(0.85).epsilon(0.02));
}

TEST_CASE("roues : le visqueux passe un couple selon l'écart de vitesse, et le bloqué n'en laisse aucun") {
    const IceStart viscous = iceStart(Differential::Viscous, 0.12);
    const double c = diffSpecOf(Differential::Viscous).viscousNmsPerRad;
    MESSAGE("visqueux : transfert " << viscous.transfer << " Nm pour " << viscous.omegaGap << " rad/s d'écart");
    CHECK(viscous.transfer == doctest::Approx(c * viscous.omegaGap).epsilon(1e-6));
    CHECK(viscous.transfer < 0.0);

    const IceStart locked = iceStart(Differential::Locked, 0.12);
    const IceStart open = iceStart(Differential::Open, 0.12);
    MESSAGE("bloqué : forces " << locked.forceLeft << " / " << locked.forceRight << " N, écart " << locked.omegaGap << " rad/s");
    CHECK(std::fabs(locked.omegaGap) < 1e-6);
    CHECK(locked.forceRight > 3.0 * locked.forceLeft);
    CHECK(locked.speedMs > open.speedMs);
}

TEST_CASE("roues : le central d'une intégrale, libre ou bloqué, l'avant sur la glace") {
    auto rearForce = [](Differential center) {
        Powertrain p = preset("hot_hatch_turbo");
        p.car.centerDiff = center;
        Trial trial(p, 1.0 / 120.0);
        trial.host.setGrip(kFrontLeft, 0.12);
        trial.host.setGrip(kFrontRight, 0.12);
        trial.controls.pedal = 0.6;
        trial.run(2.0);
        return trial.wheel(kRearLeft).forceN + trial.wheel(kRearRight).forceN;
    };
    const double open = rearForce(Differential::Open);
    const double locked = rearForce(Differential::Locked);
    const double viscous = rearForce(Differential::Viscous);
    MESSAGE("force de l'arrière : central libre " << open << " N, visqueux " << viscous << " N, bloqué " << locked << " N");
    // Libre, l'arrière n'a que ce que l'avant patinant laisse passer ; bloqué, il pousse ; le visqueux entre les deux.
    CHECK(open < 0.3 * locked);
    CHECK(viscous > open);
}

TEST_CASE("roues : marche arrière, arrêt, puis marche avant") {
    for (const char* id : {"city_14", "w12_continental", "flat_six", "electric"}) {
        Trial trial(preset(id), 1.0 / 60.0);
        trial.model.setSelector(Selector::Reverse);
        trial.controls.pedal = 0.3;
        trial.run(4.0);
        const double back = trial.host.speedMs();
        const bool reversing = trial.model.reversing();
        const double omega = trial.wheel(kFrontLeft).omega;
        const double rpm = trial.model.rpm();
        trial.controls.pedal = 0.0;
        trial.controls.brake = 0.5;
        trial.run(4.0);
        const double stopped = trial.host.speedMs();
        trial.model.setSelector(Selector::Drive);
        trial.controls.brake = 0.0;
        trial.controls.pedal = 0.3;
        trial.run(4.0);
        MESSAGE(std::string(id) << " : " << back << " m/s en marche arrière (" << rpm << " tr/min), " << stopped << " m/s freiné, " << trial.host.speedMs() << " m/s en marche avant");
        CHECK(reversing);
        CHECK(back < -2.0);
        CHECK(omega < 0.0);
        CHECK(rpm > 0.9 * trial.model.idleRpm());
        CHECK(std::fabs(stopped) < 0.05);
        CHECK(!trial.model.reversing());
        CHECK(trial.host.speedMs() > 2.0);
        CHECK(!trial.model.stalled());
    }
}

TEST_CASE("roues : marche arrière d'une manuelle") {
    Trial trial(preset("city_14"), 1.0 / 60.0);
    trial.model.setManual(true);
    trial.model.requestShift(-1);
    trial.controls.pedal = 0.3;
    trial.run(4.0);
    MESSAGE("manuelle : rapport " << trial.model.gear() << ", " << trial.host.speedMs() << " m/s, " << trial.model.rpm() << " tr/min");
    CHECK(trial.model.gear() == -1);
    CHECK(trial.host.speedMs() < -2.0);
    // Une marche avant ne s'engage pas tant qu'elle recule.
    trial.model.requestShift(1);
    trial.run(0.5);
    CHECK(trial.model.gear() <= 0);
    CHECK(!trial.model.stalled());
}

TEST_CASE("roues : pied au fond sur le frein, les roues se bloquent et la voiture glisse") {
    const Powertrain p = preset("city_14");
    Trial trial(p, 1.0 / 60.0);
    trial.controls.pedal = 1.0;
    while (trial.host.speedMs() < 100.0 / 3.6 && trial.t < 30.0) trial.step();
    REQUIRE(trial.host.speedMs() >= 100.0 / 3.6);
    trial.controls.pedal = 0.0;
    trial.controls.brake = 1.0;
    trial.run(1.0);
    const double from = trial.host.speedMs();
    bool allLocked = true;
    for (int i = 0; i < kWheels; ++i) allLocked = allLocked && trial.wheel(i).omega == 0.0;
    const double slip = trial.wheel(kFrontLeft).slipRatio;
    trial.run(1.0);
    const double deceleration = (from - trial.host.speedMs()) / 1.0;
    // Roue bloquée, le pneu glisse à κ = −1 : 71 % de son sommet (tyre.hpp), moins le report de charge vers l'avant, plus l'air.
    const double sliding = tyreGripShare(1.0) * kTyreGrip * 9.81;
    MESSAGE("freinage : κ " << slip << ", décélération " << deceleration << " m/s² (pneu glissant " << sliding << ")");
    CHECK(allLocked);
    CHECK(slip == doctest::Approx(-1.0));
    CHECK(deceleration == doctest::Approx(sliding).epsilon(0.06));
    trial.run(4.0);
    CHECK(std::fabs(trial.host.speedMs()) < 0.01);
    CHECK(!trial.model.stalled());

    // À mi-pédale, elles roulent encore : les freins donnent moins que ce que tiennent les pneus.
    Trial gentle(p, 1.0 / 60.0);
    gentle.controls.pedal = 1.0;
    while (gentle.host.speedMs() < 100.0 / 3.6 && gentle.t < 30.0) gentle.step();
    gentle.controls.pedal = 0.0;
    gentle.controls.brake = 0.4;
    gentle.run(1.0);
    for (int i = 0; i < kWheels; ++i) CHECK(gentle.wheel(i).omega > 10.0);
}

TEST_CASE("roues : le frein à main bloque les roues arrière") {
    Trial trial(preset("city_14"), 1.0 / 60.0);
    trial.controls.pedal = 1.0;
    while (trial.host.speedMs() < 50.0 / 3.6 && trial.t < 30.0) trial.step();
    trial.controls.pedal = 0.0;
    trial.controls.handbrake = 1.0;
    trial.run(0.5);
    MESSAGE("frein à main : roues " << trial.wheel(kFrontLeft).omega << " / " << trial.wheel(kRearLeft).omega << " rad/s");
    CHECK(trial.wheel(kRearLeft).omega == 0.0);
    CHECK(trial.wheel(kRearRight).omega == 0.0);
    CHECK(trial.wheel(kFrontLeft).omega > 10.0);
}

TEST_CASE("roues : l'antipatinage lit la roue motrice qui patine") {
    // La propulsion, la roue arrière gauche sur la glace, différentiel libre : la moyenne des deux roues glisse deux fois moins
    // qu'elle. L'antipatinage lit la roue qui patine le plus, et retient le moteur pour elle : il ne peut pas la freiner seule.
    auto iceSlip = [](TractionControl traction, double& worst) {
        Powertrain p = preset("inline_six");
        p.engine.tractionControl = traction;
        Trial trial(p, 1.0 / 60.0);
        trial.host.setGrip(kRearLeft, 0.12);
        trial.controls.pedal = 1.0;
        trial.run(1.0);
        double mean = 0.0;
        worst = 0.0;
        for (int i = 0; i < 120; ++i) {
            trial.step();
            worst = std::max(worst, trial.wheel(kRearLeft).slipRatio);
            mean += trial.wheel(kRearLeft).slipRatio / 120.0;
        }
        return mean;
    };
    double worstOff = 0.0, worstSport = 0.0;
    const double off = iceSlip(TractionControl::Off, worstOff);
    const double sport = iceSlip(TractionControl::Sport, worstSport);
    MESSAGE("glissement de la roue sur la glace, de 1 à 3 s : " << off << " en moyenne (au pire " << worstOff << ") sans antipatinage, " << sport << " (" << worstSport << ") avec");
    CHECK(off > 10.0);
    CHECK(sport < 1.0);
    CHECK(worstSport < 0.1 * worstOff);
}

TEST_CASE("roues : la force rendue ne bat pas d'un pas de l'hôte à l'autre") {
    // Au pas de 1/60 s, l'hôte fait tantôt 16, tantôt 17 sous-pas : sans la part prolongée, la force moyenne battrait de ±4 %.
    Trial trial(preset("electric"), 1.0 / 60.0);
    trial.controls.pedal = 0.5;
    trial.run(5.0);
    double previous = trial.totalForceN();
    double worst = 0.0;
    for (int i = 0; i < 60; ++i) {
        trial.step();
        const double now = trial.totalForceN();
        worst = std::max(worst, std::fabs(now - previous) / std::fabs(now));
        previous = now;
    }
    MESSAGE("écart relatif d'un pas au suivant : " << worst * 100.0 << " %");
    CHECK(worst < 0.005);
}

TEST_CASE("roues : au pas de 1/60 s, la copie de la caisse tient le départ arrêté et le freinage jusqu'à l'arrêt") {
    // Roues tenues par les freins, ou par le moteur au départ, le pneu répond à la vitesse de la caisse par K/m ≈ 220 s⁻¹ sous 1 m/s
    // (21,5 fois la charge par unité de κ) : une caisse figée 16,7 ms face à lui bat, puis diverge. La copie de la caisse, intégrée
    // à 1 ms dans Revforge, la tient ; sans elle, la vitesse des contacts reste celle du début du pas.
    struct Run {
        int launchFlips = 0;
        double launchKmh = 0.0;
        int stopFlips = 0;
        double residual = 0.0;
    };
    auto run = [](bool copy) {
        Run r;
        Trial trial(preset("city_14"), 1.0 / 60.0);
        trial.copy = copy;
        // Départ arrêté, pied au plancher : la vitesse ne fait que monter tant que la première tire.
        trial.controls.pedal = 1.0;
        double previous = 0.0, previousDelta = 0.0;
        for (int i = 0; i < 120; ++i) {
            trial.step();
            const double delta = trial.host.speedMs() - previous;
            if (std::fabs(delta) > 1e-9 && std::fabs(previousDelta) > 1e-9 && (delta > 0.0) != (previousDelta > 0.0)) ++r.launchFlips;
            if (std::fabs(delta) > 1e-9) previousDelta = delta;
            previous = trial.host.speedMs();
        }
        r.launchKmh = trial.host.speedMs() * 3.6;
        // Freinage jusqu'à l'arrêt, puis freins tenus : la vitesse descend, s'arrête, et ne repart dans aucun sens.
        trial.controls.pedal = 0.0;
        trial.controls.brake = 0.6;
        previousDelta = 0.0;
        for (int i = 0; i < 300; ++i) {
            trial.step();
            const double delta = trial.host.speedMs() - previous;
            if (std::fabs(delta) > 1e-9 && std::fabs(previousDelta) > 1e-9 && (delta > 0.0) != (previousDelta > 0.0)) ++r.stopFlips;
            if (std::fabs(delta) > 1e-9) previousDelta = delta;
            previous = trial.host.speedMs();
            if (i >= 240) r.residual = std::max(r.residual, std::fabs(trial.host.speedMs()));
        }
        return r;
    };
    const Run copy = run(true);
    const Run held = run(false);
    // Le modèle interne, lu au même pas : les à-coups de la transmission au départ y font aussi hésiter l'accélération.
    DrivingModel internal(preset("city_14"));
    int internalFlips = 0;
    double previous = 0.0, previousDelta = 0.0;
    for (int i = 0; i < 120; ++i) {
        internal.stepPedal(1.0 / 60.0, 1.0, 0.0);
        const double delta = internal.speedKmh() / 3.6 - previous;
        if (std::fabs(delta) > 1e-9 && std::fabs(previousDelta) > 1e-9 && (delta > 0.0) != (previousDelta > 0.0)) ++internalFlips;
        if (std::fabs(delta) > 1e-9) previousDelta = delta;
        previous = internal.speedKmh() / 3.6;
    }
    MESSAGE("avec la copie : " << copy.launchKmh << " km/h en 2 s, " << copy.launchFlips << " et " << copy.stopFlips << " changements de sens, " << copy.residual
                               << " m/s à l'arrêt ; sans : " << held.launchKmh << " km/h, " << held.launchFlips << " et " << held.stopFlips << ", " << held.residual
                               << " m/s ; modèle interne : " << internal.speedKmh() << " km/h, " << internalFlips << " changements de sens au départ");
    // Les roues libres ont ici leur inertie, que le modèle interne ne compte pas : 1,75 % de masse en plus.
    CHECK(copy.launchKmh == doctest::Approx(internal.speedKmh()).epsilon(0.025));
    CHECK(copy.launchFlips <= internalFlips);
    CHECK(copy.stopFlips <= 2);
    CHECK(copy.residual < 0.001);
    // La contre-épreuve : la caisse de l'hôte ne s'arrête pas.
    CHECK(held.residual > 0.05);
    CHECK(held.stopFlips > 20);
}

TEST_CASE("roues : freins serrés en côte de 20 %, la copie a besoin de la pente") {
    // Le pneu de Pacejka ne tient que par le glissement : roues tenues, il pousse d'autant plus que la caisse glisse, sans raideur
    // propre à l'arrêt. En côte, la voiture descend donc à la vitesse où il équilibre la pente, κ·1 m/s : quelques centimètres par
    // seconde (la déformation du pneu, à l'étape 3, la tiendra). La copie de la caisse a besoin de la gravité pour trouver cet
    // équilibre ; sans elle, chaque pas la croit immobile, et la caisse de l'hôte glisse plus vite.
    auto creep = [](bool told) {
        const Powertrain p = preset("city_14");
        DrivingModel model(p);
        model.attachWheels();
        LineHost host(p);
        host.setGrade(20.0);
        WheelControls controls;
        controls.brake = 0.6;
        const double dt = 1.0 / 60.0;
        for (int i = 0; i < 120; ++i) {
            HostBody body = host.body();
            if (!told) body.gravityMs2 = 0.0;
            model.stepWheels(dt, controls, body, host.contacts(model.wheelOutputs()));
            host.advance(dt, model.bodyOutput());
        }
        // La dernière seconde : la vitesse établie.
        const double from = host.distanceM();
        for (int i = 0; i < 60; ++i) {
            HostBody body = host.body();
            if (!told) body.gravityMs2 = 0.0;
            model.stepWheels(dt, controls, body, host.contacts(model.wheelOutputs()));
            host.advance(dt, model.bodyOutput());
        }
        return host.distanceM() - from;
    };
    const double told = creep(true);
    const double untold = creep(false);
    const double share = 0.2 / std::sqrt(1.04) / kTyreGrip;
    const double expected = -tyreSlipForShare(share) * kTyreLowSpeedMs;
    MESSAGE("vitesse établie, freins serrés : " << told << " m/s avec la pente dans la copie (pneu : " << expected << "), " << untold << " m/s sans");
    CHECK(told == doctest::Approx(expected).epsilon(0.05));
    CHECK(untold < 1.5 * told);
}

TEST_CASE("roues : un pas de l'hôte n'alloue rien") {
    Trial trial(preset("hot_hatch_turbo"), 1.0 / 60.0);
    trial.controls.pedal = 1.0;
    trial.run(1.0);
    const long before = g_allocations.load();
    trial.run(2.0);
    CHECK(g_allocations.load() == before);
}
