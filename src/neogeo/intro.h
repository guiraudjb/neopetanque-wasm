#ifndef INTRO_H
#define INTRO_H
#include <ngdevkit/types.h>
/* Gros plans animés façon jeux de combat Neo Geo (bande de couleur, personnage qui arrive,
   expression). Fanny fait un clin d'œil ; les adversaires ont chacun la leur. */
void intro_fanny(void);
/* perso : FANNY, MARIUS, KADER, LUCIEN (jeu.h). l1, l2 : deux lignes de texte sous la bande
   (0 : le nom du personnage seul). Renvoie 1 si A ou START l'a abrégée. */
int intro_perso(u8 perso, const char *l1, const char *l2);
/* Panneau « NOUVEAU CHALLENGER ! » : le joueur 2 entre en cours de partie. */
void intro_challenger(void);
#endif
