// Le souffle à haute vitesse : ce qui n'est pas le moteur (le vent, les pneus, la turbulence du gaz) garde sa place derrière lui. Voir « Le souffle
// à haute vitesse » dans docs/modele.md : les chiffres viennent de vrais enregistrements.
#include "doctest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "dsp.hpp"
#include "revforge/engine_sound.hpp"
#include "revforge/presets.hpp"
#include "test_support.hpp"

using namespace revforge;
using namespace test;

namespace {

constexpr int kFast = 48000;

/** La densité de puissance d'un son, par raies de kFast / kWindow, fenêtres de Hann à moitié recouvertes. */
template <int kWindow = 8192>
std::vector<double> spectrumOf(const std::vector<float>& x) {
    dsp::Fft fft;
    fft.init(kWindow);
    std::vector<float> re(kWindow), im(kWindow);
    std::vector<double> power(kWindow / 2, 0.0);
    int windows = 0;
    for (std::size_t at = 0; at + kWindow <= x.size(); at += kWindow / 2, ++windows) {
        for (int i = 0; i < kWindow; ++i) {
            const double hann = 0.5 - 0.5 * std::cos(2.0 * 3.141592653589793 * i / kWindow);
            re[static_cast<std::size_t>(i)] = static_cast<float>(hann * static_cast<double>(x[at + static_cast<std::size_t>(i)]));
            im[static_cast<std::size_t>(i)] = 0.0f;
        }
        fft.transform(re.data(), im.data(), false);
        for (std::size_t k = 0; k < power.size(); ++k) {
            power[k] += static_cast<double>(re[k]) * static_cast<double>(re[k]) + static_cast<double>(im[k]) * static_cast<double>(im[k]);
        }
    }
    for (double& p : power) p /= std::max(windows, 1);
    return power;
}

double aWeight(double hz) {
    const double f2 = hz * hz;
    const double r = 12194.0 * 12194.0 * f2 * f2 / ((f2 + 20.6 * 20.6) * std::sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
    return 1.259 * r;
}

/** Le niveau pondéré A d'une bande (dB, référence quelconque). */
double bandDb(const std::vector<double>& spectrum, double fromHz, double toHz) {
    double sum = 1e-30;
    for (std::size_t k = 1; k < spectrum.size(); ++k) {
        const double hz = static_cast<double>(k) * kFast / 8192.0;
        if (hz >= fromHz && hz < toHz) sum += spectrum[k] * aWeight(hz) * aWeight(hz);
    }
    return 10.0 * std::log10(sum);
}

/** La sortie d'échappement seule, en pascals à 1 m, à régime tenu et pleine charge, sans route. */
std::vector<double> tailpipe(const char* preset, float rpm) {
    EngineSound core(kFast);
    core.setProfile(findPreset(preset)->profile());
    core.setVolume(0.7f);
    core.setTargetRpm(rpm);
    core.setDrive(1.0f, 0.0f, false, false, 1.0f);
    std::vector<float> out(kFast * 4);
    std::array<float*, static_cast<std::size_t>(kSources)> lines{};
    lines[static_cast<std::size_t>(Source::ExhaustA)] = out.data();
    core.renderSources(lines.data(), static_cast<int>(out.size()));
    return spectrumOf({out.begin() + kFast, out.end()});
}

/** De combien les raies du cycle (rangs de `cycleHz`) dépassent l'entre-deux, en moyenne sur une bande (dB). */
double lineContrast(const std::vector<double>& spectrum, double cycleHz, double fromHz, double toHz) {
    const double bin = kFast / (2.0 * static_cast<double>(spectrum.size()));
    const auto at = [&](double hz) { return std::log10(spectrum[static_cast<std::size_t>(hz / bin + 0.5)] + 1e-30); };
    double sum = 0.0;
    int count = 0;
    for (int h = static_cast<int>(fromHz / cycleHz) + 1; h * cycleHz < toHz; ++h, ++count) sum += at(h * cycleHz) - at((h + 0.5) * cycleHz);
    return 10.0 * sum / std::max(count, 1);
}

/** Ce que le compartiment moteur rayonne seul, à régime tenu et pleine charge. */
std::vector<float> engineBay(const char* preset, float rpm) {
    EngineSound core(kFast);
    core.setProfile(findPreset(preset)->profile());
    core.setVolume(0.7f);
    core.setTargetRpm(rpm);
    core.setDrive(1.0f, 0.0f, false, false, 1.0f);
    std::vector<float> out(kFast * 6);
    std::array<float*, static_cast<std::size_t>(kSources)> lines{};
    lines[static_cast<std::size_t>(Source::Bay)] = out.data();
    core.renderSources(lines.data(), static_cast<int>(out.size()));
    return {out.begin() + kFast, out.end()};
}

}  // namespace

// Sept habitacles réels, de 90 à 130 km/h, fenêtres fermées (Fiat Punto, Skoda Roomster, VW Passat, VW Tiguan, Toyota Yaris et deux autres) : le
// niveau pondéré A de chaque octave, face au total. Un vent centré sur 1500 Hz et des fuites sans perte donnaient 5 dB de trop à 2 et à 4 kHz.
TEST_CASE("à 130 km/h, l'habitacle a le spectre de vraies cabines : grave, pas un souffle") {
    const Powertrain city = findPreset("city_14")->powertrain();
    EngineSound core(kFast);
    core.setProfile(city.profile());
    core.setVolume(0.7f);
    core.setListener(Listener::Cabin);
    core.setTargetRpm(3600.0f);
    core.setDrive(0.45f, 0.0f, false, false, 0.45f);
    core.setRoad(130.0f / 3.6f, 0.0f);
    std::vector<float> out(kFast * 8);
    core.render(out.data(), static_cast<int>(out.size()));
    const std::vector<double> s = spectrumOf({out.begin() + kFast * 3, out.end()});
    const double total = bandDb(s, 30.0, 20000.0);
    MESSAGE("habitacle à 130 km/h : " << core.levelDbA() << " dB(A)");
    CHECK(std::fabs(static_cast<double>(core.levelDbA()) - 68.0) < 3.0);
    // Au-dessus, les enregistrements n'ont plus que leur propre bruit de fond.
    constexpr std::array<std::array<double, 2>, 4> kReal{{{500.0, -5.6}, {1000.0, -7.1}, {2000.0, -14.6}, {4000.0, -24.1}}};
    for (const auto& [hz, real] : kReal) {
        const double level = bandDb(s, hz / std::sqrt(2.0), hz * std::sqrt(2.0)) - total;
        MESSAGE("octave de " << hz << " Hz : " << level << " dB, vraies cabines " << real);
        CHECK(level - real < 3.0);
        CHECK(level - real > -5.0);
    }
}

// Ce qui passe 2 kHz à la sortie, plein gaz : sur dix-neuf vrais échappements, de 6 à 74 dB par décade de régime, 37 en médiane, la moitié entre 25 et 54.
// Un V6 publié est à 57. Une source qui le ferait partir comme un souffle seul (en U⁶, 60 et plus) siffle à haut régime.
TEST_CASE("les aigus de l'échappement suivent la pente mesurée avec le régime") {
    double sum = 0.0;
    for (const char* id : {"hot_hatch_na", "flat_six", "v12"}) {
        const double slow = bandDb(tailpipe(id, 4500.0f), 2000.0, 8000.0), fast = bandDb(tailpipe(id, 7000.0f), 2000.0, 8000.0);
        const double slope = (fast - slow) / std::log10(7000.0 / 4500.0);
        MESSAGE(std::string(id) << " : " << slope << " dB(A) par décade");
        CHECK(slope > 6.0);
        CHECK(slope < 74.0);
        sum += slope;
    }
    CHECK(sum / 3.0 > 25.0);
    CHECK(sum / 3.0 < 54.0);
}

// De vrais micros d'échappement, plein gaz près du régime maximal : tout ce qui passe 2 kHz est de 4 à 26 dB sous le son entier, 10,5 en médiane, la moitié
// entre 8,5 et 11,6 (dix-neuf moteurs).
TEST_CASE("plein gaz à haut régime, le moteur reste devant son souffle") {
    struct Case {
        const char* id;
        float rpm;
    };
    double sum = 0.0;
    for (const Case& c : {Case{"hot_hatch_na", 7000.0f}, Case{"v8_cross_plane", 6000.0f}, Case{"flat_six", 7200.0f}, Case{"v12", 8000.0f}}) {
        const std::vector<double> s = tailpipe(c.id, c.rpm);
        const double above = bandDb(s, 2000.0, 11000.0) - bandDb(s, 100.0, 11000.0);
        MESSAGE(std::string(c.id) << " à " << c.rpm << " tr/min : " << above << " dB au-dessus de 2 kHz");
        sum += above;
    }
    // Les vraies voitures de ces quatre genres, une compacte, un V8 croisé, un six à plat et un V12 : -10,7, -7,2, -4,8 et -12,1, soit -8,7 en moyenne.
    CHECK(sum / 4.0 < -8.0);
    CHECK(sum / 4.0 > -20.0);
}

// La gigue du gaz défait les raies peu à peu vers les aigus. Tirée à chaque échantillon, elle les changeait aussi en un bruit blanc jusqu'à 16 kHz,
// que rien ne retient sur un échappement libre. Sur dix-neuf vrais, ce qui passe 8 kHz est de 14 à 44 dB sous le son entier, 29 en médiane. Contre-épreuve :
// `kJitterHz` à 20 kHz ramène ces deux moteurs à 22 et 28 dB.
TEST_CASE("sur un échappement libre, la gigue du gaz ne fait pas de bruit blanc") {
    const auto top = [](const char* id) {
        const std::vector<double> s = tailpipe(id, 5400.0f);
        return bandDb(s, 8000.0, 16000.0) - bandDb(s, 100.0, 16000.0);
    };
    const double open = top("v10_open"), twelve = top("v12");
    MESSAGE("à 5400 tr/min, au-dessus de 8 kHz : V10 libre " << open << " dB, V12 " << twelve << " dB");
    CHECK(open < -25.0);
    CHECK(twelve < -32.0);
}

// Dix enregistrements pris près du moteur, plein gaz entre 4200 et 6000 tr/min : les raies du cycle dépassent l'entre-deux de 16 dB (médiane) sous 1 kHz,
// de 9,5 dB jusqu'à 2,5 kHz. Un bloc tiré au hasard n'en gardait que 4, et soufflait derrière le moteur, surtout dans un habitacle à moteur central.
TEST_CASE("sous le capot, la mécanique a le rythme du moteur, pas celui d'un souffle") {
    for (const char* id : {"hot_hatch_na", "v8_cross_plane", "flat_six", "v12"}) {
        const std::vector<double> s = spectrumOf<16384>(engineBay(id, 6000.0f));
        const double low = lineContrast(s, 50.0, 200.0, 1000.0), high = lineContrast(s, 50.0, 1000.0, 2500.0), top = lineContrast(s, 50.0, 2500.0, 5000.0);
        MESSAGE(std::string(id) << " : raies à " << low << " dB sous 1 kHz, " << high << " jusqu'à 2,5 kHz, " << top << " jusqu'à 5 kHz");
        CHECK(low > 9.0);
        CHECK(high > 5.0);
        // Elles s'effacent vers les aigus : trop nettes, c'est la « fermeture éclair ».
        CHECK(top < high);
        CHECK(high < low);
    }
}

struct LiftOff {
    std::vector<double> spectrum;
    std::vector<int> at;
    int close = 0;
};

/**
 * Huit coups de gaz sur une ligne libre, l'échappement seul : une seconde et demie plein gaz, une et demie pied levé. Le spectre est celui des 60 ms qui suivent
 * chaque coup, ou les instants de `where` : le même lever de pied sans pétarade, aux mêmes instants, donne ce que le moteur y fait déjà.
 */
LiftOff liftOff(bool pops, const std::vector<int>* where) {
    EngineProfile profile = findPreset("v10_open")->profile();
    if (!pops) {
        profile.pops = PopLevel::Off;
        profile.overrunFuel = 0.0f;
    }
    EngineSound core(kFast);
    core.setProfile(profile);
    core.setVolume(0.7f);
    constexpr int kStep = kFast / 1000, kHeard = 60 * kStep, kWindow = 8192;
    std::vector<float> out(kFast * 24);
    std::array<float*, static_cast<std::size_t>(kSources)> lines{};
    LiftOff found;
    unsigned seen = 0;
    for (int at = 0; at + kStep <= static_cast<int>(out.size()); at += kStep) {
        const float t = std::fmod(static_cast<float>(at) / kFast, 3.0f);
        core.setTargetRpm(t < 1.5f ? 3000.0f + 2800.0f * t : 7200.0f - 2400.0f * (t - 1.5f));
        core.setDrive(t < 1.5f ? 1.0f : 0.05f, 0.0f, false, false, t < 1.5f ? 1.0f : 0.0f);
        lines[static_cast<std::size_t>(Source::ExhaustA)] = out.data() + at;
        core.renderSources(lines.data(), kStep);
        if (core.pops() == seen) continue;
        seen = core.pops();
        if (!found.at.empty() && at - found.at.back() < 75 * kStep) ++found.close;
        found.at.push_back(at);
    }
    // Un coup par fenêtre, ses bords fondus : bout à bout, ils claqueraient d'eux-mêmes.
    std::vector<float> heard;
    for (const int at : where != nullptr ? *where : found.at) {
        if (at + kHeard > static_cast<int>(out.size())) continue;
        std::vector<float> window(kWindow, 0.0f);
        for (int i = 0; i < kHeard; ++i) {
            const float edge = std::min({1.0f, static_cast<float>(i) / kStep, static_cast<float>(kHeard - i) / (10.0f * kStep)});
            window[static_cast<std::size_t>((kWindow - kHeard) / 2 + i)] = edge * out[static_cast<std::size_t>(at + i)];
        }
        heard.insert(heard.end(), window.begin(), window.end());
    }
    found.spectrum = spectrumOf(heard);
    return found;
}

// Trente-quatre pétarades enregistrées : un claquement large, dont l'octave de 2 kHz n'est qu'à 8 dB sous le total et celle de 4 kHz à 13 (dB(A), médianes),
// celle de 125 Hz à 18, souvent par rafales. Avec une résonance fine à 120 Hz, la note grave du tube passait devant (-5 dB), un coup à la fois.
TEST_CASE("une pétarade claque, large et par rafales, au lieu de sonner comme un tambour") {
    LiftOff bangs = liftOff(true, nullptr);
    REQUIRE(bangs.at.size() > 10u);
    const LiftOff engine = liftOff(false, &bangs.at);
    CHECK(engine.at.empty());
    std::vector<double>& s = bangs.spectrum;
    const double over = bandDb(s, 30.0, 11000.0) - bandDb(engine.spectrum, 30.0, 11000.0);
    for (std::size_t k = 0; k < s.size(); ++k) s[k] = std::max(s[k] - engine.spectrum[k], 0.0);
    const double total = bandDb(s, 30.0, 11000.0);
    const auto octave = [&](double hz) { return bandDb(s, hz / std::sqrt(2.0), hz * std::sqrt(2.0)) - total; };
    MESSAGE(bangs.at.size() << " coups dont " << bangs.close << " en rafale, " << over << " dB au-dessus du moteur ; 125 Hz " << octave(125.0) << ", 500 Hz " << octave(500.0) << ", 1 kHz "
                            << octave(1000.0) << ", 2 kHz " << octave(2000.0) << ", 4 kHz " << octave(4000.0) << ", 8 kHz " << octave(8000.0) << " dB");
    CHECK(octave(125.0) < -10.0);
    CHECK(octave(2000.0) > -12.0);
    // Ni étouffée, ni crachée : ses aigus s'effacent, comme sur les vraies.
    CHECK(octave(4000.0) > -17.0);
    CHECK(octave(4000.0) < octave(1000.0) - 3.0);
    CHECK(octave(8000.0) < octave(4000.0) - 3.0);
    CHECK(bangs.close >= 3);
    CHECK(bangs.at.size() < 80u);
}

// Dix-huit vraies retombées : un coup ordinaire y dépasse le moteur de 10 à 20 dB entre 1 et 8 kHz, à tout régime. À force égale, il le faisait à mi-régime et s'y
// noyait près du rupteur, où un moteur entraîné fait dix fois plus de bruit : 1 dB sur un flat-six ou une moto. Ici, des coups francs, ceux qu'on règle pour les
// entendre. Contre-épreuve : `kFlameExponent` à 0.
TEST_CASE("une pétarade franche s'entend encore près du rupteur") {
    for (const char* id : {"hot_hatch_na", "flat_six", "v10_open", "bike_four"}) {
        Powertrain car = findPreset(id)->powertrain();
        car.engine.pops = PopLevel::Strong;
        const EngineProfile p = car.profile();
        EngineSound core(kFast);
        core.setProfile(p);
        core.setVolume(0.7f);
        core.setTargetRpm(0.85f * p.redlineRpm);
        constexpr int kStep = kFast / 1000, kWindow = 20 * kStep;
        std::vector<float> out(kFast * 10), other(out.size());
        std::array<float*, static_cast<std::size_t>(kSources)> lines{};
        std::vector<int> bangs;
        unsigned seen = 0;
        const auto sinceLift = [](int at) { return std::fmod(static_cast<double>(at) / kFast, 1.2) - 0.2; };
        for (int at = 0; at + kStep <= static_cast<int>(out.size()); at += kStep) {
            const float pedal = sinceLift(at) < 0.0 ? 0.6f : 0.0f;
            core.setDrive(pedal, 0.0f, false, false, pedal);
            lines[static_cast<std::size_t>(Source::ExhaustA)] = out.data() + at;
            lines[static_cast<std::size_t>(Source::ExhaustB)] = other.data() + at;
            core.renderSources(lines.data(), kStep);
            if (core.pops() != seen) bangs.push_back(at);
            seen = core.pops();
        }
        dsp::Svf high;
        high.set(1000.0f, 0.707f, static_cast<float>(kFast));
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float x = out[i] + other[i];
            high.process(x);
            out[i] = x - high.k * high.bp - high.lp;
        }
        const auto level = [&](int from) {
            double e = 1e-12;
            for (int i = from; i < from + kWindow && i < static_cast<int>(out.size()); ++i) e += static_cast<double>(out[static_cast<std::size_t>(i)]) * out[static_cast<std::size_t>(i)];
            return 10.0 * std::log10(e);
        };
        // Le moteur, entre les coups.
        std::vector<double> engine, over;
        for (int at = 0; at + kWindow <= static_cast<int>(out.size()); at += kWindow) {
            const bool near = std::any_of(bangs.begin(), bangs.end(), [&](int b) { return at + kWindow > b - kWindow && at < b + 7 * kWindow; });
            if (!near && sinceLift(at) > 0.15) engine.push_back(level(at));
        }
        REQUIRE(engine.size() > 5u);
        REQUIRE(bangs.size() > 5u);
        std::sort(engine.begin(), engine.end());
        for (const int b : bangs) over.push_back(std::max(level(b), level(b + kWindow / 2)) - engine[engine.size() / 2]);
        std::sort(over.begin(), over.end());
        MESSAGE(std::string(id) << " : " << bangs.size() << " coups, " << over[over.size() / 2] << " dB au-dessus du moteur (médiane)");
        CHECK(over[over.size() / 2] > 6.0);
        CHECK(over[over.size() / 2] < 30.0);
    }
}

// Le gain de sortie suit le moteur, pas ses coups : il les prenait pour un coup de gaz, et baissait tout le reste de 3 à 4 dB pendant deux secondes.
// Contre-épreuve : `kToneBangS` à 0,25.
TEST_CASE("une pétarade ne fait pas baisser le moteur qui la suit") {
    const auto after = [](PopLevel pops) {
        Powertrain car = findPreset("v8_cross_plane")->powertrain();
        car.engine.pops = pops;
        EngineProfile p = car.profile();
        EngineSound core(kFast);
        core.setProfile(p);
        core.setVolume(0.7f);
        core.setListener(Listener::Microphone);
        core.setTargetRpm(3000.0f);
        std::vector<float> out(kFast * 3);
        const auto run = [&](float pedal, float seconds) {
            core.setDrive(pedal, 0.0f, false, false, pedal);
            const int count = static_cast<int>(seconds * kFast);
            core.render(out.data(), count);
            return count;
        };
        run(0.0f, 3.0f);
        run(0.5f, 0.3f);
        run(0.0f, 0.9f);
        // Ce que le moteur donne ensuite, sous une charge qui n'en fait plus naître.
        const int count = run(0.3f, 0.5f);
        double e = 0.0;
        for (int i = count / 2; i < count; ++i) e += static_cast<double>(out[static_cast<std::size_t>(i)]) * out[static_cast<std::size_t>(i)];
        CHECK((core.pops() > 2u) == (pops == PopLevel::Strong));
        return 10.0 * std::log10(e);
    };
    const double quiet = after(PopLevel::Off), loud = after(PopLevel::Strong);
    MESSAGE("le moteur, après ses coups : " << loud - quiet << " dB");
    CHECK(loud - quiet > -1.5);
}

// Dix-neuf vrais ralentis pris à l'échappement : l'octave de 2 kHz est de 6 à 28 dB sous le total en dB(A), 19 en médiane, 10,5 pour neuf sur dix ; celle de
// 4 kHz de 7 à 36 dB, 26,5 en médiane, 14 pour neuf sur dix. Le gaz n'y file qu'à quelques mètres par seconde : son souffle est sourd. Coupé à 5 kHz quelle que
// soit cette vitesse, il faisait grésiller tous les ralentis, 2 kHz à -9 et 4 kHz à -13 en médiane. Les bornes par voiture sont 1,5 dB
// au-dessus de la plus claire des neuf. Contre-épreuves : `kTailHz` à 15000, `kRushPipeMs` à 20, `kGasNoiseLeast` à 1 ou `kTailFloorPa` à 0,05 font échouer le test.
TEST_CASE("au ralenti, le gaz lent souffle grave : l'échappement a la couleur de vrais ralentis") {
    std::vector<double> twos, fours;
    for (const char* id : {"city_14", "hot_hatch_na", "flat_six", "v8_cross_plane", "v10_open", "v12", "hot_hatch_turbo", "three_cyl_turbo", "iron_six_biturbo"}) {
        const EngineProfile p = findPreset(id)->profile();
        EngineSound core(kFast);
        core.setProfile(p);
        core.setVolume(0.7f);
        core.setTargetRpm(p.idleRpm);
        // Le ralenti du modèle de conduite : pied levé, et ce que demandent ses frottements.
        core.setDrive(0.108f, 0.0f, false, false, 0.0f);
        std::vector<float> out(kFast * 5);
        std::array<float*, static_cast<std::size_t>(kSources)> lines{};
        lines[static_cast<std::size_t>(Source::ExhaustA)] = out.data();
        core.renderSources(lines.data(), static_cast<int>(out.size()));
        const std::vector<double> spectrum = spectrumOf({out.begin() + kFast, out.end()});
        const double total = bandDb(spectrum, 30.0, 20000.0);
        twos.push_back(bandDb(spectrum, 1414.0, 2828.0) - total);
        fours.push_back(bandDb(spectrum, 2828.0, 5657.0) - total);
        MESSAGE(std::string(id) << " : 2 kHz à " << twos.back() << " dB, 4 kHz à " << fours.back() << " dB");
        CHECK(twos.back() < -12.0);
        CHECK(fours.back() < -15.0);
    }
    const auto median = [](std::vector<double> x) {
        std::sort(x.begin(), x.end());
        return x[x.size() / 2];
    };
    MESSAGE("médianes : " << median(twos) << " et " << median(fours) << " dB, vrais ralentis -19 et -26,5");
    CHECK(median(twos) < -13.0);
    CHECK(median(twos) > -25.0);
    CHECK(median(fours) < -19.0);
    CHECK(median(fours) > -34.0);
}
