/* Trace d'un lancer du but, identique sur PC (printf) et sur 68000 (calque fixe),
   pour comparer les deux exécutions du moteur. Scénario : démo, graine du titre au bout de 301 images. */
#include "ia.h"
#ifdef __m68k__
#include <ngdevkit/neogeo.h>
#include <ngdevkit/ng-fix.h>
#include <ngdevkit/ng-video.h>
static int ligne = 2;
static void sortie(const char *s) { ng_text(1, (u8)ligne++, 0, s); }
#else
#include <stdio.h>
static void sortie(const char *s) { puts(s); }
#endif

static void hex(char *d, uint32_t v) { int i; for (i = 7; i >= 0; i--) { d[i] = "0123456789ABCDEF"[v & 15]; v >>= 4; } d[8] = 0; }
static void trace(const char *nom, fx a, fx b, fx c)
{
    char l[40]; int i = 0;
    while (*nom) l[i++] = *nom++;
    l[i++] = ' '; hex(l + i, (uint32_t)a); i += 8;
    l[i++] = ' '; hex(l + i, (uint32_t)b); i += 8;
    l[i++] = ' '; hex(l + i, (uint32_t)c); i += 8;
    l[i] = 0;
    sortie(l);
}

static Mene mn;

int main(void)
{
    uint32_t alea = 301u * 2654435761u + 1;
    Partie p; DecisionIA d; fx x0, y0; int k, n;
    Objet *b = &mn.monde.obj[0];
#ifdef __m68k__
    MMAP_PALBANK1[1] = 0x7fff; MMAP_PALBANK1[2] = 0x0000; MMAP_PALBANK1[4095] = 0x0000;
#endif
    partie_init(&p, FORMATION_TAT, 13, (int8_t)(alea_suivant(&alea) & 1));
    mene_init(&mn, &p, &TERRAINS[0], alea_suivant(&alea));
    ia_but(&mn, 2, &alea, &d);
    depart_lancer(&mn, &x0, &y0);
    {
        volatile int64_t na = -(int64_t)0xCB20000, pa = 0xCB20000, nb = 0x73300;
        volatile int32_t a32 = -0xCB2, b32 = 0x73300;
        trace("D3S", a32 * 1000 / 7, (-a32 * 1000) / -7, a32 % 7);
        trace("DV6", muldiv(a32, 65536, b32), muldiv(-a32, -65536, -b32), fx_div(a32, b32)); (void)na; (void)pa; (void)nb;
    }
    trace("CIB", d.coup.cible_x, d.coup.cible_y, d.puissance);
    trace("NRM", fx_norme(d.coup.cible_x - x0, d.coup.cible_y - y0), fx_norme(FX(3.0), FX(4.0)), fx_norme(FX(0.3), FX(0.4)));
    trace("MUL", fx_mul(FX(1.5), FX(-2.25)), fx_div(FX(1.0), FX(3.0)), fx_div(FX(-7.0), FX(2.0)));
    trace("VIT", vitesse_pour_portee(0, LANCER_DEMI_PORTEE, PORTEE_ARRET, FX(8.0)), alea_fx(&alea, FX(1.0)), (fx)isqrt32(1000000));
    {
        fx dx = d.coup.cible_x - x0, dy = d.coup.cible_y - y0, px = -dy, py = dx, n;
        trace("ECA", d.ecart, dx, dy);
        trace("PMU", fx_mul(px, d.ecart), fx_mul(py, d.ecart), fx_mul(FX(-7.2), FX(0.007)));
        dx += fx_mul(px, d.ecart); dy += fx_mul(py, d.ecart);
        n = fx_norme(dx, dy);
        trace("DIR", dx, dy, n);
        trace("UNI", fx_div(dx, n), fx_div(dy, n), fx_div(FX(-0.005), FX(7.2)));
    }
    coup_jouer(&mn.monde, 0, x0, y0, &d.coup, d.puissance, d.ecart);
    trace("V0 ", b->vx, b->vy, b->vz);
    for (n = 0, k = 0; k < 8; k++) {
        int lim = k < 4 ? 15 : 60;
        int i;
        for (i = 0; i < lim; i++, n++) physique_image(&mn.monde);
        trace("POS", b->x, b->y, b->z);
        trace("VEL", b->vx, b->vy, b->vz | ((fx)b->etat << 28));
    }
    physique_jusqu_arret(&mn.monde, 4000);
    trace("FIN", b->x, b->y, b->etat);
#ifdef __m68k__
    for (;;) ng_wait_vblank();
#endif
    return 0;
}
