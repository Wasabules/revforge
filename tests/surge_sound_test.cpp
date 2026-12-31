#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "dsp.hpp"
#include "surge_sound.hpp"

using namespace revforge;

// Le pompage à la bouche d'admission (docs/modele.md, « Le turbo »), face à onze vrais : ce qui manquait à la première version, jugée à
// l'oreille « un bruit de pet ». Elle avait la bonne cadence et le bon niveau, mais un son grave (tout sous 1 kHz), des fronts trop raides
// et une note fixe. Le débit vient ici d'un pompage tout fait, pour ne juger que le timbre.

namespace {

constexpr float kRate = 48000.0f;
constexpr double kPi = 3.14159265358979;

/** Des retours d'air de 35 ms, douze fois par seconde, l'arbre à une vitesse fixe. */
std::vector<float> pulses(bool open, float shaftHz, double seconds, float strength = 1.0f) {
    SurgeSound sound(kRate);
    sound.setOpen(open);
    std::vector<float> out;
    const int blocks = static_cast<int>(seconds * kRate / 16.0);
    for (int b = 0; b < blocks; ++b) {
        const double phase = std::fmod(b * 16.0 / kRate * 12.0, 1.0);
        sound.control(phase < 0.42 ? strength : 0.0f, shaftHz);
        for (int i = 0; i < 16; ++i) out.push_back(sound.sample());
    }
    return out;
}

/** La puissance moyenne entre deux fréquences, sur des fenêtres de 4096 échantillons. */
double band(const std::vector<float>& x, double low, double high) {
    constexpr int kSize = 4096;
    double sum = 0.0;
    int windows = 0;
    for (std::size_t at = kSize; at + kSize <= x.size(); at += kSize) {
        ++windows;
        for (int k = static_cast<int>(low * kSize / kRate); k < static_cast<int>(high * kSize / kRate); k += 3) {
            double re = 0.0;
            double im = 0.0;
            for (int i = 0; i < kSize; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * i / kSize);
                re += w * x[at + static_cast<std::size_t>(i)] * std::cos(2.0 * kPi * k * i / kSize);
                im += w * x[at + static_cast<std::size_t>(i)] * std::sin(2.0 * kPi * k * i / kSize);
            }
            sum += re * re + im * im;
        }
    }
    return sum / std::max(windows, 1);
}

double db(double power) { return 10.0 * std::log10(std::max(power, 1e-30)); }

}  // namespace

TEST_CASE("le pompage : la moitié de l'énergie dans les aigus à l'air libre, retenue par une boîte à air") {
    const std::vector<float> open = pulses(true, 1500.0f, 1.2);
    const double treble = db(band(open, 2000.0, 10000.0)) - db(band(open, 200.0, 2000.0));
    const std::vector<float> boxed = pulses(false, 1500.0f, 1.2);
    const double kept = db(band(boxed, 2000.0, 10000.0)) - db(band(boxed, 200.0, 2000.0));
    MESSAGE("aigus face aux graves : " << treble << " dB à l'air libre, " << kept << " dB dans une boîte");
    // Les vrais : de -4 à +9 dB. La première version : -14 dB.
    CHECK(treble > -4.0);
    CHECK(treble < 9.0);
    CHECK(kept < treble - 4.0);
}

TEST_CASE("le pompage : chaque coup gonfle et retombe, sans front raide") {
    const std::vector<float> x = pulses(true, 1500.0f, 2.4);
    // L'enveloppe moyenne d'un coup : la valeur efficace à chaque instant de la période, sur tous les coups.
    constexpr int kSteps = 40;
    std::vector<double> shape(kSteps, 0.0);
    const std::size_t period = static_cast<std::size_t>(kRate / 12.0f);
    for (std::size_t i = 4 * period; i < x.size(); ++i) shape[(i % period) * kSteps / period] += static_cast<double>(x[i]) * x[i];
    const std::size_t top = static_cast<std::size_t>(std::max_element(shape.begin(), shape.end()) - shape.begin());
    const double least = *std::min_element(shape.begin(), shape.end());
    int rise = 0;
    while (rise < kSteps && shape[(top + kSteps - static_cast<std::size_t>(rise)) % kSteps] > shape[top] / 4.0) ++rise;
    const double riseMs = rise * 1000.0 / 12.0 / kSteps;
    MESSAGE("montée de 6 dB en " << riseMs << " ms, creux à " << db(least / shape[top]) << " dB");
    CHECK(riseMs > 9.0);
    CHECK(riseMs < 35.0);
    // Les vrais : de -8 à -15 dB en moyenne ; la roue reste décrochée entre deux retours.
    CHECK(db(least / shape[top]) < -8.0);
    CHECK(db(least / shape[top]) > -26.0);
}

TEST_CASE("le pompage : la note suit l'arbre, et descend avec lui") {
    const auto lean = [](float shaftHz) {
        const std::vector<float> x = pulses(true, shaftHz, 1.2);
        return db(band(x, 780.0, 1000.0)) - db(band(x, 480.0, 620.0));
    };
    const double fast = lean(1600.0f);
    const double slow = lean(1000.0f);
    MESSAGE("800-1000 Hz face à 480-620 Hz : " << fast << " dB à 1600 tr/s, " << slow << " dB à 1000 tr/s");
    CHECK(fast > slow + 6.0);
}

TEST_CASE("le pompage : des zéros exacts tant que l'air ne revient pas, puis de nouveau après") {
    SurgeSound sound(kRate);
    sound.setOpen(true);
    sound.control(0.0f, 1500.0f);
    for (int i = 0; i < 4800; ++i) REQUIRE(sound.sample() == 0.0f);
    sound.control(1.0f, 1500.0f);
    float loudest = 0.0f;
    for (int i = 0; i < 4800; ++i) loudest = std::max(loudest, std::fabs(sound.sample()));
    CHECK(loudest > 0.5f);
    sound.control(0.0f, 1500.0f);
    for (int i = 0; i < 48000 * 6; ++i) sound.sample();
    for (int i = 0; i < 4800; ++i) REQUIRE(sound.sample() == 0.0f);
}
