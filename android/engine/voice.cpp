#include "voice.hpp"

#include "platform.hpp"

#include <algorithm>
#include <iterator>

namespace voices {

namespace {

/** Où sont les autres voitures, depuis l'auditeur (m, x devant, y à gauche) : une course autour de la caméra. */
struct Place {
    float x, y;
};
constexpr Place kPlaces[] = {{10.0f, 4.0f}, {6.0f, -5.0f}, {-8.0f, 3.5f}, {-14.0f, -4.0f}, {22.0f, 3.0f}, {30.0f, -4.0f}, {-24.0f, 1.0f}};
constexpr float kHeadHeightM = 1.5f;
/** Ce qu'elles font : des trajets qui montent dans les tours. */
constexpr int kScenarios[] = {REVFORGE_SCENARIO_TRACK, REVFORGE_SCENARIO_MOUNTAIN, REVFORGE_SCENARIO_COUNTRY};
/** Elles roulent déjà quand on les entend, chacune à un autre moment de son trajet : la physique seule, sans son, pendant ce temps. */
constexpr double kAlreadyDrivenS = 5.0;
constexpr double kApartS = 0.7;
/** Plusieurs voitures se mêlent : la distance doit s'entendre (docs/integration.md, « La perspective »). */
constexpr float kPerspective = 0.85f;
/** Les compteurs de la voiture se lisent tous les quatre blocs, une centaine de fois par seconde. */
constexpr int kDialsEvery = 4;
/** La marche d'un son qui s'interrompt se résorbe en 4 ms environ. */
constexpr float kStepDecay = 0.995f;

static_assert(std::atomic<std::int64_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free);

}  // namespace

Voice::Voice(int preset, int slot, int detail, const Controls* driver, int sampleRate)
    : preset_(preset), driver_(driver), sampleRate_(sampleRate), detail_(detail) {
    const char* id = revforge_preset_id(preset);
    if (id == nullptr) return;
    car_.reset(revforge_car_create(id, sampleRate, nullptr));
    if (!car_) return;
    sound_ = revforge_car_sound(car_.get());
    revforge_sound_set_perspective(sound_, kPerspective);
    revforge_sound_set_detail(sound_, detail);
    if (slot == 0) {
        revforge_sound_set_listener(sound_, REVFORGE_LISTENER_OUTSIDE);
    } else {
        constexpr int kCount = static_cast<int>(std::size(kPlaces));
        const Place& place = kPlaces[(slot - 1) % kCount];
        // Au-delà des places connues (le banc en demande plus), la même ronde, plus loin.
        const float further = 1.0f + static_cast<float>((slot - 1) / kCount);
        revforge_listener_pose head{};
        head.size = sizeof head;
        head.position[0] = -place.x * further;
        head.position[1] = -place.y * further;
        head.position[2] = kHeadHeightM;
        head.forward[0] = 1.0f;
        head.up[2] = 1.0f;
        revforge_sound_set_listener_pose(sound_, &head);
    }
    if (driver_ == nullptr) {
        revforge_car_set_driver(car_.get(), REVFORGE_DRIVER_AUTOPILOT);
        revforge_car_set_scenario(car_.get(), kScenarios[static_cast<std::size_t>(std::max(0, slot - 1)) % std::size(kScenarios)]);
        revforge_car_step(car_.get(), kAlreadyDrivenS + kApartS * slot);
    }
    // Le premier rendu d'un son calcule sa ligne d'échappement et son habitacle (7 ms sur un PC, près de trois fois la durée du bloc) : ici, pas
    // dans le rappel audio.
    renderBlock();
    ring_.skip(ring_.fill());
    meters_.cpuNs.store(0, std::memory_order_relaxed);
    meters_.frames.store(0, std::memory_order_relaxed);
    meters_.worstNs.store(0, std::memory_order_relaxed);
}

void Voice::setDetail(int detail) {
    if (detail == detail_ || sound_ == nullptr) return;
    detail_ = detail;
    revforge_sound_set_detail(sound_, detail);
}

void Voice::followKey() {
    const bool ignition = driver_->ignition.load(std::memory_order_relaxed);
    const std::uint32_t cranks = driver_->cranks.load(std::memory_order_relaxed);
    if (ignition != ignition_) {
        ignition_ = ignition;
        revforge_car_set_driver(car_.get(), ignition ? REVFORGE_DRIVER_PEDALS : REVFORGE_DRIVER_OFF);
    }
    if (ignition && cranks != cranks_) {
        cranks_ = cranks;
        revforge_car_crank(car_.get());
        revforge_car_release_key(car_.get());
    }
}

void Voice::renderBlock() {
    float left[kBlock];
    float right[kBlock];
    const std::int64_t start = platform::threadCpuNs();
    if (driver_ != nullptr) {
        followKey();
        revforge_car_set_controls(car_.get(), driver_->throttle.load(std::memory_order_relaxed), driver_->brake.load(std::memory_order_relaxed), 0.0f);
    }
    revforge_car_process(car_.get(), left, right, kBlock);
    const std::int64_t spent = platform::threadCpuNs() - start;
    ring_.write(left, right, kBlock);

    meters_.cpuNs.fetch_add(spent, std::memory_order_relaxed);
    meters_.frames.fetch_add(kBlock, std::memory_order_relaxed);
    if (spent > meters_.worstNs.load(std::memory_order_relaxed)) meters_.worstNs.store(spent, std::memory_order_relaxed);
    if (++sinceDials_ >= kDialsEvery) {
        sinceDials_ = 0;
        publishDials();
    }
}

void Voice::publishDials() {
    revforge_car_state state{};
    state.size = sizeof state;
    revforge_car_get_state(car_.get(), &state);
    rpm_.store(state.rpm, std::memory_order_relaxed);
    redline_.store(state.redline_rpm, std::memory_order_relaxed);
    speedKmh_.store(state.speed_ms * 3.6f, std::memory_order_relaxed);
    gear_.store(state.gear, std::memory_order_relaxed);
    flags_.store(state.flags, std::memory_order_relaxed);
    meters_.core.store(platform::currentCore(), std::memory_order_relaxed);
}

Dials Voice::dials() const {
    return {rpm_.load(std::memory_order_relaxed), redline_.load(std::memory_order_relaxed), speedKmh_.load(std::memory_order_relaxed),
            gear_.load(std::memory_order_relaxed), flags_.load(std::memory_order_relaxed)};
}

void Voice::mix(float* left, float* right, int frames) {
    const bool ready = ready_.load(std::memory_order_acquire);
    const int got = ready ? std::min(frames, ring_.fill()) : 0;
    if (ready && got < frames) meters_.missed.fetch_add(1, std::memory_order_relaxed);
    for (int i = 0; i < frames; ++i) {
        const bool starved = i >= got;
        const float l = starved ? 0.0f : ring_.left(i);
        const float r = starved ? 0.0f : ring_.right(i);
        if (starved != starved_) {
            // Le son s'arrête ou reprend ici : la marche se résorbe au lieu de claquer.
            starved_ = starved;
            stepLeft_ = lastLeft_ - l;
            stepRight_ = lastRight_ - r;
        }
        lastLeft_ = l + stepLeft_;
        lastRight_ = r + stepRight_;
        stepLeft_ *= kStepDecay;
        stepRight_ *= kStepDecay;
        left[i] += lastLeft_;
        right[i] += lastRight_;
    }
    ring_.skip(got);
}

}  // namespace voices
