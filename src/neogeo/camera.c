#include "camera.h"

#define RECUL     FX(2.6)      /* caméra derrière le cercle */
#define DECALAGE  FX(-0.90)    /* à gauche du joueur, qui apparaît à droite de l'écran : vu de dos, tourné
                                  vers la gauche, il lance du bras droit, le plus proche de nous */
#define OEIL      FX(1.35)
#define AVANCE    FX(4.0)      /* distance gardée derrière l'objet suivi */

void camera_placer(Camera *c, fx cercle_x, fx cercle_y, int8_t sens)
{
    c->sens = sens;
    c->x = cercle_x + (sens > 0 ? DECALAGE : -DECALAGE);
    c->y = cercle_y - (sens > 0 ? RECUL : -RECUL);
    c->cible_y = c->y;
    c->h = OEIL;
}

void camera_viser(Camera *c, fx y)
{
    c->cible_y = y - (c->sens > 0 ? AVANCE : -AVANCE);
}

void camera_suivre(Camera *c, fx y_objet)
{
    fx voulu = y_objet - (c->sens > 0 ? AVANCE : -AVANCE);
    /* On ne recule jamais pendant le suivi. */
    if ((c->sens > 0 && voulu > c->cible_y) || (c->sens < 0 && voulu < c->cible_y))
        c->cible_y = voulu;
}

void camera_animer(Camera *c)
{
    fx ecart = c->cible_y - c->y;
    c->y += ecart / 10;
    if (fx_abs(ecart) < FX(0.01)) c->y = c->cible_y;
}

/* Division matérielle du 68000 (DIVS.W, 32 bits par 16 bits). Le quotient doit tenir
   sur 16 bits signés : les appelants bornent leurs valeurs. Beaucoup plus rapide que la
   division 64 bits de la libgcc, qui faisait tomber l'affichage à 22 images/s. */
static inline int16_t divs16(int32_t n, int16_t d)
{
#ifdef __m68k__
    __asm__("divs.w %1,%0" : "+d"(n) : "dmi"(d) : "cc");
    return (int16_t)n;
#else
    return (int16_t)(n / d);
#endif
}

/* Projection en 32 bits : longueurs ramenées au 1/256 de mètre (4 mm). */
fx camera_projeter(const Camera *c, fx x, fx y, fx z, s16 *sx, s16 *sy)
{
    fx f = c->sens > 0 ? y - c->y : c->y - y;          /* profondeur */
    fx l = c->sens > 0 ? x - c->x : c->x - x;          /* latéral */
    int16_t f8;
    int32_t l8, h8, px, py;
    if (f < FX(0.6) || f > FX(100.0)) return 0;
    f8 = (int16_t)(f >> 8);
    l8 = l >> 8;
    h8 = (c->h - z) >> 8;
    if (l8 > 18000 || l8 < -18000 || h8 > 18000 || h8 < -18000) return 0;   /* ± 70 m */
    px = 160 + divs16(l8 * FOCALE, f8);       /* |quotient| ≤ 18000 * 260 / 153 < 32768 */
    py = HORIZON + divs16(h8 * FOCALE, f8);
    if (px < -200 || px > 520 || py < -100 || py > 400) return 0;
    *sx = (s16)px;
    *sy = (s16)py;
    return f;
}

u8 camera_zoom(fx taille, fx d, u16 pixels)
{
    int32_t px, z;
    int16_t d8 = (int16_t)(d >> 8);
    if (d8 < 16) d8 = 16;
    px = divs16((taille >> 8) * FOCALE, d8);   /* taille à l'écran ; taille < 2 m : quotient < 8320 */
    if (px > 2000) px = 2000;
    z = divs16(px * 256, (int16_t)pixels) - 1;
    if (z < 6) z = 6;
    if (z > 255) z = 255;
    return (u8)z;
}
