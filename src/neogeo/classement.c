/* Classement des meilleurs joueurs (mode histoire) : score et initiales.

   Le score d'une partie : 100 points par point de pétanque marqué, moins 100 par point
   encaissé, à chaque match joué ; plus les bonus des beaux coups et des épreuves bonus.
   Le tableau vit dans la RAM sauvegardée (_backup_ram) : la borne le garde hors tension.
   Une signature reconnaît un tableau valable ; sinon on repart du tableau par défaut. */
#include <ngdevkit/neogeo.h>
#include <ngdevkit/bios-ram.h>
#include <ngdevkit/backup-ram.h>
#include "horloge.h"
#include "video.h"
#include "scene.h"
#include "ihm.h"
#include "son.h"
#include "ambiance.h"
#include "classement.h"

#define SIGNATURE 0x4E504554u          /* « NPET » */
#define TEMPS_SAISIE (30 * 60)         /* 30 s pour les initiales */
#define NB_CONFETTIS 28

typedef struct { u32 score; char ini[4]; } Rang;
static _backup_ram struct { u32 signature; Rang r[NB_RANGS]; } tab;

typedef struct {
    s16 x0;         /* abscisse centrale (pixels) */
    s16 y8;         /* ordonnée en 1/8 de pixel */
    u8 vy;          /* vitesse de chute (1/8 px par image) */
    u8 amp;         /* amplitude du balancement latéral (pixels) */
    u8 phase;       /* déphasage initial (0..31) */
    u8 spin;        /* vitesse de retournement horizontal */
    u8 vz;          /* taille verticale (profondeur) */
    u16 spr;        /* sprite coloré 1x1 */
} Confetti;

static Confetti confettis[NB_CONFETTIS];
static const s8 SIN32[32] = {
      0,  25,  49,  71,  90, 106, 117, 125,
    127, 125, 117, 106,  90,  71,  49,  25,
      0, -25, -49, -71, -90,-106,-117,-125,
   -127,-125,-117,-106, -90, -71, -49, -25
};

void classement_fond_init(void)
{
    static const u16 SPR_CONF[6] = {
        SPR_POINT_ROUGE, SPR_POINT_BLEU, SPR_POINT_BUT,
        SPR_TRACE_VIVE, SPR_ETINCELLE_1, SPR_TRACE
    };
    u32 rng = images * 1664525u + 0x5A3C9E1Du;
    u8 i;
    scene_vider();
    scene_decor(TERRAIN_TERRE);                     /* place du village */
    ambiance_init(TERRAIN_TERRE, rng);              /* passants du village et oiseaux */
    for (i = 0; i < NB_CONFETTIS; i++) {
        Confetti *c = &confettis[i];
        rng = rng * 1664525u + 1013904223u;
        c->x0 = (s16)(18 + (i * 284) / NB_CONFETTIS + ((rng >> 16) % 15) - 7);
        if (c->x0 < 16) c->x0 = 16;
        if (c->x0 > 300) c->x0 = 300;
        rng = rng * 1664525u + 1013904223u;
        c->y8 = (s16)((((i * 240) / NB_CONFETTIS) + ((rng >> 16) % 24)) * 8);
        c->vy = (u8)(3 + (i % 5));                  /* 0,37 à 0,87 px/image : chute douce */
        c->amp = (u8)(10 + ((rng >> 20) % 11));     /* balancement 10 à 20 px */
        c->phase = (u8)((rng >> 24) & 31);
        c->spin = (u8)(1 + (i % 3));
        c->vz = (u8)(96 + (i % 5) * 26);            /* profondeur visuelle */
        c->spr = SPR_CONF[i % 6];
    }
}

void classement_fond_animer(u32 t, u16 hw_base)
{
    u16 hw = hw_base;
    u8 i;
    ambiance_fond();
    for (i = 0; i < NB_CONFETTIS; i++) {
        Confetti *c = &confettis[i];
        u8 idx = (u8)((c->phase + (t >> 2)) & 31);
        s16 x = (s16)(c->x0 + ((s16)SIN32[idx] * (s16)c->amp) / 127);
        s16 y;
        u8 spin_idx = (u8)((c->phase + (t * c->spin >> 2)) & 31);
        s8 sv = SIN32[spin_idx];
        u8 hz;
        u16 spr = c->spr;
        c->y8 = (s16)(c->y8 + c->vy);
        if (c->y8 > 232 * 8) c->y8 = -12 * 8;
        y = (s16)(c->y8 >> 3);
        if (x < 0) x = 0;
        if (x > 304) x = 304;
        if (sv < 0) sv = (s8)-sv;
        hz = (u8)(2 + ((u16)sv * 11) / 127);        /* effet papier qui tournoie en flottant */
        if (spr == SPR_ETINCELLE_1 && ((t + i * 3) & 8)) spr = SPR_ETINCELLE_2;
        hw = video_sprite_hv(hw, spr, x, y, hz, c->vz);
    }
    video_masquer(hw, (u16)(hw_base + NB_CONFETTIS));
}

static const char LETTRES[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ.!- ";
#define NB_LETTRES (sizeof(LETTRES) - 1)

static void verifier(void)
{
    static const char *const INI[NB_RANGS] = { "FAN", "MAR", "LUC", "KAD", "NEO", "PET", "BOU", "CAR", "TIR", "POI" };
    u8 i, k;
#ifdef WEB_WASM
    static u8 charge_web = 0;
    if (!charge_web) {
        charge_web = 1;
        web_backup_load("scores", &tab, (unsigned int)sizeof(tab));
    }
#endif
    if (tab.signature == SIGNATURE) return;
    for (i = 0; i < NB_RANGS; i++) {
        tab.r[i].score = (u32)(10000 - i * 1000);
        for (k = 0; k < 3; k++) tab.r[i].ini[k] = INI[i][k];
        tab.r[i].ini[3] = 0;
    }
    tab.signature = SIGNATURE;
#ifdef WEB_WASM
    web_backup_save("scores", &tab, (unsigned int)sizeof(tab));
#endif
}

int classement_rang(u32 score)
{
    int i;
    verifier();
    for (i = 0; i < NB_RANGS; i++)
        if (score > tab.r[i].score) return i;
    return -1;
}

static char *copier(char *q, const char *t) { while (*t) *q++ = *t++; *q = 0; return q; }

/* « 1ER », « 2E »… */
static char *rang_txt(char *q, int i)
{
    q = ihm_entier(q, i + 1, 1);
    return copier(q, i == 0 ? "ER" : "E ");
}

void classement_reinitialiser(void)
{
    tab.signature = 0;
    verifier();
}

void classement_dessiner_lignes(u8 y_debut, int surligne)
{
    int i;
    verifier();
    ihm_centre(y_debut, PAL_BLANC, "RANG   NOM      SCORE");
    for (i = 0; i < NB_RANGS; i++) {
        char buf[32], *q = buf;
        u8 pal = i == surligne ? PAL_JAUNE : i < 3 ? PAL_BLEU : PAL_BLANC;
        u8 y = (u8)(y_debut + 2 + i * 2);
        q = rang_txt(q, i);
        q = copier(q, i < 9 ? "    " : "   ");
        q = copier(q, tab.r[i].ini);
        ihm_texte(10, y, pal, buf);
        {   /* score aligné à droite, colonne 31 */
            char sc[12];
            u8 n = 0;
            ihm_entier(sc, (int32_t)tab.r[i].score, 1);
            while (sc[n]) n++;
            ihm_texte((u8)(31 - n), y, pal, sc);
        }
    }
}

int classement_afficher(u16 duree, int surligne, u8 interruptible)
{
    u16 t;
    verifier();
    ihm_effacer();
    classement_fond_init();
    ihm_centre(3, PAL_JAUNE, "MEILLEURS JOUEURS");
    classement_dessiner_lignes(5, surligne);
    for (t = 0; t < duree; t++) {
        classement_fond_animer(t, HW_MONDE);
        if (surligne >= 0 && t % 30 == 0)    /* la ligne du joueur clignote */
            ihm_texte(7, (u8)(7 + surligne * 2), PAL_JAUNE, (t / 30) & 1 ? " " : ">");
        if (interruptible && t > 20 &&
            (((bios_p1change | bios_p2change) & (CNT_A | CNT_B)) || (bios_statchange & (CNT_START1 | CNT_START2)))) {
            scene_vider();
            ihm_effacer();
            return 1;
        }
        attendre_image();
    }
    scene_vider();
    ihm_effacer();
    return 0;
}

/* Saisie des trois initiales : haut/bas change la lettre, gauche/droite déplace le curseur
   (0..2 : lettres, 3 : OK), A valide/avance, B recule. */
static void saisir(char ini[4], int rang, u32 score, u8 manette_j2)
{
    u8 pos = 0, k, lettre[3] = { 0, 0, 0 }, valide = 0;
    u16 t;
    char buf[32], *q = buf;
    ihm_effacer();
    classement_fond_init();
    son_jouer(SND_MUSIQUE_PROVENCE);
    ihm_centre(4, PAL_JAUNE, "NOUVEAU RECORD !");
    q = rang_txt(q, rang);
    q = copier(q, "  SCORE ");
    ihm_entier(q, (int32_t)score, 1);
    ihm_centre(7, PAL_BLANC, buf);
    ihm_centre(10, PAL_BLANC, "ENTREZ VOS INITIALES");
    ihm_centre(22, PAL_BLEU, "HAUT BAS:LETTRE  GAUCHE DROITE:CASE");
    ihm_centre(24, PAL_BLEU, "A:VALIDER   B:RETOUR");
    for (t = 0; t < TEMPS_SAISIE && !valide; t++) {
        u8 c = manette_j2 ? bios_p2change : bios_p1change;
        u8 rep = manette_j2 ? bios_p2repeat : bios_p1repeat;
        classement_fond_animer(t, HW_MONDE);
        if (pos < 3) {
            if ((c | rep) & CNT_UP)   { lettre[pos] = (u8)((lettre[pos] + 1) % NB_LETTRES); son_jouer(SND_BIP); }
            if ((c | rep) & CNT_DOWN) { lettre[pos] = (u8)((lettre[pos] + NB_LETTRES - 1) % NB_LETTRES); son_jouer(SND_BIP); }
        }
        if ((c & CNT_LEFT) && pos > 0) { pos--; son_jouer(SND_BIP); }
        if ((c & CNT_RIGHT) && pos < 3) { pos++; son_jouer(SND_BIP); }
        if (c & CNT_A) {
            son_jouer(SND_VALIDE);
            if (pos < 3) {
                pos++;
                if (pos < 3 && lettre[pos] == 0) lettre[pos] = lettre[pos - 1];
            } else {
                valide = 1;
            }
        }
        if ((c & CNT_B) && pos > 0) { pos--; son_jouer(SND_BIP); }
        for (k = 0; k < 3; k++) {
            char l[2] = { LETTRES[lettre[k]], 0 };
            if (l[0] == ' ') l[0] = '-';
            ihm_texte((u8)(14 + k * 3), 14, k == pos ? PAL_JAUNE : PAL_BLANC, l);
            ihm_texte((u8)(14 + k * 3), 15, PAL_JAUNE, k == pos && (t / 15) & 1 ? "*" : " ");
        }
        ihm_texte(24, 14, pos == 3 ? PAL_JAUNE : PAL_BLEU, "[OK]");
        ihm_texte(25, 15, PAL_JAUNE, pos == 3 && (t / 15) & 1 ? "**" : "  ");
        if (t % 60 == 0) {
            char s[8], *p = s;
            p = copier(p, "  ");
            ihm_entier(p, (TEMPS_SAISIE - t) / 60, 2);
            ihm_texte(34, 26, PAL_BLANC, s);
        }
        attendre_image();
    }
    for (k = 0; k < 3; k++) ini[k] = LETTRES[lettre[k]];
    ini[3] = 0;
}

void classement_fin_partie(u32 score, u8 manette_j2)
{
    int r = classement_rang(score), i;
    if (r < 0) { classement_afficher(360, -1, 1); return; }
    for (i = NB_RANGS - 1; i > r; i--) tab.r[i] = tab.r[i - 1];
    tab.r[r].score = score;
    tab.r[r].ini[0] = tab.r[r].ini[1] = tab.r[r].ini[2] = '.';
    tab.r[r].ini[3] = 0;
    saisir(tab.r[r].ini, r, score, manette_j2);
#ifdef WEB_WASM
    web_backup_save("scores", &tab, (unsigned int)sizeof(tab));
#endif
    son_jouer(SND_OVATION);
    classement_afficher(420, r, 1);
}
