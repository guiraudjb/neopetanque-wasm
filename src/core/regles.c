#include "regles.h"

#define PAS_DE_BOULE INT64_MAX
#define MARGE_CERCLE FX(0.5)
#define PORTEE_MINI  (RAYON_CERCLE + BUT_MAX + MARGE_BUT)   /* place pour un but à 10 m */

uint8_t boules_par_equipe(Formation f)
{
    switch (f) {
    case FORMATION_TAT:       return 3;     /* 1 x 3 */
    case FORMATION_DOUBLETTE: return 6;     /* 2 x 3 */
    default:                  return 6;     /* 3 x 2 */
    }
}

uint8_t joueurs_par_equipe(Formation f)
{
    return (uint8_t)(f + 1);
}

uint8_t joueur_courant(const Mene *mn, Formation f, int e)
{
    uint8_t jouees = (uint8_t)(boules_par_equipe(f) - mn->en_main[e]);
    return (uint8_t)(jouees % joueurs_par_equipe(f));
}

void partie_init(Partie *p, Formation f, uint8_t cible, int8_t equipe_tirage)
{
    p->formation = f;
    p->score[0] = p->score[1] = 0;
    p->cible = cible;
    p->num_mene = 0;
    p->equipe_but = equipe_tirage;
    p->dernier_but_x = 0;
    p->dernier_but_y = 0;
}

static fx borner(fx v, fx mini, fx maxi) { return v < mini ? mini : (v > maxi ? maxi : v); }

void mene_init(Mene *mn, const Partie *p, const Terrain *t, uint32_t graine)
{
    Monde *m = &mn->monde;
    monde_init(m, t, graine);
    monde_ajouter(m, OBJ_BUT, -1);

    if (p->num_mene == 0) {
        mn->cercle_x = 0;
        mn->cercle_y = FX(1.5);
        mn->sens = 1;
    } else {
        /* Art. 7 : cercle autour de la dernière position du but, en reculant si
         * le but ne peut pas être lancé à la distance maximale. */
        fx y = p->dernier_but_y;
        mn->cercle_x = borner(p->dernier_but_x, -m->demi_largeur + MARGE_CERCLE,
                              m->demi_largeur - MARGE_CERCLE);
        mn->sens = (y < m->longueur / 2) ? 1 : -1;
        if (mn->sens > 0) y = borner(y, MARGE_CERCLE, m->longueur - PORTEE_MINI);
        else              y = borner(y, PORTEE_MINI, m->longueur - MARGE_CERCLE);
        mn->cercle_y = y;
    }
    mn->en_main[0] = mn->en_main[1] = boules_par_equipe(p->formation);
    mn->equipe_but = p->equipe_but;
    mn->derniere = AUCUNE_EQUIPE;
    mn->boules_jouees = 0;
    mn->point_avant = AUCUNE_EQUIPE;
}

int but_valide(const Mene *mn, fx x, fx y)
{
    const Monde *m = &mn->monde;
    fx d = fx_norme(x - mn->cercle_x, y - mn->cercle_y) - RAYON_CERCLE;
    if (m->obj[0].etat == ETAT_NULLE) return 0;
    if (d < BUT_MIN || d > BUT_MAX) return 0;
    if (fx_abs(x) > m->demi_largeur - MARGE_BUT) return 0;
    if (y < MARGE_BUT || y > m->longueur - MARGE_BUT) return 0;
    return 1;
}

int but_nul(const Mene *mn)
{
    const Objet *b = &mn->monde.obj[0];
    fx d;
    if (b->etat == ETAT_NULLE) return 1;
    if (b->etat == ETAT_EN_MAIN) return 0;
    d = fx_norme(b->x - mn->cercle_x, b->y - mn->cercle_y);
    return d < BUT_TROP_PRES || d > BUT_TROP_LOIN;
}

static int64_t dist2_but(const Mene *mn, int i)
{
    const Objet *b = &mn->monde.obj[0], *o = &mn->monde.obj[i];
    return fx_dist2(o->x - b->x, o->y - b->y);
}

fx distance_au_but(const Mene *mn, int i)
{
    return (fx)isqrt64((uint64_t)dist2_but(mn, i));
}

static int64_t meilleure(const Mene *mn, int e)
{
    int64_t best = PAS_DE_BOULE;
    int i;
    for (i = 1; i < mn->monde.n; i++) {
        const Objet *o = &mn->monde.obj[i];
        if (o->equipe != e || !objet_en_jeu(o)) continue;
        {
            int64_t d = dist2_but(mn, i);
            if (d < best) best = d;
        }
    }
    return best;
}

int equipe_au_point(const Mene *mn)
{
    int64_t a = meilleure(mn, 0), b = meilleure(mn, 1);
    if (a == PAS_DE_BOULE && b == PAS_DE_BOULE) return AUCUNE_EQUIPE;
    if (a == b) return EGALITE;
    return a < b ? 0 : 1;
}

int equipe_suivante(const Mene *mn)
{
    int p, e;
    if (but_nul(mn)) return AUCUNE_EQUIPE;
    if (mn->en_main[0] == 0 && mn->en_main[1] == 0) return AUCUNE_EQUIPE;

    p = equipe_au_point(mn);
    if (p == AUCUNE_EQUIPE)
        e = mn->boules_jouees == 0 ? mn->equipe_but : 1 - mn->derniere;   /* art. 15 */
    else if (p == EGALITE)
        /* art. 28.3 : celle qui a créé l'égalité rejoue, puis on alterne */
        e = mn->point_avant == EGALITE ? 1 - mn->derniere : mn->derniere;
    else
        e = 1 - p;                                                         /* art. 15 */

    if (mn->en_main[e] == 0) e = 1 - e;
    return e;
}

int mene_prendre_boule(Mene *mn, int e)
{
    int i;
    if (mn->en_main[e] == 0) return -1;
    mn->point_avant = (int8_t)equipe_au_point(mn);
    i = monde_ajouter(&mn->monde, OBJ_BOULE, (int8_t)e);
    if (i < 0) return -1;
    mn->en_main[e]--;
    mn->derniere = (int8_t)e;
    mn->boules_jouees++;
    return i;
}

ResultatMene compter_mene(const Mene *mn)
{
    ResultatMene r = { AUCUNE_EQUIPE, 0 };
    int p, i;
    int64_t adv;

    if (but_nul(mn)) {                                  /* art. 13 */
        if (mn->en_main[0] && !mn->en_main[1]) { r.equipe = 0; r.points = mn->en_main[0]; }
        else if (mn->en_main[1] && !mn->en_main[0]) { r.equipe = 1; r.points = mn->en_main[1]; }
        return r;
    }

    p = equipe_au_point(mn);
    if (p == AUCUNE_EQUIPE || p == EGALITE) return r;   /* art. 28.1 et dernier alinéa */

    adv = meilleure(mn, 1 - p);
    r.equipe = (int8_t)p;
    for (i = 1; i < mn->monde.n; i++) {
        const Objet *o = &mn->monde.obj[i];
        if (o->equipe == p && objet_en_jeu(o) && dist2_but(mn, i) < adv) r.points++;
    }
    return r;
}

int partie_appliquer(Partie *p, const Mene *mn, ResultatMene r)
{
    const Objet *b = &mn->monde.obj[0];
    if (r.equipe >= 0) {
        p->score[r.equipe] += r.points;
        p->equipe_but = r.equipe;          /* le gagnant de la mène lance le but */
    } else {
        p->equipe_but = mn->equipe_but;    /* art. 28.1 */
    }
    if (objet_en_jeu(b) && !but_nul(mn)) {
        p->dernier_but_x = b->x;
        p->dernier_but_y = b->y;
    } else {
        p->dernier_but_x = mn->cercle_x;
        p->dernier_but_y = mn->cercle_y;
    }
    p->num_mene++;
    if (p->score[0] >= p->cible) return 0;
    if (p->score[1] >= p->cible) return 1;
    return AUCUNE_EQUIPE;
}
