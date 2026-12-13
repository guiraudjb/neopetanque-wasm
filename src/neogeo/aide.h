#ifndef AIDE_H
#define AIDE_H

#include <ngdevkit/types.h>

/* Écran « COMMENT JOUER ».
   interruptible : A, B ou START l'arrête (renvoie 1).
   interactif    : 1 depuis le menu principal (navigation gauche/droite entre les 6 fiches, B retour). */
int aide_jouer(u8 interruptible, u8 interactif);

#endif
