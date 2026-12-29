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

// Au-dessus de 2 kHz, la sortie n'est presque que du souffle. Mesuré sur un V6 : 57 dB par décade de régime à pleine charge.
TEST_CASE("le souffle de l'échappement suit la pente mesurée avec le régime") {
    for (const char* id : {"hot_hatch_na", "flat_six", "v12"}) {
        const double slow = bandDb(tailpipe(id, 4500.0f), 2000.0, 8000.0), fast = bandDb(tailpipe(id, 7000.0f), 2000.0, 8000.0);
        const double slope = (fast - slow) / std::log10(7000.0 / 4500.0);
        MESSAGE(std::string(id) << " : " << slope << " dB(A) par décade");
        CHECK(std::fabs(slope - 57.0) < 8.0);
    }
}

// De vrais micros d'échappement, plein gaz : tout ce qui passe 2 kHz est de 8 à 21 dB sous le son entier. En moyenne sur ces quatre moteurs, il
// n'était qu'à 13 dB : sur la voiture, une fois les graves perdus en route, le souffle passait devant.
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
    CHECK(sum / 4.0 < -14.5);
    CHECK(sum / 4.0 > -20.0);
}

// La gigue du gaz défait les raies peu à peu vers les aigus. Tirée à chaque échantillon, elle les changeait aussi en un bruit blanc jusqu'à 16 kHz,
// que rien ne retient sur un échappement libre : ce qui passe 8 kHz n'était qu'à 22 dB sous le son entier, contre 34.
TEST_CASE("sur un échappement libre, la gigue du gaz ne fait pas de bruit blanc") {
    const std::vector<double> s = tailpipe("v10_open", 5400.0f);
    const double top = bandDb(s, 8000.0, 16000.0) - bandDb(s, 100.0, 16000.0);
    MESSAGE("V10 libre à 5400 tr/min : " << top << " dB au-dessus de 8 kHz");
    CHECK(top < -25.0);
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
