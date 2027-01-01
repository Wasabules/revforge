#include "paced_output.hpp"

#include "platform.hpp"

#include <utility>

namespace voices {

PacedOutput::PacedOutput(Engine& engine, std::function<void(const float*, int)> sink)
    : engine_(engine), sink_(std::move(sink)), thread_(&PacedOutput::run, this) {}

PacedOutput::~PacedOutput() {
    stop_.store(true, std::memory_order_relaxed);
    thread_.join();
}

void PacedOutput::run() {
    platform::nameThread("revforge-output");
    platform::raisePriority();
    const std::int64_t period = static_cast<std::int64_t>(kBurst) * 1'000'000'000 / engine_.sampleRate();
    float block[2 * kBurst];
    std::int64_t due = platform::wallNs();
    while (!stop_.load(std::memory_order_relaxed)) {
        platform::sleepNs(due - platform::wallNs());
        engine_.render(block, kBurst);
        const std::int64_t over = platform::wallNs() - (due + kBursts * period);
        due += period;
        if (over > 0) {
            // La carte a joué un trou : elle repart de là, et le retard ne se compte qu'une fois.
            late_.fetch_add(1, std::memory_order_relaxed);
            due += over;
        }
        if (sink_) sink_(block, kBurst);
    }
}

}  // namespace voices
