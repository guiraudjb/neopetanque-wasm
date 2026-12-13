/* Vie autour du terrain : passants et oiseaux dans le décor, animaux au bord du terrain. */
#ifndef AMBIANCE_H
#define AMBIANCE_H

#include <ngdevkit/types.h>
#include "physique.h"
#include "camera.h"

/* terrain : 0 village, 1 parc, 2 plage. */
void ambiance_init(int terrain, u32 graine);
void ambiance_bord_init(void);
/* Passants et oiseaux du décor (à chaque image). */
void ambiance_fond(void);
/* Animaux au bord du terrain, ajoutés à la scène (à chaque image, avant scene_afficher). */
void ambiance_bord(const Camera *c, const Monde *m);

#endif
