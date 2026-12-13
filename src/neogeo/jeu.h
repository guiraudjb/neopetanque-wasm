/* Déroulement d'une partie : mènes, lancer du but, visée, jauge, vol, comptage. */
#ifndef JEU_H
#define JEU_H

#include <ngdevkit/types.h>
#include "regles.h"

/* MODE_HISTOIRE : Fanny (équipe 0, joueur humain) affronte un adversaire choisi (adversaire). */
/* MODE_BONUS : épreuve bonus entre deux adversaires (Fanny seule, 5 boules, epreuve). */
typedef enum { MODE_1J = 0, MODE_2J, MODE_HISTOIRE, NB_MODES, MODE_DEMO = NB_MODES, MODE_BONUS } ModeJeu;
enum { EPREUVE_PRECISION = 0, EPREUVE_SOUCHE, EPREUVE_OEUF, NB_EPREUVES };
#define BOULES_EPREUVE 5
/* Points bonus du joueur (mode histoire) : beaux coups en match, réussites en épreuve. */
#define BONUS_TIR      150      /* tir réussi qui prend le point */
#define BONUS_CARREAU  300
#define BONUS_BIBERON  300      /* la boule pointée touche le cochonnet et prend le point */
#define BONUS_PARFAIT  200      /* à 3 cm au plus du cochonnet, et prend le point */
#define BONUS_DEVANT   150      /* devant de boule qui prend le point */
enum { FANNY = 0, MARIUS, KADER, LUCIEN, NB_PERSOS };
/* Résultat d'une partie (jeu_resultat) : équipe gagnante 0 ou 1, ou : */
#define RES_INTERROMPUE (-1)    /* A ou START pendant la démo */
#define RES_DEFI        (-2)    /* le joueur 2 a appuyé sur START : nouveau challenger */
#define RES_QUITTER     (-3)    /* le joueur a quitté depuis le menu Pause */

typedef struct {
    u8 mode;            /* ModeJeu */
    u8 formation;       /* Formation */
    u8 terrain;
    u8 niveau;          /* IA : 0 à 3 */
    uint32_t graine;
    u8 arcade;          /* 1 : BIOS en mode MVS (crédits), fin de partie : retour au BIOS */
    u8 manette_j2;      /* 1 : les Bleus jouent avec la manette 2 (seul le joueur 2 a payé) */
    u8 distribution;    /* composition des équipes (0 à 3), voir DISTRIBUTIONS dans jeu.c */
    u8 menes_max;       /* 0 : partie complète ; sinon la partie s'arrête après ce nombre de mènes (démo) */
    u8 aux_points;      /* avec menes_max : après ces mènes, l'équipe qui mène gagne (égalité : mène décisive) */
    u8 vif;             /* arcade : temps morts raccourcis, chrono de 12 s */
    u8 adversaire;      /* MODE_HISTOIRE : personnage de l'équipe 1 (tête-à-tête) */
    u8 jauge;           /* vitesse de la jauge : images pour la remplir (90 = 1,5 s) */
    u8 challenger;      /* MODE_2J après un défi : 1 + personnage du joueur 2 (0 : équipes selon distribution) */
    u8 epreuve;         /* MODE_BONUS : EPREUVE_PRECISION, EPREUVE_SOUCHE ou EPREUVE_OEUF */
    u8 cible;           /* score cible (0 : POINTS_PARTIE = 13 ; sinon 11 ou 13) */
    u8 sans_chrono;     /* 1 : pas de chronomètre de coup (AES uniquement) */
    u8 demo_auto;       /* 1 : démo automatique (y compris en MODE_BONUS) */
    u8 coups_max;       /* 0 : illimité ; sinon arrête la démo après ce nombre de coups */
} OptionsJeu;

void jeu_demarrer(const OptionsJeu *o);

/* Une image de jeu. Renvoie 1 quand la partie est finie et que le joueur a validé. */
int jeu_image(void);

/* 1 si la dernière partie a été interrompue (A pendant la démo). */
int jeu_interrompu(void);
/* Équipe gagnante de la dernière partie, ou RES_INTERROMPUE, RES_DEFI. */
int jeu_resultat(void);
/* Le joueur 2 arrive en cours de partie à un joueur : la partie s'arrête (RES_DEFI). */
void jeu_defi(void);
/* 1 si une partie à un joueur est en cours (un challenger peut arriver). */
int jeu_defi_possible(void);
/* Points bonus gagnés par l'équipe 0 (joueur humain) pendant la dernière partie ou épreuve. */
u16 jeu_bonus(void);
/* Score final de l'équipe e (points de pétanque) de la dernière partie. */
u8 jeu_points(int e);

#endif
