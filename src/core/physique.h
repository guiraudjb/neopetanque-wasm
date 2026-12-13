/* Physique de la pétanque : vol, rebonds, roulement, collisions, sorties.
 * Repère : x latéral (0 = axe du terrain), y longitudinal (0 = ligne de
 * fond côté départ), z hauteur. Tout en mètres, Q16.16. */
#ifndef PHYSIQUE_H
#define PHYSIQUE_H

#include "fixe.h"

#define MAX_OBJ        13           /* but + 2 équipes x 6 boules */
#define SOUS_PAS       4            /* sous-pas par image (60 Hz) */
#define DT             FX(1.0 / 240.0)
#define GRAVITE        FX(9.81)

#define RAYON_BOULE    FX(0.0375)   /* art. 2 : diamètre 70,5 à 80 mm */
#define RAYON_BUT      FX(0.015)    /* art. 3 : 30 mm */
#define MASSE_BOULE    700          /* grammes */
#define MASSE_BUT      18
#define RESTITUTION    FX(0.85)     /* choc acier/acier */
#define RESTIT_BUT     FX(0.70)     /* choc boule/bois */
#define K_RETRO        FX(0.40)     /* rétro : part de vitesse horizontale gardée en plus au 1er impact */
#define E_RETRO        FX(0.50)     /* rétro : rebond amorti en plus */

typedef enum { OBJ_BOULE, OBJ_BUT } TypeObjet;

typedef enum {
    ETAT_EN_MAIN = 0,   /* pas encore lancé */
    ETAT_VOL,
    ETAT_ROULE,
    ETAT_ARRET,
    ETAT_NULLE          /* sorti du terrain (art. 9 et 18) */
} EtatObjet;

typedef enum {
    LANCER_ROULETTE = 0,
    LANCER_DEMI_PORTEE,
    LANCER_PLOMBEE,
    LANCER_RAFLE,       /* tir au sol devant la boule */
    LANCER_FER,         /* tir en l'air, boule touchée directement */
    NB_LANCERS
} TypeLancer;

typedef struct {
    fx cos_angle, sin_angle; /* angle de sortie au-dessus de l'horizontale */
    fx k_impact;             /* part de vitesse horizontale gardée au 1er impact */
    fx e_rebond;             /* restitution verticale au sol */
    const char *nom;
} ParamLancer;

typedef struct {
    fx mu;              /* frottement de roulement (décélération = mu * g) */
    fx visqueux;        /* freinage proportionnel à la vitesse, en 1/s */
    fx bruit;           /* déviation aléatoire au roulement (gravier) */
    fx e_sol;           /* multiplicateur du rebond selon le sol */
    const char *nom;
} Terrain;

typedef struct {
    fx x, y, z;
    fx vx, vy, vz;
    fx effet;           /* accélération latérale (m/s^2), signe = côté */
    fx rayon;
    int16_t masse;
    uint8_t type;       /* TypeObjet */
    uint8_t etat;       /* EtatObjet */
    int8_t  equipe;     /* -1 pour le but */
    uint8_t rebonds;
    uint8_t lancer;     /* TypeLancer */
    uint8_t touche;     /* a heurté un autre objet pendant ce lancer */
    uint8_t retro;      /* lancé avec rétro (effet arrière) : la boule mord au 1er impact */
} Objet;

typedef struct {
    Objet obj[MAX_OBJ];
    uint8_t n;
    fx demi_largeur;    /* 2 m pour 4 m de large (art. 5) */
    fx longueur;        /* 15 m */
    const Terrain *terrain;
    uint32_t alea;
} Monde;

extern const ParamLancer PARAM_LANCERS[NB_LANCERS];
extern const Terrain TERRAINS[];
enum { TERRAIN_TERRE = 0, TERRAIN_GRAVIER, TERRAIN_SABLE, NB_TERRAINS };

#define HAUTEUR_LACHER FX(0.6)

void monde_init(Monde *m, const Terrain *t, uint32_t graine);
int  monde_ajouter(Monde *m, TypeObjet type, int8_t equipe);

/* Lance l'objet i depuis (x0, y0) dans la direction (dx, dy), qui doit être
 * normée en Q16, avec la vitesse v (m/s). Sans rétro : mettre obj[i].retro à 1 après
 * l'appel pour un lancer avec rétro. */
void physique_lancer(Monde *m, int i, fx x0, fx y0, fx dx, fx dy, fx v,
                     TypeLancer lancer, fx effet);

/* Avance d'une image (1/60 s). Renvoie 1 tant qu'un objet bouge. */
int  physique_image(Monde *m);

/* Simule jusqu'à l'arrêt complet (max_images = garde-fou). */
int  physique_jusqu_arret(Monde *m, int max_images);

int  objet_en_jeu(const Objet *o);   /* lancé, pas nul */

#endif
