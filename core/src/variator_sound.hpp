#pragma once

#include <array>
#include <cstdint>

#include "dsp.hpp"
#include "revforge/gearbox.hpp"

namespace revforge {

/**
 * Le bruit d'un variateur : la courroie d'acier d'une CVT, et la pompe qui la serre. Une force sur les paliers des poulies (N), que `GearboxSound` passe
 * dans le carter avec celle des dents.
 *
 *  - Chaque élément qui entre dans une poulie ou en sort y pose ou en retire sa part du serrage : une raie à la fréquence de passage (vitesse de la
 *    courroie sur l'épaisseur d'un élément), quatre fois, aux deux bouts de chaque arc. Les arcs changent avec le rapport : les quatre raies glissent
 *    l'une sur l'autre. Des éléments d'épaisseurs mêlées l'étalent, et leur motif revient à chaque tour de courroie.
 *  - La pompe : l'ondulation de sa pression, à son nombre de palettes.
 *  - Une courroie qui glisse : le frottement de l'acier, haché par les éléments.
 *
 * Un variateur à galets passe par les mêmes raies : ses crans de caoutchouc remplacent les éléments d'acier, plus longs, plus réguliers, et trop souples
 * pour cogner ; ce que tirent les brins remplace le serrage, et il n'y a pas de pompe.
 *
 * Rien n'y suit un rapport : tout suit la courroie et la pompe. Son générateur est à lui.
 */
class VariatorSound {
public:
    explicit VariatorSound(float sampleRate);
    void setup(const GearboxSpec& spec);
    bool fitted() const { return fitted_; }
    /** Toutes les `samples` échantillons : où aller. */
    void control(const GearboxDrive& drive, int samples);
    /** `ripple` : l'écart de vitesse dû aux explosions, en part de la vitesse. */
    float sample(float ripple);

private:
    static constexpr int kEnds = 4;
    float error(int element, int salt) const;

    float sr_;
    float dt_;
    bool fitted_ = false;
    CvtSpec spec_;
    bool rubber_ = false;
    RollerSpec rollers_;
    int elements_ = 0;       // éléments d'acier ou crans
    double pitchMm_ = 1.0;
    float pitchSpread_ = 0.0f, forceSpread_ = 0.0f;
    dsp::Noise noise_;
    const dsp::SineTable& sine_;
    std::array<float, 256> errors_{};
    float smooth_ = 0.0f;

    double element_ = 0.0;     // l'élément qui entre dans la poulie primaire, et où il en est
    float beltMs_ = 0.0f, beltStep_ = 0.0f;
    float pumpHz_ = 0.0f, pumpStep_ = 0.0f, pumpAt_ = 0.0f;
    std::array<float, kEnds> at_{};       // place de chaque bout d'arc le long de la courroie, en éléments
    std::array<float, kEnds> atStep_{};
    std::array<float, kEnds> force_{};
    std::array<float, kEnds> forceStep_{};
    float pumpForce_ = 0.0f, pumpForceStep_ = 0.0f;
    float slipForce_ = 0.0f, slipForceStep_ = 0.0f, slipHz_ = 0.0f, slipAt_ = 0.0f;
    float second_ = 0.0f;                 // ce qui reste de l'harmonique 2 sous la limite du filtre
    dsp::Svf slipBand_;
};

}  // namespace revforge
