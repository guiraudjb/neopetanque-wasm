/* Vie autour du terrain : passants et oiseaux dans le décor, animaux au bord du terrain.
 *
 * Deux couches :
 * - fond (coordonnées écran) : des passants traversent le décor sur son sol, au loin, et des
 *   oiseaux passent dans le ciel. Sprites HW_FOND_ANIM, au-dessus du décor, sous le terrain.
 * - bord du terrain (coordonnées du monde, vues par la caméra) : pigeons ou mouettes qui
 *   picorent et s'envolent quand une boule arrive près d'eux ; au village un chat qui somnole
 *   et s'en va quand on le dérange ; au parc un chien qui trotte le long du terrain.
 * Chaque environnement a ses habitants : place de village, parc, plage.
 * Le hasard d'ambiance a son propre générateur : il ne change rien aux parties. */
#include "ambiance.h"
#include "scene.h"
#include "video.h"
#include "camera.h"

static u32 alea = 0x2545F491u;
static u16 hasard(u16 n)
{
    alea = alea * 1664525u + 1013904223u;
    return (u16)((alea >> 16) % n);
}

/* ---------------------------------------------------------------- fond */

typedef struct {
    u16 spr;        /* première image (deux images de marche, à la suite) */
    u8 vitesse;     /* en 1/8 de pixel par image */
    u8 pas;         /* pixels parcourus entre deux images de marche */
    u8 zoom;        /* taille au loin */
    u8 suiveur;     /* 1 : un second passant suit (le chien de son maître) */
} TypePassant;

#define NB_PASSANTS 3
typedef struct {
    u8 actif, type, compagnon;
    s16 x8;         /* position en 1/8 de pixel */
    s8 sens;
    s16 y;          /* ligne des pieds */
    u8 zoom;
} Passant;

typedef struct { u8 actif; s16 x8; s16 y; s8 sens; u8 vitesse; } Oiseau;

static const TypePassant VILLAGE[] = {
    { SPR_VIEUX_BAGUETTE_1, 3, 5, 150, 0 },
    { SPR_DAME_PANIER_1,    4, 5, 150, 0 },
    { SPR_CHAT_1,           7, 4, 110, 0 },
};
static const TypePassant PARC[] = {
    { SPR_JOGGEUSE_1,  11, 6, 150, 0 },
    { SPR_PROMENEUR_1,  4, 5, 150, 1 },     /* suivi de son chien */
    { SPR_POUSSETTE_1,  4, 5, 150, 0 },
};
static const TypePassant PLAGE[] = {
    { SPR_VACANCIER_1,     4, 5, 150, 0 },
    { SPR_DAME_OMBRELLE_1, 3, 5, 150, 0 },
    { SPR_MOUETTE_1,       3, 3, 120, 0 },
};
static const TypePassant CHIEN_SUIVEUR = { SPR_CHIEN_1, 4, 4, 120, 0 };
static const TypePassant *const TYPES[3] = { VILLAGE, PARC, PLAGE };

static u8 terrain;
static Passant passants[NB_PASSANTS + 1];   /* + le chien qui suit */
static Oiseau oiseaux[2];
static u16 attente, attente_oiseau;

static const TypePassant *type_de(const Passant *p)
{
    return p->compagnon ? &CHIEN_SUIVEUR : &TYPES[terrain][p->type];
}

static void nouveau_passant(void)
{
    u8 i;
    for (i = 0; i < NB_PASSANTS; i++) {
        Passant *p = &passants[i];
        if (p->actif) continue;
        p->actif = 1;
        p->compagnon = 0;
        p->type = (u8)hasard(3);
        p->sens = hasard(2) ? 1 : -1;
        p->x8 = (s16)(p->sens > 0 ? -48 * 8 : 330 * 8);
        p->y = (s16)(86 + hasard(9));                       /* au loin sur le sol du décor */
        p->zoom = (u8)(type_de(p)->zoom + (p->y - 86) * 6);
        if (type_de(p)->suiveur && !passants[NB_PASSANTS].actif) {
            Passant *c = &passants[NB_PASSANTS];
            *c = *p;
            c->compagnon = 1;
            c->x8 = (s16)(p->x8 + p->sens * 28 * 8);         /* le chien devant, au bout de sa laisse */
            c->zoom = (u8)(CHIEN_SUIVEUR.zoom + (p->y - 86) * 5);
        }
        return;
    }
}

void ambiance_init(int t, u32 graine)
{
    u8 i;
    terrain = (u8)t;
    alea ^= graine;
    for (i = 0; i <= NB_PASSANTS; i++) passants[i].actif = 0;
    oiseaux[0].actif = oiseaux[1].actif = 0;
    attente = (u16)(60 + hasard(120));
    attente_oiseau = (u16)(120 + hasard(300));
    ambiance_bord_init();
}

/* Tri des passants par ligne de pieds : le plus proche (plus bas) passe devant. */
void ambiance_fond(void)
{
    u16 hw = HW_FOND_ANIM;
    u8 i, j, ordre[NB_PASSANTS + 1], n = 0;

    if (attente && --attente == 0) { nouveau_passant(); attente = (u16)(180 + hasard(300)); }
    if (attente_oiseau && --attente_oiseau == 0) {
        for (i = 0; i < 2; i++) if (!oiseaux[i].actif) {
            Oiseau *o = &oiseaux[i];
            o->actif = 1;
            o->sens = hasard(2) ? 1 : -1;
            o->x8 = (s16)(o->sens > 0 ? -16 * 8 : 330 * 8);
            o->y = (s16)(8 + hasard(40));
            o->vitesse = (u8)(14 + hasard(10));
            break;
        }
        attente_oiseau = (u16)(240 + hasard(420));
    }

    for (i = 0; i <= NB_PASSANTS; i++) {
        Passant *p = &passants[i];
        if (!p->actif) continue;
        p->x8 = (s16)(p->x8 + p->sens * type_de(p)->vitesse);
        if (p->x8 < -60 * 8 || p->x8 > 340 * 8) { p->actif = 0; continue; }
        for (j = n; j > 0 && passants[ordre[j - 1]].y > p->y; j--) ordre[j] = ordre[j - 1];
        ordre[j] = i;
        n++;
    }
    for (i = 0; i < n; i++) {
        const Passant *p = &passants[ordre[i]];
        const TypePassant *t = type_de(p);
        u16 img = (u16)(((p->x8 >> 3) / t->pas) & 1);
        video_miroir(p->sens < 0);
        hw = video_sprite_ancre(hw, t->spr + img, (s16)(p->x8 >> 3), p->y, p->zoom);
    }
    for (i = 0; i < 2; i++) {
        Oiseau *o = &oiseaux[i];
        u16 spr = terrain == 2 ? SPR_MOUETTE_VOL_1 : SPR_OISEAU_VOL_1;
        if (!o->actif) continue;
        o->x8 = (s16)(o->x8 + o->sens * o->vitesse);
        if (o->x8 < -20 * 8 || o->x8 > 336 * 8) { o->actif = 0; continue; }
        video_miroir(o->sens < 0);
        hw = video_sprite(hw, spr + (u16)(((o->x8 >> 3) / 6) & 1),
                          (s16)(o->x8 >> 3), (s16)(o->y + ((o->x8 >> 5) & 3)), ZOOM_PLEIN);
    }
    video_miroir(0);
    video_masquer(hw, HW_SOL);
}

/* ---------------------------------------------------------------- bord du terrain */

enum { BETE_OISEAU, BETE_CHAT, BETE_CHIEN };
enum { POSE_REPOS, POSE_MARCHE, POSE_ENVOL, POSE_PARTI };

#define NB_BETES 4
typedef struct {
    u8 genre, pose, actif;
    s8 sens;
    fx x, y, z;
    u16 t;          /* temps dans la pose */
    u8 img;
} Bete;

static Bete betes[NB_BETES];

static void placer(Bete *b)
{
    s8 cote = hasard(2) ? 1 : -1;
    b->x = cote * (FX(2.4) + (fx)hasard(40) * 1311);          /* 2,4 à 3,2 m : hors du terrain */
    b->y = FX(3.0) + (fx)hasard(90) * 6554;                    /* 3 à 12 m */
    b->z = 0;
    b->sens = hasard(2) ? 1 : -1;
    b->pose = POSE_REPOS;
    b->t = (u16)hasard(120);
    b->actif = 1;
}

void ambiance_bord_init(void)
{
    u8 i;
    for (i = 0; i < NB_BETES; i++) betes[i].actif = 0;
    /* village : chat et pigeons ; parc : chien et pigeons ; plage : mouettes */
    betes[0].genre = BETE_OISEAU; placer(&betes[0]);
    betes[1].genre = BETE_OISEAU; placer(&betes[1]);
    betes[1].x = betes[0].x + FX(0.35); betes[1].y = betes[0].y + FX(0.2);   /* en petit groupe */
    betes[2].genre = terrain == 0 ? BETE_CHAT : (terrain == 1 ? BETE_CHIEN : BETE_OISEAU);
    placer(&betes[2]);
    if (terrain == 2) { betes[3].genre = BETE_OISEAU; placer(&betes[3]); }
}

/* Un objet du jeu bouge-t-il près de (x, y) ? (boule qui roule ou qui tombe) */
static int derange(const Monde *m, fx x, fx y, fx rayon)
{
    u8 i;
    for (i = 0; i < m->n; i++) {
        const Objet *o = &m->obj[i];
        if (o->etat != ETAT_VOL && o->etat != ETAT_ROULE) continue;
        if (fx_abs(o->x - x) < rayon && fx_abs(o->y - y) < rayon && o->z < FX(1.0)) return 1;
    }
    return 0;
}

void ambiance_bord(const Camera *c, const Monde *m)
{
    u8 i;
    for (i = 0; i < NB_BETES; i++) {
        Bete *b = &betes[i];
        s16 sx, sy;
        fx d, taille;
        u16 spr;
        if (!b->actif) continue;
        b->t++;
        switch (b->pose) {
        case POSE_REPOS:
            if (derange(m, b->x, b->y, b->genre == BETE_CHIEN ? FX(0.6) : FX(1.3))) {
                b->pose = b->genre == BETE_OISEAU ? POSE_ENVOL : POSE_MARCHE;
                b->sens = b->x > 0 ? 1 : -1;          /* s'éloigne du terrain */
                b->t = 0;
                if (b->genre == BETE_CHAT) b->t = 1000; /* le chat file pour de bon */
            } else if (b->t > 90 + hasard(400)) {
                b->pose = POSE_MARCHE; b->t = 0;
                if (hasard(2)) b->sens = (s8)-b->sens;
            }
            /* les oiseaux picorent : tête en bas de temps en temps */
            b->img = (u8)(b->genre == BETE_OISEAU && (b->t / 12) % 3 == 1);
            break;
        case POSE_MARCHE: {
            fx v = b->genre == BETE_CHIEN ? FX(0.012) : (b->genre == BETE_CHAT ? FX(0.010) : FX(0.004));
            if (b->t >= 1000) v = FX(0.05);                        /* chat effrayé : il court */
            /* le long du terrain, en restant hors des limites */
            b->y += b->sens * v;
            if (b->t >= 1000) b->x += (b->x > 0 ? FX(0.02) : -FX(0.02));
            b->img = (u8)((b->t / (b->genre == BETE_OISEAU ? 10 : 7)) & 1);
            if (b->y < FX(1.0) || b->y > FX(14.0)) b->sens = (s8)-b->sens;
            if (b->t >= 1000 && fx_abs(b->x) > FX(6.0)) { b->pose = POSE_PARTI; b->t = 0; }
            else if (b->t < 1000 && b->t > 60 + hasard(200)) { b->pose = POSE_REPOS; b->t = 0; }
            break;
        }
        case POSE_ENVOL:
            b->z += FX(0.03);
            b->x += b->x > 0 ? FX(0.025) : -FX(0.025);
            b->img = (u8)((b->t / 4) & 1);
            if (b->z > FX(4.0)) { b->pose = POSE_PARTI; b->t = 0; }
            break;
        case POSE_PARTI:                                          /* revient ailleurs plus tard */
            if (b->t > 600 + hasard(600)) placer(b);
            continue;
        }

        if (!(d = camera_projeter(c, b->x, b->y, b->z, &sx, &sy))) continue;
        if (b->genre == BETE_OISEAU) {
            int mouette = terrain == 2;
            taille = mouette ? FX(0.45) : FX(0.32);
            if (b->pose == POSE_ENVOL) spr = (u16)((mouette ? SPR_MOUETTE_VOL_1 : SPR_OISEAU_VOL_1) + b->img), taille = FX(0.35);
            else spr = (u16)((mouette ? SPR_MOUETTE_1 : SPR_PIGEON_1) + b->img);
            scene_ajouter(spr | (b->sens < 0 ? SCENE_MIROIR : 0), sx, sy,
                          camera_zoom(taille, d, b->pose == POSE_ENVOL ? 16 : 32), d);
        } else if (b->genre == BETE_CHAT) {
            spr = b->pose == POSE_REPOS ? SPR_CHAT_ASSIS : (u16)(SPR_CHAT_1 + b->img);
            scene_ajouter(spr | (b->sens < 0 ? SCENE_MIROIR : 0), sx, sy, camera_zoom(FX(0.50), d, 32), d);
        } else {
            spr = (u16)(SPR_CHIEN_1 + (b->pose == POSE_MARCHE ? b->img : 0));
            scene_ajouter(spr | (b->sens < 0 ? SCENE_MIROIR : 0), sx, sy, camera_zoom(FX(0.60), d, 32), d);
        }
    }
}
