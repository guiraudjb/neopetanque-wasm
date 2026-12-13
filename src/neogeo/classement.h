/* Classement des meilleurs joueurs du mode histoire, avec leurs initiales.
   Gardé dans la RAM sauvegardée de la borne (MVS) ; sur console, jusqu'à l'extinction. */
#ifndef CLASSEMENT_H
#define CLASSEMENT_H
#include <ngdevkit/types.h>

#define NB_RANGS 10

/* Rang (0 à NB_RANGS - 1) qu'obtiendrait ce score, ou -1 s'il n'entre pas au classement. */
int classement_rang(u32 score);
/* Fin de partie : si le score entre au classement, le joueur saisit ses initiales
   (manette 2 si manette_j2), puis le classement s'affiche avec sa ligne en jaune. */
void classement_fin_partie(u32 score, u8 manette_j2);
/* Affiche le classement (surligne : rang à mettre en jaune, ou -1) pendant duree images.
   interruptible : A, B ou START l'abrège ; renvoie alors 1. */
int classement_afficher(u16 duree, int surligne, u8 interruptible);
/* Dessine uniquement les lignes du tableau à partir de la ligne y_debut (pour écran onglets). */
void classement_dessiner_lignes(u8 y_debut, int surligne);
/* Arrière-plan animé des highscores : place du village, passants et confettis qui flottent. */
void classement_fond_init(void);
void classement_fond_animer(u32 t, u16 hw_base);
/* Remet le classement à ses valeurs par défaut. */
void classement_reinitialiser(void);
#endif
