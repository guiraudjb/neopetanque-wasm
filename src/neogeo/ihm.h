/* IHM façon Neo Turf Masters : score et messages sur le calque fixe, jauge et
 * carte du terrain (vue de dessus) en sprites. */
#ifndef IHM_H
#define IHM_H

#include <ngdevkit/types.h>
#include "regles.h"

#define PAL_BLANC  0
#define PAL_BLEU   1
#define PAL_ROUGE  2
#define PAL_JAUNE  3

void ihm_init(void);
void ihm_effacer(void);
void ihm_ligne(u8 y, u8 pal, const char *texte);          /* efface puis écrit, x = 1 */
void ihm_texte(u8 x, u8 y, u8 pal, const char *texte);
void ihm_centre(u8 y, u8 pal, const char *texte);
void ihm_effacer_ligne(u8 y);
char *ihm_entier(char *dst, int32_t v, u8 chiffres);       /* renvoie la fin */
char *ihm_metres(char *dst, fx v);                         /* « 1.23 M » */

void ihm_score(const Partie *p, const Mene *mn, const char *nom0, const char *nom1);
void ihm_bandeau(u8 pal, const char *texte);
void ihm_bandeau_effacer(void);

/* Jauge : valeur de -0,15 à 1,0 ; repère « parfait » à 0,8 (dessiné dans le sprite). */
void ihm_jauge(fx valeur);
void ihm_jauge_cacher(void);

/* Carte du terrain : objets en jeu, viseur, cercle. sens = sens du jeu. */
/* chute : montrer aussi la donnée (cx, cy), point où la boule touchera le sol. */
void ihm_carte(const Mene *mn, int viseur, fx vx, fx vy, int chute, fx cx, fx cy);
void ihm_carte_cacher(void);                /* cache aussi la lunette */
/* Lunette de visée grossie autour du point visé (wx, wy). extra : objet de plus à montrer
   (SPR_xxx, 0 : aucun) en (ex, ey), au zoom ezoom, taille à l'écran etaille px. */
void ihm_lunette(const Mene *mn, fx wx, fx wy, u16 extra, fx ex, fx ey, u8 ezoom, s16 etaille);
void ihm_lunette_cacher(void);

/* Arcade : « CREDIT n » en bas à droite, « INSERT COIN » clignotant tant qu'il n'y a pas
   de crédit. À appeler à chaque image (ne réécrit qu'aux changements de phase). */
void ihm_credits(u32 image, u8 insert);   /* insert : 0 si l'écran affiche déjà INSERT COIN */

void ihm_icone_lancer(int lancer);
void ihm_icone_cacher(void);

#endif
