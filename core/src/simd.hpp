#pragma once

#include <cstdint>
#include <cstring>

/**
 * Quatre flottants à la fois, par les extensions vectorielles de GCC et de Clang : SSE2 sur un PC, NEON sur un téléphone, `simd128` en WebAssembly, et
 * quatre calculs à la suite là où il n'y a rien de tout cela. Chaque case fait exactement l'opération écrite, avec le même arrondi : une boucle réécrite
 * ainsi rend le même son au bit près, à condition de garder l'ordre des sommes. On n'additionne donc jamais les quatre cases entre elles autrement que
 * dans l'ordre d'avant (`sum`), et on ne remplace pas une division par un produit.
 */
namespace revforge::simd {

using F4 = float __attribute__((vector_size(16)));
using I4 = std::int32_t __attribute__((vector_size(16)));

inline F4 all(float x) { return F4{x, x, x, x}; }

/** Sans alignement demandé. */
inline F4 load(const float* from) {
    F4 v;
    std::memcpy(&v, from, sizeof v);
    return v;
}
inline void store(float* to, F4 v) { std::memcpy(to, &v, sizeof v); }

/** La partie entière, vers zéro : la conversion `static_cast<int>` de chaque case. */
inline I4 toInt(F4 v) { return __builtin_convertvector(v, I4); }
inline F4 toFloat(I4 v) { return __builtin_convertvector(v, F4); }

/** Sous `floor` en valeur absolue, exactement zéro : ce qui s'éteint s'éteint pour de bon. */
inline F4 settled(F4 v, float floor) { return reinterpret_cast<F4>(reinterpret_cast<I4>(v) & ~((v < floor) & (v > -floor))); }

/** L'entier d'en dessous, pour un nombre qui tient dans un entier de 32 bits. */
inline F4 floor(F4 v) {
    const F4 whole = toFloat(toInt(v));
    return whole - reinterpret_cast<F4>(reinterpret_cast<I4>(all(1.0f)) & (v < whole));
}
/** `v` là où `keep` est vrai, zéro ailleurs. */
inline F4 where(I4 keep, F4 v) { return reinterpret_cast<F4>(reinterpret_cast<I4>(v) & keep); }

/** `from` plus chaque case, de la première à la dernière. */
inline float sum(float from, F4 v) { return from + v[0] + v[1] + v[2] + v[3]; }

/** Quatre lignes deviennent quatre colonnes. */
inline void transpose(F4& a, F4& b, F4& c, F4& d) {
    const F4 ab = __builtin_shufflevector(a, b, 0, 4, 1, 5), cd = __builtin_shufflevector(c, d, 0, 4, 1, 5);
    const F4 AB = __builtin_shufflevector(a, b, 2, 6, 3, 7), CD = __builtin_shufflevector(c, d, 2, 6, 3, 7);
    a = __builtin_shufflevector(ab, cd, 0, 1, 4, 5);
    b = __builtin_shufflevector(ab, cd, 2, 3, 6, 7);
    c = __builtin_shufflevector(AB, CD, 0, 1, 4, 5);
    d = __builtin_shufflevector(AB, CD, 2, 3, 6, 7);
}

}  // namespace revforge::simd
