#include "surge_sound.hpp"

#include "kotlin_math.hpp"

namespace revforge {

namespace {

// Un vrai coup monte et retombe de 6 dB en 16 ms chacun : la turbulence s'installe et meurt dans la roue et le conduit, deux fois lissée.
constexpr float kSwellS = 0.0085f;
// La roue reste décrochée entre deux retours, et souffle encore : les creux des vrais ne descendent que de 13 à 15 dB.
constexpr float kStalledShare = 0.24f;
constexpr float kPeakS = 0.35f;
// Le souffle, de 1,5 à 9 kHz : la moitié de l'énergie d'un vrai pompage est au-dessus de 2,8 kHz.
constexpr float kHissHz = 1500.0f;
constexpr float kHissTopHz = 9000.0f;
constexpr float kHiss = 1.5f;
// Le corps : le conduit et le carter, entre 400 et 900 Hz.
constexpr float kBodyHz = 620.0f;
constexpr float kBodyQ = 0.7f;
constexpr float kBody = 0.42f;
// Le décrochage tournant : de 0,5 à 0,9 fois la vitesse de l'arbre selon les mesures et calculs publiés sur des compresseurs de turbo.
constexpr float kToneShare = 0.5f;
constexpr float kToneGlide = 0.16f;
constexpr float kGlideS = 0.045f;
constexpr float kToneQ = 14.0f;
constexpr float kTone = 0.7f;
constexpr float kOvertone = 0.28f;
// Le niveau d'une bouche ouverte, à 1 m, pour un 2,0 L à 1,3 bar. Un jet proche du son rend en bruit 1e-4 de ce qu'il dissipe, dont le quart ou la
// moitié remonte le conduit (ordres de grandeur de la CEI 60534-8-3). Sur 3,5 bar et 0,3 kg/s de retour, 25 kW : de 107 à 110 dB au plus fort d'un coup.
constexpr float kOpenPa = 3.0f;
// Une boîte à air fermée : 10 dB de moins, et ses aigus s'y perdent (supposé, en bas de ce que retire une boîte).
constexpr float kBoxShare = 0.32f;
constexpr float kBoxTopHz = 2500.0f;
constexpr float kNoiseRmsInverse = 1.732f;
constexpr float kSilent = 1e-3f;

float onePole(float hz, float sr) { return 1.0f - km::exp(-2.0f * static_cast<float>(km::kPi) * hz / sr); }

/** Ce qui ramène à une valeur efficace de 1 un bruit uniforme passé dans une bande de `Svf`. */
float bandNorm(float hz, float q, float sr) { return kNoiseRmsInverse * km::sqrt(sr / (static_cast<float>(km::kPi) * hz * q)); }

}  // namespace

SurgeSound::SurgeSound(float sampleRate)
    : sr_(sampleRate),
      swellCoef_(1.0f - km::exp(-1.0f / (kSwellS * sampleRate))),
      peakDecay_(km::exp(-1.0f / (kPeakS * sampleRate))),
      glideDecay_(km::exp(-1.0f / (kGlideS * sampleRate))),
      topCoef_(onePole(km::min(kHissTopHz, sampleRate * 0.4f), sampleRate)),
      boxCoef_(onePole(kBoxTopHz, sampleRate)),
      bodyNorm_(bandNorm(kBodyHz, kBodyQ, sampleRate)) {
    hiss_.set(kHissHz, 0.707f, sampleRate);
    body_.set(kBodyHz, kBodyQ, sampleRate);
}

float SurgeSound::random() {
    std::uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_ = x;
    return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
}

void SurgeSound::control(float backflow, float shaftHz) {
    goal_ = backflow;
    shaftHz_ = shaftHz;
    // Chaque retour relance la note un peu plus haut ; elle redescend pendant le coup.
    const bool returning = backflow > 0.02f;
    if (returning && !returning_) glide_ = 1.0f;
    returning_ = returning;
    if (goal_ <= 0.0f && level_ < kSilent && peak_ < kSilent) return;
    const float hz = km::coerceIn(shaftHz_ * (kToneShare + kToneGlide * glide_), 150.0f, sr_ * 0.2f);
    tone_.set(hz, kToneQ, sr_);
    overtone_.set(2.0f * hz, kToneQ, sr_);
    toneNorm_ = bandNorm(hz, kToneQ, sr_);
}

float SurgeSound::sample() {
    if (goal_ <= 0.0f && level_ < kSilent && peak_ < kSilent) {
        rise_ = level_ = peak_ = 0.0f;
        return 0.0f;
    }
    rise_ += (goal_ - rise_) * swellCoef_;
    level_ += (rise_ - level_) * swellCoef_;
    peak_ = km::max(level_, peak_ * peakDecay_);
    glide_ *= glideDecay_;
    const float swell = km::max(level_, kStalledShare * peak_);
    // Le bruit d'un jet croît bien plus vite dans les aigus que dans les graves : entre deux coups, ce sont eux qui s'éteignent.
    const float bright = swell * swell / km::max(peak_, 1e-6f);

    const float wide = random();
    hiss_.process(wide);
    top_ += (wide - hiss_.lp - hiss_.k * hiss_.bp - top_) * topCoef_;
    body_.process(wide);
    const float narrow = random();
    tone_.process(narrow);
    overtone_.process(narrow);
    const float sound = kHiss * kNoiseRmsInverse * top_ * bright + kBody * bodyNorm_ * body_.bp * swell + kTone * toneNorm_ * tone_.bp * swell +
                        kOvertone * toneNorm_ * overtone_.bp * bright;
    if (open_) return sound * kOpenPa;
    box_ += (sound - box_) * boxCoef_;
    return box_ * kOpenPa * kBoxShare;
}

}  // namespace revforge
