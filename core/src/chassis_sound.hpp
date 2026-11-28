#pragma once

#include <array>
#include <cstdint>

#include "dsp.hpp"
#include "revforge/chassis_drive.hpp"

namespace revforge {

/**
 * Les sons du châssis, à part du moteur : ils reçoivent l'état de chaque roue (`ChassisDrive`, à la cadence de la physique) et
 * rendent, échantillon par échantillon, la pression à 1 m de chaque roue et ce que la caisse fait entendre dans l'habitacle.
 * Voir « Les sons du châssis » dans docs/modele.md.
 *
 *  - Le crissement : la vibration auto-entretenue des pains de gomme qui glissent (Senda et al., 1984). Sa note vient de
 *    l'épaisseur de gomme, son seuil et son niveau de la vitesse de glissement ; ses harmoniques, sa modulation et son
 *    glissement vers le grave sont mesurés sur de vrais enregistrements.
 *  - Le relief (vibreur, bandes rugueuses) : la roue suit le relief, enveloppé par l'aire de contact, à la fréquence audio ;
 *    l'amortisseur et le ressort en passent la force à la caisse, et les pains de gomme qui frappent chaque arête rayonnent.
 *  - Le gravier : un crépitement serré sous la bande de roulement, et les cailloux qu'elle projette sous la caisse.
 *  - L'herbe : un frottement faible, supposé faute de toute référence.
 *  - La caisse : la butée qui talonne, et l'amortisseur qui donne un coup sur une bosse, passent par ses modes (30 à 300 Hz).
 *
 * Chaque son tire de son propre générateur, un par roue : rien ne décale les tirages du moteur ni ceux d'une autre roue. Tant
 * que `setDrive` n'a pas été appelé, rien ne tourne ; une roue au repos sur l'enrobé rend des zéros exacts. Rien n'alloue.
 */
class ChassisSound {
public:
    explicit ChassisSound(float sampleRate);

    void setDrive(const ChassisDrive& drive);
    bool fed() const { return fed_; }
    /** Un échantillon : la pression à 1 m de chaque roue (Pa), et la pression à la tête dans l'habitacle, par la caisse (Pa). */
    void sample(std::array<float, kWheels>& wheels, float& cabin);
    /** Ce que le roulement normal des pneus devient sur ces sols, en part de celui de l'enrobé : l'herbe l'étouffe. */
    float rollingShare() const { return rollingShare_; }

    // ── Pour les tests et le banc : ce que le son a compris de l'état ──
    /** Le crissement de cette roue, de 0 à 1, et sa fondamentale (Hz). */
    float squealShare(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].squealNow; }
    float squealHz(int wheel) const { return wheels_[static_cast<std::size_t>(wheel)].squealHz; }
    /** La cadence des chocs du relief sous cette roue (Hz) : vitesse le long du relief, sur son pas. */
    float reliefHz(int wheel) const;
    /** Les cailloux projetés depuis le début, toutes roues confondues. */
    std::uint32_t stones() const { return stones_; }

    /** Le seuil du crissement (m/s de glissement dans l'aire de contact), à cette vitesse de la voiture : Sakai, Senda. */
    static float squealThresholdMs(float carMs);
    /** La fondamentale du crissement pour cette épaisseur de gomme (Hz) : un pain de gomme en cisaillement (Senda, éq. 1). */
    static float squealFundamentalHz(float treadMm);
    /** Le niveau efficace du crissement établi, à 1 m d'un pneu (Pa) : Senda (2 à 5 Pa à 1,2 m) et Sakai (1,5 Pa ramenés à 1 m). */
    static constexpr float kSquealPa = 3.5f;

private:
    static constexpr int kControlSamples = 32;
    static constexpr int kHarmonics = 4;
    static constexpr int kBodyModes = 7;

    /** Une grandeur qui suit sa cible en ligne droite d'un contrôle au suivant, et la rejoint exactement. */
    struct Ramp {
        float now = 0.0f;
        float step = 0.0f;
        float goal = 0.0f;
        void aim(float to, float samples) {
            now = goal;
            goal = to;
            step = (to - now) / samples;
        }
        void next() { now += step; }
        bool idle() const { return now == 0.0f && goal == 0.0f; }
    };

    struct Wheel {
        ChassisWheel in;
        // Glissement et crissement.
        float squealNow = 0.0f;      // part du crissement établi, 0 à 1, au contrôle
        Ramp squeal, slide;          // niveaux (Pa)
        Ramp pitch;                  // fondamentale (Hz)
        Ramp fm, am;                 // modulations aléatoires, en part
        float squealHz = 700.0f;
        float heat = 0.0f;           // l'échauffement de la gomme qui glisse, 0 à 1
        double squealPhase = 0.0;    // en tours
        double rotation = 0.0;       // tours de roue, pour ce qui revient à chaque tour
        float rotationRate = 0.0f;   // tours par échantillon
        std::array<float, kHarmonics> harmonicPhase{};
        dsp::Svf fmBand, amBand, slideBand, slideTop;
        dsp::Noise squealNoise;
        // Les repères reçus : position sur le relief et débattement, et le son rendu depuis le dernier.
        bool known = false;
        double reliefDatum = 0.0, reliefPrev = 0.0;
        float travelDatum = 0.0f, travelPrev = 0.0f;
        int since = 0;               // échantillons rendus depuis le dernier repère
        int window = 0;              // échantillons entre les deux derniers repères séparés par du son
        bool fresh = false;
        // Le relief, suivi à la fréquence audio, et la roue qui le suit. `relief` : le dernier sol à relief (`Ground`), qu'on
        // entend encore s'effacer ; `reliefShare` : sa part, qui monte et descend sur un pas du motif.
        int relief = 0;
        Ramp reliefShare;
        double reliefAt = 0.0;
        float reliefSpeed = 0.0f;    // vitesse le long du relief (m/s), mesurée entre deux repères
        float reliefVel = 0.0f;      // m par échantillon
        float travelVel = 0.0f;      // vitesse de débattement (m/s), mesurée de même
        float hubX = 0.0f, hubV = 0.0f;  // la masse non suspendue, depuis sa position de repos (m, m/s)
        float envelopeM = 0.12f;
        float treadPrev = 0.0f;      // le relief vu par un pain de gomme, à l'échantillon précédent
        float slapGain = 0.0f;
        dsp::Svf slapBand, slapNoiseBand, slapHigh, slapTop;
        dsp::Noise reliefNoise;
        // La caisse.
        Ramp damper, bump;           // forces (N)
        // Gravier.
        Ramp crunch;                 // amplitude d'un grain (Pa)
        float grainChance = 0.0f;    // probabilité d'un grain par échantillon
        float throwChance = 0.0f;    // probabilité d'une projection par échantillon
        float throwGain = 0.0f;      // amplitude médiane d'une projection (Pa)
        float hollowShare = 1.0f;
        dsp::Svf crunchLow, crunchHigh, pingBand, hollowBand, clickTop;
        float clickPrev = 0.0f;
        dsp::Noise gravelNoise;
        // Herbe.
        Ramp grass;
        dsp::Svf grassBand, grassTop;
        dsp::Noise grassNoise;
    };

    void control();
    void controlWheel(Wheel& w);
    float squealSample(Wheel& w);
    float reliefSample(Wheel& w, float& bodyForce);
    float gravelSample(Wheel& w, float& inside);
    float grassSample(Wheel& w);
    float body(float force);

    float sr_;
    float dt_;
    bool fed_ = false;
    ChassisDrive drive_;
    std::array<Wheel, kWheels> wheels_{};
    int controlLeft_ = 0;
    float rollingShare_ = 1.0f;
    std::uint32_t stones_ = 0;
    // Normalisations des bruits filtrés : un bruit uniforme passé dans un passe-bande d'état, ramené à un écart type de 1.
    float fmNorm_ = 1.0f, slideNorm_ = 1.0f, grassNorm_ = 1.0f;
    // La caisse : quelques modes de 30 à 300 Hz, après un passe-haut qui retire le mouvement lent des suspensions.
    dsp::Svf bodyHigh_, bodyHigher_;
    std::array<dsp::Svf, kBodyModes> bodyModes_{};
};

}  // namespace revforge
