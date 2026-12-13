/* Sprites matériels Neo Geo : placement, réduction, palettes.
 * Un SpriteDef de largeur L tuiles occupe L sprites matériels chaînés (sticky). */
#ifndef VIDEO_H
#define VIDEO_H

#include <ngdevkit/types.h>
#include "sprites.h"

#define PAL_SPRITES_BASE  16     /* palettes 0-15 : calque fixe */
#define ZOOM_PLEIN        255
#define HW_SPRITES 384          /* sprites matériels (381 utilisables) */

void video_charger_palettes(void);

/* Affiche le sprite def à partir du sprite matériel hw, coin haut gauche en (x, y)
 * pixels écran. zoom : 0-255, 255 = taille réelle. Renvoie le prochain hw libre. */
u16 video_sprite(u16 hw, u16 def, s16 x, s16 y, u8 zoom);

/* Comme video_sprite, avec une réduction horizontale (hz : 0-15, 15 = pleine largeur)
 * indépendante de la réduction verticale (zoom). */
/* Miroir horizontal des sprites dessinés ensuite (personnage qui marche vers la gauche). */
void video_miroir(u8 oui);

u16 video_sprite_hv(u16 hw, u16 def, s16 x, s16 y, u8 hz, u8 zoom);

/* Comme video_sprite, mais (x, y) désigne le point d'ancrage bas-centre. */
u16 video_sprite_ancre(u16 hw, u16 def, s16 x, s16 y, u8 zoom);

/* Masque les sprites matériels [hw, fin[. */
void video_masquer(u16 hw, u16 fin);

#endif
