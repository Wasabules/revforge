// Le trajet de l'oreille que donne un jeu (`ListenerPath`) : la note du Doppler d'un passage, avec des images et un fil du son irréguliers.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "acoustics.hpp"
#include "doctest.h"
#include "listener_path.hpp"
#include "revforge.h"

using namespace revforge;
using namespace revforge::acoustics;

namespace {

constexpr double kRate = 48000.0;
constexpr int kControl = 32;

/** Une caméra de bord de piste, à `side` m de la trajectoire : dans le repère de la voiture, c'est elle qui passe. */
struct Pass {
    double speed, side, middle;
    Point3 at(double t) const { return {static_cast<float>(speed * (middle - t)), static_cast<float>(side), 1.5f}; }
    /** La vitesse à laquelle la distance change. */
    double closing(double t) const {
        const double x = speed * (middle - t), z = 1.5;
        return -speed * x / std::sqrt(x * x + side * side + z * z);
    }
};

double distanceOf(const Point3& p) { return std::sqrt(static_cast<double>(p.x) * p.x + static_cast<double>(p.y) * p.y + static_cast<double>(p.z) * p.z); }

/** Ce que mesure un vrai navigateur : une image sur sept en prend deux, et le fil du son se réveille toutes les 32 ms, pour douze blocs. */
struct Jitter {
    static constexpr int kWake = 1536;
    std::uint32_t state = 7;
    double next() {
        state = state * 1664525u + 1013904223u;
        return static_cast<double>(state >> 8) / 16777216.0;
    }
};

/** L'écart de la note à la note exacte, en centièmes de demi-ton, au pire 1 % et au pire, une fois le trajet lancé. */
struct Wobble {
    double usual, worst, late;
};
Wobble wobbleOf(const Pass& pass, bool dated, double seconds) {
    SoundField field(static_cast<float>(kRate));
    Jitter jitter;
    double image = 0.0, arrives = 0.0;
    const auto nextImage = [&] {
        image += (jitter.next() < 0.14 ? 2.0 : 1.0) / 60.0;
        // Ce que montre l'image est daté juste ; elle part de la page entre 1 et 5 ms plus tard.
        arrives = image + 0.001 + 0.004 * jitter.next();
    };
    field.setPose(pass.at(0.0), {}, 0.0f, dated ? 100.0 : 0.0);
    double before = 0.0;
    nextImage();
    std::vector<double> distance;
    for (int n = 0; n < static_cast<int>(seconds * kRate); n += kControl) {
        if (n % Jitter::kWake == 0) {
            while (arrives * kRate <= n) {
                // Sans date, comme le jeu le faisait : trois fois la durée de l'image.
                field.setPose(pass.at(image), {}, static_cast<float>(3.0 * (image - before)), dated ? 100.0 + image : 0.0);
                before = image;
                nextImage();
            }
        }
        field.control(kControl);
        distance.push_back(distanceOf(field.position()));
    }
    // La note, face à celle du même passage un peu plus tard : le retard est constant, on le cherche.
    const double step = kControl / kRate;
    Wobble best{1e9, 1e9, 0.0};
    for (double late = 0.02; late < 0.16; late += 0.001) {
        std::vector<double> off;
        for (std::size_t i = static_cast<std::size_t>(0.6 / step); i + 1 < distance.size(); ++i) {
            const double closing = (distance[i + 1] - distance[i]) / step, t = (static_cast<double>(i) + 1.5) * step - late;
            off.push_back(1200.0 * std::fabs(std::log2((1.0 - closing / 343.0) / (1.0 - pass.closing(t) / 343.0))));
        }
        std::sort(off.begin(), off.end());
        const double usual = off[off.size() * 99 / 100];
        if (usual < best.usual) best = {usual, off.back(), late};
    }
    return best;
}

}  // namespace

TEST_CASE("trajet de l'oreille : la note d'un passage ne tremble pas, images et fil du son irréguliers") {
    // Une supersportive à 145 km/h, puis une voiture de record à 500 km/h, à 9 m de la caméra.
    for (const Pass& pass : {Pass{40.0, 9.0, 1.6}, Pass{139.0, 9.0, 1.6}}) {
        const Wobble before = wobbleOf(pass, false, 3.0), after = wobbleOf(pass, true, 3.0);
        CAPTURE(pass.speed);
        CAPTURE(before.usual);
        CAPTURE(after.usual);
        CAPTURE(after.worst);
        CAPTURE(after.late);
        // Sans date, le défaut entendu : l'essai le voit.
        CHECK(before.usual > 40.0);
        // Un passage balaie 400 centièmes à 40 m/s, 1 500 à 139 : l'écart reste sous ce qu'une oreille distingue.
        CHECK(after.usual < 15.0);
        CHECK(after.worst < 25.0);
        CHECK(after.late < 0.12);
    }
}

TEST_CASE("trajet de l'oreille : une image manquée ne l'arrête pas") {
    ListenerPath path;
    Point3 at, ear;
    double last = 0.0, slowest = 1e9, fastest = 0.0;
    int image = 0;
    for (int n = 0; n < static_cast<int>(2.0 * kRate); n += kControl) {
        const double t = n / kRate;
        for (; image / 60.0 <= t; ++image) {
            // Un à-coup de 130 ms, une seconde après le départ.
            if (image > 60 && image < 68) continue;
            path.push({{static_cast<float>(50.0 * image / 60.0), 0.0f, 1.0f}, {}, 1.0 + image / 60.0, image == 0});
        }
        path.advance(kControl / kRate, at, ear);
        if (t > 0.5) {
            const double speed = (at.x - last) * kRate / kControl;
            slowest = std::min(slowest, speed);
            fastest = std::max(fastest, speed);
        }
        last = at.x;
    }
    CAPTURE(slowest);
    CAPTURE(fastest);
    CHECK(slowest > 48.0);
    CHECK(fastest < 52.0);
}

TEST_CASE("trajet de l'oreille : un saut se franchit d'un coup, et le trajet repart aussitôt à sa vitesse") {
    ListenerPath path;
    Point3 at, ear;
    int jumps = 0, between = 0, still = 0;
    double last = 0.0;
    int image = 0;
    for (int n = 0; n < static_cast<int>(1.5 * kRate); n += kControl) {
        for (; image / 60.0 <= n / kRate; ++image) {
            const double t = image / 60.0;
            const float x = static_cast<float>(t < 0.75 ? 40.0 * t : 500.0 + 40.0 * t);
            path.push({{x, 3.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 10.0 + t, image == 0 || image == 45});
        }
        const bool jumped = path.advance(kControl / kRate, at, ear);
        jumps += jumped;
        if (at.x > 60.0f && at.x < 480.0f) ++between;
        if (n > 0.2 * kRate && !jumped && (at.x - last) * kRate / kControl < 30.0) ++still;
        last = at.x;
    }
    // Le premier est l'ouverture du trajet.
    CHECK(jumps == 2);
    CHECK(between == 0);
    CHECK(still == 0);
    CHECK(ear.y == doctest::Approx(1.0f));
}

TEST_CASE("trajet de l'oreille : après un silence, elle saute au lieu de traverser l'espace") {
    ListenerPath path;
    Point3 at, ear;
    const auto run = [&](double seconds) {
        int jumps = 0;
        for (int n = 0; n < static_cast<int>(seconds * kRate); n += kControl) jumps += path.advance(kControl / kRate, at, ear);
        return jumps;
    };
    path.push({{0.0f, 0.0f, 1.0f}, {}, 1.0, true});
    CHECK(run(3.0) == 1);
    path.push({{300.0f, 0.0f, 1.0f}, {}, 4.0, false});
    CHECK(run(0.3) == 1);
    CHECK(at.x == doctest::Approx(300.0f));
    // L'horloge du jeu s'arrête pendant une pause, le son non : la suite arrive à sa date, trois secondes plus tard. Puis elle repart de zéro.
    for (const double clock : {4.02, 0.5}) {
        run(3.0);
        int jumps = 0;
        double last = 0.0, worst = 0.0;
        for (int image = 0; image < 40; ++image) {
            path.push({{static_cast<float>(30.0 * image / 60.0), 0.0f, 1.0f}, {}, clock + image / 60.0, false});
            for (int k = 0; k < 25; ++k) {
                jumps += path.advance(kControl / kRate, at, ear);
                if (image > 8) worst = std::max(worst, std::fabs((at.x - last) * kRate / kControl - 30.0));
                last = at.x;
            }
        }
        CAPTURE(clock);
        CHECK(jumps == 1);
        CHECK(worst < 1.0);
    }
}

TEST_CASE("champ sonore : la note d'une caméra de jeu ne saute pas à 110 m, et le son du site y garde sa limite") {
    // Une sinusoïde qui s'éloigne de 30 à 230 m, à 100 m/s : sa note, mesurée par passages à zéro toutes les 20 ms.
    for (const bool far : {false, true}) {
        SoundField field(static_cast<float>(kRate));
        if (far) field.reachFar();
        field.setAmbient(0.0f);
        field.setPose({-30.0f, 0.0f, 1.5f}, {}, 0.0f);
        std::array<float, kSources> in{};
        std::vector<double> notes;
        double lastCross = -1.0, firstCross = -1.0;
        int crossings = 0, sample = 0;
        float previous = 0.0f;
        for (int n = 0; n < static_cast<int>(2.0 * kRate); ++n) {
            if (n % kControl == 0) {
                if (n % 800 == 0) field.setPose({static_cast<float>(-30.0 - 100.0 * (n + 800) / kRate), 0.0f, 1.5f}, {}, 800.0f / static_cast<float>(kRate));
                field.control(kControl);
            }
            in[static_cast<std::size_t>(Source::ExhaustA)] = static_cast<float>(std::sin(2.0 * kPi * 400.0 * n / kRate));
            float left = 0.0f, right = 0.0f;
            field.process(in, left, right);
            if (n > 0.3 * kRate && previous <= 0.0f && left > 0.0f) {
                const double cross = n - left / (left - previous);
                if (firstCross < 0.0) firstCross = cross;
                else ++crossings;
                lastCross = cross;
            }
            previous = left;
            if (++sample % 1920 == 0 && crossings > 0) {
                notes.push_back(kRate * crossings / (lastCross - firstCross));
                firstCross = -1.0;
                crossings = 0;
            }
        }
        double jump = 0.0;
        for (std::size_t i = 1; i < notes.size(); ++i) jump = std::max(jump, 1200.0 * std::fabs(std::log2(notes[i] / notes[i - 1])));
        CAPTURE(far);
        CAPTURE(jump);
        // 100 m/s qui s'éloignent : 1 − 100/343, soit 600 centièmes. D'un coup au plafond ; en une seconde avec le genou.
        if (far) CHECK(jump < 60.0);
        else CHECK(jump > 200.0);
    }
}

TEST_CASE("bibliothèque : une voix suit les places datées, et prend encore les poses d'avant ce champ") {
    revforge_sound* sound = revforge_sound_create("v12_supercar", 48000, nullptr);
    if (sound == nullptr) sound = revforge_sound_create(nullptr, 48000, nullptr);
    REQUIRE(sound != nullptr);
    std::vector<float> left(128), right(128);
    revforge_listener_pose pose{};
    pose.size = 44;  // sizeof(revforge_listener_pose) avant `time`
    pose.position[0] = -6.0f;
    pose.position[2] = 1.5f;
    pose.time = std::nan("");
    revforge_sound_set_listener_pose(sound, &pose);
    revforge_sound_render(sound, left.data(), right.data(), 128);
    // Plus de places que l'anneau n'en garde, sans un rendu : ni blocage, ni débordement, et le saut perdu se retrouve sur la suivante.
    pose.size = sizeof pose;
    for (int i = 0; i < 100; ++i) {
        pose.time = 50.0 + i / 60.0;
        pose.seconds = i == 90 ? 0.0f : 1.0f / 60.0f;
        pose.position[0] = i < 90 ? -6.0f : 40.0f;
        revforge_sound_set_listener_pose(sound, &pose);
    }
    bool finite = true;
    for (int i = 0; i < 400; ++i) {
        if (i % 6 == 0) {
            pose.time += 1.0 / 60.0;
            revforge_sound_set_listener_pose(sound, &pose);
        }
        revforge_sound_render(sound, left.data(), right.data(), 128);
        for (float x : left) finite = finite && std::isfinite(x);
    }
    CHECK(finite);
    revforge_sound_destroy(sound);
}
