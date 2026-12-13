/* Caméra pseudo-3D : placée derrière le cercle, regard dans le sens du jeu.
 * Projection en perspective vers l'écran 320x224 et calcul de la réduction des sprites. */
#ifndef CAMERA_H
#define CAMERA_H

#include <ngdevkit/types.h>
#include "physique.h"

#define ECRAN_L   320
#define ECRAN_H   224
#define HORIZON   96
#define FOCALE    260          /* pixels pour 1 m vu à 1 m */

typedef struct {
    fx x, y;                   /* position au sol */
    fx h;                      /* hauteur de l'œil */
    int8_t sens;               /* +1 : regarde vers y croissant */
    fx cible_y;                /* position visée (suivi en douceur) */
} Camera;

void camera_placer(Camera *c, fx cercle_x, fx cercle_y, int8_t sens);
void camera_suivre(Camera *c, fx y_objet);          /* suit un objet qui s'éloigne */
void camera_viser(Camera *c, fx y);                 /* se place pour regarder autour de y */
void camera_animer(Camera *c);                      /* une image de mouvement */

/* Projette (x, y, z). Renvoie la profondeur (> 0) ou 0 si hors champ. */
fx camera_projeter(const Camera *c, fx x, fx y, fx z, s16 *sx, s16 *sy);

/* Réduction (0-255) pour qu'un objet de « taille » m, dont le sprite fait
 * « pixels » pixels, paraisse à la bonne échelle à la profondeur d. */
u8 camera_zoom(fx taille, fx d, u16 pixels);

#endif
