#include "ia.h"

static const fx ERR_PUISSANCE[IA_NIVEAUX] = { FX(0.10), FX(0.06), FX(0.035), FX(0.018) };
static const fx ERR_ECART[IA_NIVEAUX]     = { FX(0.06), FX(0.035), FX(0.02), FX(0.01) };
static const uint8_t PROBA_TIR[IA_NIVEAUX] = { 20, 45, 70, 90 };   /* sur 100 */

void depart_lancer(const Mene *mn, fx *x0, fx *y0)
{
    *x0 = mn->cercle_x;
    *y0 = mn->cercle_y + (mn->sens > 0 ? FX(0.3) : -FX(0.3));
}

static void bruiter(DecisionIA *d, int niveau, uint32_t *alea)
{
    d->puissance = FX_UN + alea_fx(alea, ERR_PUISSANCE[niveau]);
    d->ecart = alea_fx(alea, ERR_ECART[niveau]);
}

void ia_but(const Mene *mn, int niveau, uint32_t *alea, DecisionIA *d)
{
    fx x0, y0;
    /* Art. 7 : 6 à 10 m du bord du cercle. On vise 6,5 à 9,5 m pour garder une marge. */
    fx dist = FX(8.0) - FX(0.3) + RAYON_CERCLE + alea_fx(alea, FX(1.5)) - FX(0.25);
    depart_lancer(mn, &x0, &y0);
    d->coup.lancer = LANCER_DEMI_PORTEE;
    d->coup.mode = PORTEE_ARRET;
    d->coup.cible_obj = -1;
    d->coup.effet = 0;
    d->coup.cible_x = mn->cercle_x / 2 + alea_fx(alea, FX(0.5));
    d->coup.cible_y = y0 + (mn->sens > 0 ? dist : -dist);
    bruiter(d, niveau, alea);
}

/* Un objet (autre que le but) gêne-t-il le roulement entre la donnée (point de chute,
   à « chute » m du départ) et le point visé ? Couloir de 9 cm de part et d'autre. */
static int chemin_gene(const Mene *mn, fx x0, fx y0, fx cx, fx cy, fx chute)
{
    const Monde *m = &mn->monde;
    fx dx = cx - x0, dy = cy - y0, l = fx_norme(dx, dy);
    int i;
    if (l < FX(0.2)) return 0;
    for (i = 1; i < m->n; i++) {
        const Objet *o = &m->obj[i];
        fx px, py, le, lat;
        if (!objet_en_jeu(o)) continue;
        px = o->x - x0; py = o->y - y0;
        le = fx_div(fx_mul(px, dx) + fx_mul(py, dy), l);       /* position le long du coup */
        lat = fx_div(fx_mul(px, dy) - fx_mul(py, dx), l);      /* écart au couloir */
        if (le > chute - FX(0.1) && le < l - FX(0.06) && fx_abs(lat) < FX(0.09)) return 1;
    }
    return 0;
}

void ia_boule(const Mene *mn, int e, int niveau, uint32_t *alea, DecisionIA *d)
{
    const Monde *m = &mn->monde;
    const Objet *but = &m->obj[0];
    int p = equipe_au_point(mn), i, cible = -1, t = terrain_index(m->terrain);
    fx dmin = FX(100.0), x0, y0, dist;

    depart_lancer(mn, &x0, &y0);
    d->coup.cible_obj = -1;
    d->coup.effet = 0;

    if (p == 1 - e) {
        int nb_adv = 0;                 /* boules adverses qui battent notre meilleure */
        fx nous = FX(100.0);
        for (i = 1; i < m->n; i++) {
            const Objet *o = &m->obj[i];
            fx dd;
            if (!objet_en_jeu(o)) continue;
            dd = distance_au_but(mn, i);
            if (o->equipe == e) { if (dd < nous) nous = dd; continue; }
            if (dd < dmin) { dmin = dd; cible = i; }
        }
        for (i = 1; i < m->n; i++)
            if (objet_en_jeu(&m->obj[i]) && m->obj[i].equipe == 1 - e && distance_au_but(mn, i) < nous) nb_adv++;

        /* Tirer : la boule adverse est trop bien placée pour être battue au point
           (plus fort encore si elle en cache d'autres), et pas collée au but. */
        if (cible >= 0 && dmin > FX(0.06) && mn->en_main[e] >= 1 &&
            (dmin < FX(0.25) || (nb_adv >= 2 && dmin < FX(0.45))) &&
            (alea_suivant(alea) % 100) < PROBA_TIR[niveau]) {
            d->coup.lancer = LANCER_FER;
            d->coup.mode = PORTEE_CHUTE;
            d->coup.cible_obj = (int8_t)cible;
            d->coup.cible_x = m->obj[cible].x;
            d->coup.cible_y = m->obj[cible].y;
            bruiter(d, niveau, alea);
            d->puissance = FX_UN + alea_fx(alea, ERR_PUISSANCE[niveau] / 2);
            return;
        }

        /* Pousser le but vers une de nos boules restée derrière lui (à moins de 60 cm,
           bien dans l'axe) : on vise notre boule, le but est emmené au passage. */
        if (niveau >= 1 && (alea_suivant(alea) % 100) < 25u + 20u * (unsigned)niveau) {
            fx ux = but->x - x0, uy = but->y - y0, lb = fx_norme(ux, uy);
            for (i = 1; i < m->n && lb > FX(1.0); i++) {
                const Objet *o = &m->obj[i];
                fx px, py, le, lat;
                if (!objet_en_jeu(o) || o->equipe != e) continue;
                px = o->x - but->x; py = o->y - but->y;
                le = fx_div(fx_mul(px, ux) + fx_mul(py, uy), lb);
                lat = fx_div(fx_mul(px, uy) - fx_mul(py, ux), lb);
                if (le > FX(0.15) && le < FX(0.6) && fx_abs(lat) < FX(0.08)) {
                    d->coup.lancer = LANCER_DEMI_PORTEE;
                    d->coup.mode = PORTEE_ARRET;
                    d->coup.cible_x = but->x + fx_mul(px, FX(0.6));
                    d->coup.cible_y = but->y + fx_mul(py, FX(0.6));
                    bruiter(d, niveau, alea);
                    return;
                }
            }
        }
    }

    /* Pointer. Le niveau choisit le coup le plus sûr : demi-portée, sinon plombée si une
       boule gêne le roulement, et rétro (la boule s'arrête presque où elle tombe) pour
       passer par-dessus un obstacle proche du but. */
    d->coup.cible_x = but->x;
    d->coup.cible_y = but->y - (mn->sens > 0 ? FX(0.03) : -FX(0.03));
    dist = fx_norme(d->coup.cible_x - x0, d->coup.cible_y - y0);
    d->coup.lancer = niveau >= 2 ? LANCER_PLOMBEE : LANCER_DEMI_PORTEE;
    d->coup.mode = PORTEE_ARRET;
    if (chemin_gene(mn, x0, y0, d->coup.cible_x, d->coup.cible_y,
                    chute_pour_portee(t, d->coup.lancer, PORTEE_ARRET, dist))) {
        d->coup.lancer = LANCER_PLOMBEE;
        if (niveau >= 1 && chemin_gene(mn, x0, y0, d->coup.cible_x, d->coup.cible_y,
                                       chute_pour_portee(t, LANCER_PLOMBEE, PORTEE_ARRET, dist)))
            d->coup.mode = PORTEE_RETRO;
    }
    bruiter(d, niveau, alea);
}
