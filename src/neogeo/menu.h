/* Refonte des menus : Menu Principal, Partie Libre contextuelle, Épreuves Bonus,
   Classement & Personnages, et Options à onglets (AES et MVS). */
#ifndef MENU_H
#define MENU_H

#include <ngdevkit/types.h>
#include "jeu.h"

typedef enum {
    MENU_RETOUR_TITRE = 0,
    MENU_HISTOIRE,
    MENU_PARTIE_LIBRE,
    MENU_EPREUVE_BONUS
} MenuAction;

/* Menu Principal AES (6 entrées) : gère la navigation vers tous les écrans secondaires
   et renvoie l'action de jeu choisie (ou MENU_RETOUR_TITRE sur B). */
MenuAction menu_principal_aes(OptionsJeu *opt, uint32_t *graine_out);

/* Configuration d'une Partie Libre (AES ou MVS).
   mvs_2j : 1 si 2 joueurs ont payé sur MVS (verrouille MODE_2J, masque NIVEAU CPU).
   manette_j2 : 1 si seul J2 pilote le menu.
   Renvoie 1 pour lancer, 0 si retour (B). */
int menu_partie_libre(OptionsJeu *opt, u8 arcade, u8 mvs_2j, u8 manette_j2, uint32_t *graine_out);

/* Sélection directe d'une Épreuve Bonus + terrain.
   Renvoie 1 pour lancer, 0 si retour (B). */
int menu_epreuves(OptionsJeu *opt, u8 arcade, u8 manette_j2, uint32_t *graine_out);

/* Écran secondaire « Classement & Joueurs » (2 onglets : TOP 10 | PERSONNAGES). */
void menu_classement_joueurs(void);

/* Écran secondaire « Options » (4 onglets : AUDIO | GAMEPLAY | AFFICHAGE | DONNEES). */
void menu_options(void);

#endif
