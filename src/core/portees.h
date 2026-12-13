/* Table des portées (générée sur PC par outils/table_portees.c) et coups. */
#ifndef PORTEES_H
#define PORTEES_H

#include "physique.h"

#define NB_VITESSES   56
#define VITESSE_MIN   FX(0.5)
#define VITESSE_PAS   FX(0.25)      /* 0,5 à 14,25 m/s */
#define PORTEE_CHUTE  0
#define PORTEE_ARRET  1
#define PORTEE_RETRO  2             /* arrêt, lancer avec rétro */
#define NB_MODES      3

/* PORTEES[terrain][lancer][mode][i] en cm, pour la vitesse VITESSE_MIN + i * VITESSE_PAS. */
extern const int16_t PORTEES[NB_TERRAINS][NB_LANCERS][NB_MODES][NB_VITESSES];

/* Vitesse de sortie qui donne la portée voulue (en m). Bornée à la table. */
fx vitesse_pour_portee(int terrain, int lancer, int mode, fx distance);

/* Distance du premier contact avec le sol (la « donnée ») d'un coup qui doit s'arrêter
   (mode PORTEE_ARRET ou PORTEE_RETRO) à la distance voulue. */
fx chute_pour_portee(int terrain, int lancer, int mode, fx distance);

int terrain_index(const Terrain *t);

/* Inverse de vitesse_pour_portee : portée (m) obtenue avec la vitesse v, lue dans la table. */
fx portee_pour_vitesse(int terrain, int lancer, int mode, fx v);

/* Un coup : ce qu'on vise, et comment. */
typedef struct {
    uint8_t lancer;     /* TypeLancer */
    uint8_t mode;       /* PORTEE_ARRET ou PORTEE_RETRO (pointer), PORTEE_CHUTE (tir au fer) */
    int8_t  cible_obj;  /* objet visé par un tir, -1 sinon */
    fx cible_x, cible_y;
    fx effet;
} Coup;

/* Lance l'objet i selon le coup. puissance : 1,0 = vitesse exacte pour la cible ;
 * ecart : déviation latérale relative (0,02 = 2 cm par mètre). */
void coup_jouer(Monde *m, int i, fx x0, fx y0, const Coup *c, fx puissance, fx ecart);

#endif
