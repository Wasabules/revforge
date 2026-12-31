#pragma once

#include "portable_math.hpp"
#include "revforge/chassis.hpp"

#include <cmath>

// Ce que la voiture (vehicle.cpp) et la moto (motorcycle.cpp) partagent dans la brique véhicule : le pas, les butées, l'amortisseur, le
// système 6 × 6 de la caisse. Des opérations exactes en IEEE 754, dans le même ordre pour les deux.
namespace revforge::parts {

inline constexpr double kStep = 0.001;
inline constexpr double kLn10 = 2.302585092994046;

inline double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }
inline double approach(double from, double to, double maxStep) {
    const double delta = to - from;
    return std::fabs(delta) <= maxStep ? to : from + (delta > 0.0 ? maxStep : -maxStep);
}

/** L'amortisseur bilinéaire, à la roue (N), à cette vitesse (m/s, positive) : sa pente des basses vitesses, puis l'autre. */
inline double damperForce(double rate, double low, double high, double knee) {
    return rate <= knee ? low * rate : low * knee + high * (rate - knee);
}
/** Le même dans les deux sens : positif en compression. */
inline double damperOf(const AxleSpec& axle, double rate) {
    return rate >= 0.0 ? damperForce(rate, axle.bumpDamping, axle.bumpDampingHigh, axle.dampingKneeMs)
                       : -damperForce(-rate, axle.reboundDamping, axle.reboundDampingHigh, axle.dampingKneeMs);
}

/**
 * Les butées (N, positive en compression) : nulles avant l'engagement, puis une raideur qui part de celle du ressort et décuple sur la
 * longueur d'engagement, k·10^(x/e), et continue ainsi au-delà (supposé, d'après la forme du brevet DuPont US 8 657 271).
 */
inline double bumpStopN(const AxleSpec& axle, double travel) {
    const double e = axle.bumpStopEngageM > 0.0 ? axle.bumpStopEngageM : 0.02;
    const double bumpFrom = axle.bumpTravelM - e;
    const double reboundFrom = axle.reboundTravelM - e;
    if (travel > bumpFrom) return axle.springNPerM * e / kLn10 * (portable::exp(kLn10 * (travel - bumpFrom) / e) - 1.0);
    if (travel < -reboundFrom) return -axle.springNPerM * e / kLn10 * (portable::exp(kLn10 * (-reboundFrom - travel) / e) - 1.0);
    return 0.0;
}

/** Une matrice 6 × 6 symétrique, factorisée sur place dans `chol` (Cholesky, triangle inférieur), et le système qu'elle résout. */
inline void factor6(const double (&m)[6][6], double (&chol)[6][6]) {
    for (int r = 0; r < 6; ++r) {
        for (int k = 0; k <= r; ++k) {
            double sum = m[r][k];
            for (int j = 0; j < k; ++j) sum -= chol[r][j] * chol[k][j];
            chol[r][k] = r == k ? std::sqrt(sum) : sum / chol[k][k];
        }
    }
}
inline void solve6(const double (&chol)[6][6], double (&rhs)[6]) {
    for (int r = 0; r < 6; ++r) {
        double s = rhs[r];
        for (int j = 0; j < r; ++j) s -= chol[r][j] * rhs[j];
        rhs[r] = s / chol[r][r];
    }
    for (int r = 5; r >= 0; --r) {
        double s = rhs[r];
        for (int j = r + 1; j < 6; ++j) s -= chol[j][r] * rhs[j];
        rhs[r] = s / chol[r][r];
    }
}

}  // namespace revforge::parts
