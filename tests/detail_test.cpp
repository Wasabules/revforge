// Le détail du calcul (`EngineSound::setDetail`) : le même moteur à demi-cadence, et le passage de l'un à l'autre sans que rien ne l'annonce.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "doctest.h"
#include "acoustics.hpp"
#include "dsp.hpp"
#include "exhaust_line.hpp"
#include "intake_path.hpp"
#include "revforge.h"
#include "revforge/engine_sound.hpp"
#include "revforge/presets.hpp"

extern std::atomic<long> g_allocations;

using namespace revforge;

namespace {

constexpr int kRate = 48000;
constexpr int kTick = 400;  // un état du véhicule toutes les 400 images : 120 par seconde

/** Une vraie voiture lancée, puis tenue à un filet de gaz : ce qu'un jeu envoie, une fois pour toutes. */
struct Trip {
    std::vector<unsigned char> setup;
    std::vector<std::vector<unsigned char>> frames;
};

const Trip& tripOf(const std::string& preset) {
    static std::map<std::string, Trip> trips;
    Trip& trip = trips[preset];
    if (!trip.frames.empty()) return trip;
    revforge_vehicle* car = revforge_vehicle_create(preset.c_str(), -1, -1, nullptr);
    revforge_terrain* ground = revforge_terrain_create_flat(0, 0, nullptr);
    REQUIRE(car != nullptr);
    REQUIRE(ground != nullptr);
    revforge_vehicle_controls controls{};
    controls.brake = 1.0f;
    const auto run = [&](double seconds, double rate) {
        for (int i = 0; i < static_cast<int>(seconds * rate); ++i) revforge_vehicle_step_alone(car, 1.0 / rate, &controls, ground);
    };
    run(1.0, 240.0);
    controls.brake = 0.0f;
    controls.throttle = 0.6f;
    run(5.0, 240.0);
    controls.throttle = 0.25f;
    trip.setup.resize(static_cast<std::size_t>(revforge_sound_setup_bytes()));
    revforge_vehicle_sound_setup(car, trip.setup.data(), trip.setup.size());
    for (int i = 0; i < 6 * 120; ++i) {
        revforge_vehicle_step_alone(car, 1.0 / 120.0, &controls, ground);
        trip.frames.emplace_back(static_cast<std::size_t>(revforge_sound_frame_bytes()));
        revforge_vehicle_sound_frame(car, trip.frames.back().data(), trip.frames.back().size());
    }
    revforge_vehicle_destroy(car);
    revforge_terrain_destroy(ground);
    return trip;
}

struct Change {
    int at;  // en images, un multiple du bloc
    int detail;
};

struct Heard {
    std::vector<float> left, right;
    std::vector<std::uint32_t> pops;
    long allocations = 0;
};

/** `aboard` : la tête à bord, sinon à 6 m derrière. `rate` : la cadence de sortie. */
Heard listen(const std::string& preset, double seconds, const std::vector<Change>& changes, bool aboard = false, int block = 400, int rate = kRate) {
    const Trip& trip = tripOf(preset);
    revforge_sound* sound = revforge_sound_create(nullptr, rate, nullptr);
    REQUIRE(sound != nullptr);
    revforge_sound_push_setup(sound, trip.setup.data(), trip.setup.size());
    revforge_sound_set_perspective(sound, 0.85f);
    if (aboard) {
        revforge_sound_set_listener(sound, REVFORGE_LISTENER_CABIN);
    } else {
        revforge_listener_pose pose{};
        pose.size = sizeof pose;
        pose.position[0] = -6.0f;
        pose.position[1] = 1.0f;
        pose.position[2] = 1.5f;
        pose.forward[0] = 1.0f;
        pose.up[2] = 1.0f;
        revforge_sound_set_listener_pose(sound, &pose);
    }
    const int count = static_cast<int>(seconds * rate) / block * block;
    Heard heard;
    heard.left.resize(static_cast<std::size_t>(count));
    heard.right.resize(static_cast<std::size_t>(count));
    heard.pops.reserve(static_cast<std::size_t>(count / block));
    std::size_t next = 0;
    for (int at = 0; at < count; at += block) {
        while (next < trip.frames.size() && static_cast<int>(next) * kTick <= at) {
            revforge_sound_push_frame(sound, trip.frames[next].data(), trip.frames[next].size());
            ++next;
        }
        for (const Change& change : changes) {
            if (change.at == at) revforge_sound_set_detail(sound, change.detail);
        }
        const long before = g_allocations.load();
        revforge_sound_render(sound, heard.left.data() + at, heard.right.data() + at, block);
        heard.allocations += g_allocations.load() - before;
        heard.pops.push_back(revforge_sound_pops(sound, nullptr));
    }
    revforge_sound_destroy(sound);
    return heard;
}

double levelDb(const std::vector<float>& x, int from, int count) {
    double sum = 0.0;
    for (int i = from; i < from + count; ++i) sum += static_cast<double>(x[static_cast<std::size_t>(i)]) * x[static_cast<std::size_t>(i)];
    return 10.0 * std::log10(sum / count + 1e-20);
}

/** Deux passe-bande à la suite, autour de `hz`. */
std::vector<float> band(const std::vector<float>& x, float hz, float q) {
    dsp::Svf first, second;
    first.set(hz, q, static_cast<float>(kRate));
    second.set(hz, q, static_cast<float>(kRate));
    std::vector<float> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        first.process(x[i]);
        second.process(first.bp);
        y[i] = second.bp;
    }
    return y;
}

/** À quel point deux sons vont ensemble, sans décalage : 1, le même ; 0, sans rapport ; −1, l'un contre l'autre. */
double accord(const std::vector<float>& a, const std::vector<float>& b, int from, int count) {
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (std::size_t i = static_cast<std::size_t>(from); i < static_cast<std::size_t>(from + count); ++i) {
        ab += static_cast<double>(a[i]) * b[i];
        aa += static_cast<double>(a[i]) * a[i];
        bb += static_cast<double>(b[i]) * b[i];
    }
    return ab / std::sqrt(aa * bb + 1e-30);
}

/** La pire milliseconde de l'aigu, de 0,2 à 0,8 s après `at`, face à sa médiane. */
double worstOverMedianDb(const std::vector<float>& x, int at) {
    const std::vector<float> sharp = band(x, 8000.0f, 1.0f);
    const int ms = kRate / 1000;
    std::vector<double> all;
    for (int i = at + 200 * ms; i < at + 800 * ms; i += ms) all.push_back(levelDb(sharp, i, ms));
    const double worst = *std::max_element(all.begin(), all.end());
    std::nth_element(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(all.size() / 2), all.end());
    return worst - all[all.size() / 2];
}

}  // namespace

TEST_CASE("détail : au complet, rien ne change au bit près, même redemandé à chaque bloc") {
    std::vector<Change> always;
    for (int at = 0; at < kRate; at += 400) always.push_back({at, REVFORGE_DETAIL_FULL});
    const Heard plain = listen("hot_hatch_turbo", 1.0, {}), asked = listen("hot_hatch_turbo", 1.0, always);
    CHECK(std::memcmp(plain.left.data(), asked.left.data(), plain.left.size() * sizeof(float)) == 0);
    CHECK(std::memcmp(plain.right.data(), asked.right.data(), plain.right.size() * sizeof(float)) == 0);
}

TEST_CASE("détail : réduit ou lointain, le même niveau dans chaque octave jusqu'à 4 kHz, et rien au-dessus de 12 kHz") {
    for (const std::string preset : {"city_14", "hot_hatch_turbo", "v8_cross_plane", "w16_hypercar"}) {
        for (const bool aboard : {false, true}) {
            const Heard full = listen(preset, 5.0, {}, aboard);
            for (const int detail : {REVFORGE_DETAIL_REDUCED, REVFORGE_DETAIL_DISTANT}) {
                const Heard less = listen(preset, 5.0, {{0, detail}}, aboard);
                const int from = kRate, count = 4 * kRate;
                CAPTURE(preset);
                CAPTURE(aboard);
                CAPTURE(detail);
                const double whole = levelDb(full.left, from, count);
                CHECK(std::fabs(levelDb(less.left, from, count) - whole) < 1.0);
                for (const float hz : {63.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f}) {
                    const double before = levelDb(band(full.left, hz, 1.4f), from, count), after = levelDb(band(less.left, hz, 1.4f), from, count);
                    CAPTURE(hz);
                    // À 30 dB sous le tout, une bande ne s'entend plus : son écart ne dit rien.
                    if (before > whole - 30.0) CHECK(std::fabs(after - before) < 2.5);
                }
                // Le miroir du suréchantillonnage : au-delà de la moitié de la demi-cadence, il ne doit rien rester.
                CHECK(levelDb(band(less.left, 17000.0f, 3.0f), from, count) < levelDb(less.left, from, count) - 50.0);
            }
        }
    }
}

TEST_CASE("détail : le passage ne s'entend ni comme un creux, ni comme un clic") {
    const int down = 2 * kRate, up = 4 * kRate;
    int listened = 0;
    for (const std::string preset : {"hot_hatch_turbo", "v8_cross_plane", "w16_hypercar", "bike_four"}) {
        for (const bool aboard : {false, true}) {
            const Heard full = listen(preset, 5.6, {}, aboard);
            const Heard moved = listen(preset, 5.6, {{down, REVFORGE_DETAIL_DISTANT}, {up, REVFORGE_DETAIL_FULL}}, aboard);
            CAPTURE(preset);
            CAPTURE(aboard);
            CHECK(moved.allocations == 0);
            // Le nouveau calcul se remplit 0,45 s, puis le fondu en dure 0,06 : le creux serait là.
            for (const int at : {down, up}) {
                CAPTURE(at);
                const int from = at + static_cast<int>(0.44 * kRate), count = static_cast<int>(0.08 * kRate);
                CHECK(std::fabs(levelDb(moved.left, from, count) - levelDb(full.left, from, count)) < 2.5);
                // Un clic remplit l'aigu d'un coup : la pire milliseconde, face à ce que fait la voiture sans passage (un rapport qui monte claque aussi).
                // Une détonation d'un rapport qui monte, tirée au sort dans chaque calcul, n'est pas un clic.
                const std::size_t first = static_cast<std::size_t>(at / 400 + 20), last = static_cast<std::size_t>(at / 400 + 100);
                if (moved.pops[first] != moved.pops[last] || full.pops[first] != full.pops[last]) continue;
                ++listened;
                CHECK(worstOverMedianDb(moved.left, at) < worstOverMedianDb(full.left, at) + 4.0);
            }
        }
    }
    CHECK(listened >= 12);
}

TEST_CASE("détail : les deux calculs tournent en phase, et le fondu mêle deux fois la même onde") {
    const int down = 2 * kRate;
    for (const std::string preset : {"hot_hatch_turbo", "v8_cross_plane", "w16_hypercar", "city_14"}) {
        const Heard full = listen(preset, 3.0, {}), moved = listen(preset, 3.0, {{down, REVFORGE_DETAIL_REDUCED}});
        // Juste après le fondu, avant que les dérives de régime, tirées à part, ne les séparent.
        const int from = down + static_cast<int>(0.52 * kRate), count = static_cast<int>(0.1 * kRate);
        CAPTURE(preset);
        CHECK(accord(band(full.left, 100.0f, 0.7f), band(moved.left, 100.0f, 0.7f), from, count) > 0.85);
    }
}

TEST_CASE("détail : la taille des blocs ne change rien, passages compris") {
    const auto play = [](int block) {
        auto sound = std::make_unique<EngineSound>(kRate);
        sound->setProfile(findPreset("hot_hatch_turbo")->profile());
        sound->setListener(Listener::Outside);
        sound->setTargetRpm(3200.0f);
        sound->setDrive(0.7f, 0.5f, false, false, 0.7f);
        sound->setRoad(25.0f, 0.0f);
        std::vector<float> out(static_cast<std::size_t>(6 * kRate));
        for (int at = 0; at < 3 * kRate; at += block) {
            if (at == 24000) sound->setDetail(Detail::Reduced);
            if (at == 60000) sound->setDetail(Detail::Distant);
            if (at == 96000) sound->setDetail(Detail::Full);
            sound->renderStereo(out.data() + at, out.data() + 3 * kRate + at, block);
        }
        return out;
    };
    const std::vector<float> one = play(480), other = play(75);
    CHECK(std::memcmp(one.data(), other.data(), one.size() * sizeof(float)) == 0);
}

TEST_CASE("détail : demandé avant le premier son, il s'entend tout de suite, et un demi-tour en plein passage reste propre") {
    const Heard less = listen("city_14", 1.0, {{0, REVFORGE_DETAIL_DISTANT}}), full = listen("city_14", 1.0, {});
    CHECK(std::fabs(levelDb(less.left, kRate / 2, kRate / 2) - levelDb(full.left, kRate / 2, kRate / 2)) < 1.5);
    // Demi-tour avant le fondu, puis au milieu du fondu.
    for (const int back : {2 * kRate + 4800, 2 * kRate + 22800}) {
        const Heard turned = listen("city_14", 4.0, {{2 * kRate, REVFORGE_DETAIL_REDUCED}, {back, REVFORGE_DETAIL_FULL}});
        const Heard plain = listen("city_14", 4.0, {});
        CAPTURE(back);
        for (int at = 2 * kRate; at + 4800 <= 4 * kRate; at += 4800) {
            CAPTURE(at);
            CHECK(std::fabs(levelDb(turned.left, at, 4800) - levelDb(plain.left, at, 4800)) < 3.0);
        }
    }
}

TEST_CASE("détail : le compte des détonations ne recule jamais") {
    std::vector<Change> changes;
    for (int k = 0; k < 8; ++k) changes.push_back({k * 31200 - k * 31200 % 400, k % 2 == 0 ? REVFORGE_DETAIL_DISTANT : REVFORGE_DETAIL_FULL});
    const Heard heard = listen("v8_cross_plane", 5.5, changes);
    for (std::size_t i = 1; i < heard.pops.size(); ++i) REQUIRE(heard.pops[i] >= heard.pops[i - 1]);
}

TEST_CASE("détail : sous 32 kHz, il n'y a plus rien à réduire") {
    const Heard plain = listen("city_14", 0.5, {}, false, 400, 24000), asked = listen("city_14", 0.5, {{0, REVFORGE_DETAIL_DISTANT}}, false, 400, 24000);
    CHECK(std::memcmp(plain.left.data(), asked.left.data(), plain.left.size() * sizeof(float)) == 0);
}

TEST_CASE("détail : un moteur préparé par morceaux a les mêmes filtres, au bit près, que calculé d'un coup") {
    const auto same = [](const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
    };
    for (const char* id : {"city_14", "w16_hypercar", "v8_cross_plane"}) {
        const Preset* preset = findPreset(id);
        REQUIRE(preset != nullptr);
        EngineProfile profile = preset->profile();
        for (const float rate : {48000.0f, 24000.0f}) {
            CAPTURE(id);
            CAPTURE(rate);
            ExhaustLine once(rate), pieces(rate);
            // Un autre moteur avant : rien de lui ne doit rester.
            pieces.begin(findPreset("hot_hatch_turbo")->profile());
            for (int i = 0; i < 9; ++i) pieces.prepare(96);
            pieces.begin(profile);
            int steps = 0;
            while (!pieces.prepare(96)) ++steps;
            CHECK(steps > 30);
            CHECK(same(once.compute(profile), pieces.compute(profile)));
            CHECK(once.gain() == pieces.gain());
            CHECK(once.lossDb(100.0, 800.0) == pieces.lossDb(100.0, 800.0));

            const IntakeGeometry geometry;
            IntakePath inlet(rate), inletPieces(rate);
            inletPieces.begin(AirFilter::Cone, geometry);
            while (!inletPieces.prepare(48)) {}
            CHECK(same(inlet.compute(AirFilter::Cone, geometry), inletPieces.compute(AirFilter::Cone, geometry)));

            acoustics::CabinPath cabin(rate), cabinPieces(rate);
            cabin.setCar(profile.car);
            cabinPieces.begin(profile.car);
            for (int i = 0; i < 20; ++i) cabinPieces.prepare(48);
            cabinPieces.setCar(profile.car);  // pris avant la fin : il finit ce qui reste
            bool equal = true;
            std::array<float, kSources> in{};
            for (int i = 0; i < 4000; ++i) {
                in.fill(i % 701 == 0 ? 1.0f : 0.0f);
                float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
                cabin.process(in, 0.1f, a, b, true);
                cabinPieces.process(in, 0.1f, c, d, true);
                equal = equal && a == c && b == d;
            }
            CHECK(equal);
        }
    }
}

TEST_CASE("changer d'isolation puis de moteur : l'habitacle qu'on préparait laisse la place à celui qui arrive") {
    // Sans rien de commencé, il n'y a rien à préparer : un pas de trop écrivait avant le premier filtre.
    acoustics::CabinPath cabin(static_cast<float>(kRate));
    const EngineProfile city = findPreset("city_14")->profile();
    CHECK(cabin.prepare(48));
    cabin.setCar(city.car);
    CHECK(cabin.prepare(48));

    // Une autre isolation sous le même moteur (l'habitacle se recalcule à part), puis un autre moteur, tout de suite ou plus tard : ce que fait le site
    // entre deux voitures presque pareilles.
    const EngineProfile truck = findPreset("iron_six_warhorse")->profile();
    EngineProfile between = city;
    between.car.insulation = truck.car.insulation == Insulation::Stripped ? Insulation::Luxury : Insulation::Stripped;
    const auto levelAfter = [&](bool inTwo, int apart) {
        EngineSound sound(kRate, 7);
        sound.setListener(Listener::Cabin);
        sound.setProfile(city);
        sound.setTargetRpm(1500.0f);
        std::vector<float> out(static_cast<std::size_t>(kRate / 2));
        sound.render(out.data(), kRate / 2);
        if (inTwo) sound.setProfile(between);
        if (apart > 0) sound.render(out.data(), apart);
        sound.setProfile(truck);
        for (int i = 0; i < 3; ++i) sound.render(out.data(), kRate / 2);
        double energy = 0.0;
        for (const float v : out) energy += static_cast<double>(v) * v;
        return 10.0 * std::log10(energy / out.size() + 1e-20);
    };
    const double straight = levelAfter(false, 0);
    CHECK(straight > -80.0);
    for (const int apart : {0, 240, 1200, 2400, 4800, 24000}) {
        CAPTURE(apart);
        CHECK(levelAfter(true, apart) == doctest::Approx(straight).epsilon(0.02));
    }
}
