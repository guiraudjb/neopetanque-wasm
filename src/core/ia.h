/* IA : choisit un coup puis l'erreur de puissance et de direction selon son niveau. */
#ifndef IA_H
#define IA_H

#include "regles.h"
#include "portees.h"

#define IA_NIVEAUX 4

typedef struct {
    Coup coup;
    fx puissance;   /* 1,0 = parfait */
    fx ecart;       /* déviation latérale relative */
} DecisionIA;

/* Lancer du but (6 à 10 m) ou d'une boule pour l'équipe e. niveau : 0 à 3. */
void ia_but(const Mene *mn, int niveau, uint32_t *alea, DecisionIA *d);
void ia_boule(const Mene *mn, int e, int niveau, uint32_t *alea, DecisionIA *d);

/* Point de départ du lancer : devant le cercle, dans le sens du jeu. */
void depart_lancer(const Mene *mn, fx *x0, fx *y0);

#endif
