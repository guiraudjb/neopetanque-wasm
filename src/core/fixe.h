/* Virgule fixe Q16.16 (1.0 = 65536). Unité de longueur : le mètre. */
#ifndef FIXE_H
#define FIXE_H

#include <stdint.h>

typedef int32_t fx;

#define FX_UN      65536
#define FX(v)      ((fx)((v) * 65536.0))      /* constantes uniquement */
#define FX_ENT(i)  ((fx)((i) * FX_UN))

static inline fx fx_mul(fx a, fx b) { return (fx)(((int64_t)a * b) >> 16); }
/* a * b / d sans débordement, en arithmétique non signée.
   Sur 68000, gcc 15 de ngdevkit calcule faux certains décalages 64 bits signés
   (« (int64_t)a << 16 » avec a négatif : mot haut erroné), ce qui faussait fx_div
   et les déviations latérales. On travaille donc sur les valeurs absolues, en non
   signé, puis on remet le signe. tests/trace_lancer.c (make trace68k) le vérifie. */
static inline int32_t muldiv(int32_t a, int32_t b, int32_t d)
{
    uint32_t ua = a < 0 ? 0u - (uint32_t)a : (uint32_t)a;
    uint32_t ub = b < 0 ? 0u - (uint32_t)b : (uint32_t)b;
    uint32_t ud = d < 0 ? 0u - (uint32_t)d : (uint32_t)d;
    uint32_t q = (uint32_t)(((uint64_t)ua * ub) / ud);
    return ((a < 0) ^ (b < 0) ^ (d < 0)) ? -(int32_t)q : (int32_t)q;
}

/* Division Q16. */
static inline fx fx_div(fx a, fx b) { return muldiv(a, 65536, b); }
static inline fx fx_abs(fx a) { return a < 0 ? -a : a; }

/* Racine entière de n (64 bits). */
static inline uint32_t isqrt64(uint64_t n)
{
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}

/* Carré de la distance en Q32 (64 bits), pour comparer sans racine. */
static inline int64_t fx_dist2(fx dx, fx dy)
{
    return (int64_t)dx * dx + (int64_t)dy * dy;
}

/* Racine entière 32 bits (rapide sur 68000). */
static inline uint32_t isqrt32(uint32_t n)
{
    uint32_t r = 0, bit = (uint32_t)1 << 30;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

/* Norme d'un vecteur, résultat en Q16. Calcul 32 bits avec une précision de
 * 1/256 m (ou m/s) au-delà de 0,5, exact en dessous ; 64 bits au-delà de 128. */
static inline fx fx_norme(fx x, fx y)
{
    uint32_t ax = (uint32_t)(x < 0 ? -x : x), ay = (uint32_t)(y < 0 ? -y : y);
    if (ax < 0x8000 && ay < 0x8000)
        return (fx)isqrt32(ax * ax + ay * ay);
    if (ax < 0x800000 && ay < 0x800000) {
        ax >>= 8; ay >>= 8;
        return (fx)(isqrt32(ax * ax + ay * ay) << 8);
    }
    return (fx)isqrt64((uint64_t)fx_dist2(x, y));
}

/* Générateur pseudo-aléatoire déterministe (xorshift32). */
static inline uint32_t alea_suivant(uint32_t *etat)
{
    uint32_t x = *etat;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *etat = x;
}

/* Valeur dans [-amp, +amp]. */
static inline fx alea_fx(uint32_t *etat, fx amp)
{
    int32_t r = (int32_t)(alea_suivant(etat) & 0xFFFF) - 0x8000; /* [-32768, 32767] */
    return (fx)(((int64_t)r * amp) >> 15);
}

#endif
