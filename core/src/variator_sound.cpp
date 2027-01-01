#include "variator_sound.hpp"

#include <algorithm>
#include <cmath>

#include "kotlin_math.hpp"
#include "revforge/cvt.hpp"
#include "revforge/roller_variator.hpp"

namespace revforge {

namespace {

constexpr float kPi = 3.14159265f;
// Le piston de la poulie secondaire, et l'angle des flasques (cvt.cpp).
constexpr float kPistonM2 = 0.019f;
constexpr float kTanHalfAngle = 0.19438f;
// Un élément n'entre pas d'un coup : il se cale en glissant de quelques degrés. Ce qui reste d'un échelon à sa fréquence de passage (supposé).
constexpr float kEntryShare = 0.25f;
constexpr float kSecondHarmonic = 0.3f;
// Il frappe d'autant plus fort que la courroie va vite.
constexpr float kReferenceMs = 10.0f;
// Les épaisseurs mêlées et les défauts de chaque élément, en part d'un élément et de sa force (supposés).
constexpr float kPitchSpread = 0.16f;
constexpr float kForceSpread = 0.25f;
// La pompe : dix palettes, une ondulation de 2 % de sa pression sur un centimètre carré de carter (supposés).
constexpr float kPumpVanes = 10.0f;
constexpr float kPumpRipple = 0.02f;
constexpr float kPumpAreaM2 = 1e-4f;
// Une courroie qui glisse : la part de son frottement qui ondule (supposée).
constexpr float kFriction = 0.09f;
constexpr float kSlipRough = 0.15f;
// Le caoutchouc : un cran s'écrase en entrant, il n'en reste qu'un dixième d'échelon ; moulés, les crans se ressemblent ; et il frotte bien plus que
// l'acier dans l'huile (supposés : aucune mesure trouvée du bruit d'une courroie de scooter seule).
constexpr float kRubberEntry = 0.10f;
constexpr float kRubberSecond = 0.15f;
constexpr float kRubberPitchSpread = 0.05f;
constexpr float kRubberForceSpread = 0.18f;
constexpr float kRubberFriction = 0.4f;
constexpr float kRubberSlipMs = 1.5f;
// En dessous, elle ne glisse pas : elle s'étire en passant le couple, sans bruit.
constexpr float kRubberCreepMs = 0.8f;

}  // namespace

VariatorSound::VariatorSound(float sampleRate) : sr_(sampleRate), dt_(1.0f / sampleRate), sine_(dsp::sineTable()) {
    noise_.state = 0x51C7E9u;
    dsp::Noise draw;
    draw.state = 0x2B7D13u;
    for (float& e : errors_) e = draw.next();
    slipBand_.set(km::min(2600.0f, sr_ * 0.4f), 0.7f, sr_);
}

float VariatorSound::error(int element, int salt) const {
    const unsigned at = static_cast<unsigned>(element) * 37u + static_cast<unsigned>(element >> 8) * 91u + static_cast<unsigned>(salt) * 101u;
    return errors_[at & 255u];
}

void VariatorSound::setup(const GearboxSpec& spec) {
    rubber_ = spec.roller.fitted;
    fitted_ = spec.cvt.fitted || rubber_;
    spec_ = spec.cvt;
    rollers_ = spec.roller;
    elements_ = rubber_ ? spec.roller.cogs : spec.cvt.elements;
    pitchMm_ = rubber_ ? spec.roller.cogMm : spec.cvt.elementMm;
    pitchSpread_ = rubber_ ? kRubberPitchSpread : kPitchSpread;
    forceSpread_ = rubber_ ? kRubberForceSpread : kForceSpread;
    slipBand_.set(km::min(rubber_ ? 1100.0f : 2600.0f, sr_ * 0.4f), 0.7f, sr_);
    element_ = 0.0;
}

void VariatorSound::control(const GearboxDrive& drive, int samples) {
    if (!fitted_) return;
    const float per = 1.0f / static_cast<float>(samples);
    // La même douceur que les dents : 2 ms.
    if (smooth_ == 0.0f) smooth_ = 1.0f - km::exp(-static_cast<float>(samples) / (0.002f * sr_));
    const float target = std::fabs(drive.beltMs);
    beltStep_ = (target - beltMs_) * smooth_ * per;
    // La pompe tourne avec le moteur ; ponté ou presque, c'est la vitesse de l'arbre d'entrée.
    pumpStep_ = (std::fabs(drive.inputOmega) / (2.0f * kPi) * kPumpVanes - pumpHz_) * smooth_ * per;

    const double ratio = drive.variatorRatio > 0.0f ? static_cast<double>(drive.variatorRatio) : (rubber_ ? rollers_.low : spec_.low);
    const CvtRadii radii = rubber_ ? rollerRadii(rollers_, ratio) : cvtRadii(spec_, ratio);
    const float primary = static_cast<float>(radii.primary);
    const float secondary = static_cast<float>(radii.secondary);
    const float centre = static_cast<float>(rubber_ ? rollers_.centerMm : spec_.centerMm) * 1e-3f;
    const float pitch = static_cast<float>(pitchMm_) * 1e-3f;
    // Les deux arcs, au premier ordre de l'inclinaison des brins.
    const float lean = (secondary - primary) / centre;
    const float arcPrimary = primary * (kPi - 2.0f * lean);
    const float arcSecondary = secondary * (kPi + 2.0f * lean);
    const float span = centre * (1.0f - 0.5f * lean * lean);
    const std::array<float, kEnds> place{0.0f, arcPrimary / pitch, (arcPrimary + span) / pitch, (arcPrimary + span + arcSecondary) / pitch};

    const float clamp = drive.clampBar * 1e5f * kPistonM2 * static_cast<float>(spec_.scale) / km::max(centre / 0.171f, 0.1f);
    const float hz = beltMs_ / pitch;
    const float nyquist = sr_ * 0.46f;
    const auto audible = [nyquist](float f) { return km::coerceIn((nyquist - f) / (0.1f * nyquist), 0.0f, 1.0f); };
    // À l'arrêt, rien ne passe, donc rien ne sonne.
    const float speed = km::min(beltMs_ / kReferenceMs, 3.0f) * audible(hz);
    second_ = (rubber_ ? kRubberSecond : kSecondHarmonic) * audible(2.0f * hz);
    for (std::size_t k = 0; k < kEnds; ++k) {
        const float arc = k < 2 ? arcPrimary : arcSecondary;
        // Le serrage écarte la courroie de l'axe : 2·F·tan(11°), partagé entre les éléments de l'arc.
        const float each = 2.0f * clamp * kTanHalfAngle * pitch / km::max(arc, 0.01f);
        // Une courroie tendue appuie sur sa poulie de sa tension sur le rayon : ici, la moyenne des deux brins.
        const float pressed = 0.5f * drive.beltPullN * pitch / km::max(k < 2 ? primary : secondary, 0.01f);
        forceStep_[k] = ((rubber_ ? kRubberEntry * pressed : kEntryShare * each) * speed - force_[k]) * per;
        atStep_[k] = (place[k] - at_[k]) * per;
        if (beltMs_ == 0.0f) at_[k] = place[k], atStep_[k] = 0.0f;
    }
    const float slip = drive.beltSlipMs;
    slipHz_ = slip / pitch;
    if (rubber_) {
        slipForceStep_ = (kSlipRough * drive.beltPullN * kRubberFriction * km::coerceIn((slip - kRubberCreepMs) / kRubberSlipMs, 0.0f, 1.0f) - slipForce_) * per;
        return;
    }
    const float line = (drive.clampBar + 2.0f) * 1e5f;
    const float turning = km::min(std::fabs(drive.inputOmega) / 60.0f, 1.0f);
    pumpForceStep_ = (kPumpRipple * line * kPumpAreaM2 * static_cast<float>(spec_.scale) * turning - pumpForce_) * per;
    slipForceStep_ = (kSlipRough * 2.0f * clamp * kFriction * km::min(slip / 0.5f, 1.0f) - slipForce_) * per;
}

float VariatorSound::sample(float ripple) {
    if (!fitted_) return 0.0f;
    beltMs_ += beltStep_;
    pumpHz_ += pumpStep_;
    pumpForce_ += pumpForceStep_;
    slipForce_ += slipForceStep_;
    const auto sine = [this](float turns) {
        const float position = turns * static_cast<float>(dsp::kSineSize);
        const int whole = static_cast<int>(position);
        const float t = position - static_cast<float>(whole);
        const int index = whole & (dsp::kSineSize - 1);
        return sine_[static_cast<std::size_t>(index)] + (sine_[static_cast<std::size_t>(index + 1)] - sine_[static_cast<std::size_t>(index)]) * t;
    };
    float total = 0.0f;
    const double count = static_cast<double>(elements_);
    element_ += static_cast<double>(beltMs_ * (1.0f + ripple) * dt_) / (pitchMm_ * 1e-3);
    if (element_ >= count) element_ -= count;
    for (std::size_t k = 0; k < kEnds; ++k) {
        at_[k] += atStep_[k];
        force_[k] += forceStep_[k];
        if (force_[k] < 1e-4f) continue;
        // Les éléments de ce bout d'arc : ceux qui sont entrés dans la poulie primaire un peu plus tôt.
        double here = element_ - static_cast<double>(at_[k]);
        while (here < 0.0) here += count;
        const int n = static_cast<int>(here);
        const int next = n + 1 >= elements_ ? 0 : n + 1;
        const float within = static_cast<float>(here - static_cast<double>(n));
        const float place = within + pitchSpread_ * (error(n, 3) + (error(next, 3) - error(n, 3)) * within) + 1.0f;
        const float amount = 1.0f + forceSpread_ * (error(n, 11) + (error(next, 11) - error(n, 11)) * within);
        // Un élément entre d'un côté et sort de l'autre : deux échelons contraires.
        const float sense = (k & 1u) == 0u ? 1.0f : -1.0f;
        total += sense * force_[k] * amount * (sine(place) + second_ * sine(2.0f * place + 0.2f));
    }
    if (pumpForce_ > 1e-4f) {
        pumpAt_ += pumpHz_ * dt_;
        pumpAt_ -= km::floor(pumpAt_);
        total += pumpForce_ * (sine(pumpAt_) + 0.4f * sine(2.0f * pumpAt_ + 0.31f));
    }
    if (slipForce_ > 1e-3f) {
        slipAt_ += slipHz_ * dt_;
        slipAt_ -= km::floor(slipAt_);
        slipBand_.process(noise_.next() * dsp::noiseShare(sr_));
        total += slipBand_.bp * slipForce_ * (1.0f + 0.7f * sine(slipAt_));
    }
    return total;
}

}  // namespace revforge
