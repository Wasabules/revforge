#include "bench.hpp"

#include <cstdarg>
#include <cstdio>
#include <initializer_list>

namespace voices {

namespace {

/** Une ligne de plus, à la manière de printf. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void line(std::string& out, const char* format, ...) {
    char text[200];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    out += text;
    out += '\n';
}

/** "12.3", ou "-" sans mesure. */
std::string percent(double share) {
    if (share < 0.0) return "-";
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", share * 100.0);
    return text;
}

/** `text` calé à droite sur `width` caractères (un accent prend deux octets, que printf compterait pour deux). */
std::string cell(const std::string& text, int width) {
    int seen = 0;
    for (const char c : text) seen += (static_cast<unsigned char>(c) & 0xC0u) != 0x80u;
    return std::string(static_cast<std::size_t>(width > seen ? width - seen : 0), ' ') + text;
}

/** Une ligne de tableau : un titre, puis ses colonnes. */
void row(std::string& out, const std::string& title, int titleWidth, std::initializer_list<std::string> cells, int width) {
    out += title;
    out += cell("", titleWidth - static_cast<int>(title.size()));
    for (const std::string& text : cells) out += cell(text, width);
    out += '\n';
}

std::string carsOf(int cars) {
    if (cars < 0) return "-";
    return cars >= kMaxVoices ? std::to_string(kMaxVoices) + "+" : std::to_string(cars);
}

}  // namespace

// Des colonnes de caractères de même largeur, 40 au plus : de quoi tenir sur un téléphone et dans un message.
std::string report(const BenchResult& result, std::string_view device, bool french) {
    const auto say = [french](const char* english, const char* frenchText) { return french ? frenchText : english; };
    std::string out;
    line(out, say("Revforge %s, voice bench", "Revforge %s, banc des voix"), revforge_version_string());
    if (!device.empty()) {
        out += device;
        out += '\n';
    }
    int cores = 0;
    for (const platform::CoreGroup& group : result.cores) cores += group.count;
    std::string groups;
    for (const platform::CoreGroup& group : result.cores) {
        char text[32] = "";
        if (group.maxMhz > 0) std::snprintf(text, sizeof text, "%s%dx%.1f", groups.empty() ? "" : " + ", group.count, group.maxMhz / 1000.0);
        groups += text;
    }
    line(out, say("%d cores%s%s%s, %d-bit", "%d cœurs%s%s%s, %d bits"), cores, groups.empty() ? "" : " (", groups.c_str(), groups.empty() ? "" : " GHz)",
         static_cast<int>(8 * sizeof(void*)));

    out += '\n';
    line(out, "%s", say("One voice, % of a fast core (48 kHz)", "Une voix, en % d'un cœur rapide (48 kHz)"));
    row(out, "", 15, {say("full", "complet"), say("reduced", "réduit"), say("distant", "lointain")}, 9);
    for (const Cost& cost : result.costs) {
        row(out, cost.preset, 15, {percent(cost.share[0]), percent(cost.share[1]), percent(cost.share[2])}, 9);
        row(out, say("  on 4 wheels", "  sur 4 roues"), 15, {percent(cost.wheelsFull), "", percent(cost.wheelsDistant)}, 9);
    }
    double worst = 0.0;
    for (const Cost& cost : result.costs) worst = worst > cost.worstMs ? worst : cost.worstMs;
    line(out, say("Worst block: %.1f ms of %.1f", "Pire bloc : %.1f ms sur %.1f"), worst, 1000.0 * kBlock / kSampleRate);
    if (result.slowShare >= 0.0) {
        line(out, say("Slow core, %s: %s %%", "Cœur lent, %s : %s %%"), kBenchCars[kSlowCar], percent(result.slowShare).c_str());
    }

    out += '\n';
    line(out, "%s", say("Cars held in real time", "Voitures tenues en temps réel"));
    row(out, "", 16, {say("1 thread", "1 fil"), say("1 per car", "1 chacune")}, 12);
    for (const int others : {REVFORGE_DETAIL_FULL, REVFORGE_DETAIL_DISTANT}) {
        int one = -1;
        int each = -1;
        for (const Capacity& capacity : result.capacities) {
            if (capacity.others == others) (capacity.threads ? each : one) = capacity.cars;
        }
        row(out, others == REVFORGE_DETAIL_FULL ? say("all full", "tout en complet") : say("others distant", "autres lointain"), 16, {carsOf(one), carsOf(each)}, 12);
    }
    line(out, say("Thread priority: %d. Took %.0f s.", "Priorité des fils : %d. Durée : %.0f s."), result.nice, result.seconds);
    if (!result.complete) line(out, "%s", say("Interrupted before the end.", "Interrompu avant la fin."));
    return out;
}

}  // namespace voices
