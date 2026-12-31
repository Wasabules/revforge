#include "doctest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>

#include "acoustics.hpp"
#include "dsp.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/presets.hpp"
#include "test_support.hpp"

using namespace revforge;
using namespace test;

extern std::atomic<long> g_allocations;

namespace {

constexpr double kPi = 3.141592653589793;

std::vector<const Preset*> allPresets() {
    std::size_t count = 0;
    const Preset* all = presets(count);
    std::vector<const Preset*> list;
    for (std::size_t i = 0; i < count; ++i) list.push_back(&all[i]);
    return list;
}

EngineProfile profileOf(const char* id) { return findPreset(id)->profile(); }

double powerAt(const Samples& x, double hz) {
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double a = 2.0 * kPi * hz * static_cast<double>(i) / kRate;
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(x.size()));
        re += x[i] * w * std::cos(a);
        im += x[i] * w * std::sin(a);
    }
    return re * re + im * im;
}

/** La valeur efficace pondérée A : ce que l'oreille reçoit. */
double heardRms(const Samples& x) {
    acoustics::AWeighting filter;
    filter.init(static_cast<float>(kRate));
    double sum = 0.0;
    for (const float v : x) {
        const double y = filter.process(static_cast<double>(v));
        sum += y * y;
    }
    return std::sqrt(sum / static_cast<double>(x.size()));
}

/** L'énergie au-dessus de `hz`, en dB sous celle du signal : tout le spectre, pas des raies choisies, qui tomberaient à côté de celles du moteur. */
double highBandDb(const Samples& x, double hz) {
    constexpr int kSize = 16384;
    dsp::Fft fft;
    fft.init(kSize);
    double band = 0.0, full = 0.0;
    for (std::size_t at = 0; at + kSize <= x.size(); at += kSize / 2) {
        std::vector<float> re(kSize), im(kSize, 0.0f);
        for (std::size_t i = 0; i < kSize; ++i) re[i] = x[at + i] * static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / kSize));
        fft.transform(re.data(), im.data(), false);
        for (std::size_t k = 1; k < kSize / 2; ++k) {
            const double power = static_cast<double>(re[k]) * re[k] + static_cast<double>(im[k]) * im[k];
            full += power;
            if (static_cast<double>(k) * kRate / kSize >= hz) band += power;
        }
    }
    return 10.0 * std::log10(band / full);
}

/** Les aigus d'un son face au tout (dB) : sa dérivée troisième, rapportée à lui. */
double grainDb(const Samples& x) {
    Samples d(x.size(), 0.0f);
    for (std::size_t i = 3; i < x.size(); ++i) d[i] = x[i] - 3.0f * x[i - 1] + 3.0f * x[i - 2] - x[i - 3];
    return 20.0 * std::log10(rms(d) / rms(x));
}

/** Pied au plancher à régime tenu, au micro de l'échappement : là où sont prises les vraies montées en régime. */
Samples atMicrophone(const EngineProfile& p, float rpm) {
    EngineSound core(kRate);
    core.setProfile(p);
    core.setVolume(0.7f);
    core.setListener(Listener::Microphone);
    core.setTargetRpm(rpm);
    core.setDrive(1.0f, p.turbo || p.supercharged ? 1.0f : 0.0f, false, false);
    Samples out(kRate * 3);
    core.render(out.data(), static_cast<int>(out.size()));
    return slice(out, kRate, out.size());
}

/** Le spectre par tiers d'octave (dB), de `fromHz` à `fromHz`·2^((n − 1)/3) : des passe-bande d'un tiers d'octave. */
std::vector<double> thirdOctaves(const Samples& x, double fromHz, int n) {
    std::vector<double> bands;
    for (int k = 0; k < n; ++k) {
        const double w = 2.0 * kPi * fromHz * std::pow(2.0, k / 3.0) / kRate, alpha = std::sin(w) / (2.0 * 4.32), a0 = 1.0 + alpha;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0, sum = 0.0;
        for (const float v : x) {
            const double y = (alpha * (static_cast<double>(v) - x2) + 2.0 * std::cos(w) * y1 - (1.0 - alpha) * y2) / a0;
            x2 = x1;
            x1 = static_cast<double>(v);
            y2 = y1;
            y1 = y;
            sum += y * y;
        }
        bands.push_back(10.0 * std::log10(sum / static_cast<double>(x.size()) + 1e-30));
    }
    return bands;
}

/** L'écart de forme entre deux spectres par tiers d'octave (dB), le second lu `shift` bandes plus haut, leur différence de niveau ôtée. */
double shapeGap(const std::vector<double>& a, const std::vector<double>& b, int shift) {
    const int n = static_cast<int>(a.size()) - shift;
    double mean = 0.0, sum = 0.0;
    for (int k = 0; k < n; ++k) mean += (b[static_cast<std::size_t>(k + shift)] - a[static_cast<std::size_t>(k)]) / n;
    for (int k = 0; k < n; ++k) {
        const double off = b[static_cast<std::size_t>(k + shift)] - a[static_cast<std::size_t>(k)] - mean;
        sum += off * off;
    }
    return std::sqrt(sum / n);
}

/** Autocorrélation maximale sur les périodes de 15 à 400 Hz, signal vu au-dessus de ~500 Hz. */
double highBandPeriodicity(const Samples& x) {
    Samples d(x.size(), 0.0f);
    for (std::size_t i = 2; i < x.size(); ++i) d[i] = x[i] - 2.0f * x[i - 1] + x[i - 2];
    const int n = std::min(static_cast<int>(d.size()), kRate) - kRate / 15;
    double energy = 0.0;
    for (int i = 0; i < n; ++i) energy += static_cast<double>(d[i]) * d[i];
    double best = 0.0;
    for (int lag = kRate / 400; lag <= kRate / 15; ++lag) {
        double sum = 0.0;
        for (int i = 0; i < n; ++i) sum += static_cast<double>(d[i]) * d[i + lag];
        best = std::max(best, sum / energy);
    }
    return best;
}

}  // namespace

TEST_CASE("le résultat ne dépend pas de la taille des blocs") {
    const EngineProfile p = profileOf("four_cyl_sport");
    const Samples a = sweep(p, 64);
    const Samples b = sweep(p, 1024);
    CHECK(a == b);
}

TEST_CASE("n'écrête jamais à plein volume") {
    for (const Preset* preset : allPresets()) {
        INFO(std::string(preset->id));
        CHECK(peak(sweep(preset->profile())) < 0.99f);
    }
}

// La gigue du gaz lit une ligne à retard entre deux cases, plusieurs dizaines de milliers de fois par seconde : l'instant à peine négatif finit par venir.
TEST_CASE("une ligne à retard lue à peine avant son début ne donne jamais un trou") {
    std::array<float, 1024> ring;
    ring.fill(1.0f);
    for (const float at : {-1023.5f, -1.0f, -0.5f, -1e-3f, -6e-5f, -1e-5f, -1e-9f, -std::numeric_limits<float>::denorm_min(), 0.0f, 0.25f, 1022.5f, 1023.0f, 1023.9999f}) {
        INFO(at);
        CHECK(dsp::readRing(ring, at) == 1.0f);
    }
    for (std::size_t i = 0; i < ring.size(); ++i) ring[i] = static_cast<float>(i);
    CHECK(dsp::readRing(ring, 10.25f) == 10.25f);
    CHECK(dsp::readRing(ring, -14.0f) == 1010.0f);
    // Un sinus par table, de même : une phase à peine négative vaut un tour entier.
    CHECK(std::fabs(dsp::sinTurns(-1e-9f)) < 1e-3f);
}

TEST_CASE("pas de clic quand le régime bouge") {
    for (const Preset* preset : allPresets()) {
        INFO(std::string(preset->id));
        // Détonations et décharge du turbo sont voulues : on cherche ici les clics parasites.
        EngineConfig clean = preset->config;
        clean.pops = PopLevel::Off;
        clean.aspiration = Aspiration::Natural;
        const Samples x = sweep(preset->electric ? preset->profile() : clean.toProfile());
        std::vector<float> jumps;
        jumps.reserve(x.size());
        for (std::size_t i = 1; i < x.size(); ++i) jumps.push_back(std::fabs(x[i] - x[i - 1]));
        std::sort(jumps.begin(), jumps.end());
        // Un clic est un saut hors de proportion avec le signal qui l'entoure. Sur moins de quatre explosions en deux tours, les fronts occupent d'autant
        // moins d'échantillons : le même rang parmi eux est plus près du sommet.
        const double fronts = preset->electric ? 1.0 : std::min(clean.firingsPerTwoTurns() / 4.0, 1.0);
        CHECK(jumps.back() < jumps[static_cast<std::size_t>(static_cast<double>(jumps.size()) * (1.0 - 0.01 * fronts))] * 6.0f);
        // Une Formule 1 explose de 650 à 1583 fois par seconde au rupteur : son onde elle-même monte plus vite d'un échantillon à l'autre.
        CHECK(jumps.back() < (preset->config.redlineRpm > 12500 ? 0.65f : 0.55f));
    }
}

// Ils ne jouent plus au même niveau : une citadine est bien plus discrète qu'une ligne libre. Mais aucun n'est
// inaudible, et la correspondance vers la sortie les garde tous sous le seuil du limiteur.
TEST_CASE("aucun moteur n'est inaudible, aucun ne sature") {
    for (const Preset* preset : allPresets()) {
        INFO(std::string(preset->id));
        const double level = rms(steady(preset->profile(), 3000.0f));
        CHECK(level >= (preset->electric ? 0.002 : 0.01));
        CHECK(level <= 0.45);
    }
}

TEST_CASE("le limiteur reste à l'écart à volume normal") {
    for (const Preset* preset : allPresets()) {
        INFO(std::string(preset->id));
        CHECK(peak(steady(preset->profile(), 3000.0f, 3.0f, 0.6f)) < 0.9f);
    }
}

// Le rang d'une fois et demie l'allumage, celui que font des cylindres inégaux : sur 17 vrais moteurs à allumage régulier, de 10 à 26 dB sous celui de
// l'allumage. En moyenne sur cinq régimes, comme eux : une résonance de la ligne peut le porter à un régime donné. Une seule ligne, aussi : avec deux
// sorties, chacune ne porte que sa rangée, et ce rang monte au niveau de l'allumage, comme sur un vrai flat-six à deux sorties (de −9 à +12 dB).
TEST_CASE("la cadence d'allumage s'entend") {
    for (const char* id : {"four_cyl_sport", "inline_six", "diesel_four"}) {
        INFO(id);
        const EngineProfile p = profileOf(id);
        double under = 0.0;
        for (const float share : {0.3f, 0.4f, 0.5f, 0.6f, 0.7f}) {
            const float rpm = p.idleRpm + (p.redlineRpm - p.idleRpm) * share;
            const double firingHz = static_cast<double>(rpm) / 120.0 * p.firingCount;
            const Samples x = steady(p, rpm);
            under += 2.0 * std::log10(powerAt(x, firingHz) / powerAt(x, firingHz * 1.5));
        }
        MESSAGE(id << " : le rang 1½ est " << under << " dB sous celui de l'allumage");
        CHECK(under > 8.0);
    }
}

TEST_CASE("les explosions continuent dans la durée") {
    for (const Preset* preset : allPresets()) {
        if (preset->electric) continue;
        INFO(std::string(preset->id));
        const EngineProfile p = preset->profile();
        const double firingHz = 3000.0 / 120.0 * p.firingCount;
        const Samples x = steady(p, 3000.0f, 12.0f);
        const Samples last = slice(x, x.size() - kRate, x.size());
        // Au-delà de 1 kHz, la turbulence a remplacé les raies : c'est voulu.
        double harmonics = 0.0;
        for (int k = 2; k <= 6 && firingHz * k < 1000.0; ++k) harmonics += powerAt(last, firingHz * k);
        CHECK(10.0 * std::log10(harmonics / powerAt(last, firingHz)) > -30.0);
    }
}

// Le défaut « moustique » : des raies trop pures en haut du spectre. De vraies voitures
// mesurées en charge donnent 0,25 à 0,35 ; l'ancien modèle à raies donnait 0,5 à 0,7.
TEST_CASE("ne siffle pas comme un moustique") {
    for (const Preset* preset : allPresets()) {
        if (preset->electric) continue;
        INFO(std::string(preset->id));
        const EngineProfile p = preset->profile();
        const Samples x = steady(p, p.idleRpm + (p.redlineRpm - p.idleRpm) * 0.5f, 2.5f);
        CHECK(highBandPeriodicity(x) < 0.45);
    }
}

TEST_CASE("deux cycles ne sont jamais identiques") {
    const Samples x = steady(profileOf("city_14"), 2000.0f);
    const std::size_t cycle = static_cast<std::size_t>(kRate) * 120 / 2000;
    const Samples a = slice(x, kRate, kRate + cycle);
    const Samples b = slice(x, kRate + cycle, kRate + 2 * cycle);
    Samples difference(cycle);
    for (std::size_t i = 0; i < cycle; ++i) difference[i] = a[i] - b[i];
    // Sans aucun aléa, cet écart tombe à 0,04.
    CHECK(rms(difference) > rms(a) * 0.1);
}

// Le défaut « étouffé » : il faut de l'énergie jusque dans les aigus, comme en réel. Dehors, dix voitures mesurées vont de -47 à -3 dB, médiane -32 ;
// pied au plancher, au micro de l'échappement, dix-neuf vont de -41 à -6, médiane -26. Les nôtres y restent plus sourdes de quelques décibels, surtout
// les turbos derrière un silencieux, à haut régime : ce qui manque est au-dessus de 6 kHz. D'où une borne au micro 4 dB sous le plus sourd des vrais. Dehors, la
// 2 000 ch à régime tenu passe 3 dB sous le plus sourd : une petite charge se traîne dans son gros tube, et ses graves écrasent tout.
TEST_CASE("garde son grain dans les aigus") {
    for (const Preset* preset : allPresets()) {
        if (preset->electric) continue;
        INFO(std::string(preset->id));
        const EngineProfile p = preset->profile();
        const float rpm = p.idleRpm + (p.redlineRpm - p.idleRpm) * 0.6f;
        const double outside = grainDb(steady(p, rpm)), full = grainDb(atMicrophone(p, rpm));
        MESSAGE(std::string(preset->id) << " : grain dehors " << outside << " dB, à fond au micro " << full << " dB");
        CHECK(outside > -51.0);
        CHECK(full > -45.0);
    }
}

TEST_CASE("un moteur irrégulier a des sous-harmoniques") {
    const double cycleHz = 2000.0 / 120.0;
    const Samples x = steady(profileOf("v8_cross_plane"), 2000.0f);
    double between = 0.0;
    for (int k = 2; k <= 7; ++k) between = std::max(between, powerAt(x, cycleHz * k));
    CHECK(between / powerAt(x, cycleHz * 8) > 0.01);
}

TEST_CASE("pas de repliement en haut du spectre") {
    for (const Preset* preset : allPresets()) {
        INFO(std::string(preset->id));
        const EngineProfile p = preset->profile();
        const double high = highBandDb(steady(p, p.redlineRpm), 14000.0);
        INFO(high << " dB au-dessus de 14 kHz");
        CHECK(high < -25.0);
    }
}

TEST_CASE("moteur coupé : silence après un fondu") {
    EngineSound core(kRate);
    core.setVolume(0.8f);
    core.setTargetRpm(3000.0f);
    Samples running(kRate);
    core.render(running.data(), kRate);
    core.setTargetRpm(0.0f);
    Samples fading(kRate);
    core.render(fading.data(), kRate);
    CHECK(core.isSilent());
    CHECK(worstJump(fading) < 0.2f);
    CHECK(peak(slice(fading, fading.size() - 100, fading.size())) <= 1e-3f);
}

TEST_CASE("le son reprend après un moteur à l'arrêt") {
    EngineSound core(48000);
    core.setVolume(0.7f);
    Samples idle(48000 * 2);
    core.setTargetRpm(0.0f);
    core.render(idle.data(), static_cast<int>(idle.size()));
    CHECK(core.isSilent());
    CHECK(peak(idle) == 0.0f);
    core.setTargetRpm(2000.0f);
    CHECK_FALSE(core.isSilent());
    Samples running(48000);
    core.render(running.data(), 48000);
    CHECK(rms(running) > 0.05);
}

TEST_CASE("changer de moteur ne fait pas de clic") {
    EngineSound core(kRate);
    core.setVolume(0.8f);
    core.setTargetRpm(3000.0f);
    Samples first(kRate);
    core.render(first.data(), kRate);
    core.setProfile(profileOf("v8_cross_plane"));
    Samples switching(kRate);
    core.render(switching.data(), kRate);
    CHECK(worstJump(switching) < 0.2f);
    CHECK(peak(slice(switching, switching.size() - kRate / 4, switching.size())) > 0.01f);
}

TEST_CASE("fonctionne au taux natif des navigateurs") {
    for (int rate : {48000, 96000}) {
        for (const Preset* preset : allPresets()) {
            INFO(preset->id);
            EngineSound core(rate);
            core.setProfile(preset->profile());
            core.setVolume(0.7f);
            core.setTargetRpm(3000.0f);
            Samples out(static_cast<std::size_t>(rate) * 3);
            core.render(out.data(), static_cast<int>(out.size()));
            const Samples played = slice(out, rate / 2, out.size());
            CHECK(std::none_of(played.begin(), played.end(), [](float s) { return std::isnan(s); }));
            CHECK(peak(played) < 0.99f);
            CHECK(rms(played) > 0.002);
        }
    }
}

TEST_CASE("le rendu n'alloue jamais de mémoire") {
    // Le plus chargé : tout activé, avec changement de moteur en plein rendu.
    EngineConfig config;
    config.cylinders = 12;
    config.layout = Layout::V;
    config.exhaust = Exhaust::Straight;
    config.aspiration = Aspiration::Turbo;
    config.pops = PopLevel::Strong;
    const EngineProfile big = config.toProfile();
    const EngineProfile other = profileOf("diesel_four");
    EngineSound core(kRate);
    core.setProfile(big);
    core.setVolume(0.8f);
    Samples out(kRate);
    const long before = g_allocations.load();
    for (int i = 0; i < 40; ++i) {
        core.setTargetRpm(i % 2 == 0 ? 7000.0f : 1200.0f);
        if (i == 20) core.setProfile(other);
        core.render(out.data(), 4096);
    }
    CHECK(g_allocations.load() == before);
}

TEST_CASE("assez léger pour un autoradio") {
    EngineSound core(kRate);
    core.setTargetRpm(4000.0f);
    Samples out(static_cast<std::size_t>(kRate) * 10);
    const auto started = std::chrono::steady_clock::now();
    core.render(out.data(), static_cast<int>(out.size()));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    CHECK(seconds < 2.0);
    MESSAGE("Coût : " << seconds / 10.0 * 100.0 << " % d'un cœur");
}

namespace {

constexpr double kNoiseCombDb = 8.0;

/** Moteur tenu à ce régime et ce remplissage, sans la première seconde. */
Samples held(const EngineProfile& p, float rpm, float load, Listener listener = Listener::Outside, float seconds = 4.0f) {
    EngineSound core(kRate);
    core.setProfile(p);
    core.setVolume(0.7f);
    core.setListener(listener);
    core.setTargetRpm(rpm);
    core.setDrive(load, 0.0f, false, false);
    Samples out(static_cast<std::size_t>(seconds * kRate));
    core.render(out.data(), static_cast<int>(out.size()));
    return slice(out, kRate, out.size());
}

/**
 * Hauteur des raies au-dessus du fond (dB) entre deux fréquences, sur des fenêtres courtes : la
 * lente dérive du régime étalerait les raies sur une longue fenêtre et les cacherait.
 * Un simple bruit donne environ 8 dB.
 */
double combDb(const Samples& x, double fromHz, double toHz) {
    constexpr std::size_t kWindow = 8192;
    const double resolution = static_cast<double>(kRate) / static_cast<double>(kWindow);
    std::vector<double> scores;
    for (std::size_t start = 0; start + kWindow <= x.size() && scores.size() < 6; start += kWindow * 2) {
        const Samples part = slice(x, start, start + kWindow);
        std::vector<double> bins;
        for (double hz = fromHz; hz < toHz; hz += resolution) bins.push_back(powerAt(part, hz));
        std::sort(bins.begin(), bins.end());
        const double top = bins[static_cast<std::size_t>(static_cast<double>(bins.size()) * 0.98)];
        scores.push_back(10.0 * std::log10(top / bins[bins.size() / 2]));
    }
    std::sort(scores.begin(), scores.end());
    return scores[scores.size() / 2];
}

}  // namespace

// Le défaut « fermeture éclair » : des raies aussi nettes à 3 kHz qu'à 300 Hz. Le défaut inverse,
// trouvé ensuite par un audit : plus aucune raie au-dessus de 800 Hz. Mesuré sur de vrais moteurs entre
// 1,5 et 3,5 kHz : de 8,7 à 17,1 dB (GT500, Cobra, MX-5, 106, S550, GTV6, RC F, S2000).
TEST_CASE("les raies s'effacent progressivement vers les aigus, sans disparaître") {
    EngineConfig big;
    big.cylinders = 8;
    big.layout = Layout::CrossPlane;
    big.displacementCc = 7000;
    big.boreMm = 99;
    big.redlineRpm = 6000;
    big.exhaust = Exhaust::Sport;
    for (float rpm : {2500.0f, 4500.0f}) {
        INFO(rpm);
        const Samples x = held(big.toProfile(), rpm, 1.0f);
        const double low = combDb(x, 100.0, 800.0);
        const double high = combDb(x, 1500.0, 3500.0);
        MESSAGE("raies à " << rpm << " tr/min : " << low << " dB en bas, " << high << " dB en haut");
        CHECK(high > 8.5);
        CHECK(high < 18.0);
        CHECK(low > high + 6.0);
    }
}

TEST_CASE("le silencieux ne suit pas le régime : l'énergie reste dans les mêmes bosses") {
    // Un timbre qui monte tout entier avec la hauteur, c'est un jouet. À deux fois le régime, dix-neuf vrais échappements gardent leurs bosses à leur place
    // à peu près autant qu'ils les montent d'une octave : le rapport de ces deux écarts va de 0,6 à 1,7 (médiane 1,0) ; celui d'un jouet dépasse 10.
    // Tout près de la sortie, pour n'entendre qu'elle : le bloc, lui, monte vraiment avec le régime.
    const EngineProfile p = profileOf("v8_cross_plane");
    const Point3& outlet = p.car.sources[static_cast<std::size_t>(Source::ExhaustA)].at;
    const auto heard = [&p, &outlet](float rpm) {
        EngineSound core(kRate);
        core.setProfile(p);
        core.setVolume(0.7f);
        core.setListenerPosition(outlet.x - 0.7f, outlet.y + 0.7f, outlet.z + 0.1f);
        core.setTargetRpm(rpm);
        core.setDrive(1.0f, 0.0f, false, false);
        Samples out(kRate * 4);
        core.render(out.data(), kRate * 4);
        return slice(out, kRate, out.size());
    };
    // Au-dessus de 250 Hz, pour ne pas compter les premiers rangs, qui montent forcément avec le régime. Six octaves, en tiers.
    const Samples slow = heard(2000.0f);
    const Samples fast = heard(4000.0f);
    const auto low = thirdOctaves(slow, 250.0, 15), high = thirdOctaves(fast, 250.0, 15);
    const double same = shapeGap(low, high, 0), octave = shapeGap(low, high, 3);
    // Le jouet : le même son, lu deux fois plus vite.
    Samples toy;
    for (std::size_t i = 0; i + 1 < slow.size(); i += 2) toy.push_back(slow[i]);
    const auto toyBands = thirdOctaves(toy, 250.0, 15);
    const double toySame = shapeGap(low, toyBands, 0), toyOctave = shapeGap(low, toyBands, 3);
    MESSAGE("de 2000 à 4000 tr/min, écart de forme : " << same << " dB à la même hauteur, " << octave << " une octave plus haut ; un jouet : " << toySame << " et " << toyOctave);
    CHECK(same < 1.7 * octave);
    CHECK(toySame > 5.0 * toyOctave);
}

TEST_CASE("plein gaz, le moteur est bien plus fort que pied léger, même dans la durée") {
    const EngineProfile p = profileOf("four_cyl_sport");
    EngineSound core(kRate);
    core.setProfile(p);
    core.setVolume(0.7f);
    core.setTargetRpm(3500.0f);
    // En dB(A) : la sortie resserre les écarts, et l'oreille n'entend pas les graves d'un pied léger à leur niveau.
    Samples out(kRate * 8);
    core.setDrive(1.0f, 0.0f, false, false);
    core.render(out.data(), static_cast<int>(out.size()));
    const double full = static_cast<double>(core.levelDbA()), fullOut = heardRms(slice(out, out.size() - kRate, out.size()));
    core.setDrive(0.2f, 0.0f, false, false);
    core.render(out.data(), static_cast<int>(out.size()));
    const double light = static_cast<double>(core.levelDbA()), lightOut = heardRms(slice(out, out.size() - kRate, out.size()));
    MESSAGE("plein gaz " << full << " dB(A), pied léger " << light << " ; à la sortie, " << 20.0 * std::log10(fullOut / lightOut) << " dB");
    CHECK(full > light + 8.0);
    CHECK(fullOut > lightOut * 1.6);
}

TEST_CASE("régler la cylindrée pendant que le moteur tourne ne coupe pas le son") {
    EngineConfig c;
    EngineSound core(kRate);
    core.setProfile(c.toProfile());
    core.setVolume(0.7f);
    core.setTargetRpm(3000.0f);
    Samples out(kRate);
    core.render(out.data(), kRate);
    Samples block(1024);
    float lowest = 1.0f;
    for (int cc = 2000; cc < 3000; cc += 50) {
        c.displacementCc = cc;
        core.setProfile(c.toProfile());
        core.render(block.data(), 1024);
        lowest = std::min(lowest, peak(block));
        CHECK(worstJump(block) < 0.3f);
    }
    CHECK(lowest > 0.02f);
}

TEST_CASE("chaque position d'écoute s'entend") {
    const EngineProfile p = profileOf("four_cyl_sport");
    const auto brightnessAt = [&p](Listener listener) {
        const Samples x = held(p, 4000.0f, 1.0f, listener);
        return slopeRms(x) / rms(x);
    };
    const double outside = brightnessAt(Listener::Outside);
    CHECK(brightnessAt(Listener::Cabin) < outside);
    CHECK(brightnessAt(Listener::EngineBay) > outside);
}

TEST_CASE("le vent et les pneus montent avec la vitesse") {
    const auto noiseAt = [](float speed) {
        EngineSound core(kRate);
        core.setVolume(0.7f);
        core.setTargetRpm(1500.0f);
        core.setDrive(0.3f, 0.0f, false, false);
        core.setRoad(speed, 0.0f);
        Samples out(kRate * 2);
        core.render(out.data(), static_cast<int>(out.size()));
        return rms(slice(out, kRate, out.size()));
    };
    CHECK(noiseAt(50.0f) > noiseAt(0.0f));
}

TEST_CASE("le démarreur s'entend sans explosions") {
    EngineSound core(kRate);
    core.setVolume(0.7f);
    core.setTargetRpm(240.0f);
    core.setDrive(0.0f, 0.0f, true, true);
    core.setStarter(true, true);
    Samples out(kRate);
    core.render(out.data(), kRate);
    CHECK(rms(slice(out, kRate / 4, out.size())) > 0.01);
    CHECK(core.pops() == 0u);
}

TEST_CASE("le rendu reste léger, même à douze cylindres") {
    EngineConfig c;
    c.cylinders = 12;
    c.layout = Layout::V;
    c.exhaust = Exhaust::Straight;
    c.aspiration = Aspiration::Turbo;
    c.pops = PopLevel::Strong;
    EngineSound core(kRate);
    core.setProfile(c.toProfile());
    core.setTargetRpm(7000.0f);
    core.setDrive(1.0f, 1.0f, false, false);
    core.setRoad(60.0f, 0.0f);
    core.setListener(Listener::Cabin);
    Samples out(static_cast<std::size_t>(kRate) * 5);
    const auto started = std::chrono::steady_clock::now();
    core.render(out.data(), static_cast<int>(out.size()));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    CHECK(seconds < 1.0);
    MESSAGE("Coût à 12 cylindres : " << seconds / 5.0 * 100.0 << " % d'un cœur");
}

namespace {

/** Niveau sur des tranches de 4 ms. */
std::vector<double> envelope(const Samples& x) {
    constexpr std::size_t kFrame = 176;
    std::vector<double> levels;
    for (std::size_t at = 0; at + kFrame <= x.size(); at += kFrame) levels.push_back(rms(slice(x, at, at + kFrame)));
    return levels;
}

double percentile(std::vector<double> values, double share) {
    std::sort(values.begin(), values.end());
    return values[static_cast<std::size_t>(static_cast<double>(values.size() - 1) * share)];
}

/** Le moteur conduit par le modèle, pied au plancher, au point mort : il finit sur le rupteur. */
Samples onLimiter(const Powertrain& powertrain, unsigned* pops = nullptr) {
    DrivingModel model(powertrain);
    EngineSound core(kRate);
    core.setProfile(powertrain.profile());
    core.setVolume(0.7f);
    Samples out(static_cast<std::size_t>(kRate) * 6);
    constexpr int kBlock = 128;
    const double dt = static_cast<double>(kBlock) / kRate;
    for (std::size_t done = 0; done + kBlock <= out.size(); done += kBlock) {
        model.stepNeutral(dt, 1.0);
        core.setTargetRpm(static_cast<float>(model.rpm()));
        core.setDrive(static_cast<float>(model.load()), static_cast<float>(model.boost()), model.cut(), false);
        core.render(out.data() + done, kBlock);
    }
    if (pops != nullptr) *pops = core.pops();
    return slice(out, out.size() - kRate * 3, out.size());
}

/** Part du sifflement du turbo dans ce qu'on entend (dB) : la bande où il se trouve, par rapport à tout le signal. */
double whistleLevel(Listener listener, float bar, double fromHz = 4000.0, double toHz = 13000.0) {
    EngineConfig c;
    c.aspiration = Aspiration::Turbo;
    c.boostBar = bar;
    EngineSound core(kRate);
    core.setProfile(c.toProfile());
    core.setVolume(0.7f);
    core.setListener(listener);
    core.setTargetRpm(4500.0f);
    core.setDrive(1.0f, 1.0f, false, false);
    Samples out(kRate * 5);
    core.render(out.data(), static_cast<int>(out.size()));
    const Samples last = slice(slice(out, out.size() - kRate, out.size()), 0, 8192);
    // Le sifflement monte avec la turbine : énergie dans la bande où il se trouve.
    double energy = 0.0;
    for (double hz = fromHz; hz <= toHz; hz += 40.0) energy += powerAt(last, hz);
    double all = 0.0;
    for (std::size_t i = 0; i < last.size(); ++i) all += static_cast<double>(last[i]) * last[i];
    return 10.0 * std::log10(energy / all);
}

}  // namespace

// Le défaut du rupteur « pas réaliste » : une note tenue, à peine agitée. Un vrai rupteur coupe
// franchement : le son tombe et revient, une dizaine de fois par seconde.
TEST_CASE("le rupteur s'entend : le son tombe et revient") {
    for (const char* id : {"four_cyl_sport", "v8_cross_plane"}) {
        INFO(id);
        const std::vector<double> levels = envelope(onLimiter(findPreset(id)->powertrain()));
        const double contrast = 20.0 * std::log10(percentile(levels, 0.9) / percentile(levels, 0.1));
        MESSAGE(id << " : contraste au rupteur " << contrast << " dB");
        CHECK(contrast > 8.0);
    }
}

TEST_CASE("le rupteur ne déclenche pas la décharge du turbo") {
    // Le papillon reste ouvert : aucune raison de décharger, seul un vrai lever de pied le fait.
    const Powertrain p = findPreset("hot_hatch_turbo")->powertrain();
    EngineSound core(kRate);
    core.setProfile(p.profile());
    core.setVolume(0.7f);
    core.setTargetRpm(6000.0f);
    core.setDrive(1.0f, 1.0f, false, false);
    Samples block(kRate);
    core.render(block.data(), kRate);
    core.render(block.data(), kRate);
    for (int i = 0; i < 20; ++i) {
        core.setDrive(1.0f, 1.0f, i % 2 == 0, false);
        core.render(block.data(), 2205);
        REQUIRE(core.turboRelease() == 0.0f);
    }
    core.setDrive(0.0f, 1.0f, false, false);
    core.render(block.data(), 4410);
    CHECK(core.turboRelease() > 0.05f);
}

TEST_CASE("la détonation à la reprise du rupteur dépend du réglage") {
    Powertrain p = findPreset("v8_cross_plane")->powertrain();
    p.engine.pops = PopLevel::Off;
    unsigned none = 0, strong = 0;
    onLimiter(p, &none);
    p.engine.pops = PopLevel::Strong;
    onLimiter(p, &strong);
    CHECK(none == 0u);
    CHECK(strong > 3u);
}

TEST_CASE("le sifflement du turbo dépend d'où l'on écoute") {
    // À pleine pression, la turbine siffle vers 7,1 kHz : son niveau à cette place, ses voisines ôtées. Face aux seules voisines, on mesurerait
    // aussi le souffle qui la masque, et l'habitacle en a peu.
    const auto whistleDb = [](Listener listener) {
        // Dans une vraie voiture : un moteur seul n'a ni cloison ni distances, et son « habitacle » ne retient rien.
        Powertrain car;
        car.engine.aspiration = Aspiration::Turbo;
        car.engine.boostBar = 1.0f;
        EngineSound core(kRate);
        core.setProfile(car.profile());
        core.setVolume(0.7f);
        core.setListener(listener);
        core.setTargetRpm(4500.0f);
        core.setDrive(1.0f, 1.0f, false, false);
        Samples out(kRate * 6);
        core.render(out.data(), static_cast<int>(out.size()));
        const Samples last = slice(out, out.size() - 16384, out.size());
        const auto band = [&last](double from, double to) {
            double sum = 0.0;
            int count = 0;
            for (double hz = from; hz <= to; hz += 10.0, ++count) sum += powerAt(last, hz);
            return sum / count;
        };
        const double line = band(6900.0, 7300.0) - 0.5 * (band(5600.0, 6400.0) + band(7800.0, 8600.0));
        double energy = 0.0;
        for (const float v : last) energy += static_cast<double>(v) * static_cast<double>(v);
        // powerAt n'est pas étalonné : le même facteur aux deux places. Le sonomètre rend le niveau que la sortie a comprimé.
        return static_cast<double>(core.levelDbA()) + 10.0 * std::log10(std::max(line, 1e-12) / energy);
    };
    const double cabin = whistleDb(Listener::Cabin);
    const double front = whistleDb(Listener::Front);
    MESSAGE("sifflement : devant " << front << " dB, habitacle " << cabin << " dB (même référence)");
    // Il sort par l'admission, à l'avant, et l'habitacle retient ces aigus.
    CHECK(front > cabin + 10.0);
}

TEST_CASE("les soupapes s'entendent sous le capot, à peine dehors") {
    const EngineProfile p = profileOf("four_cyl_sport");
    const auto hiss = [&p](Listener listener) {
        const Samples x = held(p, p.idleRpm, 0.2f, listener);
        Samples d(x.size(), 0.0f);
        for (std::size_t i = 3; i < x.size(); ++i) d[i] = x[i] - 3.0f * x[i - 1] + 3.0f * x[i - 2] - x[i - 3];
        return rms(d);
    };
    CHECK(hiss(Listener::EngineBay) > hiss(Listener::Outside) * 2.0);
}

TEST_CASE("plus de pression, une turbine plus rapide : le sifflement monte") {
    CHECK(whistleLevel(Listener::EngineBay, 2.5f, 7500.0, 10000.0) > whistleLevel(Listener::EngineBay, 0.5f, 7500.0, 10000.0));
}

// Le défaut « métal qui claque » : des salves de bruit aiguës, à niveau fixe, à chaque mouvement de
// soupape. Quand l'échappement se fait discret à bas régime, elles passaient devant. De vrais ralentis en ont, une par explosion : cette mesure y donne
// 1,2 à 4,0 à l'échappement (médiane 1,5), et 1,3 à 3,6 devant le bloc (médiane 2,1).
// Pied levé, l'injection est coupée : les cylindres pompent, pareils à chaque cycle. Sur quinze vraies retombées au micro de l'échappement, ce qui change
// d'un cycle à l'autre, de 90 à 700 Hz, est à -13,5 dB(A) du tout en médiane, et de -15 à -10 pour la moitié d'entre elles ; à -3 pour un V12 dont le
// calculateur laisse passer du carburant. Un résidu tiré au hasard plus d'un cycle sur deux en faisait un grondement désordonné, à -6,5 dB.
// Contre-épreuve : `kCoastLit` à 0,6.
TEST_CASE("pied levé, un moteur redescend régulièrement, sauf réglé pour pétarader") {
    const auto irregularDb = [](const char* id, PopLevel pops) {
        constexpr int kCycle = 1024, kCycles = 64, kSize = kCycle * kCycles;
        EngineProfile p = profileOf(id);
        p.pops = pops;
        EngineSound core(kRate);
        core.setProfile(p);
        core.setVolume(0.7f);
        core.setListener(Listener::Microphone);
        // Un cycle tient en 1024 échantillons : tout ce qui se répète tombe sur un multiple de la 64e raie, le reste entre elles.
        core.setTargetRpm(120.0f * kRate / kCycle);
        core.setDrive(0.0f, 0.0f, false, false, 0.0f);
        Samples out(static_cast<std::size_t>(kRate + kSize));
        core.render(out.data(), static_cast<int>(out.size()));
        acoustics::AWeighting heard;
        heard.init(static_cast<float>(kRate));
        for (float& v : out) v = static_cast<float>(heard.process(static_cast<double>(v)));
        std::vector<float> re(kSize), im(kSize, 0.0f);
        for (int i = 0; i < kSize; ++i) re[static_cast<std::size_t>(i)] = out[static_cast<std::size_t>(kRate + i)] * static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / kSize));
        dsp::Fft fft;
        fft.init(kSize);
        fft.transform(re.data(), im.data(), false);
        double between = 0.0, all = 0.0;
        for (int k = 20 * kSize / kRate; k < kSize / 2; ++k) {
            const std::size_t at = static_cast<std::size_t>(k);
            const double power = static_cast<double>(re[at]) * re[at] + static_cast<double>(im[at]) * im[at];
            all += power;
            const int off = k % kCycles;
            const double hz = static_cast<double>(k) * kRate / kSize;
            if (hz > 90.0 && hz < 700.0 && off > 3 && off < kCycles - 3) between += power;
        }
        return 10.0 * std::log10(between / all);
    };
    // Un V12 n'y est pas : ses douze aspirations égales s'annulent si bien qu'une seule explosion s'y entend seule.
    for (const char* id : {"four_cyl_sport", "hot_hatch_na", "v8_cross_plane", "flat_six", "v8_supercharged"}) {
        const double plain = irregularDb(id, PopLevel::Off), tuned = irregularDb(id, PopLevel::Strong);
        MESSAGE(std::string(id) << " : ce qui change d'un cycle à l'autre à " << plain << " dB du tout, " << tuned << " réglé pour pétarader");
        CHECK(plain < -9.5);
        CHECK(plain > -20.0);
        CHECK(tuned > plain + 4.0);
    }
}

TEST_CASE("au ralenti, pas de salves dans les aigus") {
    for (const char* id : {"four_cyl_sport", "city_14", "v8_cross_plane", "v12"}) {
        INFO(id);
        const EngineProfile p = profileOf(id);
        const Samples x = held(p, p.idleRpm, 0.2f);
        Samples hiss(x.size(), 0.0f);
        for (std::size_t i = 3; i < x.size(); ++i) hiss[i] = x[i] - 3.0f * x[i - 1] + 3.0f * x[i - 2] - x[i - 3];
        const std::vector<double> levels = envelope(hiss);
        const double punch = percentile(levels, 0.97) / percentile(levels, 0.4);
        MESSAGE(id << " : salves " << punch);
        CHECK(punch < 2.1);
    }
}

// Le défaut « bruit blanc derrière le moteur » : un souffle à niveau presque fixe, sans rythme, jusqu'en haut du
// spectre. De vrais ralentis ont de -15,5 à -26 dB entre 8-16 kHz et 500-2000 Hz (Saxo, MX-5, 107, RC F, Cobra) ;
// le défaut donnait de -5 à -9 dB. Contre-épreuve : le test échoue sans `kNoiseTopHz`.
TEST_CASE("au ralenti, pas de bruit blanc derrière le moteur") {
    const auto bandPower = [](const Samples& x, double from, double to) {
        double sum = 0.0;
        const Samples head = slice(x, 0, 16384);
        for (double hz = from; hz < to; hz += 50.0) sum += powerAt(head, hz);
        return sum;
    };
    for (const char* id : {"four_cyl_sport", "city_14", "v8_cross_plane", "v12"}) {
        INFO(id);
        const EngineProfile p = profileOf(id);
        const Samples x = held(p, p.idleRpm, 0.1f);
        const double air = 10.0 * std::log10(bandPower(x, 8000.0, 16000.0) / bandPower(x, 500.0, 2000.0));
        MESSAGE(id << " : 8-16 kHz à " << air << " dB sous 500-2000 Hz");
        CHECK(air < -11.0);
    }
}

namespace {

/** Le démarrage tel que le joue le site : contact, démarreur, le moteur qui prend. */
Samples starting(const char* id, Listener listener = Listener::EngineBay) {
    const Powertrain powertrain = findPreset(id)->powertrain();
    DrivingModel model(powertrain);
    model.halt();
    model.crank();
    EngineSound core(kRate);
    core.setProfile(powertrain.profile());
    core.setVolume(0.7f);
    // De près, comme les enregistrements sur lesquels le démarreur est calé.
    core.setListener(listener);
    Samples sound(static_cast<std::size_t>(kRate) * 5);
    constexpr int kBlock = 128;
    const double dt = static_cast<double>(kBlock) / kRate;
    for (std::size_t done = 0; done + kBlock <= sound.size(); done += kBlock) {
        model.stepNeutral(dt, 0.0);
        core.setTargetRpm(static_cast<float>(model.rpm()));
        core.setDrive(static_cast<float>(model.load()), static_cast<float>(model.boost()), model.cut(), model.cranking());
        core.setStarter(model.starterPowered(), model.starterMeshed(), static_cast<float>(model.starterLoad()));
        core.render(sound.data() + done, kBlock);
    }
    return sound;
}

/** Régime moyen pendant le lancement, en laissant passer le premier effort. */
double crankingRpm(const char* id) {
    DrivingModel model(findPreset(id)->powertrain());
    model.halt();
    model.crank();
    double sum = 0.0;
    int samples = 0;
    for (double t = 0.0; model.cranking(); t += 0.001) {
        model.stepNeutral(0.001, 0.0);
        if (t > 0.25) {
            sum += model.rpm();
            ++samples;
        }
    }
    return sum / samples;
}

/** Ressemblance du niveau avec lui-même, décalé de `lag` tranches de 4 ms. */
double selfSimilarity(const std::vector<double>& levels, std::size_t lag) {
    double mean = 0.0;
    for (double level : levels) mean += level;
    mean /= static_cast<double>(levels.size());
    double top = 0.0, bottom = 0.0;
    for (std::size_t i = 0; i < levels.size(); ++i) bottom += (levels[i] - mean) * (levels[i] - mean);
    for (std::size_t i = 0; i + lag < levels.size(); ++i) top += (levels[i] - mean) * (levels[i + lag] - mean);
    return top / bottom;
}

}  // namespace

// Le défaut « aspirateur » : une nappe de souffle régulière. Un vrai démarreur bat au rythme des
// compressions : 8,3 Hz mesurés sur un 4 cylindres de 1,8 L, 11,9 Hz sur un V8 de 5,4 L.
TEST_CASE("le démarreur bat au rythme des compressions") {
    for (const char* id : {"four_cyl_sport", "inline_six", "v8_cross_plane", "diesel_four"}) {
        INFO(id);
        const double rpm = crankingRpm(id);
        const double beatHz = rpm / 120.0 * findPreset(id)->config.cylinders;
        const Samples cranking = slice(starting(id), kRate / 10, kRate * 65 / 100);
        const std::vector<double> levels = envelope(cranking);
        const std::size_t lag = static_cast<std::size_t>(1.0 / beatHz / 0.004 + 0.5);
        const double onBeat = selfSimilarity(levels, lag);
        const double offBeat = selfSimilarity(levels, lag / 2);
        MESSAGE(id << " : " << rpm << " tr/min, " << beatHz << " Hz, ressemblance " << onBeat << " sur le rythme, " << offBeat << " à contretemps");
        CHECK(onBeat > offBeat + 0.1);
    }
}

// Le régime n'est pas imposé : il vient du moteur électrique et des compressions, et il rejoint
// ce qu'on mesure sur de vrais démarrages (250 tr/min pour un 1.8, 180 pour un 5.4).
TEST_CASE("le régime de lancement vient de la mécanique") {
    const double small = crankingRpm("four_cyl_sport");
    CHECK(small > 220.0);
    CHECK(small < 310.0);
    CHECK(crankingRpm("v8_cross_plane") < small);
    CHECK(crankingRpm("v8_cross_plane") > 150.0);
}

TEST_CASE("chaque moteur a son démarreur") {
    const StarterSpec small = findPreset("city_14")->profile().starter;
    const StarterSpec big = findPreset("v8_cross_plane")->profile().starter;
    CHECK(small.kind == StarterKind::Reduction);
    CHECK(big.kind == StarterKind::Direct);
    CHECK(big.powerKw > small.powerKw);
    CHECK(big.ringTeeth > small.ringTeeth);
    CHECK(small.helixDeg > big.helixDeg);
    CHECK(findPreset("electric")->profile().starter.powerKw == 0.0f);
}

TEST_CASE("tous les moteurs démarrent") {
    std::size_t count = 0;
    const Preset* all = presets(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (all[i].electric) continue;
        INFO(all[i].id);
        DrivingModel model(all[i].powertrain());
        model.halt();
        model.crank();
        double top = 0.0;
        for (int step = 0; step < 300; ++step) {
            model.stepNeutral(0.01, 0.0);
            top = std::max(top, model.rpm());
        }
        CHECK_FALSE(model.cranking());
        CHECK(top > model.idleRpm());
        CHECK(model.rpm() > model.idleRpm() * 0.9);
    }
}

TEST_CASE("le solénoïde claque avant que le démarreur ne tourne") {
    const Samples sound = starting("four_cyl_sport");
    // Sur de vrais démarrages, le premier choc arrive 8 à 18 ms après la mise sous tension.
    const float clack = peak(slice(sound, 0, kRate * 25 / 1000));
    const float cranking = peak(slice(sound, kRate / 5, kRate / 2));
    MESSAGE("claquement " << clack << ", démarreur " << cranking);
    CHECK(clack > 0.15f);
    CHECK(rms(slice(sound, 0, kRate * 25 / 1000)) > 0.03);
}

TEST_CASE("le moteur démarre plus fort que son ralenti, puis redescend") {
    for (const char* id : {"four_cyl_sport", "v8_cross_plane"}) {
        INFO(id);
        // Derrière la voiture : c'est l'échappement qui monte, le bloc s'entend à peine plus.
        const Samples sound = starting(id, Listener::Outside);
        // En niveau pondéré A : la sortie suit ce que l'oreille reçoit, si bien qu'un ralenti plus grave ressort plus fort en valeur brute.
        const double flare = heardRms(slice(sound, kRate * 9 / 10, kRate * 14 / 10));
        const double idle = heardRms(slice(sound, kRate * 4, kRate * 5));
        MESSAGE(std::string(id) << " : la prise vaut " << flare / idle << " fois le ralenti");
        CHECK(flare > idle * 1.2);
    }
}

TEST_CASE("le démarreur dépend d'où l'on écoute") {
    const auto starterAt = [](Listener listener) {
        EngineSound core(kRate);
        core.setVolume(0.7f);
        core.setListener(listener);
        core.setTargetRpm(250.0f);
        core.setDrive(0.0f, 0.0f, true, true);
        core.setStarter(true, true);
        Samples out(kRate);
        core.render(out.data(), kRate);
        return rms(slice(out, kRate / 2, out.size()));
    };
    CHECK(starterAt(Listener::EngineBay) > starterAt(Listener::Outside) * 1.5);
}

// Valeurs mesurées sur neuf vrais démarrages (tools/analyze_starter.py). Hauteur des raies, sur des
// fenêtres courtes : une longue étale une raie qui ondule et la fait passer pour faible.
double shortWindowLinesDb(const Samples& cranking) {
    constexpr std::size_t kWindow = 1024;
    std::vector<double> heights;
    for (std::size_t at = 0; at + kWindow <= cranking.size(); at += kWindow / 2) {
        const Samples part = slice(cranking, at, at + kWindow);
        std::vector<double> bins;
        for (double hz = 400.0; hz < 3000.0; hz += static_cast<double>(kRate) / kWindow) bins.push_back(powerAt(part, hz));
        std::sort(bins.begin(), bins.end());
        heights.push_back(10.0 * std::log10(bins[bins.size() * 98 / 100] / bins[bins.size() / 2]));
    }
    std::sort(heights.begin(), heights.end());
    return heights[heights.size() / 2];
}

double bandEnergy(const Samples& x, double fromHz, double toHz) {
    double energy = 0.0;
    constexpr std::size_t kWindow = 4096;
    for (std::size_t at = 0; at + kWindow <= x.size(); at += kWindow) {
        const Samples part = slice(x, at, at + kWindow);
        for (double hz = fromHz; hz < toHz; hz += static_cast<double>(kRate) / kWindow) energy += powerAt(part, hz);
    }
    return energy;
}

// « Un vaisseau extraterrestre » : des raies trop pures. « Un ballon en latex » : rien que du frottement,
// sans raie. Un vrai démarreur est entre les deux : de 10 à 16 dB.
TEST_CASE("le démarreur a des raies, ni trop pures ni noyées") {
    for (const char* id : {"city_14", "four_cyl_sport", "v8_cross_plane", "diesel_four"}) {
        INFO(id);
        const double lines = shortWindowLinesDb(slice(starting(id), kRate / 10, kRate * 65 / 100));
        MESSAGE(id << " : raies du démarreur " << lines << " dB");
        CHECK(lines > 9.5);
        CHECK(lines < 18.0);
    }
}

// Mesuré : -5 à -30 dB sous 250 Hz, -6 à -17 dB au-dessus de 4 kHz, par rapport à 500-2000 Hz.
TEST_CASE("un démarreur chante dans les médiums, sans graves") {
    for (const char* id : {"four_cyl_sport", "v8_cross_plane"}) {
        INFO(id);
        const Samples cranking = slice(starting(id), kRate / 10, kRate * 65 / 100);
        const double mid = bandEnergy(cranking, 500.0, 2000.0) / 1500.0;
        const double low = 10.0 * std::log10(bandEnergy(cranking, 40.0, 250.0) / 210.0 / mid);
        const double top = 10.0 * std::log10(bandEnergy(cranking, 4000.0, 9000.0) / 5000.0 / mid);
        MESSAGE(id << " : graves " << low << " dB, aigus " << top << " dB (par hertz)");
        CHECK(low < -8.0);
        CHECK(top < 0.0);
    }
}

// C'est ce qui le fait « s'exprimer » : la hauteur des raies balance à chaque compression.
TEST_CASE("le lancement balance à chaque compression") {
    DrivingModel model(findPreset("four_cyl_sport")->powertrain());
    model.halt();
    model.crank();
    double low = 1e9, high = 0.0;
    for (double t = 0.0; model.cranking(); t += 0.001) {
        model.stepNeutral(0.001, 0.0);
        if (t > 0.2) {
            low = std::min(low, model.rpm());
            high = std::max(high, model.rpm());
        }
    }
    MESSAGE("régime de " << low << " à " << high << " tr/min");
    CHECK((high - low) / high > 0.25);
}

// Le défaut « un DJ qui fait drifter un CD » : un volume constant et une seule note, forte, qui glisse.
// Dans de vrais démarreurs, le volume bat de 6 à 13 dB à chaque compression, et l'énergie est dans
// les harmoniques vers 1 à 1,5 kHz, plus que dans la raie fondamentale.
TEST_CASE("le démarreur bat en volume, sur des harmoniques") {
    for (const char* id : {"city_14", "four_cyl_sport", "v8_cross_plane", "diesel_four"}) {
        INFO(id);
        const Samples cranking = slice(starting(id), kRate / 10, kRate * 65 / 100);
        const std::vector<double> levels = envelope(cranking);
        const double contrast = 20.0 * std::log10(percentile(levels, 0.9) / percentile(levels, 0.1));
        const double fundamental = bandEnergy(cranking, 400.0, 800.0) / 400.0;
        const double harmonics = bandEnergy(cranking, 900.0, 1600.0) / 700.0;
        MESSAGE(id << " : contraste " << contrast << " dB, fondamentale/harmoniques " << 10.0 * std::log10(fundamental / harmonics) << " dB");
        CHECK(contrast > 7.0);
        CHECK(contrast < 24.0);
        CHECK(fundamental < harmonics * 1.6);
    }
}
