#include "physique.h"

/* Angles : roulette 10°, demi-portée 35°, plombée 60°, rafle 6°, fer 40°. */
const ParamLancer PARAM_LANCERS[NB_LANCERS] = {
    { FX(0.98481), FX(0.17365), FX(0.92), FX(0.15), "ROULETTE" },
    { FX(0.81915), FX(0.57358), FX(0.60), FX(0.25), "DEMI-PORTEE" },
    { FX(0.50000), FX(0.86603), FX(0.22), FX(0.15), "PLOMBEE" },
    { FX(0.99452), FX(0.10453), FX(0.95), FX(0.10), "RAFLE" },
    { FX(0.76604), FX(0.64279), FX(0.45), FX(0.20), "FER" },
};

const Terrain TERRAINS[NB_TERRAINS] = {
    { FX(0.080), FX(0.05), FX(0.000), FX(1.00), "TERRE BATTUE" },
    { FX(0.140), FX(0.08), FX(0.060), FX(0.80), "GRAVIER" },
    { FX(0.220), FX(0.20), FX(0.010), FX(0.50), "SABLE" },
};

#define SEUIL_REBOND  FX(0.6)    /* m/s verticaux sous lesquels on roule */
#define K_REBOND_SUIV FX(0.85)   /* vitesse horizontale gardée aux rebonds suivants */
#define DECROIS_EFFET FX(0.996)

void monde_init(Monde *m, const Terrain *t, uint32_t graine)
{
    m->n = 0;
    m->demi_largeur = FX(2.0);
    m->longueur = FX(15.0);
    m->terrain = t;
    m->alea = graine ? graine : 0x1234567u;
}

int monde_ajouter(Monde *m, TypeObjet type, int8_t equipe)
{
    Objet *o;
    if (m->n >= MAX_OBJ) return -1;
    o = &m->obj[m->n];
    o->x = o->y = o->z = 0;
    o->vx = o->vy = o->vz = 0;
    o->effet = 0;
    o->type = (uint8_t)type;
    o->etat = ETAT_EN_MAIN;
    o->equipe = equipe;
    o->rebonds = 0;
    o->lancer = 0;
    o->touche = 0;
    o->retro = 0;
    if (type == OBJ_BUT) { o->rayon = RAYON_BUT;   o->masse = MASSE_BUT; }
    else                 { o->rayon = RAYON_BOULE; o->masse = MASSE_BOULE; }
    return m->n++;
}

int objet_en_jeu(const Objet *o)
{
    return o->etat != ETAT_EN_MAIN && o->etat != ETAT_NULLE;
}

static int objet_bouge(const Objet *o)
{
    return o->etat == ETAT_VOL || o->etat == ETAT_ROULE;
}

void physique_lancer(Monde *m, int i, fx x0, fx y0, fx dx, fx dy, fx v,
                     TypeLancer lancer, fx effet)
{
    Objet *o = &m->obj[i];
    const ParamLancer *p = &PARAM_LANCERS[lancer];
    fx vh = fx_mul(v, p->cos_angle);
    o->x = x0;
    o->y = y0;
    o->z = HAUTEUR_LACHER;
    o->vx = fx_mul(vh, dx);
    o->vy = fx_mul(vh, dy);
    o->vz = fx_mul(v, p->sin_angle);
    o->effet = effet;
    o->etat = ETAT_VOL;
    o->rebonds = 0;
    o->lancer = (uint8_t)lancer;
    o->touche = 0;
    o->retro = 0;
}

static void verifier_sortie(Monde *m, Objet *o)
{
    /* Nul seulement quand l'objet est entièrement au-delà de la ligne
     * (art. 9 et 18). On ne regarde qu'au sol. */
    if (o->z > o->rayon) return;
    if (fx_abs(o->x) > m->demi_largeur + o->rayon ||
        o->y < -o->rayon || o->y > m->longueur + o->rayon) {
        o->etat = ETAT_NULLE;
        o->vx = o->vy = o->vz = 0;
    }
}

static void pas_vol(Monde *m, Objet *o)
{
    const ParamLancer *p = &PARAM_LANCERS[o->lancer];
    o->vz -= fx_mul(GRAVITE, DT);
    o->x += fx_mul(o->vx, DT);
    o->y += fx_mul(o->vy, DT);
    o->z += fx_mul(o->vz, DT);
    if (o->z <= 0 && o->vz < 0) {
        fx k = o->rebonds == 0 ? p->k_impact : K_REBOND_SUIV;
        fx e = fx_mul(p->e_rebond, m->terrain->e_sol);
        /* Rétro : la rotation arrière freine la boule au premier contact avec le sol. */
        if (o->retro && o->rebonds == 0) { k = fx_mul(k, K_RETRO); e = fx_mul(e, E_RETRO); }
        o->z = 0;
        o->vx = fx_mul(o->vx, k);
        o->vy = fx_mul(o->vy, k);
        o->vz = fx_mul(-o->vz, e);
        o->rebonds++;
        if (o->vz < SEUIL_REBOND || o->rebonds >= 3) {
            o->vz = 0;
            o->etat = ETAT_ROULE;
        }
    }
}

static void pas_roule(Monde *m, Objet *o)
{
    const Terrain *t = m->terrain;
    fx v = fx_norme(o->vx, o->vy);
    fx dec, nv;
    if (v == 0) { o->etat = ETAT_ARRET; return; }

    /* Effet et bruit : accélération perpendiculaire à la vitesse. */
    if (o->effet || t->bruit) {
        fx lat = fx_mul(o->effet, DT);
        if (t->bruit) lat += fx_mul(alea_fx(&m->alea, t->bruit), fx_mul(v, DT)) * 8;
        /* perpendiculaire unitaire = (-vy, vx) / v */
        fx vx0 = o->vx, vy0 = o->vy;
        o->vx += muldiv(-vy0, lat, v);
        o->vy += muldiv(vx0, lat, v);
        o->effet = fx_mul(o->effet, DECROIS_EFFET);
        v = fx_norme(o->vx, o->vy);
        if (v == 0) { o->etat = ETAT_ARRET; return; }
    }

    dec = fx_mul(fx_mul(t->mu, GRAVITE), DT) + fx_mul(fx_mul(t->visqueux, v), DT);
    if (v <= dec) {
        o->vx = o->vy = 0;
        o->etat = ETAT_ARRET;
        return;
    }
    nv = v - dec;
    o->vx = muldiv(o->vx, nv, v);
    o->vy = muldiv(o->vy, nv, v);
    o->x += fx_mul(o->vx, DT);
    o->y += fx_mul(o->vy, DT);
}

/* Choc entre deux sphères (centres à z + rayon). */
static void collision(Objet *a, Objet *b)
{
    fx r = a->rayon + b->rayon;
    fx dx = b->x - a->x, dy = b->y - a->y;
    /* Deux objets posés ou roulant au sol : le sol encaisse la composante verticale du
       choc, tout se passe dans le plan (sinon le but, plus petit, est « écrasé » contre
       le sol et ne part presque pas, et la boule saute). En l'air : choc de sphères. */
    int au_sol = a->etat != ETAT_VOL && b->etat != ETAT_VOL;
    fx dz = au_sol ? 0 : (b->z + b->rayon) - (a->z + a->rayon);
    int64_t d2;
    fx d, nx, ny, nz, vrel, e, recouvre;
    int32_t mt;

    if (fx_abs(dx) >= r || fx_abs(dy) >= r || fx_abs(dz) >= r) return;
    d2 = fx_dist2(dx, dy) + (int64_t)dz * dz;
    if (d2 >= (int64_t)r * r || d2 == 0) return;

    d = (fx)isqrt64((uint64_t)d2);
    nx = fx_div(dx, d); ny = fx_div(dy, d); nz = fx_div(dz, d);
    mt = a->masse + b->masse;

    /* Séparer les objets proportionnellement aux masses. */
    recouvre = r - d;
    a->x -= muldiv(fx_mul(recouvre, nx), b->masse, mt);
    a->y -= muldiv(fx_mul(recouvre, ny), b->masse, mt);
    b->x += muldiv(fx_mul(recouvre, nx), a->masse, mt);
    b->y += muldiv(fx_mul(recouvre, ny), a->masse, mt);

    vrel = fx_mul(a->vx - b->vx, nx) + fx_mul(a->vy - b->vy, ny) + fx_mul(a->vz - b->vz, nz);
    if (vrel <= 0) return;      /* déjà en train de s'éloigner */

    e = (a->type == OBJ_BUT || b->type == OBJ_BUT) ? RESTIT_BUT : RESTITUTION;
    {
        fx j = fx_mul(FX_UN + e, vrel);                 /* (1+e) * vrel */
        fx ja = muldiv(j, b->masse, mt);       /* variation de vitesse de a */
        fx jb = muldiv(j, a->masse, mt);
        a->vx -= fx_mul(ja, nx); a->vy -= fx_mul(ja, ny); a->vz -= fx_mul(ja, nz);
        b->vx += fx_mul(jb, nx); b->vy += fx_mul(jb, ny); b->vz += fx_mul(jb, nz);
    }
    a->touche = b->touche = 1;

    {
        Objet *o[2]; int k;
        o[0] = a; o[1] = b;
        for (k = 0; k < 2; k++) {
            if (o[k]->z > 0 || o[k]->vz > 0) {
                if (o[k]->etat != ETAT_VOL) { o[k]->etat = ETAT_VOL; o[k]->rebonds = 1; }
            } else {
                o[k]->vz = 0;
                o[k]->etat = ETAT_ROULE;
            }
        }
    }
}

int physique_image(Monde *m)
{
    int s, i, j, bouge = 0;
    for (s = 0; s < SOUS_PAS; s++) {
        for (i = 0; i < m->n; i++) {
            Objet *o = &m->obj[i];
            if (o->etat == ETAT_VOL) pas_vol(m, o);
            else if (o->etat == ETAT_ROULE) pas_roule(m, o);
        }
        for (i = 0; i < m->n; i++) {
            Objet *a = &m->obj[i];
            if (!objet_en_jeu(a)) continue;
            for (j = i + 1; j < m->n; j++) {
                Objet *b = &m->obj[j];
                if (!objet_en_jeu(b)) continue;
                if (!objet_bouge(a) && !objet_bouge(b)) continue;
                collision(a, b);
            }
        }
        for (i = 0; i < m->n; i++) {
            Objet *o = &m->obj[i];
            if (objet_bouge(o)) verifier_sortie(m, o);
        }
    }
    for (i = 0; i < m->n; i++)
        if (objet_bouge(&m->obj[i])) bouge = 1;
    return bouge;
}

int physique_jusqu_arret(Monde *m, int max_images)
{
    int n = 0;
    while (n < max_images && physique_image(m)) n++;
    return n;
}
