#include "aaudio_output.hpp"

#include <android/log.h>

#include <algorithm>

namespace voices {

namespace {

constexpr int32_t kStartBursts = 2;
constexpr int64_t kStopPatienceNs = 100'000'000;

void warn(const char* what, aaudio_result_t result) {
    __android_log_print(ANDROID_LOG_WARN, "revforge", "%s: %s", what, AAudio_convertResultToText(result));
}

}  // namespace

aaudio_data_callback_result_t AAudioOutput::onData(AAudioStream* stream, void* self, void* audio, int32_t frames) {
    auto& out = *static_cast<AAudioOutput*>(self);
    out.engine_.render(static_cast<float*>(audio), frames);
    // Ces trois appels sont permis dans le rappel : ni attente, ni allocation.
    const int32_t holes = AAudioStream_getXRunCount(stream);
    if (holes > out.holes_) {
        out.holes_ = holes;
        const int32_t longer = AAudioStream_getBufferSizeInFrames(stream) + AAudioStream_getFramesPerBurst(stream);
        AAudioStream_setBufferSizeInFrames(stream, longer);
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void AAudioOutput::onError(AAudioStream*, void* self, aaudio_result_t error) {
    warn("stream lost", error);
    // Un flux ne se ferme pas depuis son propre rappel : `tick` s'en charge.
    static_cast<AAudioOutput*>(self)->lost_.store(true, std::memory_order_release);
}

bool AAudioOutput::open() {
    if (stream_ != nullptr) return true;
    AAudioStreamBuilder* builder = nullptr;
    if (const aaudio_result_t result = AAudio_createStreamBuilder(&builder); result != AAUDIO_OK) {
        warn("no builder", result);
        return false;
    }
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    // La fréquence du simulateur, pas celle de la sortie : à AAudio de convertir si elles diffèrent.
    AAudioStreamBuilder_setSampleRate(builder, engine_.sampleRate());
    AAudioStreamBuilder_setDataCallback(builder, &AAudioOutput::onData, this);
    AAudioStreamBuilder_setErrorCallback(builder, &AAudioOutput::onError, this);
    lost_.store(false, std::memory_order_relaxed);
    holes_ = 0;
    aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &stream_);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK) {
        warn("open", result);
        stream_ = nullptr;
        return false;
    }
    // Une autre fréquence ou un autre format changeraient la note, ou pire : on préfère le silence, et le dire.
    if (AAudioStream_getSampleRate(stream_) != engine_.sampleRate() || AAudioStream_getFormat(stream_) != AAUDIO_FORMAT_PCM_FLOAT ||
        AAudioStream_getChannelCount(stream_) != 2) {
        warn("unexpected stream", AAUDIO_ERROR_INVALID_FORMAT);
        close();
        return false;
    }
    AAudioStream_setBufferSizeInFrames(stream_, kStartBursts * AAudioStream_getFramesPerBurst(stream_));
    result = AAudioStream_requestStart(stream_);
    if (result != AAUDIO_OK) {
        warn("start", result);
        close();
        return false;
    }
    return true;
}

void AAudioOutput::close() {
    if (stream_ == nullptr) return;
    // Certains systèmes se ferment mal pendant que le rappel tourne encore : on lui laisse le temps de finir.
    if (AAudioStream_requestStop(stream_) == AAUDIO_OK) {
        aaudio_stream_state_t state = AAUDIO_STREAM_STATE_STOPPING;
        AAudioStream_waitForStateChange(stream_, AAUDIO_STREAM_STATE_STOPPING, &state, kStopPatienceNs);
    }
    AAudioStream_close(stream_);
    stream_ = nullptr;
}

void AAudioOutput::tick() {
    if (!lost_.exchange(false, std::memory_order_acquire)) return;
    close();
    // La nouvelle sortie n'est pas toujours prête : on y revient au prochain passage.
    if (!open()) lost_.store(true, std::memory_order_release);
}

AAudioOutput::Info AAudioOutput::info() const {
    if (stream_ == nullptr) return {};
    return {AAudioStream_getSampleRate(stream_),
            AAudioStream_getFramesPerBurst(stream_),
            AAudioStream_getBufferSizeInFrames(stream_),
            AAudioStream_getBufferCapacityInFrames(stream_),
            std::max(0, AAudioStream_getXRunCount(stream_)),
            AAudioStream_getPerformanceMode(stream_) == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY};
}

}  // namespace voices
