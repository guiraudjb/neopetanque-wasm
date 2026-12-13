#include "portees.h"

int terrain_index(const Terrain *t)
{
    int i;
    for (i = 0; i < NB_TERRAINS; i++)
        if (t == &TERRAINS[i]) return i;
    return 0;
}

fx vitesse_pour_portee(int terrain, int lancer, int mode, fx distance)
{
    const int16_t *tab = PORTEES[terrain][lancer][mode];
    int32_t cm = (int32_t)(((int64_t)distance * 100) >> 16);
    int i;
    if (cm <= tab[0]) return VITESSE_MIN;
    for (i = 1; i < NB_VITESSES; i++) {
        if (tab[i] >= cm) {
            int32_t a = tab[i - 1], b = tab[i];
            fx frac = b > a ? (fx)(((cm - a) << 16) / (b - a)) : 0;
            return VITESSE_MIN + (i - 1) * VITESSE_PAS + fx_mul(VITESSE_PAS, frac);
        }
    }
    return VITESSE_MIN + (NB_VITESSES - 1) * VITESSE_PAS;
}

fx portee_pour_vitesse(int terrain, int lancer, int mode, fx v)
{
    const int16_t *tab = PORTEES[terrain][lancer][mode];
    fx r = v - VITESSE_MIN;
    int i;
    fx frac;
    if (r < 0) r = 0;
    i = (int)(r / VITESSE_PAS);
    if (i >= NB_VITESSES - 1) return (fx)(((int32_t)tab[NB_VITESSES - 1] << 16) / 100);
    frac = (r - i * VITESSE_PAS) * 4;               /* /VITESSE_PAS (0,25) */
    return (fx)(((int32_t)tab[i] * 65536 + (int32_t)(tab[i + 1] - tab[i]) * frac) / 100);
}

fx chute_pour_portee(int terrain, int lancer, int mode, fx distance)
{
    /* Même vitesse que le coup joué, lue dans la table des chutes (même lancer, même rétro :
       la chute ne dépend pas du rétro, qui n'agit qu'au contact du sol). */
    fx v = vitesse_pour_portee(terrain, lancer, mode, distance) - VITESSE_MIN;
    const int16_t *tab = PORTEES[terrain][lancer][PORTEE_CHUTE];
    int i = (int)(v / VITESSE_PAS);
    fx frac = (v - i * VITESSE_PAS) * 4;            /* /VITESSE_PAS (0,25) */
    if (i >= NB_VITESSES - 1) return (fx)tab[NB_VITESSES - 1] * 655;
    if (i < 0) i = 0;
    return (fx)(((int32_t)tab[i] * 65536 + (int32_t)(tab[i + 1] - tab[i]) * frac) / 100);
}

void coup_jouer(Monde *m, int i, fx x0, fx y0, const Coup *c, fx puissance, fx ecart)
{
    fx dx = c->cible_x - x0, dy = c->cible_y - y0;
    fx dist = fx_norme(dx, dy);
    fx v, ux, uy;
    if (dist < FX(0.1)) dist = FX(0.1);
    /* Déviation latérale : on ajoute ecart x la perpendiculaire (-dy, dx). */
    {
        fx px = -dy, py = dx, n;
        dx += fx_mul(px, ecart);
        dy += fx_mul(py, ecart);
        n = fx_norme(dx, dy);
        ux = fx_div(dx, n);
        uy = fx_div(dy, n);
    }
    v = fx_mul(vitesse_pour_portee(terrain_index(m->terrain), c->lancer, c->mode, dist), puissance);
    physique_lancer(m, i, x0, y0, ux, uy, v, (TypeLancer)c->lancer, c->effet);
    m->obj[i].retro = c->mode == PORTEE_RETRO;
}
