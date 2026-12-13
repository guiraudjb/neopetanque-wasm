#ifndef HORLOGE_H
#define HORLOGE_H
/* Synchronisation sur le retour de trame, avec un compteur d'images (60 par seconde).
   Remplace ng_wait_vblank de ngdevkit, dont le gestionnaire ne compte pas les images. */
#include <ngdevkit/types.h>

extern volatile u32 images;     /* trames écoulées depuis le démarrage */

void attendre_image(void);

#endif
