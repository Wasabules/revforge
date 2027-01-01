#include "engine.hpp"

#include "platform.hpp"

#include <algorithm>
#include <functional>
#include <iterator>

namespace voices {

namespace {

/** Le rappel se découpe en tranches de cette taille : ses tampons de travail sont sur la pile. */
constexpr int kSlice = 256;

double ms(std::int64_t ns) { return static_cast<double>(ns) * 1e-6; }

}  // namespace

std::array<Setup::Car, kMaxVoices> grid(int mine, int myDetail, int othersDetail) {
    constexpr const char* kOthers[] = {"hot_hatch_turbo", "v8_cross_plane", "city_14", "flat_six", "five_cyl_turbo", "w16_hypercar", "inline_six"};
    std::array<Setup::Car, kMaxVoices> cars;
    cars[0] = {mine, myDetail};
    for (std::size_t i = 1; i < cars.size(); ++i) cars[i] = {presetIndex(kOthers[(i - 1) % std::size(kOthers)]), othersDetail};
    return cars;
}

int presetIndex(std::string_view id) {
    for (int i = 0; i < revforge_preset_count(); ++i) {
        if (id == revforge_preset_id(i)) return i;
    }
    return -1;
}

Engine::Engine(int sampleRate) : sampleRate_(sampleRate), limiter_(sampleRate) {}

Engine::~Engine() { pause(); }

bool Engine::configure(const Setup& wanted) {
    Setup next = wanted;
    next.count = std::clamp(next.count, 1, kMaxVoices);
    next.leadFrames = std::clamp(next.leadFrames, 2 * kBlock, kLeadMax);
    std::array<std::unique_ptr<Voice>, kMaxVoices> fresh;
    for (int i = 0; i < next.count; ++i) {
        const auto k = static_cast<std::size_t>(i);
        if (cars_[k] && cars_[k]->preset() == next.cars[k].preset) continue;
        fresh[k] = std::make_unique<Voice>(next.cars[k].preset, i, next.cars[k].detail, i == 0 ? &controls_ : nullptr, sampleRate_);
        if (!fresh[k]->valid()) return false;
    }
    const bool same = next.count == setup_.count && next.threads == setup_.threads && next.leadFrames == setup_.leadFrames &&
                      next.leadGrows == setup_.leadGrows && std::none_of(fresh.begin(), fresh.end(), [](const auto& v) { return v != nullptr; });
    const bool resume = playing();
    // Le niveau de détail seul change en marche : le son passe de l'un à l'autre en fondu.
    if (!same) pause();
    for (std::size_t k = 0; k < fresh.size(); ++k) {
        if (fresh[k]) {
            cars_[k] = std::move(fresh[k]);
            seen_[k] = {};
        }
        if (static_cast<int>(k) < next.count) cars_[k]->setDetail(next.cars[k].detail);
    }
    setup_ = next;
    if (!same && resume) play();
    return true;
}

void Engine::play() {
    if (playing() || !cars_[0]) return;
    stop_.store(false, std::memory_order_relaxed);
    deepest_.store(0, std::memory_order_relaxed);
    for (int i = 0; i < setup_.count; ++i) {
        Voice& voice = *cars_[static_cast<std::size_t>(i)];
        // Dans le rappel, une voix se calcule à la demande : elle est toujours prête.
        voice.setReady(!setup_.threads);
        if (setup_.threads) workers_[static_cast<std::size_t>(i)] = std::thread(&Engine::work, this, std::ref(voice), setup_.leadFrames, setup_.leadGrows);
    }
    live_.store(true, std::memory_order_seq_cst);
}

void Engine::pause() {
    live_.store(false, std::memory_order_seq_cst);
    while (inside_.load(std::memory_order_seq_cst)) platform::sleepNs(100'000);
    stop_.store(true, std::memory_order_relaxed);
    for (std::thread& worker : workers_) {
        if (worker.joinable()) worker.join();
    }
}

bool Engine::ready() const {
    for (int i = 0; i < setup_.count; ++i) {
        if (!cars_[static_cast<std::size_t>(i)] || !cars_[static_cast<std::size_t>(i)]->ready()) return false;
    }
    return true;
}

int Engine::ahead() const {
    int least = Ring::kCapacity;
    for (int i = 0; i < setup_.count; ++i) least = std::min(least, cars_[static_cast<std::size_t>(i)]->ahead());
    return least;
}

/**
 * Le fil d'une voiture. Il dort jusqu'à ce qu'un bloc tienne dans son avance, sans que le rappel ait à le réveiller : réveiller un fil est un
 * appel au système, que le rappel ferait une fois par voiture.
 */
void Engine::work(Voice& voice, int lead, bool grows) {
    platform::nameThread("revforge-voice");
    nice_.store(platform::raisePriority(), std::memory_order_relaxed);
    std::uint32_t missed = voice.meters().missed.load(std::memory_order_relaxed);
    while (!stop_.load(std::memory_order_relaxed)) {
        if (const std::uint32_t now = voice.meters().missed.load(std::memory_order_relaxed); now != missed) {
            missed = now;
            if (grows) lead = std::min(lead + kLeadStep, kLeadMax);
        }
        if (lead > deepest_.load(std::memory_order_relaxed)) deepest_.store(lead, std::memory_order_relaxed);
        const int room = lead - voice.ahead();
        if (room >= kBlock) {
            voice.renderBlock();
            continue;
        }
        if (!voice.ready()) voice.setReady(true);
        const std::int64_t wait = static_cast<std::int64_t>(kBlock - room) * 1'000'000'000 / sampleRate_;
        platform::sleepNs(std::max<std::int64_t>(wait, 500'000));
    }
}

void Engine::render(float* interleaved, int frames) noexcept {
    inside_.store(true, std::memory_order_seq_cst);
    if (live_.load(std::memory_order_seq_cst)) {
        const std::int64_t start = platform::threadCpuNs();
        mix(interleaved, frames);
        const std::int64_t spent = platform::threadCpuNs() - start;
        callbackCpuNs_.fetch_add(spent, std::memory_order_relaxed);
        callbackFrames_.fetch_add(frames, std::memory_order_relaxed);
        if (spent > callbackWorstNs_.load(std::memory_order_relaxed)) callbackWorstNs_.store(spent, std::memory_order_relaxed);
    } else {
        std::fill_n(interleaved, 2 * static_cast<std::size_t>(std::max(0, frames)), 0.0f);
    }
    inside_.store(false, std::memory_order_seq_cst);
}

void Engine::mix(float* interleaved, int frames) noexcept {
    for (int done = 0; done < frames;) {
        const int n = std::min(kSlice, frames - done);
        float left[kSlice] = {};
        float right[kSlice] = {};
        for (int i = 0; i < setup_.count; ++i) {
            Voice& voice = *cars_[static_cast<std::size_t>(i)];
            if (!setup_.threads) {
                while (voice.ahead() < n) voice.renderBlock();
            }
            voice.mix(left, right, n);
        }
        limiter_.process(left, right, n);
        for (int i = 0; i < n; ++i) {
            interleaved[2 * (done + i)] = left[i];
            interleaved[2 * (done + i) + 1] = right[i];
        }
        done += n;
    }
    limiterGain_.store(limiter_.gain(), std::memory_order_relaxed);
}

Dials Engine::dials() const { return cars_[0] ? cars_[0]->dials() : Dials{}; }

Load Engine::load() {
    Load out;
    out.count = setup_.count;
    out.threads = setup_.threads;
    std::int64_t voicesCpuNs = 0;
    for (int i = 0; i < setup_.count; ++i) {
        const auto k = static_cast<std::size_t>(i);
        if (!cars_[k]) continue;
        Meters& meters = cars_[k]->meters();
        const Seen now{meters.cpuNs.load(std::memory_order_relaxed), meters.frames.load(std::memory_order_relaxed),
                       meters.missed.load(std::memory_order_relaxed)};
        const std::int64_t cpu = now.cpuNs - seen_[k].cpuNs;
        const std::int64_t frames = now.frames - seen_[k].frames;
        Load::Car& car = out.cars[k];
        if (frames > 0) car.share = static_cast<double>(cpu) * 1e-9 * sampleRate_ / static_cast<double>(frames);
        car.worstMs = ms(meters.worstNs.exchange(0, std::memory_order_relaxed));
        car.missed = static_cast<int>(now.missed - seen_[k].missed);
        car.core = meters.core.load(std::memory_order_relaxed);
        seen_[k] = now;
        voicesCpuNs += cpu;
        out.share += car.share;
        out.missed += car.missed;
    }
    const std::int64_t callbackCpuNs = callbackCpuNs_.load(std::memory_order_relaxed);
    const std::int64_t callbackFrames = callbackFrames_.load(std::memory_order_relaxed);
    // Sans fils, le temps du rappel comprend celui des voix.
    const std::int64_t extra = callbackCpuNs - seenCallbackCpuNs_ - (setup_.threads ? 0 : voicesCpuNs);
    const std::int64_t frames = callbackFrames - seenCallbackFrames_;
    if (frames > 0) out.mixShare = std::max(0.0, static_cast<double>(extra) * 1e-9 * sampleRate_ / static_cast<double>(frames));
    seenCallbackCpuNs_ = callbackCpuNs;
    seenCallbackFrames_ = callbackFrames;
    out.share += out.mixShare;
    out.worstCallbackMs = ms(callbackWorstNs_.exchange(0, std::memory_order_relaxed));
    out.leadFrames = setup_.threads ? std::max(deepest_.load(std::memory_order_relaxed), setup_.leadFrames) : 0;
    out.nice = setup_.threads ? nice_.load(std::memory_order_relaxed) : 0;
    out.limiterGain = limiterGain_.load(std::memory_order_relaxed);
    return out;
}

}  // namespace voices
