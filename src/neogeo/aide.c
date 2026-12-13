/* « COMMENT JOUER » : écran d'explication façon Neo Geo, entre le titre et la démo.
   Un stick et les boutons A B C D dessinés : celui qu'on « presse » s'allume, et la commande est
   montrée à côté, avec les vrais éléments de l'IHM (carte et viseur, icône du lancer, jauge),
   puis les deux gestes (pointer, tirer). Six étapes de 6 s. */
#include <ngdevkit/neogeo.h>
#include <ngdevkit/bios-ram.h>
#include "horloge.h"
#include "video.h"
#include "son.h"
#include "scene.h"
#include "ihm.h"
#include "aide.h"

#define HW_AIDE      HW_MONDE           /* stick, 4 boutons, carte, points, viseur, joueur */
#define HW_AIDE_FIN  (HW_MONDE + 40)
#define ETAPE        360                /* images par étape en mode interactif (6 s) */
#define ETAPE_ATTRACT 150               /* images par étape en attract mode (2,5 s -> 15 s au total) */
#define NB_ETAPES    6
#define STICK_X      40
#define BOUTON_X     92                 /* le bouton k est en BOUTON_X + 32 k ; sa lettre en colonne 13 + 4 k */
#define MANETTE_Y    96
#define CARTE_X      280
#define CARTE_Y      44

enum { B_A, B_B, B_C, B_D };

static const char *const LANCERS[] = { "ROULETTE   ", "DEMI-PORTEE", "PLOMBEE    ", "RAFLE      ", "AU FER     " };
static const char *const EFFETS[] = { "SANS EFFET  ", "EFFET GAUCHE", "EFFET DROITE", "RETRO       " };

/* Points de la carte : le but, une boule rouge, une boule bleue (position dans le sprite carte). */
static const s16 CIBLES[3][2] = { { 14, 26 }, { 19, 33 }, { 9, 45 } };

static void textes(const char *l1, const char *l2, const char *l3)
{
    u8 y;
    for (y = 5; y <= 9; y++) ihm_effacer_ligne(y);
    ihm_texte(2, 5, PAL_JAUNE, l1);
    if (l2) ihm_texte(2, 7, PAL_BLANC, l2);
    if (l3) ihm_texte(2, 8, PAL_BLANC, l3);
}

/* Dessine le stick (direction : 0 centre, 1 haut, 2 bas, 3 gauche, 4 droite) et les boutons
   (bit k de presses : le bouton k est enfoncé). */
static u16 manette(u16 hw, u8 direction, u8 presses)
{
    u8 k;
    hw = video_sprite(hw, SPR_STICK_CENTRE + direction, STICK_X, MANETTE_Y, ZOOM_PLEIN);
    for (k = 0; k < 4; k++)
        hw = video_sprite(hw, SPR_BOUTON_A + 2 * k + ((presses >> k) & 1), (s16)(BOUTON_X + 32 * k), MANETTE_Y,
                          ZOOM_PLEIN);
    return hw;
}

static u16 carte(u16 hw, s16 vx, s16 vy)
{
    hw = video_sprite(hw, SPR_CARTE, CARTE_X, CARTE_Y, ZOOM_PLEIN);
    hw = video_sprite(hw, SPR_POINT_BUT, CARTE_X + CIBLES[0][0] - 8, CARTE_Y + CIBLES[0][1] - 8, ZOOM_PLEIN);
    hw = video_sprite(hw, SPR_POINT_ROUGE, CARTE_X + CIBLES[1][0] - 8, CARTE_Y + CIBLES[1][1] - 8, ZOOM_PLEIN);
    hw = video_sprite(hw, SPR_POINT_BLEU, CARTE_X + CIBLES[2][0] - 8, CARTE_Y + CIBLES[2][1] - 8, ZOOM_PLEIN);
    return video_sprite(hw, SPR_VISEUR, CARTE_X + vx - 8, CARTE_Y + vy - 8, ZOOM_PLEIN);
}

/* Un appui « montré » : vrai pendant les 12 premières images de chaque période. */
static u8 presse(u16 t, u16 periode, u16 decalage)
{
    return t >= decalage && (u16)(t - decalage) % periode < 12;
}

static void debut_etape(u8 e, u8 interactif)
{
    ihm_jauge_cacher();
    ihm_icone_cacher();
    ihm_bandeau_effacer();
    ihm_effacer_ligne(18);
    ihm_effacer_ligne(19);
    ihm_effacer_ligne(23);
    if (interactif) {
        char p[8];
        p[0] = (char)('1' + e);
        p[1] = ' '; p[2] = '/'; p[3] = ' ';
        p[4] = (char)('0' + NB_ETAPES);
        p[5] = 0;
        ihm_texte(32, 3, PAL_BLANC, p);
    }
    switch (e) {
    case 0: textes("STICK : DEPLACER LE VISEUR", "CROIX AU SOL, CARTE ET LUNETTE", "LA MAIN SE CALME A L'ARRET"); break;
    case 1: textes("D : VISER UNE AUTRE CIBLE", "LE VISEUR SAUTE SUR LE BUT", "PUIS SUR CHAQUE BOULE EN JEU"); break;
    case 2: textes("B : CHOISIR LE LANCER", "POINTER : ROULETTE, DEMI-PORTEE", "PLOMBEE  TIRER : RAFLE, AU FER"); break;
    case 3: textes("C : DONNER UN EFFET", "A GAUCHE, A DROITE, OU RETRO :", "LA BOULE FREINE EN TOMBANT"); break;
    case 4: textes("A : JAUGE  A : LANCER  B : ANNULER", "ALIGNER L'ANNEAU JAUNE SUR LE BLEU", "CADRE BLANC : BONNE PUISSANCE"); break;
    default: textes("POINTER : PRES DU BUT", "TIRER : CHASSER LA BOULE ADVERSE", "LA PLUS PROCHE DU BUT MARQUE"); break;
    }
}

int aide_jouer(u8 interruptible, u8 interactif)
{
    u16 t = 0, hw;
    u8 e = 0xff, etape = 0, direction, presses, k;
    s16 vx = 14, vy = 80;
    fx jauge = 0;
    u8 jauge_monte = 0;
    u16 appui2 = 0xffff;                /* image du second appui sur A */
    int fini = 0;

    ihm_effacer();
    scene_vider();
    scene_decor(0);
    ihm_centre(3, PAL_JAUNE, "COMMENT JOUER");
    ihm_texte(13, 16, PAL_BLANC, "A");
    ihm_texte(17, 16, PAL_BLANC, "B");
    ihm_texte(21, 16, PAL_BLANC, "C");
    ihm_texte(25, 16, PAL_BLANC, "D");
    if (interactif)
        ihm_centre(26, PAL_BLEU, "GAUCHE DROITE:PAGE   B:RETOUR");
    attendre_image();

    for (;;) {
        u16 duree_etape = interactif ? ETAPE : ETAPE_ATTRACT;
        u16 u;
        if (!interactif) {
            etape = (u8)(t / duree_etape);
            u = (u16)(t % duree_etape);
            if (etape >= NB_ETAPES) break;
        } else {
            u8 c = (u8)(bios_p1change | bios_p2change);
            if (c & CNT_LEFT)  { etape = etape == 0 ? (u8)(NB_ETAPES - 1) : (u8)(etape - 1); t = 0; son_jouer(SND_BIP); }
            if (c & CNT_RIGHT) { etape = (u8)((etape + 1) % NB_ETAPES); t = 0; son_jouer(SND_BIP); }
            if ((c & CNT_B) || (bios_statchange & (CNT_START1 | CNT_START2))) {
                son_jouer(SND_BIP);
                fini = 1;
                break;
            }
            u = (u16)(t % ETAPE);
        }
        if (etape != e) {
            e = etape;
            vx = 14; vy = 80;
            jauge = 0; jauge_monte = 0; appui2 = 0xffff;
            debut_etape(e, interactif);
        }
        direction = 0;
        presses = 0;
        hw = HW_AIDE;
        switch (e) {
        case 0:                         /* le stick pousse le viseur : haut, droite, bas, gauche */
            k = (u8)((u / 45) % 4);
            if (u % 45 < 35) {
                direction = (u8[]){ 1, 4, 2, 3 }[k];
                if (direction == 1 && vy > 20) vy--;
                if (direction == 2 && vy < 84) vy++;
                if (direction == 3 && vx > 4) vx--;
                if (direction == 4 && vx < 24) vx++;
            }
            hw = carte(hw, vx, vy);
            break;
        case 1:                         /* D : le viseur saute de cible en cible */
            if (presse(u, 60, 20)) presses = 1 << B_D;
            if (u >= 20 && (u - 20) % 60 == 0) son_jouer(SND_BIP);
            k = u < 20 ? 0xff : (u8)(((u - 20) / 60) % 3);
            if (k != 0xff) { vx = CIBLES[k][0]; vy = CIBLES[k][1]; }
            hw = carte(hw, vx, vy);
            break;
        case 2:                         /* B : le lancer change */
            if (presse(u, 72, 20)) presses = 1 << B_B;
            if (u >= 20 && (u - 20) % 72 == 0) son_jouer(SND_BIP);
            k = u < 20 ? 0 : (u8)(((u - 20) / 72 + 1) % 5);
            ihm_icone_lancer(k);
            if (u % 72 == 21 || u == 0) ihm_texte(7, 23, PAL_BLANC, LANCERS[k]);
            break;
        case 3:                         /* C : l'effet change */
            if (presse(u, 72, 20)) presses = 1 << B_C;
            if (u >= 20 && (u - 20) % 72 == 0) son_jouer(SND_BIP);
            k = u < 20 ? 0 : (u8)(((u - 20) / 72 + 1) % 4);
            ihm_icone_lancer(1);
            if (u % 72 == 21 || u == 0) { ihm_texte(7, 23, PAL_BLANC, LANCERS[1]); ihm_texte(20, 23, PAL_BLANC, EFFETS[k]); }
            break;
        case 4: {                       /* A, la jauge monte ; A dans le cadre : bonne puissance */
            u16 periode = interactif ? 180 : ETAPE_ATTRACT;
            u16 v = (u16)(u % periode);
            if (v == 0) { ihm_effacer_ligne(23); jauge = 0; jauge_monte = 0; appui2 = 0xffff; ihm_jauge_cacher(); ihm_bandeau_effacer(); }
            if (v >= 15 && v < 27) presses = 1 << B_A;
            if (v == 15) { jauge_monte = 1; son_jouer(SND_BIP); }
            if (jauge_monte) {
                jauge += FX(1.0 / 60);
                ihm_jauge(jauge);
                if (jauge >= FX(0.8)) {          /* second appui juste dans le cadre */
                    jauge_monte = 0;
                    appui2 = v;
                    ihm_bandeau(PAL_JAUNE, "BONNE PUISSANCE");
                    son_jouer(SND_VALIDE);
                }
            }
            if (appui2 != 0xffff && v - appui2 < 12) presses = 1 << B_A;
            break;
        }
        default: {                      /* pointer puis tirer : Marius montre les deux gestes */
            u16 demi = (u16)(duree_etape / 2);
            u16 v = (u16)(u % demi);
            u8 tir = u >= demi, img = (u8)(v < 12 ? 0 : v < 57 ? (v - 12) / 5 : 8);
            if (v == 0) ihm_texte(25, 23, PAL_BLANC, tir ? "TIRER  " : "POINTER");
            hw = video_sprite_ancre(hw, (u16)((tir ? SPR_MARIUS_TIR_1 : SPR_MARIUS_POINTE_1) + img), 256, 216,
                                    ZOOM_PLEIN);
            break;
        }
        }
        hw = manette(hw, direction, presses);
        video_masquer(hw, HW_AIDE_FIN);
        if (!interactif && interruptible &&
            (((bios_p1change | bios_p2change) & (CNT_A | CNT_B)) || (bios_statchange & (CNT_START1 | CNT_START2)))) {
            fini = 1;
            break;
        }
        attendre_image();
        t++;
    }
    video_masquer(HW_AIDE, HW_AIDE_FIN);
    ihm_jauge_cacher();
    ihm_icone_cacher();
    ihm_effacer();
    return fini;
}
