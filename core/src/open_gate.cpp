#include "open_gate.hpp"

#include "kotlin_math.hpp"
#include "revforge/engine_config.hpp"

namespace revforge {

namespace {

constexpr float kPiF = static_cast<float>(km::kPi);
// Le gaz qui sort de la soupape : 1 000 K sous une atmosphère, comme dans les tubes du collecteur.
constexpr float kGasSoundMs = 622.0f;
constexpr float kGasDensity = 0.353f;
constexpr float kAirDensity = 1.2f;
constexpr float kAirImpedance = 413.0f;
// Un bout de tube de 45 cm, de la soupape au bas de caisse.
constexpr float kPipeM = 0.45f;
// À pleine puissance, un tiers du gaz contourne la turbine ; un tube de tuning le laisse passer à six dixièmes de la vitesse du son. De 38 mm, la
// plus petite soupape externe du commerce, à 76 mm.
constexpr float kRatedShare = 0.35f;
constexpr float kRatedMach = 0.6f;
constexpr float kSmallestM = 0.038f;
constexpr float kLargestM = 0.076f;
// Le débit nominal du gaz : 88 % de remplissage, 3,6 fois plus dilaté que l'air admis.
constexpr float kRatedGas = 0.88f * 3.6f;
// Une soupape entrouverte renvoie encore l'onde qui remonte ; l'embouchure la renverse, moins fort dans les aigus (ka = 1).
constexpr float kValveEcho = 0.6f;
constexpr float kMouthEcho = 0.9f;
// Le bruit d'un jet subsonique : 1,2e-4·M⁵ de sa puissance (Lighthill), et son sommet vers 0,2·U/D.
constexpr float kJetEfficiency = 1.2e-4f;
constexpr float kJetStrouhal = 0.2f;
constexpr float kLeastJetMs = 60.0f;

}  // namespace

OpenGate::OpenGate(float sampleRate) : sr_(sampleRate) {}

void OpenGate::setProfile(const EngineProfile& p) {
    const float swept = 0.25f * kPiF * p.boreM * p.boreM * p.strokeM * static_cast<float>(p.cylinders);
    const float rated = swept * p.redlineRpm / 120.0f * kRatedGas * (1.0f + km::max(p.boostBar, 0.0f));
    pipeM_ = km::coerceIn(km::sqrt(rated * kRatedShare / (kRatedMach * kGasSoundMs) * 4.0f / kPiF), kSmallestM, kLargestM);
    area_ = 0.25f * kPiF * pipeM_ * pipeM_;
    impedance_ = kGasDensity * kGasSoundMs / area_;
    delay_ = km::coerceIn(kPipeM / kGasSoundMs * sr_, 2.0f, static_cast<float>(kSlots - 2));
    mouthCoef_ = 1.0f - km::exp(-2.0f * kGasSoundMs / (pipeM_ * sr_));
}

void OpenGate::clear() {
    ahead_.fill(0.0f);
    back_.fill(0.0f);
    at_ = 0;
    quiet_ = 0;
    mouth_ = gone_ = low_ = lower_ = 0.0f;
}

float OpenGate::random() {
    std::uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_ = x;
    return static_cast<float>(static_cast<std::int32_t>(x)) * (1.0f / 2147483648.0f);
}

float OpenGate::read(const std::array<float, kSlots>& line) const {
    const float exact = static_cast<float>(at_) - delay_ + static_cast<float>(kSlots);
    const std::size_t whole = static_cast<std::size_t>(exact);
    const float part = exact - static_cast<float>(whole);
    const float older = line[whole & (kSlots - 1)];
    return older + (line[(whole + 1) & (kSlots - 1)] - older) * part;
}

float OpenGate::sample(float flow) {
    // Vingt allers et retours sans une bouffée : il ne reste rien dans le tube.
    if (flow != 0.0f) {
        quiet_ = static_cast<int>(delay_) * 40;
    } else if (quiet_ == 0) {
        return 0.0f;
    } else if (--quiet_ == 0) {
        const std::uint32_t kept = rng_;
        clear();
        rng_ = kept;
        return 0.0f;
    }
    ahead_[at_] = impedance_ * flow + kValveEcho * read(back_);
    const float arriving = read(ahead_);
    mouth_ += (arriving - mouth_) * mouthCoef_;
    // Le gaz qui sort emporte l'onde : près de la vitesse du son, presque rien ne revient (Munt).
    const float mach = km::coerceIn(gone_ / (area_ * kGasSoundMs), 0.0f, 0.95f);
    const float returned = -kMouthEcho * (1.0f - mach) / (1.0f + mach) * mouth_;
    back_[at_] = returned;
    at_ = (at_ + 1) & (kSlots - 1);
    // L'embouchure, un monopôle : la dérivée de son débit, à 1 m.
    const float out = (arriving - returned) / impedance_;
    const float puff = kAirDensity / (4.0f * kPiF) * (out - gone_) * sr_;
    gone_ = out;
    // Le jet : une part de ½·ρ·S·U³, à la vitesse de l'instant ; elle suit donc chaque bouffée.
    const float speed = km::coerceIn(out / area_, 0.0f, kGasSoundMs), share = speed / kGasSoundMs, square = share * share;
    const float watts = 0.5f * kGasDensity * area_ * speed * speed * speed * kJetEfficiency * square * square * share;
    const float hz = kJetStrouhal * km::max(speed, kLeastJetMs) / pipeM_;
    const float coef = km::min(2.0f * kPiF * hz / sr_, 0.8f);
    low_ += (random() - low_) * coef;
    lower_ += (low_ - lower_) * coef * 0.3f;
    const float band = (low_ - lower_) * 1.732f * km::sqrt((2.0f - coef) / coef);
    return puff + band * km::sqrt(watts * kAirImpedance / (4.0f * kPiF));
}

}  // namespace revforge
