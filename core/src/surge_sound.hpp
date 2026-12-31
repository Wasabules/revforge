#pragma once

#include <cstdint>

#include "dsp.hpp"

namespace revforge {

/**
 * Le pompage d'un turbo sans soupape de décharge, le « stututu ». Son rythme vient de `TurboCharger` : l'air comprimé revient par la roue, la
 * pression retombe, le compresseur reprend. Ici, ce qu'on en entend à la bouche d'admission, d'après onze vrais pompages (docs/modele.md, « Le turbo ») :
 * un gonflement rond à chaque retour, large de 500 Hz à 10 kHz, dont les aigus s'éteignent entre les coups ; et la note du décrochage tournant de
 * la roue, à une part de la vitesse de l'arbre, qui glisse dans chaque coup et descend de coup en coup avec lui.
 *
 * Rien ne tourne, et rien n'est tiré, tant que l'air ne revient pas.
 */
class SurgeSound {
public:
    explicit SurgeSound(float sampleRate);

    /** Une boîte à air fermée garde les aigus et le gros du niveau ; un cône ou des cornets laissent tout sortir. */
    void setOpen(bool open) { open_ = open; }
    /** Tous les quelques échantillons : la force du retour d'air (`TurboDrive::backflowShare`) et la vitesse de l'arbre. */
    void control(float backflow, float shaftHz);
    /** Ce qui sort de la bouche, en pascals à 1 m. */
    float sample();
    /** Le niveau du moment, avant le timbre : pour les tests et l'affichage. */
    float level() const { return level_; }

private:
    float random();

    float sr_;
    std::uint32_t rng_ = 0x51ED270Bu;
    bool open_ = false;
    float goal_ = 0.0f;
    float rise_ = 0.0f;
    float level_ = 0.0f;
    float peak_ = 0.0f;
    float glide_ = 0.0f;
    float shaftHz_ = 0.0f;
    bool returning_ = false;
    float swellCoef_, peakDecay_, glideDecay_, topCoef_, boxCoef_;
    float bodyNorm_;
    float toneNorm_ = 0.0f;
    float top_ = 0.0f;
    float box_ = 0.0f;
    dsp::Svf hiss_, body_, tone_, overtone_;
};

}  // namespace revforge
