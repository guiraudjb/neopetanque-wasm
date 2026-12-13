#include <ngdevkit/neogeo.h>
#include <ngdevkit/ng-fix.h>
#include "ihm.h"
#include "video.h"
#include "scene.h"

#ifdef WEB_WASM
#include <ngdevkit/bios-ram.h>
#define CREDITS_BCD web_credits_bcd
#else
#define CREDITS_BCD (*(volatile u8 *)0xd00034)     /* crédits du joueur 1 (RAM sauvegardée MVS) */
#endif
#define LIGNE_CREDITS 28

#define HW_JAUGE   HW_HUD              /* 8 sprites */
#define HW_CURSEUR (HW_JAUGE + 8)
#define HW_ICONE   (HW_CURSEUR + 1)    /* 2 */
#define HW_CARTE   (HW_ICONE + 2)      /* 2 */
#define HW_POINTS  (HW_CARTE + 2)      /* 14 */
#define HW_FIN_IHM (HW_POINTS + 16)
#define HW_LUNETTE HW_FIN_IHM          /* jusqu'à HW_MAX : 32 sprites */

#define JAUGE_X    96
#define JAUGE_Y    200
#define CARTE_X    280
#define CARTE_Y    44
#define PX_PAR_M   6

static const u16 TEXTE_PAL[4][3] = {
    { 0x8000, 0x7fff, 0x0124 },
    { 0x8000, 0x37bf, 0x0013 },
    { 0x8000, 0x7f66, 0x0300 },
    { 0x8000, 0x7fe3, 0x0420 },
};

void ihm_init(void)
{
    u8 p, c;
    for (p = 0; p < 4; p++)
        for (c = 0; c < 3; c++)
            MMAP_PALBANK1[p * 16 + c] = TEXTE_PAL[p][c];
    ihm_effacer();
}

void ihm_effacer(void)
{
    ng_cls();
}

void ihm_effacer_ligne(u8 y)
{
    ng_text(0, y, PAL_BLANC, "                                        ");
}

void ihm_texte(u8 x, u8 y, u8 pal, const char *texte)
{
    ng_text(x, y, pal, texte);
}

void ihm_ligne(u8 y, u8 pal, const char *texte)
{
    ihm_effacer_ligne(y);
    ng_text(1, y, pal, texte);
}

void ihm_centre(u8 y, u8 pal, const char *texte)
{
    u8 n = 0;
    while (texte[n]) n++;
    ihm_effacer_ligne(y);
    ng_text((u8)((40 - n) / 2), y, pal, texte);
}

char *ihm_entier(char *dst, int32_t v, u8 chiffres)
{
    char tmp[12];
    u8 n = 0;
    if (v < 0) { *dst++ = '-'; v = -v; }
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v || n < chiffres);
    while (n) *dst++ = tmp[--n];
    *dst = 0;
    return dst;
}

char *ihm_metres(char *dst, fx v)
{
    int32_t cm = (int32_t)(((int64_t)v * 100) >> 16);
    if (cm < 0) { *dst++ = '-'; cm = -cm; }
    dst = ihm_entier(dst, cm / 100, 1);
    *dst++ = '.';
    dst = ihm_entier(dst, cm % 100, 2);
    *dst++ = ' '; *dst++ = 'M'; *dst = 0;
    return dst;
}

void ihm_score(const Partie *p, const Mene *mn, const char *nom0, const char *nom1)
{
    char buf[42], *q;
    u8 i;
    ihm_effacer_ligne(3);
    ihm_effacer_ligne(4);
    ng_text(1, 3, PAL_BLEU, nom0);
    q = ihm_entier(buf, p->score[0], 2);
    *q++ = ' '; *q++ = '-'; *q++ = ' ';
    ihm_entier(q, p->score[1], 2);
    ng_text(16, 3, PAL_BLANC, buf);
    {
        u8 n = 0;
        while (nom1[n]) n++;
        ng_text((u8)(39 - n), 3, PAL_ROUGE, nom1);
    }
    for (i = 0; i < mn->en_main[0] && i < 6; i++) buf[i] = 'o';
    buf[i] = 0;
    ng_text(1, 4, PAL_BLEU, buf);
    for (i = 0; i < mn->en_main[1] && i < 6; i++) buf[i] = 'o';
    buf[i] = 0;
    ng_text((u8)(39 - i), 4, PAL_ROUGE, buf);
    q = buf;
    *q++ = 'M'; *q++ = 'E'; *q++ = 'N'; *q++ = 'E'; *q++ = ' ';
    ihm_entier(q, p->num_mene + 1, 1);
    ng_text(16, 4, PAL_BLANC, buf);
}

void ihm_bandeau(u8 pal, const char *texte)
{
    ihm_centre(10, pal, texte);
}

void ihm_bandeau_effacer(void)
{
    ihm_effacer_ligne(10);
}

void ihm_jauge(fx valeur)
{
    s16 x;
    if (valeur < -FX(0.15)) valeur = -FX(0.15);
    if (valeur > FX_UN) valeur = FX_UN;
    video_sprite(HW_JAUGE, SPR_JAUGE, JAUGE_X, JAUGE_Y, ZOOM_PLEIN);
    x = (s16)(JAUGE_X + 2 + ((valeur * 123) >> 16) - 7);
    video_sprite(HW_CURSEUR, SPR_CURSEUR, x, JAUGE_Y - 12, ZOOM_PLEIN);
}

void ihm_jauge_cacher(void)
{
    video_masquer(HW_JAUGE, HW_CURSEUR + 1);
}

/* Loupe : pendant la visée, la carte montre 1,3 m × 4 m autour du viseur, à PX_LOUPE pixels
   par mètre (un pixel = 4 cm, moins qu'une boule), au lieu du terrain entier. */
#define PX_LOUPE   24
static u8 loupe;
static fx loupe_x, loupe_y;

static void point_carte(u16 *hw, u16 def, const Mene *mn, fx x, fx y)
{
    s16 px, py;
    /* La carte est vue depuis le joueur : le bout du terrain en haut, et sa droite à droite.
       Quand on joue vers y décroissant, la droite du joueur est du côté des x négatifs. */
    fx yy = mn->sens > 0 ? mn->monde.longueur - y : y;
    fx xx = mn->sens > 0 ? x : -x;
    if (loupe) {
        fx dx = mn->sens > 0 ? x - loupe_x : loupe_x - x;
        fx dy = mn->sens > 0 ? loupe_y - y : y - loupe_y;
        px = (s16)((dx * PX_LOUPE) >> 16);
        py = (s16)((dy * PX_LOUPE) >> 16);
        if (px < -14 || px > 14 || py < -44 || py > 44) return;   /* hors de la loupe */
        px = (s16)(CARTE_X + 16 + px - 8);
        py = (s16)(CARTE_Y + 48 + py - 8);
    } else {
        px = (s16)(CARTE_X + 16 + ((xx * PX_PAR_M) >> 16) - 8);
        py = (s16)(CARTE_Y + 3 + ((yy * PX_PAR_M) >> 16) - 8);
    }
    *hw = video_sprite(*hw, def, px, py, ZOOM_PLEIN);
}

void ihm_carte(const Mene *mn, int viseur, fx vx, fx vy, int chute, fx cx, fx cy)
{
    u16 hw = HW_POINTS;
    u8 i;
    video_sprite(HW_CARTE, SPR_CARTE, CARTE_X, CARTE_Y, ZOOM_PLEIN);
    loupe = (u8)viseur;
    loupe_x = vx;
    loupe_y = vy;
    /* Viseur d'abord : les points des boules et du but, tracés après, restent visibles dessus. */
    if (viseur) point_carte(&hw, SPR_VISEUR, mn, vx, vy);
    if (viseur && chute) point_carte(&hw, SPR_TRACE, mn, cx, cy);
    for (i = 0; i < mn->monde.n && hw < HW_FIN_IHM - 1; i++) {
        const Objet *o = &mn->monde.obj[i];
        if (!objet_en_jeu(o)) continue;
        point_carte(&hw, o->type == OBJ_BUT ? SPR_POINT_BUT :
                    (o->equipe == 0 ? SPR_POINT_BLEU : SPR_POINT_ROUGE), mn, o->x, o->y);
    }
    video_masquer(hw, HW_FIN_IHM);
}

void ihm_carte_cacher(void)
{
    video_masquer(HW_CARTE, HW_MAX);            /* la carte et la lunette */
}

/* Lunette de visée : le sol autour du point visé, vu de dessus et grossi (200 px par mètre),
   boules et cochonnet à leur taille réelle (boule : 15 px). Le réticule reste au centre et
   c'est le terrain qui bouge dessous avec le tremblement. Les repères rouges du réticule sont
   à un rayon de boule du centre : viser pleine boule, ou à gauche, ou à droite. Le cercle en
   pointillés est la zone où la boule lancée touche la boule visée. */
#define LUNETTE_X  8
#define LUNETTE_Y  72
#define LUNETTE_C  48                           /* centre dans le sprite de 96 px */
#define PX_LUNETTE 200
#define ZOOM_BOULE_REELLE 123                   /* 31 px -> 15 px */
#define ZOOM_BUT_REEL     95                    /* 16 px -> 6 px */

static u16 lunette_objet(u16 hw, u16 def, const Mene *mn, fx wx, fx wy, fx x, fx y, u8 zoom, s16 taille)
{
    fx dx = mn->sens > 0 ? x - wx : wx - x;
    fx dy = mn->sens > 0 ? wy - y : y - wy;
    s32 px = (dx * PX_LUNETTE) >> 16, py = (dy * PX_LUNETTE) >> 16;
    if (px < -38 || px > 38 || py < -38 || py > 38 || px * px + py * py > 38 * 38) return hw;
    if (hw + SPRITES[def].larg >= HW_MAX - 6) return hw;     /* place pour le réticule */
    return video_sprite(hw, def, (s16)(LUNETTE_X + LUNETTE_C + px - taille / 2),
                        (s16)(LUNETTE_Y + LUNETTE_C + py - taille / 2), zoom);
}

void ihm_lunette(const Mene *mn, fx wx, fx wy, u16 extra, fx ex, fx ey, u8 ezoom, s16 etaille)
{
    u16 hw = video_sprite(HW_LUNETTE, SPR_LUNETTE_FOND, LUNETTE_X, LUNETTE_Y, ZOOM_PLEIN);
    u8 i;
    for (i = 0; i < mn->monde.n; i++) {
        const Objet *o = &mn->monde.obj[i];
        if (!objet_en_jeu(o)) continue;
        if (o->type == OBJ_BUT) hw = lunette_objet(hw, SPR_COCHONNET, mn, wx, wy, o->x, o->y, ZOOM_BUT_REEL, 6);
        else hw = lunette_objet(hw, o->equipe == 0 ? SPR_BOULE : SPR_BOULE_ROUGE, mn, wx, wy, o->x, o->y, ZOOM_BOULE_REELLE, 15);
    }
    if (extra) hw = lunette_objet(hw, extra, mn, wx, wy, ex, ey, ezoom, etaille);
    hw = video_sprite(hw, SPR_LUNETTE_RETICULE, LUNETTE_X, LUNETTE_Y, ZOOM_PLEIN);
    video_masquer(hw, HW_MAX);
}

void ihm_lunette_cacher(void)
{
    video_masquer(HW_LUNETTE, HW_MAX);
}

void ihm_credits(u32 image, u8 insert)
{
    u8 c = CREDITS_BCD, n = (u8)((c >> 4) * 10 + (c & 15));
    char buf[12], *q = buf;
    const char *e = "CREDIT ";
    if (image % 30) return;                    /* deux fois par seconde : allumé, éteint */
    while (*e) *q++ = *e++;
    q = ihm_entier(q, n, 1);
    *q++ = ' '; *q = 0;
    ihm_effacer_ligne(LIGNE_CREDITS);
    ng_text(29, LIGNE_CREDITS, PAL_BLANC, buf);
    if (insert && n == 0 && (image / 30) % 2 == 0) ng_text(14, LIGNE_CREDITS, PAL_JAUNE, "INSERT COIN");
}

void ihm_icone_lancer(int lancer)
{
    video_sprite(HW_ICONE, SPR_ICONE_ROULETTE + lancer, 16, 176, ZOOM_PLEIN);
}

void ihm_icone_cacher(void)
{
    video_masquer(HW_ICONE, HW_ICONE + 2);
}
