#pragma once

#include "ring.hpp"

#include <revforge.h>

#include <atomic>
#include <cstdint>
#include <memory>

namespace voices {

/** La fréquence du simulateur, celle du site et du jeu : il n'est pas invariant en fréquence d'échantillonnage (docs/modele.md). */
inline constexpr int kSampleRate = 48000;
/** Ce qu'une voix calcule d'un coup : le bloc d'un navigateur. */
inline constexpr int kBlock = 128;

/** Les pédales et la clé de la voiture qu'on conduit : écrites par l'écran, lues par le fil qui la calcule. */
struct Controls {
    std::atomic<float> throttle{0.0f};
    std::atomic<float> brake{0.0f};
    std::atomic<bool> ignition{false};
    std::atomic<std::uint32_t> cranks{0}; /* un de plus : un coup de démarreur */
};

/** Ce que fait la voiture, publié par son fil. */
struct Dials {
    float rpm = 0.0f;
    float redline = 0.0f;
    float speedKmh = 0.0f;
    int gear = 0;
    std::uint32_t flags = 0; /* REVFORGE_STATE_* */
};

/** Ce que coûte une voix, depuis sa création ; chaque compteur n'a qu'un écrivain. */
struct Meters {
    std::atomic<std::int64_t> cpuNs{0};
    std::atomic<std::int64_t> frames{0};
    std::atomic<std::int64_t> worstNs{0}; /* le pire bloc ; remis à zéro par qui le lit */
    std::atomic<std::uint32_t> missed{0}; /* rappels audio où la voix n'avait pas de quoi répondre */
    std::atomic<int> core{-1};
};

/**
 * Une voiture, sa simulation et son son, avec son avance dans un tampon circulaire. Un seul fil la calcule (`renderBlock`) : le sien, ou le
 * rappel audio quand tout passe par lui. Le rappel la lit (`mix`).
 */
class Voice {
public:
    /**
     * `driver` : les pédales ; NULL : le pilote automatique. `slot` : sa place autour de l'auditeur (0 : la voiture qu'on conduit, écoutée de
     * derrière). Créer alloue et calcule (de 15 à 45 ms sur un PC), premier bloc compris : hors du fil audio. `valid` est faux si le préréglage
     * n'existe pas.
     */
    Voice(int preset, int slot, int detail, const Controls* driver, int sampleRate = kSampleRate);
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;

    bool valid() const { return car_ != nullptr; }
    int preset() const { return preset_; }
    /** `REVFORGE_DETAIL_*`, de n'importe quel fil sauf celui du son : le premier passage sous le plein détail alloue. */
    void setDetail(int detail);

    /** Calcule `kBlock` échantillons de plus. L'appelant a vérifié la place. N'alloue pas. */
    void renderBlock();
    int ahead() const { return ring_.fill(); }

    /** Rappel audio : ajoute `frames` échantillons à `left` et `right`. Ce qui manque est compté, et le son s'éteint sans claquer. */
    void mix(float* left, float* right, int frames);

    /** Son fil a pris son avance : d'ici là, le rappel ne compte pas de manque. */
    void setReady(bool ready) { ready_.store(ready, std::memory_order_release); }
    bool ready() const { return ready_.load(std::memory_order_acquire); }

    Meters& meters() { return meters_; }
    Dials dials() const;

private:
    struct Destroy {
        void operator()(revforge_car* car) const { revforge_car_destroy(car); }
    };

    void followKey();
    void publishDials();

    std::unique_ptr<revforge_car, Destroy> car_;
    revforge_sound* sound_ = nullptr; /* il vit et meurt avec la voiture */
    const int preset_;
    const Controls* const driver_;
    const int sampleRate_;
    int detail_;
    bool ignition_ = false;
    std::uint32_t cranks_ = 0;
    int sinceDials_ = 0;

    Ring ring_;
    std::atomic<bool> ready_{false};
    Meters meters_;

    std::atomic<float> rpm_{0.0f};
    std::atomic<float> redline_{0.0f};
    std::atomic<float> speedKmh_{0.0f};
    std::atomic<int> gear_{0};
    std::atomic<std::uint32_t> flags_{0};

    // Côté rappel : de quoi passer sans claquer du son au silence, et retour.
    bool starved_ = true;
    float lastLeft_ = 0.0f;
    float lastRight_ = 0.0f;
    float stepLeft_ = 0.0f;
    float stepRight_ = 0.0f;
};

}  // namespace voices
