/* Cinématiques de tir réussi, façon manga : gros plan de profil des deux boules.
   - Approche : la boule du tireur arrive de la gauche en cloche, avec traînée et lignes de vitesse.
   - Choc : arrêt sur image, fond de lignes de concentration, étoile d'impact, éclair, secousse.
   - Puis selon le coup :
     CINE_CARREAU : la boule adverse s'envole, celle du tireur prend sa place et tourne sur place ;
     CINE_PATINE  : la boule du tireur patine en arrière en tournant à l'envers, dans la poussière ;
     CINE_CHOC    : arrêt sur image plus long avec étincelles, puis les deux boules partent.
   Gros texte « CARREAU ! » ou « TIR REUSSI ! », et une ligne d'explication sur le calque fixe.
   Tout est dessiné dans les sprites du monde (au-dessus du décor) ; la scène redessine le
   terrain à l'image suivante. */
#include <ngdevkit/neogeo.h>
#include <ngdevkit/bios-ram.h>
#include "horloge.h"
#include "video.h"
#include "son.h"
#include "scene.h"
#include "ihm.h"
#include "prefs.h"
#include "cine.h"

#define HW_CINE      HW_MONDE
#define HW_CINE_FIN  HW_HUD
#define SOL_Y        176                /* haut de la bande de sol */
#define CIBLE_X      196                /* centre de la boule visée */
#define BOULE_Y      (SOL_Y - 47)       /* centre des boules posées */
#define CONTACT_X    (CIBLE_X - 96)     /* centre de la boule du tireur au contact */
#define T_CHOC       36
#define FOND         MMAP_PALBANK1[4095]
#define LIGNE_TXT    25

static u16 hw;

static void boule(u16 base, s16 cx, s16 cy, u16 phase)
{
    hw = video_sprite(hw, base + (phase & 3), (s16)(cx - 48), (s16)(cy - 48), ZOOM_PLEIN);
}

static void texte_def(u16 def, u16 t)
{
    /* Le texte arrive en grandissant (6 images), centré en x = 160, y = 40. */
    s16 l = (s16)(SPRITES[def].larg * 16);
    u8 k = t >= 6 ? 15 : (u8)(3 + t * 2);
    s16 lz = (s16)((l * (k + 1)) / 16), hz = (s16)((48 * (k + 1)) / 16);
    hw = video_sprite_hv(hw, def, (s16)(160 - lz / 2), (s16)(40 - hz / 2), k, (u8)(k * 17));
}

static void texte(u8 carreau, u16 t) { texte_def(carreau ? SPR_CINE_TXT_CARREAU : SPR_CINE_TXT_TIR, t); }

void cine_tir(u8 type, u8 carreau, u8 interruptible)
{
    static const s8 DIR[6][2] = { { 3, -4 }, { -2, -5 }, { 5, -1 }, { -4, -2 }, { 4, 3 }, { -1, 4 } };
    u16 t, k, duree = type == CINE_CHOC ? 200 : 190;
    u16 arret = type == CINE_CHOC ? 28 : 12;            /* durée de l'arrêt sur image */
    u16 fin_choc = T_CHOC + arret;
    s16 ax = 0, ay = 0, bx = CIBLE_X, by = BOULE_Y;     /* a : boule du tireur ; b : boule visée */
    s16 s = 0;                                          /* secousse */
    u16 pa = 0, pb = 0;                                 /* phases de rotation */
    s32 defile = 0;
    s16 poussiere_x[3];
    u16 poussiere_t[3];                                 /* image de naissance de chaque nuage, 0xffff : aucun */
    u8 n_pouss = 0;
    const char *expl = type == CINE_CARREAU ? "ELLE PREND LA PLACE DE L'AUTRE" :
                       type == CINE_PATINE ? "LA BOULE PATINE EN ARRIERE" : "LA BOULE ADVERSE EST CHASSEE";
    for (k = 0; k < 3; k++) poussiere_t[k] = 0xffff;
    ihm_bandeau_effacer();
    ihm_carte_cacher();
    ihm_icone_cacher();
    ihm_jauge_cacher();
    for (t = 0; t < duree; t++) {
        u8 choc = t >= T_CHOC && t < fin_choc;
        u16 d = t >= fin_choc ? (u16)(t - fin_choc) : 0;
        /* ---- mouvement */
        if (t < T_CHOC) {
            /* Approche en cloche : de (-60, -50) au contact, la boule tourne vite. */
            s32 u = ((s32)t << 8) / T_CHOC;                         /* 0..256 */
            ax = (s16)(-60 + (((s32)(CONTACT_X + 60) * u) >> 8));
            ay = (s16)(-50 + (((s32)(BOULE_Y + 50) * ((u * u) >> 8)) >> 8));
            pa = t / 2;
            defile += 24;
        } else if (choc) {
            s = (t & 2) ? 3 : -3;
            if (t == T_CHOC) son_jouer(SND_CHOC);
        } else {
            s = 0;
            if (d == 0) son_jouer(SND_APPLAUDISSEMENTS);
            /* La boule visée s'envole vers la droite en tournant. */
            if (bx < 400) { bx = (s16)(bx + (type == CINE_CHOC ? 10 : 14)); by = (s16)(by - (d < 8 ? 3 : 0) + (d > 14 ? 2 : 0)); pb++; }
            if (type == CINE_CARREAU) {
                /* Prend la place de l'autre en 10 images, puis tourne sur place en ralentissant. */
                ax = d < 10 ? (s16)(CONTACT_X + (96 * (s16)(d * (20 - d))) / 100) : CIBLE_X;
                if (d < 20 || (d < 60 && d % 2 == 0) || (d < 100 && d % 4 == 0) || (d < 130 && d % 8 == 0)) pa++;
                defile += d < 40 ? 6 : 2;
                if (d == 0) { poussiere_x[0] = CIBLE_X - 84; poussiere_x[1] = CIBLE_X + 36; poussiere_t[0] = poussiere_t[1] = t; }
            } else if (type == CINE_PATINE) {
                /* Recule de 40 px en ralentissant, rotation à l'envers, un nuage tous les 14 images. */
                ax = (s16)(CONTACT_X - (d < 50 ? (s16)((40 * (s16)(d * (100 - d))) / 2500) : 40));
                if (d < 50 && (d < 25 || d % 2 == 0)) pa--;
                defile -= d < 50 ? 8 : 1;
                if (d < 42 && d % 14 == 0 && n_pouss < 3) { poussiere_x[n_pouss] = (s16)(ax - 4); poussiere_t[n_pouss++] = t; }
            } else {
                /* Les deux boules partent à droite, celle du tireur plus lentement. */
                if (ax < 400) ax = (s16)(ax + 5);
                pa++;
                defile += 20;
            }
        }
        /* ---- dessin, du fond vers l'avant (sprite matériel plus grand = devant) */
        hw = HW_CINE;
        if (choc) {
            hw = video_sprite(hw, SPR_CINE_CONCENTRATION_1 + ((t / 2) & 1), 0, 0, ZOOM_PLEIN);
        } else {
            s16 x = (s16)(-(s16)(((defile % 96) + 96) % 96));
            hw = video_sprite(hw, SPR_CINE_VITESSE, x, 0, ZOOM_PLEIN);
            hw = video_sprite(hw, SPR_CINE_SOL, 0, SOL_Y, ZOOM_PLEIN);
        }
        if (t < T_CHOC)
            hw = video_sprite(hw, SPR_CINE_TRAINEE, (s16)(ax - 48 - 84), (s16)(ay - 32), ZOOM_PLEIN);
        if (bx < 370) boule(SPR_CINE_BOULE_B_0, (s16)(bx - s), by, pb);
        if (ax > -90 && ax < 370) boule(SPR_CINE_BOULE_A_0, (s16)(ax + s), ay, pa);
        for (k = 0; k < 3; k++)
            if (poussiere_t[k] != 0xffff && t - poussiere_t[k] < 18)
                hw = video_sprite(hw, SPR_CINE_POUSSIERE_1 + (t - poussiere_t[k]) / 6, poussiere_x[k], SOL_Y - 28, ZOOM_PLEIN);
        if (choc) {
            hw = video_sprite(hw, SPR_CINE_ETOILE_1 + ((t / 3) & 1), (s16)(CONTACT_X + 48 - 64), (s16)(BOULE_Y - 64), ZOOM_PLEIN);
            if (type == CINE_CHOC) {                /* étincelles qui jaillissent du point de choc */
                s16 r = (s16)((t - T_CHOC) * 3);
                for (k = 0; k < 6; k++)
                    hw = video_sprite(hw, ((t + k) & 2) ? SPR_ETINCELLE_1 : SPR_ETINCELLE_2,
                                      (s16)(CONTACT_X + 48 - 8 + DIR[k][0] * r / 2),
                                      (s16)(BOULE_Y - 8 + DIR[k][1] * r / 2), ZOOM_PLEIN);
            }
        }
        if (t >= fin_choc + 8) texte(carreau, (u16)(d - 8));
        video_masquer(hw, HW_CINE_FIN);
        FOND = (!prefs_get()->reduire_flashs && (t == T_CHOC || t == T_CHOC + 1)) ? 0x7fff : 0x0000;
        if (t >= fin_choc && d == 14) ihm_centre(LIGNE_TXT, PAL_BLANC, expl);
        if (interruptible && ((bios_p1change & (CNT_A | CNT_B)) || (bios_p2change & (CNT_A | CNT_B)) ||
            (bios_statchange & (CNT_START1 | CNT_START2)))) break;
        attendre_image();
    }
    FOND = 0x0000;
    video_masquer(HW_CINE, HW_CINE_FIN);
    ihm_effacer_ligne(LIGNE_TXT);
}

/* ---------------------------------------------------------------- beaux points

   Gros plan de profil : la boule arrive en roulant de la gauche, ralentit et s'arrête près du
   cochonnet. BIBERON : elle vient le toucher (petit choc, cœur) ; POINT PARFAIT : elle s'arrête
   à un souffle ; DEVANT DE BOULE : elle s'arrête juste devant, la boule adverse est derrière. */
#define BUT_X      214                  /* centre du cochonnet */
#define BUT_Y      (SOL_Y - 46)         /* coin haut du sprite (48 px, cochonnet posé au sol) */
#define T_ROULE    70

void cine_point(u8 type, u8 interruptible)
{
    u16 t, duree = 170;
    s16 arret = type == CINE_BIBERON ? BUT_X - 66 : type == CINE_PARFAIT ? BUT_X - 74 : BUT_X - 112;
    s16 ax = -60, bx = BUT_X, but_dx = 0;
    u16 pa = 0;
    s32 defile = 0;
    u16 def_txt = type == CINE_BIBERON ? SPR_CINE_TXT_BIBERON : type == CINE_PARFAIT ? SPR_CINE_TXT_PARFAIT : SPR_CINE_TXT_DEVANT;
    const char *expl = type == CINE_BIBERON ? "LA BOULE EMBRASSE LE COCHONNET" :
                       type == CINE_PARFAIT ? "A UN SOUFFLE DU COCHONNET" : "PLACEE JUSTE DEVANT : ELLE PROTEGE LE POINT";
    ihm_bandeau_effacer();
    ihm_carte_cacher();
    ihm_icone_cacher();
    ihm_jauge_cacher();
    son_jouer(SND_ROULE);
    for (t = 0; t < duree; t++) {
        u8 pose = t >= T_ROULE && t < T_ROULE + 14;          /* arrêt sur image à l'arrivée */
        if (t < T_ROULE) {
            /* Roule en ralentissant (arrivée en douceur) ; la rotation ralentit avec. */
            s32 u = ((s32)(T_ROULE - t) << 8) / T_ROULE;     /* 256 → 0 */
            ax = (s16)(arret - (((s32)(arret + 60) * ((u * u) >> 8)) >> 8));
            if (t < 30 || (t < 50 && t % 2 == 0) || t % 4 == 0) pa++;
            defile += (u >> 4) + 1;
        }
        if (t == T_ROULE) {
            son_jouer(type == CINE_BIBERON ? SND_CHOC : SND_VALIDE);
        }
        if (type == CINE_BIBERON && t >= T_ROULE && t < T_ROULE + 8) but_dx = (s16)((t - T_ROULE) / 2);   /* le cochonnet frémit */
        if (t == T_ROULE + 14) son_jouer(SND_APPLAUDISSEMENTS);
        /* ---- dessin */
        hw = HW_CINE;
        if (pose) hw = video_sprite(hw, SPR_CINE_CONCENTRATION_1 + ((t / 2) & 1), 0, 0, ZOOM_PLEIN);
        else {
            s16 x = (s16)(-(s16)(((defile % 96) + 96) % 96));
            hw = video_sprite(hw, SPR_CINE_VITESSE, x, 0, ZOOM_PLEIN);
            hw = video_sprite(hw, SPR_CINE_SOL, 0, SOL_Y, ZOOM_PLEIN);
        }
        if (type == CINE_DEVANT) boule(SPR_CINE_BOULE_B_0, (s16)(bx + 100), BOULE_Y, 1);
        hw = video_sprite(hw, SPR_CINE_BUT, (s16)(BUT_X - 24 + but_dx), BUT_Y, ZOOM_PLEIN);
        if (ax > -90) boule(SPR_CINE_BOULE_A_0, ax, BOULE_Y, pa);
        if (t >= T_ROULE && t < T_ROULE + 40) {
            u16 k = (u16)(t - T_ROULE);
            s16 cx = type == CINE_BIBERON ? BUT_X - 20 : (s16)((ax + 46 + BUT_X - 20) / 2);
            if (type == CINE_BIBERON)          /* cœur qui monte du point de contact */
                hw = video_sprite(hw, SPR_CINE_COEUR, (s16)(cx - 16), (s16)(BOULE_Y - 40 - k), ZOOM_PLEIN);
            else if (k < 24)                   /* étincelle entre la boule et le cochonnet */
                hw = video_sprite(hw, (k & 4) ? SPR_ETINCELLE_1 : SPR_ETINCELLE_2, (s16)(cx - 8), (s16)(BOULE_Y - 8), ZOOM_PLEIN);
        }
        if (t >= T_ROULE + 16) texte_def(def_txt, (u16)(t - T_ROULE - 16));
        video_masquer(hw, HW_CINE_FIN);
        FOND = (!prefs_get()->reduire_flashs && t == T_ROULE) ? 0x7fff : 0x0000;
        if (t == T_ROULE + 24) ihm_centre(LIGNE_TXT, PAL_BLANC, expl);
        if (interruptible && t > 20 && ((bios_p1change & (CNT_A | CNT_B)) || (bios_p2change & (CNT_A | CNT_B)) ||
            (bios_statchange & (CNT_START1 | CNT_START2)))) break;
        attendre_image();
    }
    FOND = 0x0000;
    video_masquer(HW_CINE, HW_CINE_FIN);
    ihm_effacer_ligne(LIGNE_TXT);
}
