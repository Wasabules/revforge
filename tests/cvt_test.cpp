#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "doctest.h"
#include "gearbox_sound.hpp"
#include "revforge/consumption.hpp"
#include "revforge/cvt.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/presets.hpp"

using namespace revforge;

namespace {

constexpr double kDt = 0.01;
constexpr double kPi = 3.141592653589793;

Powertrain withCvt(const char* id) {
    const Preset* preset = findPreset(id);
    REQUIRE(preset != nullptr);
    Powertrain p = preset->powertrain();
    p.gearbox = GearboxConfig{};
    p.gearbox.kind = GearboxKind::Cvt;
    return p;
}

void drive(DrivingModel& m, double seconds, double pedal, double brake = 0.0) {
    for (int i = 0; i < static_cast<int>(seconds / kDt + 0.5); ++i) m.stepPedal(kDt, pedal, brake);
}

/** Jusqu'à cette vitesse, puis tenue par un régulateur simple. */
void holdSpeed(DrivingModel& m, double kmh, double seconds) {
    double integral = 0.0;
    for (int i = 0; i < static_cast<int>(seconds / kDt + 0.5); ++i) {
        const double error = kmh - m.speedKmh();
        if (std::fabs(error) < 5.0) integral = std::clamp(integral + error * 0.004 * kDt, 0.0, 1.0);
        m.stepPedal(kDt, std::clamp(integral + 0.04 * error, 0.0, 1.0), 0.0);
    }
}

CvtSpec reference() { return designCvt(2.65, 0.38, 7, 550.0); }

}  // namespace

TEST_CASE("CVT : les pertes retrouvent celles mesurées au banc") {
    const CvtSpec v = reference();
    // Le rendement de la boîte entière à 85 °C (EPA, « 2013 Nissan Jatco CVT8 Transmission - Test Data Package », 2019) : rapport, tr/min, Nm, rendement.
    // La boîte mesurée comprend son réducteur et son pont, comme `drivelineEfficiency`.
    struct Point { double ratio, rpm, nm, efficiency; };
    const Point points[] = {{0.4, 2000, 25, 0.5953},
                            {0.4, 1000, 50, 0.8203},
                            {0.4, 1000, 100, 0.8720},
                            {0.4, 2000, 150, 0.8769},
                            {0.7, 2000, 25, 0.7001},
                            {0.7, 1000, 50, 0.8448},
                            {0.7, 1000, 100, 0.8885},
                            {0.7, 3000, 100, 0.8687},
                            {0.7, 2000, 150, 0.8968},
                            {1, 2000, 25, 0.7652},
                            {1, 1000, 50, 0.8747},
                            {1, 1000, 100, 0.8996},
                            {1, 3000, 100, 0.8870},
                            {1, 2000, 150, 0.9057},
                            {1, 2000, 250, 0.9094},
                            {1.5, 2000, 25, 0.6942},
                            {1.5, 1000, 50, 0.8377},
                            {1.5, 1000, 100, 0.8860},
                            {1.5, 3000, 100, 0.8740},
                            {1.5, 2000, 150, 0.8890},
                            {1.9, 2000, 25, 0.6465},
                            {1.9, 1000, 50, 0.8161},
                            {1.9, 1000, 100, 0.8585},
                            {1.9, 3000, 100, 0.8484},
                            {1.9, 2000, 150, 0.8529},
                            {2.6, 2000, 25, 0.6541},
                            {2.6, 1000, 50, 0.8093},
                            {2.6, 1000, 100, 0.8441},
                            {2.6, 3000, 100, 0.8356}};
    const double proportional = drivelineEfficiency(GearboxKind::Cvt, ToothForm::Helical, false, false);
    double worst = 0.0, sum = 0.0;
    int count = 0;
    for (const Point& p : points) {
        const double loss = cvtLossNm(v, p.ratio, p.nm, p.rpm * kPi / 30.0) + (1.0 - proportional) * p.nm;
        const double error = loss - (1.0 - p.efficiency) * p.nm;
        worst = std::max(worst, std::fabs(error));
        sum += error * error;
        ++count;
        CHECK_MESSAGE(std::fabs(error) < 3.2, "rapport " << p.ratio << ", " << p.rpm << " tr/min, " << p.nm << " Nm : " << error << " Nm");
    }
    MESSAGE(count << " points : " << std::sqrt(sum / count) << " Nm d'écart type, au pire " << worst);
    CHECK(std::sqrt(sum / count) < 1.3);
}

TEST_CASE("CVT : la courroie garde sa longueur, et le couple admissible suit le rayon de la poulie primaire") {
    const CvtSpec v = reference();
    double before = 0.0;
    for (double ratio = v.low; ratio >= v.high; ratio -= 0.05) {
        const CvtRadii r = cvtRadii(v, ratio);
        CHECK(r.secondary / r.primary == doctest::Approx(ratio).epsilon(1e-9));
        // La longueur exacte d'une courroie autour de deux poulies, face à celle, développée, que tient le modèle.
        const double a = v.centerMm * 1e-3;
        const double lean = std::asin((r.secondary - r.primary) / a);
        const double length = 2.0 * a * std::cos(lean) + kPi * (r.primary + r.secondary) + 2.0 * lean * (r.secondary - r.primary);
        CHECK(length * 1000.0 == doctest::Approx(v.beltMm).epsilon(0.002));
        CHECK(r.primary > before);
        before = r.primary;
    }
    CHECK(cvtCapacityNm(v, 550.0, v.low) == doctest::Approx(550.0));
    CHECK(cvtCapacityNm(v, 550.0, 1.0) > 900.0);
    // Une boîte deux fois plus forte est 1,26 fois plus grande.
    CHECK(designCvt(2.65, 0.38, 7, 1100.0).centerMm == doctest::Approx(v.centerMm * std::cbrt(2.0)).epsilon(1e-6));
}

TEST_CASE("CVT : pied au plancher, le moteur reste à son régime de puissance pendant que la voiture accélère") {
    for (const char* id : {"city_14", "hot_hatch_na", "diesel_four", "hot_hatch_turbo", "v12"}) {
        CAPTURE(id);
        const Powertrain p = withCvt(id);
        DrivingModel m(p);
        for (int i = 0; i < 6000 && m.speedKmh() < 80.0; ++i) m.stepPedal(kDt, 1.0, 0.0);
        const double peak = powerSummary(p).peakPowerRpm;
        double low = 1e9, high = 0.0;
        const double from = m.speedKmh();
        for (int i = 0; i < 1000 && m.speedKmh() < 125.0; ++i) {
            m.stepPedal(kDt, 1.0, 0.0);
            low = std::min(low, m.rpm());
            high = std::max(high, m.rpm());
        }
        CHECK(m.speedKmh() > from + 15.0);
        CHECK(low > 0.95 * peak);
        CHECK(high < 1.05 * std::max(peak, 1.0));
        CHECK(m.simulatedGear() == 0);
        CHECK(m.beltSlipMs() == 0.0);
    }
}

TEST_CASE("CVT : à vitesse tenue, le moteur tourne à peine, et boit moins qu'avec une automatique") {
    double rpm[2] = {}, fuel[2] = {};
    for (int k = 0; k < 2; ++k) {
        Powertrain p = withCvt("hot_hatch_na");
        if (k == 1) p.gearbox.kind = GearboxKind::Converter;
        DrivingModel m(p);
        holdSpeed(m, 90.0, 60.0);
        CHECK(m.speedKmh() == doctest::Approx(90.0).epsilon(0.02));
        rpm[k] = m.rpm();
        fuel[k] = m.consumption().fuelGps();
    }
    MESSAGE("90 km/h : " << rpm[0] << " tr/min et " << fuel[0] << " g/s, automatique " << rpm[1] << " et " << fuel[1]);
    CHECK(rpm[0] < 1800.0);
    CHECK(rpm[0] > 1100.0);
    CHECK(fuel[0] < fuel[1]);
}

TEST_CASE("CVT : la reprise monte en régime avant de pousser, sans jamais retenir la voiture") {
    DrivingModel m(withCvt("hot_hatch_na"));
    holdSpeed(m, 60.0, 40.0);
    const double from = m.rpm();
    REQUIRE(from < 2000.0);
    double least = 1e9, before = m.speedKmh();
    double reached = 0.0;
    for (int i = 1; i <= 400; ++i) {
        m.stepPedal(kDt, 1.0, 0.0);
        // Sur cinq pas : l'accélération, pas son bruit.
        if (i % 5 == 0) {
            least = std::min(least, (m.speedKmh() - before) / 3.6 / (5.0 * kDt));
            before = m.speedKmh();
        }
        if (reached == 0.0 && m.rpm() > 6000.0) reached = i * kDt;
    }
    MESSAGE("reprise à 60 : " << from << " tr/min, 6000 atteints en " << reached << " s, accélération minimale " << least << " m/s²");
    CHECK(reached > 0.4);
    CHECK(reached < 2.0);
    CHECK(least > -0.15);
}

TEST_CASE("CVT : les rapports simulés passent sans couper le couple") {
    Powertrain p = withCvt("hot_hatch_na");
    DrivingModel m(p);
    m.setShiftMode(ShiftMode::Sport);
    int shifts = 0, gear = 0, top = 0;
    double least = 1e9, before = 0.0;
    for (int i = 0; i < 2500; ++i) {
        m.stepPedal(kDt, 1.0, 0.0);
        if (m.gear() != gear) {
            if (gear > 0) ++shifts;
            gear = m.gear();
        }
        top = std::max(top, m.gear());
        if (m.gear() > 0 && m.meshed() && i > 100) CHECK(m.simulatedGear() == m.gear());
        if (i % 10 == 0) {
            if (m.speedKmh() > 60.0 && m.speedKmh() < 150.0) least = std::min(least, (m.speedKmh() - before) / 3.6 / (10.0 * kDt));
            before = m.speedKmh();
        }
    }
    MESSAGE(shifts << " passages, au plus le " << top << "e, accélération minimale entre 60 et 150 km/h " << least);
    CHECK(shifts >= 3);
    CHECK(m.gears() == 7);
    CHECK(least > 0.5);
    // Au pied et aux palettes, le même levier : un rapport de moins, le régime monte de la raison des rapports.
    DrivingModel hand(p);
    hand.setManual(true);
    hand.requestShift(1);
    for (int i = 0; i < 3000 && hand.speedKmh() < 80.0; ++i) {
        hand.stepPedal(kDt, 0.6, 0.0);
        if (hand.rpm() > 4500.0 && !hand.shifting()) hand.requestShift(1), drive(hand, 0.5, 0.6);
    }
    drive(hand, 1.0, 0.2);
    const int was = hand.gear();
    const double rpm = hand.rpm();
    REQUIRE(was > 1);
    hand.requestShift(-1);
    drive(hand, 0.8, 0.2);
    CHECK(hand.gear() == was - 1);
    CHECK(hand.rpm() > rpm * 1.25);
}

TEST_CASE("CVT : un arrêt d'urgence ne laisse pas le temps de revenir au rapport court") {
    DrivingModel slow(withCvt("hot_hatch_na")), hard(withCvt("hot_hatch_na"));
    for (DrivingModel* m : {&slow, &hard}) holdSpeed(*m, 90.0, 40.0);
    const double cruising = slow.variatorRatio();
    CHECK(cruising < 0.5);
    for (int i = 0; i < 6000 && slow.speedKmh() > 0.01; ++i) slow.stepPedal(kDt, 0.0, 0.12);
    for (int i = 0; i < 6000 && hard.speedKmh() > 0.01; ++i) hard.stepPedal(kDt, 0.0, 1.0);
    CHECK(slow.variatorRatio() > 2.4);
    CHECK(hard.variatorRatio() < slow.variatorRatio() - 0.2);
    CHECK(hard.variatorRatio() > cruising);
    MESSAGE("arrêté doucement au rapport " << slow.variatorRatio() << ", d'urgence à " << hard.variatorRatio());
    // Repartie, elle y revient en roulant.
    const double stopped = hard.variatorRatio();
    drive(hard, 4.0, 0.4);
    CHECK(hard.speedKmh() > 10.0);
    CHECK(hard.variatorRatio() > stopped + 0.5);
}

TEST_CASE("CVT : l'énergie du moteur se retrouve dans la voiture, moins ce que la boîte prend") {
    const Powertrain p = withCvt("hot_hatch_na");
    DrivingModel m(p);
    for (int i = 0; i < 4000 && m.speedKmh() < 80.0; ++i) m.stepPedal(kDt, 1.0, 0.0);
    const Gearing g = m.gearing();
    const double inertia = engineInertia(p);
    const double secondary = g.box.cvt.secondaryInertia * g.box.finalDrive * g.box.finalDrive;
    const double radius = wheelRadiusM(p.car);
    const auto stored = [&] {
        const double w = m.rpm() * kPi / 30.0;
        const double wheel = m.wheelRpm() * kPi / 30.0;
        const double v = m.speedKmh() / 3.6;
        // Les 1,6 kg·m² des roues motrices : `kWheelInertia` du modèle.
        return 0.5 * static_cast<double>(p.car.massKg) * v * v + 0.5 * (inertia + g.box.inputInertia) * w * w + 0.5 * (secondary + 1.6) * wheel * wheel;
    };
    const double start = stored();
    double engine = 0.0, box = 0.0, road = 0.0;
    constexpr double kFine = 0.001;
    // On relâche et on reprend : le rapport varie tout du long.
    for (int i = 0; i < 12000; ++i) {
        m.stepPedal(kFine, (i / 3000) % 2 == 0 ? 0.35 : 1.0, 0.0);
        const double w = m.rpm() * kPi / 30.0;
        const double through = static_cast<double>(m.gearboxDrive().torqueNm);
        const double loss = cvtLossNm(g.box.cvt, m.variatorRatio(), through, w);
        engine += m.torqueNm() * w * kFine;
        box += (loss + (through > 0.0 ? 1.0 - g.box.meshEfficiency : 0.0) * through) * w * kFine;
        road += roadLoadN(p, m.speedKmh() / 3.6) * m.speedKmh() / 3.6 * kFine;
        // Le pneu glisse un peu : ce qu'il dissipe.
        road += through * m.variatorRatio() * g.box.finalDrive * g.box.meshEfficiency / radius * (m.wheelRpm() * kPi / 30.0 * radius - m.speedKmh() / 3.6) * kFine;
    }
    const double gained = stored() - start;
    MESSAGE("moteur " << engine / 1e3 << " kJ, boîte " << box / 1e3 << ", route " << road / 1e3 << ", gagnée " << gained / 1e3);
    CHECK(engine - box - road == doctest::Approx(gained).epsilon(0.03));
}

TEST_CASE("CVT : la courroie d'origine ne glisse jamais, une courroie trop faible glisse, chauffe et casse") {
    for (const char* id : {"city_14", "hot_hatch_turbo", "v8_supercharged"}) {
        if (findPreset(id) == nullptr) continue;
        CAPTURE(id);
        DrivingModel m(withCvt(id));
        double worst = 0.0;
        for (int i = 0; i < 3000; ++i) {
            m.stepPedal(kDt, (i / 300) % 3 == 2 ? 0.0 : 1.0, i > 2000 && i < 2150 ? 1.0 : 0.0);
            worst = std::max(worst, m.beltSlipMs());
        }
        CHECK(worst == 0.0);
        CHECK_FALSE(m.broken());
    }
    Powertrain weak = withCvt("hot_hatch_turbo");
    weak.gearbox.limitNm = 250.0f;
    DrivingModel m(weak);
    double worst = 0.0;
    double broke = 0.0;
    for (int i = 0; i < 6000 && broke == 0.0; ++i) {
        m.stepPedal(kDt, 1.0, 0.0);
        worst = std::max(worst, m.beltSlipMs());
        if (m.broken()) broke = i * kDt;
    }
    MESSAGE("courroie de 250 Nm : glisse jusqu'à " << worst << " m/s, casse après " << broke << " s");
    CHECK(worst > 0.5);
    CHECK(broke > 0.0);
    m.repairGearbox();
    CHECK_FALSE(m.broken());
}

TEST_CASE("CVT : tous les moteurs roulent, et les rapports simulés ne changent presque rien au 0 à 100") {
    std::size_t count = 0;
    const Preset* all = presets(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (all[i].powertrain().electric) continue;
        CAPTURE(std::string(all[i].id));
        const Powertrain p = withCvt(all[i].id);
        double seconds[2] = {};
        for (int k = 0; k < 2; ++k) {
            DrivingModel m(p);
            m.setShiftMode(k == 0 ? ShiftMode::Normal : ShiftMode::Sport);
            for (int s = 1; s <= 5000 && seconds[k] == 0.0; ++s) {
                m.stepPedal(kDt, 1.0, 0.0);
                // Un 50 cm³ n'atteint jamais 100 km/h : on le chronomètre à 40.
                if (m.speedKmh() >= (p.engine.displacementCc < 125 ? 40.0 : 100.0)) seconds[k] = s * kDt;
            }
            CHECK(m.beltSlipMs() == 0.0);
            CHECK_FALSE(m.broken());
        }
        MESSAGE(std::string(all[i].id) << " : " << seconds[0] << " s, avec les rapports simulés " << seconds[1]);
        CHECK(seconds[0] > 0.0);
        // Un moteur qui tourne à 18 000 tr/min y perd du temps à lancer son propre vilebrequin : les rapports simulés le lui épargnent.
        CHECK(seconds[1] > seconds[0] - (p.engine.redlineRpm > 15000 ? 0.7 : 0.35));
        CHECK(seconds[1] < seconds[0] * 1.3);
    }
}

namespace {

/** La boîte seule, à ce que `drive` lui dit, une fois le régime établi. */
std::vector<float> boxSound(const GearboxSpec& box, const GearboxDrive& drive, double seconds) {
    GearboxSound sound(48000.0f);
    sound.setup(box);
    sound.setDrive(drive);
    for (int i = 0; i < 24000; ++i) sound.sample(0.0f);
    std::vector<float> out(static_cast<std::size_t>(seconds * 48000.0));
    for (float& v : out) v = sound.sample(0.0f);
    return out;
}

/** La plus forte raie d'une bande étroite (puissance). */
double peak(const std::vector<float>& x, double fromHz, double toHz) {
    double most = 0.0;
    for (double hz = fromHz; hz <= toHz; hz += 1.0) {
        double re = 0.0, im = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i) {
            const double window = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(x.size()));
            const double at = 2.0 * kPi * hz * static_cast<double>(i) / 48000.0;
            re += window * x[i] * std::cos(at);
            im += window * x[i] * std::sin(at);
        }
        most = std::max(most, re * re + im * im);
    }
    return most;
}

}  // namespace

TEST_CASE("CVT : la courroie sonne à sa fréquence de passage, et nulle part à l'arrêt") {
    const GearboxSpec box = gearingOf(withCvt("hot_hatch_na")).box;
    for (const double beltMs : {4.0, 6.0}) {
        GearboxDrive d;
        d.gear = 1;
        d.running = true;
        d.variatorRatio = 1.5f;
        d.beltMs = static_cast<float>(beltMs);
        const CvtRadii r = cvtRadii(box.cvt, 1.5);
        d.outputOmega = static_cast<float>(beltMs / r.secondary);
        d.inputOmega = d.outputOmega * 1.5f;
        d.torqueNm = 60.0f;
        d.clampBar = static_cast<float>(cvtClampBar(box.cvt, 1.5, 60.0));
        const std::vector<float> x = boxSound(box, d, 1.0);
        const double hz = beltMs / (box.cvt.elementMm * 1e-3);
        const double tone = peak(x, hz * 0.985, hz * 1.015);
        const double beside = std::max(peak(x, hz * 0.90, hz * 0.93), peak(x, hz * 1.07, hz * 1.10));
        MESSAGE(beltMs << " m/s : raie à " << hz << " Hz, " << 10.0 * std::log10(tone / beside) << " dB au-dessus de ses voisines");
        CHECK(tone > 2.0 * beside);
    }
    GearboxDrive still;
    still.variatorRatio = 2.65f;
    still.clampBar = 11.0f;
    for (const float v : boxSound(box, still, 0.2)) REQUIRE(v == 0.0f);
}

TEST_CASE("CVT : une courroie qui glisse s'entend") {
    const GearboxSpec box = gearingOf(withCvt("hot_hatch_na")).box;
    double level[2] = {};
    for (int k = 0; k < 2; ++k) {
        GearboxDrive d;
        d.gear = 1;
        d.running = true;
        d.variatorRatio = 2.0f;
        d.inputOmega = 300.0f;
        d.outputOmega = 150.0f;
        d.beltMs = 11.0f;
        d.torqueNm = 200.0f;
        d.clampBar = 30.0f;
        d.beltSlipMs = k == 0 ? 0.0f : 2.0f;
        for (const float v : boxSound(box, d, 0.5)) level[k] += static_cast<double>(v) * static_cast<double>(v);
    }
    MESSAGE("la glissade ajoute " << 10.0 * std::log10(level[1] / level[0]) << " dB");
    CHECK(level[1] > 2.0 * level[0]);
}
