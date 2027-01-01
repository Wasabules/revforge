#pragma once

#include "limiter.hpp"
#include "voice.hpp"

#include <array>
#include <atomic>
#include <memory>
#include <string_view>
#include <thread>

namespace voices {

/** L'application en propose 8 ; le banc va chercher plus loin où l'appareil cède. */
inline constexpr int kMaxVoices = 16;

/** Ce qui joue. */
struct Setup {
    struct Car {
        int preset = 0;
        int detail = REVFORGE_DETAIL_FULL;
    };
    std::array<Car, kMaxVoices> cars{}; /* la première est celle qu'on conduit */
    int count = 1;
    bool threads = true;         /* un fil par voiture ; sinon le rappel audio calcule tout, comme dans un navigateur */
    int leadFrames = 1024;       /* l'avance que prend chaque fil (21 ms) */
    bool leadGrows = true;       /* une voix qui manque prend plus d'avance, jusqu'à `kLeadMax` */
};
/** La place d'un préréglage dans la bibliothèque ; -1 : inconnu. */
int presetIndex(std::string_view id);
/** La voiture `mine` et un plateau varié autour d'elle. */
std::array<Setup::Car, kMaxVoices> grid(int mine, int myDetail, int othersDetail);
inline constexpr int kLeadStep = 256;
inline constexpr int kLeadMax = 4096;

/** Ce que cela coûte, depuis la lecture précédente. */
struct Load {
    struct Car {
        double share = 0.0;   /* part d'un cœur : temps de processeur sur durée du son rendu */
        double worstMs = 0.0; /* le pire bloc de `kBlock` échantillons */
        int missed = 0;
        int core = -1;
    };
    std::array<Car, kMaxVoices> cars{};
    int count = 0;
    bool threads = true;
    double share = 0.0;      /* toutes les voix et le mélange */
    double mixShare = 0.0;   /* ce que le rappel audio fait en plus : mélange et limiteur */
    double worstCallbackMs = 0.0;
    int missed = 0;          /* blocs manqués, toutes voix */
    int leadFrames = 0;      /* l'avance de la voix qui en prend le plus ; 0 : tout dans le rappel */
    int nice = 0;            /* la politesse obtenue par les fils de calcul */
    float limiterGain = 1.0f;
};

/**
 * Le moteur audio : N voitures, chacune avec son fil qui calcule en avance, et le mélange que fait le rappel audio. Rien ici ne connaît Android.
 *
 * Les fils : `render` depuis le rappel audio ; `controls` de partout ; tout le reste depuis un même fil, qui n'est ni l'un ni l'autre.
 */
class Engine {
public:
    explicit Engine(int sampleRate = kSampleRate);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /**
     * Met ce réglage en place : ne crée que les voitures qui changent, puis les échange avec les anciennes en quelques millisecondes de silence.
     * Une voiture en trop se range, prête à revenir. Alloue et calcule. Faux si un préréglage n'existe pas : rien ne change.
     */
    bool configure(const Setup& setup);
    const Setup& setup() const { return setup_; }
    int sampleRate() const { return sampleRate_; }

    void play();
    /** Arrête les fils de calcul ; `render` ne donne plus que du silence. Au retour, le rappel ne touche plus aucune voiture. */
    void pause();
    bool playing() const { return live_.load(std::memory_order_relaxed); }
    /** Toutes les voix ont pris leur avance. */
    bool ready() const;
    /** L'avance de la voix qui en a le moins, en échantillons. */
    int ahead() const;

    /** Le rappel audio : `frames` échantillons stéréo entrelacés. N'alloue pas, ne verrouille pas, n'attend pas. */
    void render(float* interleaved, int frames) noexcept;

    Controls& controls() { return controls_; }
    Dials dials() const;
    Load load();

private:
    void work(Voice& voice, int lead, bool grows);
    void mix(float* interleaved, int frames) noexcept;

    const int sampleRate_;
    Setup setup_;
    Controls controls_;
    std::array<std::unique_ptr<Voice>, kMaxVoices> cars_;
    std::array<std::thread, kMaxVoices> workers_;
    std::atomic<bool> stop_{false};
    std::atomic<int> deepest_{0};
    std::atomic<int> nice_{0};

    // La poignée de main avec le rappel : il dit qu'il entre, puis regarde s'il peut ; `pause` ferme, puis attend qu'il soit sorti.
    std::atomic<bool> live_{false};
    std::atomic<bool> inside_{false};

    Limiter limiter_;
    std::atomic<std::int64_t> callbackCpuNs_{0};
    std::atomic<std::int64_t> callbackFrames_{0};
    std::atomic<std::int64_t> callbackWorstNs_{0};
    std::atomic<float> limiterGain_{1.0f};

    /** Ce que `load` avait lu la fois d'avant. */
    struct Seen {
        std::int64_t cpuNs = 0;
        std::int64_t frames = 0;
        std::uint32_t missed = 0;
    };
    std::array<Seen, kMaxVoices> seen_{};
    std::int64_t seenCallbackCpuNs_ = 0;
    std::int64_t seenCallbackFrames_ = 0;
};

}  // namespace voices
