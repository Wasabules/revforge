// Le moteur audio et le banc de l'application, sans téléphone ni carte son : un rappel audio simulé à la bonne cadence.
//   revforge-voices bench [--lang fr]
//   revforge-voices play [--car ID] [--cars N] [--threads on|off] [--mine full|reduced|distant] [--others full|reduced|distant] [--seconds S] [--wav F]
#include "bench.hpp"
#include "paced_output.hpp"
#include "platform.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace voices;

int usage() {
    std::fprintf(stderr,
                 "usage: revforge-voices bench [--lang en|fr]\n"
                 "       revforge-voices play [--car ID] [--cars 1..%d] [--threads on|off] [--mine full|reduced|distant]\n"
                 "                            [--others full|reduced|distant] [--seconds S] [--wav FILE]\n"
                 "       revforge-voices list\n",
                 kMaxVoices);
    return 2;
}

int detailOf(const std::string& name) {
    return name == "full" ? REVFORGE_DETAIL_FULL : name == "reduced" ? REVFORGE_DETAIL_REDUCED : name == "distant" ? REVFORGE_DETAIL_DISTANT : -1;
}

void writeWav(const std::string& path, const std::vector<float>& samples, int rate) {
    std::ofstream f(path, std::ios::binary);
    const auto u32 = [&f](std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&f](std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const auto bytes = static_cast<std::uint32_t>(samples.size() * 2);
    f.write("RIFF", 4);
    u32(36 + bytes);
    f.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(2);
    u32(static_cast<std::uint32_t>(rate));
    u32(static_cast<std::uint32_t>(rate) * 4);
    u16(4);
    u16(16);
    f.write("data", 4);
    u32(bytes);
    for (const float s : samples) u16(static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lrint(std::clamp(s, -1.0f, 1.0f) * 32767.0f))));
}

int bench(bool french) {
    BenchControl control;
    BenchResult result;
    std::atomic<bool> done{false};
    std::thread runner([&] {
        result = runBench(control);
        done.store(true);
    });
    while (!done.load()) {
        std::fprintf(stderr, "\r%3.0f %%", static_cast<double>(control.progress.load()) * 100.0);
        platform::sleepNs(200'000'000);
    }
    runner.join();
    std::fprintf(stderr, "\r     \r");
    std::fputs(report(result, "Linux", french).c_str(), stdout);
    return 0;
}

/** Les pédales d'un conducteur pressé : au ralenti, plein gaz, lever de pied, frein. */
void drive(Controls& controls, double t) {
    const double cycle = std::fmod(t, 9.0);
    controls.throttle.store(cycle < 1.5 ? 0.0f : cycle < 6.5 ? 1.0f : 0.0f);
    controls.brake.store(cycle > 7.5 ? 0.6f : 0.0f);
}

int play(const Setup& setup, double seconds, const std::string& wav) {
    Engine engine;
    if (!engine.configure(setup)) return 1;
    std::vector<float> recorded;
    recorded.reserve(static_cast<std::size_t>((seconds + 1.0) * 2.0 * engine.sampleRate()));
    engine.controls().ignition.store(true);
    engine.controls().cranks.store(1);
    engine.play();
    int missed = 0;
    int late = 0;
    float peak = 0.0f;
    {
        PacedOutput output(engine, [&](const float* block, int frames) {
            for (int i = 0; i < 2 * frames; ++i) peak = std::max(peak, std::fabs(block[i]));
            if (!wav.empty() && recorded.size() + static_cast<std::size_t>(2 * frames) <= recorded.capacity()) recorded.insert(recorded.end(), block, block + 2 * frames);
        });
        const std::int64_t start = platform::wallNs();
        double shown = 0.0;
        for (double t = 0.0; t < seconds; t = static_cast<double>(platform::wallNs() - start) * 1e-9) {
            drive(engine.controls(), t);
            platform::sleepNs(10'000'000);
            if (t < shown + 1.0) continue;
            shown += 1.0;
            const Load load = engine.load();
            const Dials dials = engine.dials();
            missed += load.missed;
            std::printf("%3.0f s %5.0f rpm %4.0f km/h gear %d | total %5.1f %% mix %4.2f %% | lead %d missed %d late %d | limiter %.2f |", t,
                        static_cast<double>(dials.rpm), static_cast<double>(dials.speedKmh), dials.gear, load.share * 100.0, load.mixShare * 100.0, load.leadFrames, missed,
                        output.late(), static_cast<double>(load.limiterGain));
            for (int i = 0; i < load.count; ++i) {
                const Load::Car& car = load.cars[static_cast<std::size_t>(i)];
                std::printf(" %.1f%% (%.2f ms)", car.share * 100.0, car.worstMs);
            }
            std::printf("\n");
        }
        late = output.late();
    }
    engine.pause();
    std::printf("missed %d, late %d, peak %.3f\n", missed, late, static_cast<double>(peak));
    if (!wav.empty()) writeWav(wav, recorded, engine.sampleRate());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string command = argc > 1 ? argv[1] : "";
    std::string car = "v8_cross_plane";
    std::string wav;
    Setup setup;
    double seconds = 10.0;
    bool french = false;
    int mine = REVFORGE_DETAIL_FULL;
    int others = REVFORGE_DETAIL_FULL;
    for (int i = 2; i < argc; i += 2) {
        if (i + 1 >= argc) return usage();
        const std::string option = argv[i];
        const std::string value = argv[i + 1];
        if (option == "--lang") french = value == "fr";
        else if (option == "--car") car = value;
        else if (option == "--cars") setup.count = std::atoi(value.c_str());
        else if (option == "--threads") setup.threads = value == "on";
        else if (option == "--mine") mine = detailOf(value);
        else if (option == "--others") others = detailOf(value);
        else if (option == "--seconds") seconds = std::atof(value.c_str());
        else if (option == "--wav") wav = value;
        else return usage();
    }
    if (command == "bench") return bench(french);
    if (command == "list") {
        for (int i = 0; i < revforge_preset_count(); ++i) std::printf("%s\t%s\n", revforge_preset_id(i), revforge_preset_name(i));
        return 0;
    }
    if (command != "play" || mine < 0 || others < 0 || presetIndex(car) < 0) return usage();
    setup.cars = grid(presetIndex(car), mine, others);
    return play(setup, seconds, wav);
}
