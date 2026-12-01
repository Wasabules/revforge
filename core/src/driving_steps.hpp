#pragma once

#include <cmath>

// Ce que partagent les deux chemins de `DrivingModel` : le modèle interne (driving_model.cpp) et les roues d'un hôte
// (driving_wheels.cpp). Le même pas, les mêmes pédales.
namespace revforge::driving {

inline constexpr double kPi = 3.141592653589793;
inline constexpr double kStep = 0.001;
inline constexpr double kPedalUpPerS = 6.0;
inline constexpr double kPedalDownPerS = 12.0;
inline constexpr double kBrakeRatePerS = 3.6;
// La route : la pente change progressivement.
inline constexpr double kGradePerSecond = 0.02;

inline double approach(double from, double to, double maxStep) {
    const double delta = to - from;
    return std::fabs(delta) <= maxStep ? to : from + maxStep * (delta > 0 ? 1 : -1);
}

inline double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

// Un petit filet d'accélérateur remplit vite à bas régime, moins à haut régime : le remplissage vaut p·(1 + s)/(p + s), p la pédale.
inline double pedalSoftness(double rpm, double redline) { return 0.15 + 0.6 * clamp(rpm / redline, 0.0, 1.0); }

inline double toOmega(double rpm) { return rpm * 2.0 * kPi / 60.0; }
inline double toRpm(double omega) { return omega * 60.0 / (2.0 * kPi); }

}  // namespace revforge::driving
