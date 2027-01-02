#pragma once

#include <array>

#include "revforge/engine_config.hpp"

namespace revforge::acoustics {

/**
 * Le trajet d'une oreille que donne un jeu, image par image, chaque place à sa date (l'horloge du jeu, en secondes).
 *
 * Les places n'arrivent pas quand le son en a besoin : le fil du son se réveille pour plusieurs blocs d'un coup (32 ms ne sont pas rares), et une image
 * prend une ou deux périodes d'écran. Aller vers chaque place à son arrivée donne une vitesse qui saute de ±30 % quinze fois par seconde, donc une note
 * du Doppler qui tremble. Ici, le son parcourt le trajet à sa propre horloge, juste assez en retard pour avoir presque toujours la place suivante, et
 * la vitesse est continue d'une place à l'autre (Hermite). Sans allocation.
 */
class ListenerPath {
public:
    struct Place {
        Point3 at{};
        Point3 ear{};       // l'axe des oreilles, vers la gauche ; nul : la tête regarde la voiture
        double time = 0.0;
        bool cut = false;   // un saut de caméra : on n'y va pas en glissant
    };

    /** Une place de plus. Une date déjà connue ne compte pas ; après un long silence, le trajet repart de là, par un saut. */
    void push(Place place);
    /** Le son avance de `seconds`. Rend vrai si un saut vient d'être franchi (la première place en est un). `at` et `ear` : où est la tête. */
    bool advance(double seconds, Point3& at, Point3& ear);
    /** Le trajet est connu, mais sa date n'est pas encore venue : il manquerait la suite pour partir à la bonne vitesse. */
    bool waiting() const { return opening_; }
    /** Rien à suivre. */
    bool empty() const { return count_ == 0; }
    void clear();
    /** De combien le son lit le trajet après l'arrivée la plus rapide (s), pour les essais. */
    double lateness() const;

private:
    static constexpr int kPlaces = 24;

    Place& place(int i) { return places_[static_cast<std::size_t>((first_ + i) % kPlaces)]; }
    const Place& place(int i) const { return places_[static_cast<std::size_t>((first_ + i) % kPlaces)]; }
    /** Deux places se suivent-elles sans saut ? */
    bool joined(int i) const { return i >= 0 && i + 1 < count_ && !place(i + 1).cut; }
    /** La vitesse du trajet à cette place, par la parabole qui passe par ses voisines. */
    Point3 speedAt(int i) const;
    Point3 along(double time) const;
    Point3 earAlong(double time) const;
    /** La place où l'on est : la dernière dont la date est passée. */
    int reached(double time) const;
    void drop(int n);
    /** Le retard qu'il faut : le pire des dernières secondes, sans dépasser `kMostLate`. */
    double wantedLag() const;

    std::array<Place, kPlaces> places_{};
    int first_ = 0;
    int count_ = 0;
    bool opening_ = false;
    // L'horloge du son, et le retard avec lequel il lit celle du jeu : `now_ - lag_` est la date lue.
    double now_ = 0.0;
    double lag_ = 0.0;
    // Le plus grand retard utile, et le plus petit possible, sur la fenêtre en cours et la précédente.
    double need_ = 0.0, needBefore_ = 0.0;
    double soonest_ = 0.0, soonestBefore_ = 0.0;
    double windowEnd_ = 0.0;
    // Ce que l'arrivée d'une place a changé au trajet déjà entamé : rendu en douceur, jamais d'un coup.
    Point3 mend_{};
};

}  // namespace revforge::acoustics
