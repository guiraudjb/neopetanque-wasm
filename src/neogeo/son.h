#ifndef SON_H
#define SON_H
/* Bruitages : commandes envoyées au pilote Z80 nullsound (voir outils/sons/preparer.py). */
#include "sons.h"

void son_init(void);
void son_jouer(unsigned char commande);

#endif
