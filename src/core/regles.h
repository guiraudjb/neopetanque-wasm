/* Règles FIPJP : ordre de jeu, comptage, but nul, égalité.
 * Voir docs/reglement/regles-implementees.md. */
#ifndef REGLES_H
#define REGLES_H

#include "physique.h"

typedef enum { FORMATION_TAT = 0, FORMATION_DOUBLETTE, FORMATION_TRIPLETTE } Formation;

#define AUCUNE_EQUIPE  (-1)
#define EGALITE        (2)

#define RAYON_CERCLE   FX(0.25)     /* cercle de 50 cm (art. 6) */
#define BUT_MIN        FX(6.0)      /* art. 7 */
#define BUT_MAX        FX(10.0)
#define MARGE_BUT      FX(1.0)      /* à 1 m des limites (art. 7.3) */
#define BUT_TROP_PRES  FX(3.0)      /* art. 9.3 */
#define BUT_TROP_LOIN  FX(20.0)

typedef struct {
    Monde monde;            /* obj[0] = but, puis les boules */
    uint8_t en_main[2];     /* boules restant à jouer par équipe */
    int8_t equipe_but;      /* équipe qui a lancé le but */
    int8_t derniere;        /* équipe qui a joué la dernière boule */
    uint8_t boules_jouees;
    int8_t point_avant;     /* équipe au point avant la dernière boule */
    fx cercle_x, cercle_y;
    int8_t sens;            /* +1 : on joue vers y croissant, -1 sinon */
} Mene;

typedef struct {
    Formation formation;
    uint8_t score[2];
    uint8_t cible;          /* 13 (ou 11, art. 5) */
    uint8_t num_mene;
    int8_t equipe_but;      /* équipe qui lancera le but à la prochaine mène */
    fx dernier_but_x, dernier_but_y;
} Partie;

typedef struct {
    int8_t equipe;          /* AUCUNE_EQUIPE si la mène est nulle */
    uint8_t points;
} ResultatMene;

uint8_t boules_par_equipe(Formation f);
uint8_t joueurs_par_equipe(Formation f);

/* Joueur de l'équipe e qui lance la prochaine boule (chacun son tour). */
uint8_t joueur_courant(const Mene *mn, Formation f, int e);

void partie_init(Partie *p, Formation f, uint8_t cible, int8_t equipe_tirage);

/* Prépare la mène : cercle placé selon le dernier but (art. 7). */
void mene_init(Mene *mn, const Partie *p, const Terrain *t, uint32_t graine);

/* Art. 7 : le but arrêté en (x, y) est-il réglementaire ? */
int but_valide(const Mene *mn, fx x, fx y);

/* Art. 9 : le but est-il nul en cours de mène ? */
int but_nul(const Mene *mn);

/* Équipe qui tient le point, AUCUNE_EQUIPE ou EGALITE. */
int equipe_au_point(const Mene *mn);

/* Équipe qui doit jouer (art. 15 et 28), ou AUCUNE_EQUIPE si la mène est finie. */
int equipe_suivante(const Mene *mn);

/* Prend une boule en main pour l'équipe e. Renvoie l'indice de l'objet. */
int mene_prendre_boule(Mene *mn, int e);

/* Comptage de fin de mène (art. 13 et 28). */
ResultatMene compter_mene(const Mene *mn);

/* Met à jour le score. Renvoie l'équipe gagnante de la partie, ou AUCUNE_EQUIPE. */
int partie_appliquer(Partie *p, const Mene *mn, ResultatMene r);

/* Distance au but en Q16 (pour l'affichage). */
fx distance_au_but(const Mene *mn, int i);

#endif
