#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "kotlin_math.hpp"
#include "simd.hpp"

// Les briques communes aux sons du moteur et du démarreur.
namespace revforge::dsp {

inline constexpr int kSineSize = 2048;
/** Un tour, sa fin comprise, et une case de plus : une phase à peine négative s'arrondit à un tour entier. */
using SineTable = std::array<float, kSineSize + 2>;

inline const SineTable& sineTable() {
    static const auto table = [] {
        SineTable t{};
        for (int i = 0; i < kSineSize + 2; ++i) {
            t[static_cast<std::size_t>(i)] = static_cast<float>(std::sin(2.0 * km::kPi * i / kSineSize));
        }
        return t;
    }();
    return table;
}

/** Sinus d'une phase exprimée en tours, par table interpolée. */
inline float sinTurns(float turns) {
    const auto& sine = sineTable();
    const float position = (turns - km::floor(turns)) * static_cast<float>(kSineSize);
    const int index = static_cast<int>(position);
    const float t = position - static_cast<float>(index);
    return sine[index] + (sine[index + 1] - sine[index]) * t;
}

/** La même lecture de la table pour quatre positions, déjà en cases : `at` entre 0 et `kSineSize`. */
inline simd::F4 sineBetween(const SineTable& sine, simd::I4 at, simd::F4 t) {
    const simd::F4 from{sine[static_cast<std::size_t>(at[0])], sine[static_cast<std::size_t>(at[1])], sine[static_cast<std::size_t>(at[2])], sine[static_cast<std::size_t>(at[3])]};
    const simd::F4 to{sine[static_cast<std::size_t>(at[0]) + 1], sine[static_cast<std::size_t>(at[1]) + 1], sine[static_cast<std::size_t>(at[2]) + 1], sine[static_cast<std::size_t>(at[3]) + 1]};
    return from + (to - from) * t;
}
/** `sinTurns` de quatre phases. */
inline simd::F4 sinTurns(simd::F4 turns) {
    const simd::F4 position = (turns - simd::floor(turns)) * static_cast<float>(kSineSize);
    const simd::I4 index = simd::toInt(position);
    return sineBetween(sineTable(), index, position - simd::toFloat(index));
}

/**
 * Une ligne à retard circulaire, lue entre deux cases ; `position`, d'un tour en arrière au tour présent. Un instant à peine négatif s'arrondit au dernier
 * flottant, la case d'après la dernière : c'est la première. Lue au-delà, elle donnait un échantillon nul, donc un « tac » toutes les quelques minutes.
 */
template <std::size_t N>
inline float readRing(const std::array<float, N>& ring, float position) {
    const float wrapped = position < 0.0f ? position + static_cast<float>(N) : position;
    const std::size_t whole = static_cast<std::size_t>(static_cast<int>(wrapped));
    const float part = wrapped - static_cast<float>(whole);
    const float older = ring[whole % N];
    return older + (ring[(whole + 1) % N] - older) * part;
}

/** Filtre d'état à deux pôles (trapézoïdal) : stable quand sa fréquence bouge. */
struct Svf {
    float lp = 0.0f;
    float bp = 0.0f;
    float k = 1.0f;
    float g = 0.0f;
    float a1 = 0.0f;
    float ic1 = 0.0f;
    float ic2 = 0.0f;

    void set(float hz, float q, float sampleRate) {
        g = static_cast<float>(std::tan(km::kPi * static_cast<double>(hz) / static_cast<double>(sampleRate)));
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
    }

    void process(float x) {
        const float v3 = x - ic2;
        const float v1 = a1 * (ic1 + g * v3);
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        bp = v1;
        lp = v2;
    }
};

/** Quatre `Svf` à la fois, chacun son réglage ; les mêmes sorties, au bit près. Une case jamais réglée rend zéro. */
struct Svf4 {
    simd::F4 lp{}, bp{}, k{}, g{}, a1{}, ic1{}, ic2{};

    void set(int lane, float hz, float q, float sampleRate) {
        Svf one;
        one.set(hz, q, sampleRate);
        k[lane] = one.k;
        g[lane] = one.g;
        a1[lane] = one.a1;
    }
    void process(simd::F4 x) {
        const simd::F4 v3 = x - ic2;
        const simd::F4 v1 = a1 * (ic1 + g * v3);
        const simd::F4 v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        bp = v1;
        lp = v2;
    }
};

/** Disperse l'onde sans la colorer : l'écho d'un habitacle. */
struct AllPass {
    std::vector<float> line;
    float g = 0.0f;
    int at = 0;

    void init(float sampleRate, float seconds, float gain) {
        line.assign(std::max(static_cast<int>(sampleRate * seconds), 1), 0.0f);
        g = gain;
        at = 0;
    }

    void reset() {
        std::fill(line.begin(), line.end(), 0.0f);
        at = 0;
    }

    float process(float x) {
        const float delayed = line[at];
        const float input = x + delayed * g;
        line[at] = input;
        at = at + 1 == static_cast<int>(line.size()) ? 0 : at + 1;
        return delayed - input * g;
    }
};

/** La cadence à laquelle les bruits du son ont été réglés à l'oreille (Hz), et celle sous laquelle on calcule à demi-cadence. */
constexpr float kTunedRate = 48000.0f;
constexpr float kReducedBelow = 32000.0f;

/**
 * Un bruit tiré à chaque échantillon garde sa variance quelle que soit la fréquence : à demi-cadence, la même énergie tient dans deux fois moins de
 * hertz, et il sonne 3 dB trop fort. Ce que chaque tirage d'un bruit continu garde alors, pour la même densité qu'à 48 kHz ; exactement 1 aux
 * fréquences ordinaires. Un tirage qui décide (une force, un instant, une chance) ne le prend pas.
 */
/**
 * Une taille de partition ou un retard donnés en échantillons à pleine cadence : moitié moins à demi-cadence, pour le même temps. Toutes les sources d'une
 * voiture gardent ainsi entre elles les mêmes retards, quelle que soit la cadence du calcul.
 */
inline int sameTime(int samples, float rate) { return rate < kReducedBelow ? samples / 2 : samples; }

inline float noiseShare(float rate) { return rate < kReducedBelow ? km::sqrt(rate / kTunedRate) : 1.0f; }

/** Générateur déterministe, dans [-1, 1[. */
struct Noise {
    std::uint32_t state = 0x51A7E;

    float next() {
        std::uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return static_cast<float>(static_cast<std::int32_t>(x)) * 4.656613e-10f;
    }
};

/** FFT complexe en place, radix 2, taille puissance de deux. Déterministe et sans allocation après `init`. */
class Fft {
public:
    void init(int size) {
        size_ = size;
        cosine_.resize(static_cast<std::size_t>(size));
        sine_.resize(static_cast<std::size_t>(size));
        reversed_.resize(static_cast<std::size_t>(size));
        int bits = 0;
        while ((1 << bits) < size) ++bits;
        for (int i = 0; i < size; ++i) {
            int r = 0;
            for (int b = 0; b < bits; ++b) {
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            }
            reversed_[static_cast<std::size_t>(i)] = r;
        }
        // Étage par étage, les facteurs à la suite : quatre se lisent d'un coup.
        for (int half = 1; half < size; half *= 2) {
            const int step = size / (2 * half);
            for (int k = 0; k < half; ++k) {
                const double angle = -2.0 * km::kPi * (k * step) / size;
                cosine_[static_cast<std::size_t>(half - 1 + k)] = static_cast<float>(std::cos(angle));
                sine_[static_cast<std::size_t>(half - 1 + k)] = static_cast<float>(std::sin(angle));
            }
        }
    }

    int size() const { return size_; }

    /** `inverse` : sans division par la taille, à la charge de l'appelant. */
    void transform(float* re, float* im, bool inverse) const {
        for (int i = 0; i < size_; ++i) {
            const int r = reversed_[static_cast<std::size_t>(i)];
            if (r > i) {
                std::swap(re[i], re[r]);
                std::swap(im[i], im[r]);
            }
        }
        const float sign = inverse ? -1.0f : 1.0f;
        for (int half = 1; half < size_; half *= 2) {
            const float* cosine = cosine_.data() + half - 1;
            const float* sine = sine_.data() + half - 1;
            for (int start = 0; start < size_; start += 2 * half) {
                float *ra = re + start, *ia = im + start, *rb = ra + half, *ib = ia + half;
                int k = 0;
                for (; k + 4 <= half; k += 4) {
                    const simd::F4 wr = simd::load(cosine + k), wi = sign * simd::load(sine + k);
                    const simd::F4 br = simd::load(rb + k), bi = simd::load(ib + k), ar = simd::load(ra + k), ai = simd::load(ia + k);
                    const simd::F4 tr = br * wr - bi * wi, ti = br * wi + bi * wr;
                    simd::store(rb + k, ar - tr);
                    simd::store(ib + k, ai - ti);
                    simd::store(ra + k, ar + tr);
                    simd::store(ia + k, ai + ti);
                }
                for (; k < half; ++k) {
                    const float wr = cosine[k], wi = sign * sine[k];
                    const float tr = rb[k] * wr - ib[k] * wi;
                    const float ti = rb[k] * wi + ib[k] * wr;
                    rb[k] = ra[k] - tr;
                    ib[k] = ia[k] - ti;
                    ra[k] += tr;
                    ia[k] += ti;
                }
            }
        }
    }

private:
    int size_ = 0;
    std::vector<float> cosine_, sine_;
    std::vector<int> reversed_;
};

/**
 * Un filtre à phase minimale tiré de son module, par le cepstre réel : pour une caisse et pour une entrée d'air. Le calcul est long : il se fait d'un
 * coup, ou par étapes (`step`) pendant que l'ancien son joue encore. Le résultat est le même. N'alloue rien après `init`.
 */
class MinimumPhase {
public:
    /** `points` : ceux de la réponse ; `kept` : ceux qu'on garde, la fin en fondu. */
    void init(int points, int kept, float rate) {
        size_ = points * 2;
        kept_ = kept;
        rate_ = rate;
        fft_.init(size_);
        re_.assign(static_cast<std::size_t>(size_), 0.0f);
        im_.assign(static_cast<std::size_t>(size_), 0.0f);
    }
    void begin() { at_ = 0; }
    bool done() const { return at_ > size_ / 2 + 1; }

    /** Encore `bins` fréquences, ou la fin. `logGain` : le logarithme du module voulu à cette fréquence (Hz). Rend vrai quand `out` est écrit. */
    template <typename LogGain>
    bool step(int bins, float* out, LogGain&& logGain) {
        const int half = size_ / 2;
        if (at_ <= half) {
            for (const int end = at_ + bins; at_ <= half && at_ < end; ++at_) {
                const float value = static_cast<float>(logGain(static_cast<double>(at_) * static_cast<double>(rate_) / size_));
                re_[static_cast<std::size_t>(at_)] = value;
                im_[static_cast<std::size_t>(at_)] = 0.0f;
                if (at_ > 0 && at_ < half) {
                    re_[static_cast<std::size_t>(size_ - at_)] = value;
                    im_[static_cast<std::size_t>(size_ - at_)] = 0.0f;
                }
            }
            return false;
        }
        if (done()) return true;
        fft_.transform(re_.data(), im_.data(), true);
        const float scale = 1.0f / static_cast<float>(size_);
        for (int n = 0; n < size_; ++n) {
            const float folded = n == 0 || n == half ? 1.0f : (n < half ? 2.0f : 0.0f);
            re_[static_cast<std::size_t>(n)] *= scale * folded;
            im_[static_cast<std::size_t>(n)] = 0.0f;
        }
        fft_.transform(re_.data(), im_.data(), false);
        for (int k = 0; k < size_; ++k) {
            const double magnitude = std::exp(static_cast<double>(re_[static_cast<std::size_t>(k)]));
            const double angle = static_cast<double>(im_[static_cast<std::size_t>(k)]);
            re_[static_cast<std::size_t>(k)] = static_cast<float>(magnitude * std::cos(angle));
            im_[static_cast<std::size_t>(k)] = static_cast<float>(magnitude * std::sin(angle));
        }
        fft_.transform(re_.data(), im_.data(), true);
        for (int n = 0; n < kept_; ++n) {
            const float rest = static_cast<float>(kept_ - n) / (static_cast<float>(kept_) * 0.25f);
            const float fade = rest < 1.0f ? rest * rest * (3.0f - 2.0f * rest) : 1.0f;
            out[n] = re_[static_cast<std::size_t>(n)] * scale * fade;
        }
        ++at_;
        return true;
    }

private:
    Fft fft_;
    std::vector<float> re_, im_;
    int size_ = 0, kept_ = 0, at_ = 0;
    float rate_ = 48000.0f;
};

/**
 * Convolution uniforme partitionnée : toute une réponse impulsionnelle pour environ 1 % d'un cœur.
 * Échantillon par échantillon, avec son propre compteur : le résultat ne dépend pas de la taille des
 * blocs. Latence : une partition. Aucune allocation après `init`.
 */
class Convolver {
public:
    /** `partition` : puissance de deux. Capacité : `partition * partitions` points de réponse. */
    void init(int partition, int partitions) {
        partition_ = partition;
        maxPartitions_ = partitions;
        const int fftSize = partition * 2;
        bins_ = partition + 1;
        fft_.init(fftSize);
        const auto sized = static_cast<std::size_t>(bins_ * partitions);
        irRe_.assign(sized, 0.0f);
        irIm_.assign(sized, 0.0f);
        lineRe_.assign(sized, 0.0f);
        lineIm_.assign(sized, 0.0f);
        const auto full = static_cast<std::size_t>(fftSize);
        workRe_.assign(full, 0.0f);
        workIm_.assign(full, 0.0f);
        input_.assign(full, 0.0f);
        output_.assign(static_cast<std::size_t>(partition), 0.0f);
        reset();
    }

    void reset() {
        std::fill(lineRe_.begin(), lineRe_.end(), 0.0f);
        std::fill(lineIm_.begin(), lineIm_.end(), 0.0f);
        std::fill(input_.begin(), input_.end(), 0.0f);
        std::fill(output_.begin(), output_.end(), 0.0f);
        at_ = 0;
        head_ = 0;
    }

    /** Charge une réponse de `count` points. Sans allocation, mais à appeler hors du son : c'est long. */
    void setImpulse(const float* h, int count) {
        used_ = std::min((count + partition_ - 1) / partition_, maxPartitions_);
        const int fftSize = partition_ * 2;
        for (int p = 0; p < used_; ++p) {
            for (int i = 0; i < fftSize; ++i) {
                const int source = p * partition_ + i;
                workRe_[static_cast<std::size_t>(i)] = i < partition_ && source < count ? h[source] : 0.0f;
                workIm_[static_cast<std::size_t>(i)] = 0.0f;
            }
            fft_.transform(workRe_.data(), workIm_.data(), false);
            for (int b = 0; b < bins_; ++b) {
                const auto to = static_cast<std::size_t>(p * bins_ + b);
                irRe_[to] = workRe_[static_cast<std::size_t>(b)];
                irIm_[to] = workIm_[static_cast<std::size_t>(b)];
            }
        }
        reset();
    }

    float process(float x) {
        input_[static_cast<std::size_t>(partition_ + at_)] = x;
        const float y = output_[static_cast<std::size_t>(at_)];
        if (++at_ == partition_) {
            at_ = 0;
            block();
        }
        return y;
    }

private:
    void block() {
        const int fftSize = partition_ * 2;
        for (int i = 0; i < fftSize; ++i) {
            workRe_[static_cast<std::size_t>(i)] = input_[static_cast<std::size_t>(i)];
            workIm_[static_cast<std::size_t>(i)] = 0.0f;
        }
        fft_.transform(workRe_.data(), workIm_.data(), false);
        head_ = head_ == 0 ? maxPartitions_ - 1 : head_ - 1;
        for (int b = 0; b < bins_; ++b) {
            const auto to = static_cast<std::size_t>(head_ * bins_ + b);
            lineRe_[to] = workRe_[static_cast<std::size_t>(b)];
            lineIm_[to] = workIm_[static_cast<std::size_t>(b)];
        }
        // Somme des produits, de la partition la plus récente à la plus ancienne.
        std::fill(workRe_.begin(), workRe_.end(), 0.0f);
        std::fill(workIm_.begin(), workIm_.end(), 0.0f);
        for (int p = 0; p < used_; ++p) {
            const int slot = (head_ + p) % maxPartitions_;
            const float* ar = lineRe_.data() + slot * bins_;
            const float* ai = lineIm_.data() + slot * bins_;
            const float* br = irRe_.data() + p * bins_;
            const float* bi = irIm_.data() + p * bins_;
            float* wr = workRe_.data();
            float* wi = workIm_.data();
            int b = 0;
            for (; b + 4 <= bins_; b += 4) {
                const simd::F4 a = simd::load(ar + b), ia = simd::load(ai + b), h = simd::load(br + b), ih = simd::load(bi + b);
                simd::store(wr + b, simd::load(wr + b) + (a * h - ia * ih));
                simd::store(wi + b, simd::load(wi + b) + (a * ih + ia * h));
            }
            for (; b < bins_; ++b) {
                wr[b] += ar[b] * br[b] - ai[b] * bi[b];
                wi[b] += ar[b] * bi[b] + ai[b] * br[b];
            }
        }
        // Symétrie hermitienne : le signal est réel.
        for (int b = 1; b < partition_; ++b) {
            workRe_[static_cast<std::size_t>(fftSize - b)] = workRe_[static_cast<std::size_t>(b)];
            workIm_[static_cast<std::size_t>(fftSize - b)] = -workIm_[static_cast<std::size_t>(b)];
        }
        fft_.transform(workRe_.data(), workIm_.data(), true);
        const float scale = 1.0f / static_cast<float>(fftSize);
        for (int i = 0; i < partition_; ++i) {
            output_[static_cast<std::size_t>(i)] = workRe_[static_cast<std::size_t>(partition_ + i)] * scale;
            input_[static_cast<std::size_t>(i)] = input_[static_cast<std::size_t>(partition_ + i)];
        }
    }

    int partition_ = 128;
    int maxPartitions_ = 0;
    int used_ = 0;
    int bins_ = 0;
    int at_ = 0;
    int head_ = 0;
    Fft fft_;
    std::vector<float> irRe_, irIm_, lineRe_, lineIm_, workRe_, workIm_, input_, output_;
};

}  // namespace revforge::dsp
