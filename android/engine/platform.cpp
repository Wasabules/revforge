#if !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "platform.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <thread>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace voices::platform {

std::int64_t threadCpuNs() {
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<std::int64_t>(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}

std::int64_t wallNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void sleepNs(std::int64_t ns) {
    if (ns > 0) std::this_thread::sleep_for(std::chrono::nanoseconds(ns));
}

#if defined(__linux__)

int raisePriority() {
    const auto tid = static_cast<id_t>(syscall(SYS_gettid));
    // Sous Linux, la politesse est celle du fil, pas du processus.
    for (const int nice : {-16, -10}) {
        if (setpriority(PRIO_PROCESS, tid, nice) == 0) break;
    }
    errno = 0;
    const int got = getpriority(PRIO_PROCESS, tid);
    return errno == 0 ? got : 0;
}

void nameThread(const char* name) { pthread_setname_np(pthread_self(), name); }

int currentCore() { return sched_getcpu(); }

std::vector<CoreGroup> coreGroups() {
    std::vector<CoreGroup> groups;
    const int cores = static_cast<int>(std::min(64L, std::max(1L, sysconf(_SC_NPROCESSORS_CONF))));
    for (int core = 0; core < cores; ++core) {
        char path[96];
        std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", core);
        int khz = 0;
        if (std::FILE* f = std::fopen(path, "r")) {
            if (std::fscanf(f, "%d", &khz) != 1) khz = 0;
            std::fclose(f);
        }
        const int mhz = khz / 1000;
        auto at = std::find_if(groups.begin(), groups.end(), [mhz](const CoreGroup& g) { return g.maxMhz == mhz; });
        if (at == groups.end()) at = groups.insert(groups.end(), CoreGroup{0, mhz, 0});
        ++at->count;
        at->mask |= std::uint64_t{1} << core;
    }
    std::sort(groups.begin(), groups.end(), [](const CoreGroup& a, const CoreGroup& b) { return a.maxMhz < b.maxMhz; });
    return groups;
}

namespace {

cpu_set_t setOf(std::uint64_t mask) {
    cpu_set_t set;
    CPU_ZERO(&set);
    for (int core = 0; core < 64; ++core) {
        if ((mask >> core) & 1u) CPU_SET(core, &set);
    }
    return set;
}

}  // namespace

Pin::Pin(std::uint64_t mask) {
    cpu_set_t now;
    CPU_ZERO(&now);
    if (mask == 0 || sched_getaffinity(0, sizeof now, &now) != 0) return;
    for (int core = 0; core < 64; ++core) {
        if (CPU_ISSET(core, &now)) before_ |= std::uint64_t{1} << core;
    }
    const cpu_set_t wanted = setOf(mask);
    held_ = sched_setaffinity(0, sizeof wanted, &wanted) == 0;
}

Pin::~Pin() {
    if (!held_) return;
    const cpu_set_t before = setOf(before_);
    sched_setaffinity(0, sizeof before, &before);
}

#else

int raisePriority() { return 0; }
void nameThread(const char*) {}
int currentCore() { return -1; }
std::vector<CoreGroup> coreGroups() { return {CoreGroup{static_cast<int>(std::max(1u, std::thread::hardware_concurrency())), 0, 0}}; }
Pin::Pin(std::uint64_t) {}
Pin::~Pin() = default;

#endif

}  // namespace voices::platform
