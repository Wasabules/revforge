// Une voiture qui démarre, monte en régime et roule : douze secondes de son dans un WAV, par l'interface C publique.
// Usage : minimal [sortie.wav] [préréglage]
// Écrit aussi l'empreinte du rendu 16 bits, que tools/check_library.mjs compare à celle du WebAssembly.
#include <revforge.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <vector>

namespace {

void writeWav(const char* path, const std::vector<std::int16_t>& pcm, int rate) {
    std::ofstream f(path, std::ios::binary);
    const auto u32 = [&f](std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&f](std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const auto bytes = static_cast<std::uint32_t>(pcm.size() * 2);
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
    f.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(bytes));
}

/** Le pied droit : deux secondes de ralenti après la clé, plein gaz jusqu'à 7 s (l'automatique monte), pied levé, puis un filet. */
float throttleAt(double t) { return t < 2.0 ? 0.0f : (t < 7.0 ? 1.0f : (t < 8.5 ? 0.0f : 0.25f)); }

}  // namespace

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : "revforge-minimal.wav";
    const char* preset = argc > 2 ? argv[2] : "hot_hatch_na";
    constexpr int kRate = 48000;
    constexpr int kBlock = 128;
    constexpr int kSeconds = 12;

    if (revforge_abi_version() != REVFORGE_ABI_VERSION) {
        std::fprintf(stderr, "revforge: built against ABI %d, loaded %u\n", REVFORGE_ABI_VERSION, revforge_abi_version());
        return 1;
    }
    revforge_error error;
    revforge_car* car = revforge_car_create(preset, kRate, &error);
    if (car == nullptr) {
        std::fprintf(stderr, "revforge: %s (%s)\n", error.message, revforge_status_name(error.code));
        return 1;
    }
    revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
    revforge_car_crank(car);
    revforge_car_release_key(car);

    std::vector<float> left(kBlock), right(kBlock);
    std::vector<std::int16_t> pcm;
    pcm.reserve(static_cast<std::size_t>(kRate) * kSeconds * 2);
    std::uint32_t hash = 2166136261u;
    for (int i = 0; i < kSeconds * kRate / kBlock; ++i) {
        revforge_car_set_controls(car, throttleAt(static_cast<double>(i) * kBlock / kRate), 0.0f, 0.0f);
        revforge_car_process(car, left.data(), right.data(), kBlock);
        for (int k = 0; k < kBlock; ++k) {
            for (const float s : {left[static_cast<std::size_t>(k)], right[static_cast<std::size_t>(k)]}) {
                const int v = std::clamp(static_cast<int>(s * 32767.0f), -32768, 32767);
                pcm.push_back(static_cast<std::int16_t>(v));
                hash = (hash ^ (static_cast<std::uint32_t>(v) & 0xffffu)) * 16777619u;
            }
        }
    }

    revforge_car_state state{};
    state.size = sizeof state;
    revforge_car_get_state(car, &state);
    std::printf("%s, %s: %.0f km/h in gear %d at %.0f rpm, %.1f dB(A)\n", revforge_version_string(), preset, state.speed_ms * 3.6, state.gear, state.rpm,
                state.level_dba);
    std::printf("%08x\n", hash);
    revforge_car_destroy(car);
    writeWav(out, pcm, kRate);
    return 0;
}
