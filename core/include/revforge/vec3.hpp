#pragma once

#include <cmath>

namespace revforge {

/**
 * Un vecteur et une rotation, pour la brique véhicule (vehicle.hpp). Que des sommes, des produits, des divisions et `sqrt` : le
 * résultat est le même partout. Les sinus et cosinus passent par `revforge::portable`, dans les .cpp (`quatFromAxisAngle`).
 */
struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(const Vec3& a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(const Vec3& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline Vec3 operator*(double k, const Vec3& a) { return {a.x * k, a.y * k, a.z * k}; }
inline Vec3& operator+=(Vec3& a, const Vec3& b) {
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    return a;
}
inline Vec3& operator-=(Vec3& a, const Vec3& b) {
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    return a;
}
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(const Vec3& a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalized(const Vec3& a) {
    const double l = length(a);
    return l > 0.0 ? a * (1.0 / l) : Vec3{};
}

/** Une rotation : le quaternion unitaire (w, x, y, z), du repère de la caisse vers celui du monde. */
struct Quat {
    double w = 1.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline Quat operator*(const Quat& a, const Quat& b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
inline Quat conjugate(const Quat& q) { return {q.w, -q.x, -q.y, -q.z}; }
inline Quat normalized(const Quat& q) {
    const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return l > 0.0 ? Quat{q.w / l, q.x / l, q.y / l, q.z / l} : Quat{};
}
/** Le vecteur `v` du repère de la caisse, dans celui du monde. */
inline Vec3 rotate(const Quat& q, const Vec3& v) {
    // v + 2·u × (u × v + w·v), u la partie vectorielle.
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = cross(u, v) + v * q.w;
    return v + cross(u, t) * 2.0;
}
/** Le vecteur `v` du monde, dans le repère de la caisse. */
inline Vec3 unrotate(const Quat& q, const Vec3& v) { return rotate(conjugate(q), v); }

/** La rotation d'angle `angle` (rad) autour de l'axe unitaire `axis`. */
Quat quatFromAxisAngle(const Vec3& axis, double angle);
/** Le cap (rad, de −π à π) : l'angle de l'axe x de la caisse, projeté sur le plan horizontal, avec l'axe x du monde. */
double headingOf(const Quat& q);

}  // namespace revforge
