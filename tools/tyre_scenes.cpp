// Les scènes d'écoute des pneus : des trajets qu'on peut faire en vrai, conduits sur la vraie brique véhicule (vehicle.hpp), et rendus
// comme un jeu les rendrait, dehors ou dans l'habitacle. Le banc des sons du châssis (chassis_bench.hpp) écrit ses états à la main ;
// ici, ils viennent de la physique. Voir « Les sons du châssis » dans docs/modele.md.
//
//   revforge-scenes --list
//   revforge-scenes SCENE [--preset ID] [--ground asphalt|smooth|kerb] [--listener chase|roadside|cabin] [--rate 48000]
//                   [--out FILE.wav] [--csv FILE.csv] [--sources PREFIX] [--mute-engine]
//
// --csv écrit, tous les 10 ms, la vitesse, l'accélération latérale et longitudinale, et pour chaque roue sa charge, ses glissements, la
// part d'adhérence utilisée, ce que le son en fait. --sources écrit la pression à 1 m de chaque roue et de la route, une piste par
// fichier : de quoi mesurer le roulement et le crissement sans le moteur.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "revforge/engine_sound.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/steering_assist.hpp"
#include "revforge/vehicle.hpp"

using namespace revforge;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kG = 9.81;

// ── Les chemins : des droites et des arcs, au pas de 0,5 m ──
struct Route {
    Path path;
    double x = 0.0, y = 0.0, heading = 0.0;

    Route() { path.points.push_back({0.0, 0.0, 0.0}); }
    void straight(double lengthM) {
        const int n = std::max(1, static_cast<int>(lengthM / 0.5));
        for (int i = 0; i < n; ++i) advance(lengthM / n);
    }
    /** Un arc de ce rayon et de cet angle (degrés), à gauche s'il est positif ; les raccords suivent une rampe de courbure. */
    void arc(double radiusM, double degrees, double easeM = 6.0) {
        const double turn = std::fabs(degrees) * kPi / 180.0;
        const double sign = degrees > 0.0 ? 1.0 : -1.0;
        const double full = std::max(turn * radiusM - easeM, 0.0);
        const double total = full + 2.0 * easeM;
        const int n = std::max(1, static_cast<int>(total / 0.25));
        for (int i = 0; i < n; ++i) {
            const double s = (i + 0.5) * total / n;
            const double share = s < easeM ? s / easeM : (s > total - easeM ? (total - s) / easeM : 1.0);
            heading += sign * share / radiusM * total / n;
            advance(total / n);
        }
    }
    void advance(double d) {
        x += d * std::cos(heading);
        y += d * std::sin(heading);
        path.points.push_back({x, y, 0.0});
    }
};

/** Une vitesse visée le long du chemin : des points (distance, km/h), reliés par des droites. */
struct SpeedPlan {
    std::vector<std::array<double, 2>> points;
    double at(double s) const {
        if (points.empty()) return 0.0;
        if (s <= points.front()[0]) return points.front()[1] / 3.6;
        for (std::size_t i = 1; i < points.size(); ++i) {
            if (s <= points[i][0]) {
                const double t = (s - points[i - 1][0]) / std::max(points[i][0] - points[i - 1][0], 1e-6);
                return (points[i - 1][1] + t * (points[i][1] - points[i - 1][1])) / 3.6;
            }
        }
        return points.back()[1] / 3.6;
    }
};

struct Scene {
    const char* name;
    const char* what;
};
const Scene kScenes[] = {
    {"ville", "trajet calme en ville, virages a 0,25 g, feu : aucun cri attendu"},
    {"rond-point-30", "rond-point de 15 m de rayon a 30 km/h (0,47 g)"},
    {"rond-point-40", "rond-point de 20 m de rayon a 40 km/h (0,63 g)"},
    {"rond-point-50", "rond-point de 25 m de rayon a 50 km/h (0,79 g) : pres de la limite d'un pneu de tourisme"},
    {"autoroute", "130 km/h, courbe de 450 m de rayon (0,3 g)"},
    {"nationale", "90 km/h, courbes de 160 m de rayon (0,4 g)"},
    {"limite-30", "cercle serre, vitesse tenue a 30 km/h, volant de plus en plus serre jusqu'au-dela de la limite"},
    {"limite-60", "60 km/h, volant de plus en plus serre jusqu'au-dela de la limite"},
    {"limite-90", "90 km/h, idem"},
    {"limite-130", "130 km/h, idem"},
    {"cercle", "cercle de 45,72 m, vitesse de plus en plus elevee jusqu'a la limite"},
    {"freinage", "100 km/h : freinage doux (0,2 g), puis appuye (0,55 g), jusqu'a l'arret"},
    {"freinage-abs", "100 km/h : pedale au fond, ABS"},
    {"freinage-bloque", "90 km/h : pedale au fond, sans ABS"},
    {"depart", "depart arrete, pied au plancher, sans antipatinage"},
    {"depart-calme", "depart arrete, gaz moderes"},
    {"frein-a-main", "50 km/h, coup de volant et frein a main"},
    {"parking", "manoeuvres serrees a 12 km/h"},
    {"clavier", "60 km/h, touches de clavier a fond a travers l'aide de direction"},
    {"roulement", "vitesses tenues : 30, 50, 80, 110, 130 km/h, trois secondes chacune"},
};

void put16(std::FILE* f, std::uint32_t v) {
    std::fputc(static_cast<int>(v & 0xff), f);
    std::fputc(static_cast<int>((v >> 8) & 0xff), f);
}
void put32(std::FILE* f, std::uint32_t v) {
    put16(f, v & 0xffff);
    put16(f, v >> 16);
}

/** Un WAV : 16 bits (le rendu) ou 32 bits flottants (des pascals). */
bool writeWav(const std::string& path, const std::vector<float>& data, int channels, int rate, bool pascals) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (f == nullptr) return false;
    const std::uint32_t bytes = static_cast<std::uint32_t>(data.size() * (pascals ? 4u : 2u));
    const std::uint32_t align = static_cast<std::uint32_t>(channels * (pascals ? 4 : 2));
    std::fwrite("RIFF", 1, 4, f);
    put32(f, 36 + bytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16);
    put16(f, pascals ? 3 : 1);
    put16(f, static_cast<std::uint32_t>(channels));
    put32(f, static_cast<std::uint32_t>(rate));
    put32(f, static_cast<std::uint32_t>(rate) * align);
    put16(f, align);
    put16(f, pascals ? 32 : 16);
    std::fwrite("data", 1, 4, f);
    put32(f, bytes);
    for (const float x : data) {
        if (pascals) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &x, sizeof bits);
            put32(f, bits);
        } else {
            const float s = std::clamp(x, -1.0f, 1.0f) * 32767.0f;
            put16(f, static_cast<std::uint32_t>(static_cast<std::int32_t>(s)) & 0xffff);
        }
    }
    std::fclose(f);
    return true;
}

double ramp(double t, double t0, double t1, double v0, double v1) {
    if (t <= t0) return v0;
    if (t >= t1) return v1;
    return v0 + (v1 - v0) * (t - t0) / (t1 - t0);
}

Ground groundNamed(const std::string& name) {
#ifndef REVFORGE_SCENES_BEFORE
    if (name == "smooth") return Ground::SmoothFloor;
#endif
    if (name == "kerb") return Ground::Kerb;
    return Ground::Asphalt;
}

}  // namespace

int main(int argc, char** argv) {
    std::string scene, presetId = "city_14", ground = "asphalt", listener = "chase", outPath, csvPath, sourcesPrefix;
    int rate = 48000;
    bool mute = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--list") {
            for (const Scene& s : kScenes) std::printf("%-16s %s\n", s.name, s.what);
            return 0;
        } else if (a == "--preset") presetId = value();
        else if (a == "--ground") ground = value();
        else if (a == "--listener") listener = value();
        else if (a == "--rate") rate = std::atoi(value().c_str());
        else if (a == "--out") outPath = value();
        else if (a == "--csv") csvPath = value();
        else if (a == "--sources") sourcesPrefix = value();
        else if (a == "--mute-engine") mute = true;
        else scene = a;
    }
    const Preset* preset = findPreset(presetId.c_str());
    if (scene.empty() || preset == nullptr) {
        std::fprintf(stderr, "usage: revforge-scenes SCENE [--preset ID] [--ground G] [--listener chase|roadside|cabin] [--out WAV] [--csv CSV] [--sources PREFIX]\n");
        return 2;
    }

    const Powertrain powertrain = preset->powertrain();
    auto vehicle = std::make_unique<Vehicle>(powertrain);
    VehicleAids aids;
    FlatGround flat(0.0, groundNamed(ground));

    // ── La scène : un chemin et des vitesses, ou des commandes ──
    Route route;
    SpeedPlan plan;
    double v0 = 50.0 / 3.6, seconds = 10.0;
    const bool limit = scene.rfind("limite-", 0) == 0;
    if (scene == "ville") {
        v0 = 0.0;
        route.straight(90.0);
        route.arc(12.0, 90.0, 8.0);
        route.straight(50.0);
        route.arc(10.0, -90.0, 8.0);
        route.straight(80.0);
        route.arc(30.0, 60.0, 12.0);
        route.straight(90.0);
        plan.points = {{0.0, 12.0}, {10.0, 30.0}, {45.0, 46.0}, {60.0, 40.0}, {86.0, 20.0}, {110.0, 20.0}, {125.0, 32.0}, {145.0, 30.0}, {164.0, 17.0}, {180.0, 17.0}, {215.0, 42.0}, {245.0, 34.0}, {262.0, 31.0}, {290.0, 31.0}, {320.0, 44.0}, {345.0, 30.0}, {372.0, 4.0}, {376.0, 0.0}};
        seconds = 56.0;
    } else if (scene == "rond-point-30" || scene == "rond-point-40" || scene == "rond-point-50") {
        const double r = scene == "rond-point-30" ? 15.0 : (scene == "rond-point-40" ? 20.0 : 25.0);
        const double k = scene == "rond-point-30" ? 30.0 : (scene == "rond-point-40" ? 40.0 : 50.0);
        v0 = 50.0 / 3.6;
        route.straight(50.0);
        route.arc(1.6 * r, -50.0, 10.0);
        route.arc(r, 280.0, 12.0);
        route.arc(1.6 * r, -50.0, 10.0);
        route.straight(120.0);
        const double in = 50.0 + 1.6 * r * 50.0 * kPi / 180.0 + 10.0;
        const double out = in + r * 280.0 * kPi / 180.0 + 24.0;
        plan.points = {{0.0, 50.0}, {22.0, 50.0}, {48.0, k}, {out, k}, {out + 60.0, 50.0}};
        seconds = scene == "rond-point-30" ? 24.0 : 22.0;
    } else if (scene == "autoroute") {
        v0 = 130.0 / 3.6;
        route.straight(160.0);
        route.arc(450.0, 40.0, 60.0);
        route.straight(120.0);
        route.arc(450.0, -40.0, 60.0);
        route.straight(250.0);
        plan.points = {{0.0, 130.0}};
        seconds = 27.0;
    } else if (scene == "nationale") {
        v0 = 90.0 / 3.6;
        route.straight(90.0);
        route.arc(160.0, 50.0, 40.0);
        route.straight(60.0);
        route.arc(160.0, -50.0, 40.0);
        route.straight(200.0);
        plan.points = {{0.0, 90.0}};
        seconds = 24.0;
    } else if (scene == "cercle") {
        route.path = Path::circle(45.72, true);
        v0 = std::sqrt(0.35 * kG * 45.72);
        seconds = 40.0;
    } else if (limit) {
        v0 = std::atof(scene.c_str() + 7) / 3.6;
        route.straight(4000.0);
        seconds = 22.0;
        aids.stability = false;
    } else if (scene == "freinage" || scene == "freinage-abs" || scene == "freinage-bloque") {
        v0 = (scene == "freinage-bloque" ? 90.0 : 100.0) / 3.6;
        route.straight(4000.0);
        plan.points = {{0.0, v0 * 3.6}};
        seconds = scene == "freinage" ? 13.0 : 7.0;
        if (scene == "freinage-bloque") aids.abs = false;
    } else if (scene == "depart" || scene == "depart-calme") {
        v0 = 0.0;
        route.straight(4000.0);
        seconds = 9.0;
        aids.tractionBrakes = false;
        aids.stability = false;
    } else if (scene == "frein-a-main") {
        v0 = 50.0 / 3.6;
        route.straight(4000.0);
        seconds = 7.0;
        aids.stability = false;
    } else if (scene == "parking") {
        v0 = 0.0;
        route.straight(12.0);
        route.arc(6.0, 90.0, 3.0);
        route.straight(6.0);
        route.arc(5.5, 180.0, 3.0);
        route.straight(6.0);
        route.arc(6.0, -90.0, 3.0);
        route.straight(40.0);
        plan.points = {{0.0, 8.0}, {10.0, 14.0}, {60.0, 14.0}, {70.0, 18.0}};
        seconds = 24.0;
    } else if (scene == "clavier") {
        v0 = 60.0 / 3.6;
        route.straight(4000.0);
        plan.points = {{0.0, 60.0}};
        seconds = 14.0;
    } else if (scene == "roulement") {
        v0 = 30.0 / 3.6;
        route.straight(4000.0);
        seconds = 15.0;
    } else {
        std::fprintf(stderr, "unknown scene '%s'\n", scene.c_str());
        return 2;
    }
    vehicle->setAids(aids);

    RigidState start;
    start.position = {0.0, 0.0, vehicle->rideHeightM()};
    start.velocity = {v0, 0.0, 0.0};
    if (scene == "cercle") start.angularVelocity = {0.0, 0.0, v0 / 45.72};
    vehicle->place(start);

    PathDriver driver(route.path);
    driver.setFrontTracking(scene != "cercle", 1.8);
    if (scene == "cercle") driver.setIntegral(0.005);
    SteeringAssist assist;

    // ── Le son ──
    EngineSound sound(rate);
    sound.setProfile(powertrain.profile());
    sound.setVolume(0.7f);
    if (listener == "cabin") sound.setListener(Listener::Cabin);
    const EngineProfile profile = powertrain.profile();
    const int frames = static_cast<int>(seconds * rate);
    std::vector<float> stereo;
    stereo.reserve(static_cast<std::size_t>(frames) * 2);
    const bool dry = !sourcesPrefix.empty();
    std::vector<std::vector<float>> tracks(dry ? static_cast<std::size_t>(kSources) : 0u);
    for (auto& t : tracks) t.resize(static_cast<std::size_t>(frames));
    std::vector<float> left(64), right(64);
    std::FILE* csv = csvPath.empty() ? nullptr : std::fopen(csvPath.c_str(), "w");
    if (csv != nullptr) {
        std::fprintf(csv, "t,kmh,ay_g,ax_g,level_dba");
        for (const char* w : {"fl", "fr", "rl", "rr"}) std::fprintf(csv, ",load_%s,slipx_%s,slipy_%s,grip_%s,alpha_%s,squeal_%s,hz_%s", w, w, w, w, w, w, w);
        std::fprintf(csv, "\n");
    }

    const int tick = 48;
    const double dt = static_cast<double>(tick) / rate;
    double t = 0.0, steer = 0.0, hold = 0.0, throttle = 0.0;
    double peakAy = 0.0, onsetAy = -1.0, onsetT = -1.0, onsetKmh = 0.0;
    bool cut = true;
    for (int done = 0; done < frames; done += tick) {
        const RigidState& state = vehicle->state();
        const Vec3 local = unrotate(state.orientation, state.velocity);
        VehicleControls ctl;
        if (limit) {
            driver.setSpeed(v0);
            ctl = driver.drive(*vehicle, state, dt);
            // Le volant monte lentement : 0,55 fois ce que demande le braquage d'Ackermann d'un g, par seconde.
            if (t > 2.0) steer += dt * (t < 19.0 ? 1.0 : -4.0) * (v0 > 30.0 ? 5.0 : (v0 > 20.0 ? 8.0 : (v0 > 12.0 ? 12.0 : 28.0))) * kPi / 180.0;
            steer = std::max(steer, 0.0);
            ctl.steeringWheelRad = steer;
            ctl.brake = 0.0;
        } else if (scene == "depart" || scene == "depart-calme") {
            ctl.throttle = t < 1.0 ? 0.0 : ramp(t, 1.0, scene == "depart" ? 1.15 : 2.2, 0.0, scene == "depart" ? 1.0 : 0.32);
        } else if (scene == "frein-a-main") {
            driver.setSpeed(v0);
            ctl = driver.drive(*vehicle, state, dt);
            if (t > 1.8) {
                ctl.throttle = 0.0;
                ctl.steeringWheelRad = ramp(t, 1.8, 2.2, 0.0, 4.2);
                ctl.handbrake = t > 2.1 && t < 4.6 ? 1.0 : 0.0;
                if (t > 4.6) ctl.brake = 0.3;
            }
        } else if (scene == "roulement") {
            const double wanted = t < 3.0 ? 30.0 : (t < 6.0 ? 50.0 : (t < 9.0 ? 80.0 : (t < 12.0 ? 110.0 : 130.0)));
            // Les vitesses tenues : on repose la voiture à la vitesse suivante, sans l'accélération entre deux.
            if (std::fabs(local.x * 3.6 - wanted) > 12.0) {
                RigidState next;
                next.position = {state.position.x, 0.0, vehicle->rideHeightM()};
                next.velocity = {wanted / 3.6, 0.0, 0.0};
                vehicle->place(next);
            }
            driver.setSpeed(wanted / 3.6);
            ctl = driver.drive(*vehicle, vehicle->state(), dt);
        } else if (scene == "cercle") {
            driver.setSpeed(v0 + 0.2 * t);
            ctl = driver.drive(*vehicle, state, dt);
        } else {
            driver.setSpeed(plan.at(driver.progressM()));
            ctl = driver.drive(*vehicle, state, dt);
            const double end = plan.points.back()[1];
            if (scene == "ville" && end == 0.0 && driver.progressM() > plan.points.back()[0] - 6.0) {
                ctl.throttle = 0.0;
                ctl.brake = local.x > 0.3 ? 0.12 : 0.2;
            }
            // Un conducteur calme ne démarre pas pied au plancher.
            if (scene == "ville" || scene == "parking") ctl.throttle = std::min(ctl.throttle, ramp(local.x, 0.0, 10.0, 0.14, 0.28));
            if (scene == "freinage" && t > 2.0) {
                ctl.throttle = 0.0;
                // Doux, puis appuyé, puis relâché avant l'arrêt : la pédale en part de la pression maximale.
                ctl.brake = t < 5.0 ? ramp(t, 2.0, 2.6, 0.0, 0.16) : ramp(t, 5.0, 5.6, 0.16, 0.46);
                if (local.x < 4.0) ctl.brake = 0.12;
            }
            if ((scene == "freinage-abs" || scene == "freinage-bloque") && t > 2.0) {
                ctl.throttle = 0.0;
                ctl.brake = ramp(t, 2.0, 2.1, 0.0, 1.0);
            }
            if (scene == "clavier") {
                double key = 0.0;
                if (t > 2.0 && t < 3.2) key = 1.0;
                else if (t > 4.5 && t < 5.2) key = -1.0;
                else if (t > 6.5 && t < 9.5) key = 1.0;
                else if (t > 10.5 && t < 10.9) key = -1.0;
                ctl.steeringWheelRad = assist.apply(key, dt, *vehicle);
            }
        }
        (void)hold;
        (void)throttle;
        vehicle->stepAlone(dt, ctl, flat);
        t += dt;
        SoundDrive d = vehicle->soundDrive();
        if (mute) {
            // Le moteur se tait presque (coupé, entraîné) : il reste la route et les roues.
            d.load = 0.0f;
            d.throttle = 0.0f;
        }
        sound.apply(d, &vehicle->model().box());
        if (listener == "chase" || listener == "roadside") {
            ListenerPose pose;
            if (listener == "chase") {
                // La caméra de poursuite de la piste d'essai : six mètres derrière l'arrière, à 2 m du sol.
                pose.at = {-0.5f * profile.car.lengthM - 4.5f, 0.0f, 1.9f};
                pose.forward = {1.0f, 0.0f, -0.12f};
                pose.seconds = cut ? 0.0f : static_cast<float>(dt);
            } else {
                // Au bord de la route, au milieu du trajet, à 7,5 m de l'axe : le vrai passage.
                const double px = v0 * 4.0;
                const Vec3 rel = unrotate(vehicle->state().orientation, Vec3{px, -7.5, 1.2} - vehicle->state().position);
                pose.at = {static_cast<float>(rel.x), static_cast<float>(rel.y), static_cast<float>(1.2)};
                pose.seconds = cut ? 0.0f : static_cast<float>(dt);
            }
            sound.setListenerPose(pose);
            cut = false;
        }
        const int n = std::min(tick, frames - done);
        if (dry) {
            std::array<float*, kSources> pointers{};
            for (int s = 0; s < kSources; ++s) pointers[static_cast<std::size_t>(s)] = tracks[static_cast<std::size_t>(s)].data() + done;
            sound.renderSources(pointers.data(), n);
        } else {
            sound.renderStereo(left.data(), right.data(), n);
            for (int i = 0; i < n; ++i) {
                stereo.push_back(left[static_cast<std::size_t>(i)]);
                stereo.push_back(right[static_cast<std::size_t>(i)]);
            }
        }
        const Vec3 a = unrotate(vehicle->state().orientation, vehicle->acceleration());
        const double ay = a.y / kG, ax = a.x / kG;
        double squeal = 0.0;
        for (int k = 0; k < kWheels; ++k) squeal = std::max(squeal, static_cast<double>(sound.chassisSquealShare(k)));
        if (t > 1.0) peakAy = std::max(peakAy, std::fabs(ay));
        if (squeal > 0.5 && onsetT < 0.0 && t > 1.0) {
            onsetT = t;
            onsetAy = std::fabs(ay);
            onsetKmh = local.x * 3.6;
        }
        if (csv != nullptr && (done / tick) % 10 == 0) {
            std::fprintf(csv, "%.3f,%.2f,%.3f,%.3f,%.1f", t, local.x * 3.6, ay, ax, static_cast<double>(sound.levelDbA()));
            for (int k = 0; k < kWheels; ++k) {
                const WheelState& w = vehicle->output().wheels[static_cast<std::size_t>(k)];
                std::fprintf(csv, ",%.0f,%.3f,%.3f,%.3f,%.2f,%.3f,%.0f", w.loadN, w.slipSpeedX, w.slipSpeedY, w.gripUsed, w.slipAngle * 180.0 / kPi, static_cast<double>(sound.chassisSquealShare(k)),
                             static_cast<double>(sound.chassisSquealHz(k)));
            }
            std::fprintf(csv, "\n");
        }
    }
    if (csv != nullptr) std::fclose(csv);
    std::printf("%s %s %s: peak %.2f g lateral", scene.c_str(), presetId.c_str(), ground.c_str(), peakAy);
    if (onsetT > 0.0) std::printf(", squeal from %.2f s at %.2f g, %.0f km/h\n", onsetT, onsetAy, onsetKmh);
    else std::printf(", no squeal\n");
    if (!outPath.empty() && !dry && !writeWav(outPath, stereo, 2, rate, false)) return 1;
    if (dry) {
        const char* names[kSources] = {};
        names[static_cast<int>(Source::Road)] = "road";
        for (int k = 0; k < kWheels; ++k) names[static_cast<int>(wheelSource(k))] = k == 0 ? "fl" : (k == 1 ? "fr" : (k == 2 ? "rl" : "rr"));
        for (int s = 0; s < kSources; ++s) {
            if (names[s] == nullptr) continue;
            if (!writeWav(sourcesPrefix + "-" + names[s] + ".wav", tracks[static_cast<std::size_t>(s)], 1, rate, true)) return 1;
        }
    }
    return 0;
}
