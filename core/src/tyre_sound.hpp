#pragma once

#include <array>
#include <cstdint>

#include "dsp.hpp"
#include "revforge/chassis_drive.hpp"

namespace revforge {

/** Ce qu'un sol change au bruit d'un pneu (voir « Le bruit des pneus » dans docs/modele.md). */
struct TyreGround {
    /** Le roulement, en part de celui de l'enrobé ; `dull` : il perd ses aigus au-dessus de cette fréquence (Hz, 0 : non). */
    float rolling = 1.0f;
    float dullHz = 0.0f;
    /** Le frottement d'un pneu qui glisse, en part de celui de l'enrobé. */
    float friction = 1.0f;
    /**
     * La branche descendante du frottement, qui fait crier (Senda) : sa pente, en taux de croissance de la vibration par m/s (1/s par
     * m/s), la vitesse de glissement où elle commence (le sommet du frottement, m/s), et celle sur laquelle elle s'aplatit (m/s).
     */
    float squealGain = 0.0f;
    float squealFromMs = 0.7f;
    float squealWidthMs = 1.6f;
    /** Ce que la texture du sol dérange la vibration : le bruit qui l'entretient sous le seuil, et qui brouille sa note au-dessus. */
    float roughness = 1.0f;
};
const TyreGround& tyreGroundOf(Ground ground);

/**
 * Le bruit d'un pneu dans toute sa plage, en pascals à 1 m de lui, échantillon par échantillon, à partir de l'état de sa roue :
 *
 *  - le roulement : le spectre par octave de CNOSSOS, dont chaque bande a sa pente avec la vitesse, la charge, le sol, la route qui
 *    varie au fil des mètres, et la note des pains de gomme qui suit la vitesse ;
 *  - le frottement : large, il monte avec la vitesse de glissement bien avant tout cri, et sa bande monte avec elle ;
 *  - le cri : la vibration auto-entretenue des pains qui glissent, née de la branche descendante du frottement (Senda). Son amplitude
 *    complexe suit la forme normale d'une bifurcation de Hopf, celle que donne la méthode de la moyenne de Senda : elle croît si la
 *    pente du frottement l'emporte sur ce que les pains emportent en quittant l'aire de contact, et sature d'elle-même. Le seuil, la
 *    montée, l'extinction, le bruit coloré qui précède le cri et le brouillage de sa note en découlent : rien n'est saisi.
 *
 * Chaque pneu a son générateur : rien ne décale les tirages d'une autre roue. Rien n'alloue ; un pneu immobile rend des zéros exacts.
 */
class TyreSound {
public:
    /**
     * La note de chaque pneu face à celle de sa gomme : deux pneus n'ont jamais la même. Les prises montrent deux raies à la fois dans un
     * virage tenu, à un tiers d'octave l'une de l'autre ; les pneus avant, plus usés, chantent plus haut (écarts supposés).
     */
    static constexpr std::array<float, kWheels> kWheelNote{1.0f, 1.05f, 0.87f, 0.91f};
    static constexpr int kControlSamples = 32;
    static constexpr int kVoices = 3;

    /** `salt` : la graine de ce pneu ; `note` : sa note face à celle de sa gomme (deux pneus n'ont jamais la même). */
    void init(float sampleRate, std::uint32_t salt, float note);
    /** L'état de la roue, à chaque contrôle (32 échantillons). `rolling` : le roulement est à lui (faux : la route le fait). */
    void control(const ChassisWheel& in, bool rolling);
    /** Un échantillon : la pression à 1 m (Pa). */
    float sample();
    /**
     * De loin, quatre pneus qui roulent n'en font qu'un : le premier prend la puissance des quatre, bande par bande, et les autres ne roulent plus. Leur
     * frottement et leur cri restent à chacun. Après leurs quatre `control`, à chaque contrôle.
     */
    static void gatherRolling(const std::array<TyreSound*, kWheels>& tyres);
    /** Reprend ce qui dure : la chaleur de la gomme, et le chemin roulé. */
    void follow(const TyreSound& o) {
        heatK_ = o.heatK_;
        path_ = o.path_;
    }
    /** Ce que la route fait passer au moyeu en roulant (N, efficace) : la caisse l'entend (chassis_sound.cpp). */
    float structureN() const { return structureN_; }

    /** Plus rien à rendre : ni frottement, ni cri. */
    bool silent() const { return rollingIdle_ && slide_.idle() && squealIdle_; }
    /** Le cri dans ce que rend le pneu, de 0 à 1 : sa pression face au tout. Nul tant que la vibration ne croît pas. */
    float squealShare() const { return squealNow_; }
    /** Sa note (Hz). */
    float squealHz() const { return squealHz_; }
    /** Le taux de croissance de la vibration (1/s) : négatif, elle s'éteint. */
    float growth() const { return growth_; }
    /** L'échauffement de la gomme qui frotte (K). */
    float heatK() const { return heatK_; }
    /** Ce roulement en part de celui de l'enrobé, pour les essais. */
    float rollingPa() const { return rollingPa_; }

    // ── Les lois, à part, pour les essais ──
    /** La note d'un pain de gomme en cisaillement (Hz ; Senda, éq. 1), de cette épaisseur de gomme et de cette largeur (mm). */
    static float fundamentalHz(float treadMm, float blockMm = 25.0f);
    /** La part de l'aire de contact qui glisse (pneu à brosse) : le glissement rapporté à celui du sommet d'adhérence. */
    static float slidingShare(float saturation);
    /** La longueur de l'aire de contact (m), 2·√(r·Δz). */
    static float contactLengthM(float loadN, float radiusM, float tyreNPerM);
    /** Le taux de croissance du cri (1/s) : ce que donne la pente du frottement, moins ce qu'emportent les pains qui sortent. */
    static float growthPerS(const TyreGround& ground, float slideMs, float rollMs, float slidingShare, float contactM);
    /** Le glissement rapporté à celui du sommet, quand la physique ne le dit pas : un pneu de tourisme chargé de 4 kN. */
    static float estimatedSaturation(const ChassisWheel& in);

private:
    static constexpr int kBands = 6, kPattern = kBands;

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
        /** Une autre cible pour le contrôle en cours. */
        void turn(float to, float samples) {
            goal = to;
            step = (to - now) / samples;
        }
        void next() { now += step; }
        bool idle() const { return now == 0.0f && goal == 0.0f; }
    };
    /** Huit `Ramp` de front. */
    struct Ramps {
        std::array<simd::F4, 2> now{}, step{}, goal{};
        void aim(int i, float to, float samples) {
            now[slot(i)][i % 4] = goal[slot(i)][i % 4];
            turn(i, to, samples);
        }
        void turn(int i, float to, float samples) {
            goal[slot(i)][i % 4] = to;
            step[slot(i)][i % 4] = (to - now[slot(i)][i % 4]) / samples;
        }
        float goalOf(int i) const { return goal[slot(i)][i % 4]; }
        bool idle() const {
            for (int i = 0; i < 8; ++i) {
                if (now[slot(i)][i % 4] != 0.0f || goal[slot(i)][i % 4] != 0.0f) return false;
            }
            return true;
        }
        static std::size_t slot(int i) { return static_cast<std::size_t>(i / 4); }
    };
    float roadSample();
    float squealSample();

    float sr_ = 48000.0f;
    float dt_ = 1.0f / 48000.0f;
    float note_ = 1.0f;

    // Le roulement.
    std::array<dsp::Svf4, 2> bands_{};  // les bandes, puis les pains de la bande de roulement (`kPattern`)
    std::array<float, kBands> bandNorm_{};
    Ramps bandGain_;
    float patternNorm_ = 1.0f;
    dsp::Svf roadTop_, dull_;
    float dullHz_ = 0.0f;
    Ramp dullMix_;
    dsp::Noise roadNoise_;
    std::uint32_t salt_ = 0;
    double path_ = 0.0;        // le chemin roulé (m)
    float rollingPa_ = 0.0f;
    bool rollingIdle_ = true;

    float structureN_ = 0.0f;

    // Le frottement.
    dsp::Svf slideBand_, slideTop_;
    float slideHz_ = 0.0f;
    float slideNorm_ = 1.0f;
    Ramp slide_;
    float slideMs_ = 0.0f;     // la vitesse de glissement, lissée (m/s)
    float sliding_ = 0.0f;     // la part de l'aire qui glisse, lissée

    // Le cri.
    simd::F4 re_{}, im_{};                     // l'amplitude complexe de chaque voix, dans le repère qui tourne à la note
    std::array<double, kVoices> phases_{};     // en tours
    Ramp growthRamp_, level_, pitch_, fm_, am_;
    float add_ = 0.0f;         // bruit ajouté par échantillon
    float smear_ = 0.0f;       // brouillage de phase par échantillon
    dsp::Svf fmBand_, amBand_, flickerBand_;
    float fmNorm_ = 1.0f;
    dsp::Noise squealNoise_;
    double rotation_ = 0.0;
    float rotationRate_ = 0.0f;
    std::array<float, 3> harmonicCos_{}, harmonicSin_{};
    float growth_ = -1000.0f;
    float squealHz_ = 900.0f;
    float squealNow_ = 0.0f;
    float heatK_ = 0.0f;
    bool squealIdle_ = true;
};

}  // namespace revforge
