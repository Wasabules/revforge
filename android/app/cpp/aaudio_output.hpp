#pragma once

#include "engine.hpp"

#include <aaudio/AAudio.h>

#include <atomic>

namespace voices {

/**
 * La sortie d'un téléphone : un flux AAudio à faible latence, qui appelle `Engine::render`. Son tampon commence au plus court et grandit d'un
 * bloc à chaque trou. Un casque branché ou retiré coupe le flux : `tick` le rouvre. Tout s'appelle du même fil, hors du rappel.
 */
class AAudioOutput {
public:
    /** Ce que le système a donné. */
    struct Info {
        int sampleRate = 0;
        int burst = 0;
        int buffer = 0;
        int capacity = 0;
        int holes = 0; /* trous comptés par le système depuis l'ouverture */
        bool lowLatency = false;
    };

    explicit AAudioOutput(Engine& engine) : engine_(engine) {}
    ~AAudioOutput() { close(); }
    AAudioOutput(const AAudioOutput&) = delete;
    AAudioOutput& operator=(const AAudioOutput&) = delete;

    /** Faux : aucune sortie audio ne s'ouvre. */
    bool open();
    void close();
    /** À appeler plusieurs fois par seconde : rouvre un flux coupé. */
    void tick();
    bool isOpen() const { return stream_ != nullptr; }
    Info info() const;

private:
    static aaudio_data_callback_result_t onData(AAudioStream* stream, void* self, void* audio, int32_t frames);
    static void onError(AAudioStream* stream, void* self, aaudio_result_t error);

    Engine& engine_;
    AAudioStream* stream_ = nullptr;
    std::atomic<bool> lost_{false};
    int32_t holes_ = 0; /* au rappel */
};

}  // namespace voices
