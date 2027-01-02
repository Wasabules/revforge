#include "listener_path.hpp"

#include <algorithm>

#include "kotlin_math.hpp"

namespace revforge::acoustics {

namespace {

// Le pire des arrivées se juge sur une à deux fenêtres de cette durée : un à-coup isolé s'oublie ensuite.
constexpr double kWindowS = 1.5;
// Ce qu'on garde au-delà du pire, et au départ, quand on ne sait rien encore de la régularité du jeu.
constexpr double kMarginS = 0.002;
constexpr double kFirstLagS = 0.045;
// Un jeu qui saute des images ne repousse pas l'oreille plus loin : on prolonge le trajet.
constexpr double kMostLateS = 0.15;
// Le retard change en lisant un peu plus vite ou plus lentement : 1 à 3 % de la vitesse, soit quelques centièmes de demi-ton au plus sur la note.
constexpr double kLagGlideS = 0.4;
constexpr double kCatchUp = 0.01;
constexpr double kHoldBack = 0.03;
// Sans place suivante, la tête continue à sa vitesse tout ce temps, puis s'arrête en douceur.
constexpr double kCoastS = 0.12;
constexpr double kStopS = 0.08;
// Au-delà, ce n'est plus le même trajet : une pause, un chargement.
constexpr double kSilenceS = 0.25;
constexpr double kFarAheadS = 0.6;
constexpr double kMendS = 0.05;

Point3 mix(const Point3& a, float ka, const Point3& b, float kb) { return {a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb}; }
Point3 plus(const Point3& a, const Point3& b) { return mix(a, 1.0f, b, 1.0f); }
bool given(const Point3& ear) { return ear.x != 0.0f || ear.y != 0.0f || ear.z != 0.0f; }

}  // namespace

void ListenerPath::clear() {
    count_ = 0;
    opening_ = false;
    mend_ = {};
}

double ListenerPath::lateness() const { return lag_ - std::min(soonest_, soonestBefore_); }

double ListenerPath::wantedLag() const {
    return std::min(std::max(need_, needBefore_) + kMarginS, std::min(soonest_, soonestBefore_) + kMostLateS);
}

void ListenerPath::drop(int n) {
    first_ = (first_ + n) % kPlaces;
    count_ -= n;
}

int ListenerPath::reached(double time) const {
    int i = count_ - 1;
    while (i > 0 && place(i).time > time) --i;
    return i;
}

void ListenerPath::push(Place next) {
    if (count_ > 0) {
        // Un trou dans les dates, une horloge du jeu qui s'est arrêtée (une pause) ou qui est repartie de zéro : rien de ce qu'on sait ne vaut plus.
        const double last = place(count_ - 1).time, here = now_ - lag_;
        if (next.time - last > kSilenceS || here - next.time > kSilenceS || next.time - here > kFarAheadS) clear();
    }
    if (count_ == 0) {
        next.cut = true;
        first_ = 0;
        count_ = 1;
        place(0) = next;
        opening_ = true;
        mend_ = {};
        soonest_ = soonestBefore_ = now_ - next.time;
        need_ = needBefore_ = soonest_ + kFirstLagS;
        lag_ = need_;
        windowEnd_ = now_ + kWindowS;
        return;
    }
    const double last = place(count_ - 1).time;
    if (next.time <= last) {
        if (!next.cut) return;
        next.time = last + 1e-4;
    }
    need_ = std::max(need_, now_ - last);
    soonest_ = std::min(soonest_, now_ - next.time);
    if (count_ == kPlaces) drop(1);
    const double here = now_ - lag_;
    const Point3 before = along(here);
    ++count_;
    place(count_ - 1) = next;
    // La place connue, la fin du trajet s'infléchit : l'écart se rend en douceur.
    if (!opening_) mend_ = plus(mend_, mix(before, 1.0f, along(here), -1.0f));
}

bool ListenerPath::advance(double seconds, Point3& at, Point3& ear) {
    now_ += seconds;
    if (now_ >= windowEnd_) {
        needBefore_ = need_;
        soonestBefore_ = soonest_;
        // Rien encore dans la nouvelle fenêtre : la précédente parle pour elle.
        need_ = -1e300;
        soonest_ = 1e300;
        windowEnd_ = now_ + kWindowS;
    }
    if (opening_ && now_ - lag_ < place(0).time) {
        at = place(0).at;
        ear = place(0).ear;
        return false;
    }
    bool jumped = opening_;
    opening_ = false;
    if (need_ > -1e299 || needBefore_ > -1e299) lag_ += std::clamp((wantedLag() - lag_) / kLagGlideS, -kCatchUp, kHoldBack) * seconds;
    int i = reached(now_ - lag_);
    for (int k = i; k >= 1; --k) {
        if (!place(k).cut) continue;
        drop(k);
        mend_ = {};
        jumped = true;
        // Rien ne glisse à travers un saut : c'est le moment de prendre le bon retard.
        lag_ = wantedLag();
        i = reached(now_ - lag_);
        break;
    }
    if (i > 2) drop(i - 2);
    const double here = now_ - lag_;
    const float fade = km::exp(static_cast<float>(-seconds / kMendS));
    mend_ = mix(mend_, fade, mend_, 0.0f);
    at = plus(along(here), mend_);
    ear = earAlong(here);
    return jumped;
}

Point3 ListenerPath::speedAt(int i) const {
    const auto slope = [&](int from) {
        const float per = static_cast<float>(1.0 / (place(from + 1).time - place(from).time));
        return mix(place(from + 1).at, per, place(from).at, -per);
    };
    const auto span = [&](int from) { return static_cast<float>(place(from + 1).time - place(from).time); };
    const bool before = joined(i - 1), after = joined(i);
    if (before && after) {
        const float a = span(i - 1), b = span(i);
        return mix(slope(i - 1), b / (a + b), slope(i), a / (a + b));
    }
    if (before) {
        if (!joined(i - 2)) return slope(i - 1);
        const float k = span(i - 1) / (span(i - 2) + span(i - 1));
        return mix(slope(i - 1), 1.0f + k, slope(i - 2), -k);
    }
    if (after) {
        if (!joined(i + 1)) return slope(i);
        const float k = span(i) / (span(i) + span(i + 1));
        return mix(slope(i), 1.0f + k, slope(i + 1), -k);
    }
    return {};
}

Point3 ListenerPath::along(double time) const {
    const int i = reached(time);
    const Place& from = place(i);
    const double since = time - from.time;
    if (since < 0.0) return mix(from.at, 1.0f, speedAt(i), static_cast<float>(std::max(since, -kCoastS)));
    if (!joined(i)) {
        float far = static_cast<float>(std::min(since, kCoastS));
        if (since > kCoastS) far += static_cast<float>(kStopS) * (1.0f - km::exp(static_cast<float>((kCoastS - since) / kStopS)));
        return mix(from.at, 1.0f, speedAt(i), far);
    }
    const Place& to = place(i + 1);
    const double whole = to.time - from.time;
    const float t = static_cast<float>(since / whole), h = static_cast<float>(whole);
    const float t2 = t * t, t3 = t2 * t;
    const Point3 ends = mix(from.at, 2.0f * t3 - 3.0f * t2 + 1.0f, to.at, 3.0f * t2 - 2.0f * t3);
    return plus(ends, mix(speedAt(i), (t3 - 2.0f * t2 + t) * h, speedAt(i + 1), (t3 - t2) * h));
}

Point3 ListenerPath::earAlong(double time) const {
    const int i = reached(time);
    const Place& from = place(i);
    if (time <= from.time || !joined(i) || !given(from.ear) || !given(place(i + 1).ear)) return from.ear;
    const Place& to = place(i + 1);
    const float t = static_cast<float>((time - from.time) / (to.time - from.time));
    const Point3 ear = mix(from.ear, 1.0f - t, to.ear, t);
    const float norm = km::sqrt(ear.x * ear.x + ear.y * ear.y + ear.z * ear.z);
    return norm > 1e-6f ? mix(ear, 1.0f / norm, ear, 0.0f) : from.ear;
}

}  // namespace revforge::acoustics
