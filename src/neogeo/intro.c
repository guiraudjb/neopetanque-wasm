/* Gros plans animés façon jeux de combat Neo Geo des années 90 : sur fond noir, une bande à
   lignes de vitesse (couleur du personnage) traverse l'écran, le gros plan arrive par la droite
   avec un éclair blanc, son expression change (clin d'œil de Fanny, sourire en coin de Marius,
   regard de champion de Kader, éclat de rire de Lucien), son nom s'inscrit.
   - Au démarrage : Fanny (intro_fanny).
   - Mode histoire : chaque adversaire avant son match (intro_perso).
   - Joueur 2 en cours de partie : panneau « NOUVEAU CHALLENGER ! » (intro_challenger).
   Environ 4 s ; A ou START l'abrège. */
#include <ngdevkit/neogeo.h>
#include <ngdevkit/bios-ram.h>
#include "horloge.h"
#include "video.h"
#include "son.h"
#include "scene.h"
#include "ihm.h"
#include "jeu.h"
#include "prefs.h"
#include "intro.h"

#define HW_INTRO      HW_MONDE
#define HW_INTRO_FIN  (HW_MONDE + 40)
#define BANDE_Y       64                /* bande de 128 px de haut */
#define PERSO_X       124               /* gros plan 176 × 192 */
#define PERSO_Y       28
#define DUREE         250
#define FOND          MMAP_PALBANK1[4095]          /* couleur de fond */

static const u16 IMAGES[NB_PERSOS] = { SPR_INTRO_FANNY_1, SPR_INTRO_MARIUS_1, SPR_INTRO_KADER_1, SPR_INTRO_LUCIEN_1 };
static const u16 BANDES[NB_PERSOS] = { SPR_BANDE_INTRO, SPR_BANDE_INTRO_BLEU, SPR_BANDE_INTRO_VERT, SPR_BANDE_INTRO_JAUNE };
static const char *const NOMS_ESPACES[NB_PERSOS] = { "F A N N Y", "M A R I U S", "K A D E R", "L U C I E N" };
static const u8 PAL_NOM[NB_PERSOS] = { PAL_JAUNE, PAL_BLANC, PAL_JAUNE, PAL_ROUGE };

/* Images du gros plan (7). Fanny : 0 visage, 1-4 sourire, 5 l'œil se ferme, 6 clin d'œil, puis
   elle rouvre l'œil. Adversaires : l'expression monte de 0 à 6 et reste. */
static u16 image_perso(u8 perso, u16 t)
{
    if (perso != FANNY) {
        if (t < 70) return 0;
        if (t < 130) return (u16)(1 + (t - 70) / 10);   /* 1 à 6 */
        return 6;
    }
    if (t < 80) return 0;
    if (t < 120) return (u16)(1 + (t - 80) / 10);       /* 1 à 4 */
    if (t < 126) return 5;
    if (t < 175) return 6;
    if (t < 181) return 5;
    return 4;
}

static int interrompu(void)
{
    return (bios_p1change & CNT_A) || (bios_statchange & (CNT_START1 | CNT_START2));
}

int intro_perso(u8 perso, const char *l1, const char *l2)
{
    u16 t, hw, k;
    s16 bx, fx;
    int abrege = 0;
    ihm_effacer();
    scene_vider();
    scene_cacher_decor();
    video_masquer(HW_INTRO, HW_INTRO_FIN);
    FOND = 0x0000;
    son_jouer(SND_MUSIQUE_STOP);
    for (t = 0; t < DUREE; t++) {
        hw = HW_INTRO;
        /* Bande : arrive de la gauche en 16 images, puis ses lignes défilent. */
        bx = t < 16 ? (s16)(-336 + t * 21) : (s16)(-12 + (t * 3) % 12);
        for (k = 0; k < 22; k++)             /* x < -16 : la Neo Geo le replierait à droite */
            if (bx + k * 16 > -16) hw = video_sprite(hw, BANDES[perso], (s16)(bx + k * 16), BANDE_Y, ZOOM_PLEIN);
        /* Le personnage : de la droite à sa place entre les images 12 et 36, en ralentissant. */
        if (t < 12) fx = 330;
        else if (t < 36) { s16 r = (s16)(36 - t); fx = (s16)(PERSO_X + (r * r * (330 - PERSO_X)) / (24 * 24)); }
        else fx = PERSO_X;
        hw = video_sprite(hw, IMAGES[perso] + image_perso(perso, t), fx, PERSO_Y, ZOOM_PLEIN);
        /* Étincelle du clin d'œil de Fanny, au coin de l'œil fermé. */
        if (perso == FANNY && t >= 124 && t < 172) {
            u16 p = (u16)((t - 124) / 4) & 1;
            hw = video_sprite(hw, p ? SPR_ETINCELLE_2 : SPR_ETINCELLE_1, PERSO_X + 96, PERSO_Y + 68, ZOOM_PLEIN);
            hw = video_sprite(hw, p ? SPR_ETINCELLE_1 : SPR_ETINCELLE_2, PERSO_X + 108, PERSO_Y + 58, ZOOM_PLEIN);
        }
        video_masquer(hw, HW_INTRO_FIN);
        /* Éclair blanc à l'arrivée, puis le nom et le texte. */
        FOND = (!prefs_get()->reduire_flashs && t >= 36 && t < 40) ? 0x7fff : 0x0000;
        if (t == 36) son_jouer(SND_CHOC);
        if (t == 124) son_jouer(perso == FANNY ? SND_VALIDE : SND_APPLAUDISSEMENTS_COURTS);
        if (t == 60) ihm_texte(4, 24, PAL_NOM[perso], NOMS_ESPACES[perso]);
        if (t == 90 && l1) ihm_texte(2, 4, PAL_BLANC, l1);
        if (t == 100 && l2) ihm_texte(2, 6, PAL_JAUNE, l2);
        if (t > 30 && interrompu()) { abrege = 1; break; }   /* pas l'appui qui vient de lancer la partie */
        attendre_image();
    }
    FOND = 0x0000;
    video_masquer(HW_INTRO, HW_INTRO_FIN);
    ihm_effacer();
    return abrege;
}

void intro_fanny(void)
{
    intro_perso(FANNY, 0, 0);
}

/* « NOUVEAU CHALLENGER ! » : écran noir, éclairs blancs, le texte arrive par la droite sur une
   bande rouge, avec une sirène de bips. Environ 3 s, sans interruption possible. */
void intro_challenger(void)
{
    u16 t, hw, k;
    s16 tx;
    ihm_effacer();
    scene_vider();
    scene_cacher_decor();
    son_jouer(SND_MUSIQUE_STOP);
    for (t = 0; t < 180; t++) {
        hw = HW_INTRO;
        for (k = 0; k < 22; k++) {
            s16 x = (s16)(-12 + (t * 6) % 12 + k * 16);
            if (x > -16) hw = video_sprite(hw, SPR_BANDE_INTRO, x, BANDE_Y, ZOOM_PLEIN);
        }
        tx = t < 20 ? (s16)(330 - (t * (330 - 16)) / 20) : 16;
        hw = video_sprite(hw, SPR_CINE_TXT_CHALLENGER, tx, BANDE_Y + 40, ZOOM_PLEIN);
        video_masquer(hw, HW_INTRO_FIN);
        FOND = (!prefs_get()->reduire_flashs &&
                (t < 4 || (t >= 20 && t < 24) || (t / 8) % 6 == 0)) ? 0x7fff : 0x0000;
        if (t % 16 == 0 && t < 96) son_jouer(SND_BIP);
        if (t == 20) son_jouer(SND_CHOC);
        if (t == 30) ihm_centre(4, PAL_ROUGE, "ATTENTION !");
        if (t == 60) ihm_centre(24, PAL_BLANC, "LE JOUEUR 2 ENTRE DANS LA PARTIE");
        attendre_image();
    }
    FOND = 0x0000;
    video_masquer(HW_INTRO, HW_INTRO_FIN);
    ihm_effacer();
}
