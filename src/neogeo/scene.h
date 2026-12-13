/* Liste d'affichage : les objets du monde sont triés du plus loin au plus proche
 * puis rangés dans les sprites matériels (les numéros élevés passent devant). */
#ifndef SCENE_H
#define SCENE_H

#include <ngdevkit/types.h>
#include "physique.h"
#include "camera.h"

#define HW_DECOR   1           /* 20 sprites : décor de fond */
#define HW_FOND_ANIM 21        /* 16 sprites : passants et oiseaux dans le décor (ambiance.c) */
#define HW_SOL     37          /* 20 sprites : sol en perspective (défile avec la caméra) */
#define HW_ABORDS  57          /* 20 sprites : abords, du bout du terrain à l'horizon */
#define HW_POUTRE  77          /* 20 sprites : poutre en bois au bout du terrain */
#define HW_BORDS   97          /* 64 sprites : planches de bordure sur les côtés */
#define HW_MONDE   161         /* objets du monde, triés */
#define SCENE_MIROIR 0x8000    /* à ajouter au numéro de sprite : dessiné retourné */
#define HW_HUD     320         /* IHM en sprites (jauge, carte), au-dessus de tout */
#define HW_MAX     381

void scene_decor(int terrain);
void scene_cacher_decor(void);
/* Sol, bordures et bout du terrain vus de la caméra (une fois par image, pendant la partie). */
void scene_terrain(const Camera *c, fx demi_largeur, fx longueur);

void scene_debut(void);
/* Objet ancré en bas au centre (x, y), à la profondeur d (plus grand = plus loin). */
void scene_ajouter(u16 def, s16 x, s16 y, u8 zoom, fx d);
void scene_afficher(void);
void scene_vider(void);

#endif
