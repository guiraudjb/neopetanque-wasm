#include "scene.h"
#include "video.h"
#include "camera.h"

#define MAX_ELEMENTS 72

typedef struct { u16 def; s16 x, y; u8 zoom; fx d; } Element;

static Element elements[MAX_ELEMENTS];
static u8 ordre[MAX_ELEMENTS];
static u8 nb;
static u16 hw_avant = HW_MONDE;

static const u16 DECORS[3] = { SPR_DECOR_VILLAGE, SPR_DECOR_PARC, SPR_DECOR_PLAGE };
/* Sol en perspective : 16 images par terrain, décalées de 1/16 m (outils/sprites/rendus.py). */
static const u16 SOLS3D[3] = { SPR_SOL3D_TERRE_0, SPR_SOL3D_GRAVIER_0, SPR_SOL3D_SABLE_0 };
static const u16 ABORDS[3] = { SPR_ABORDS_VILLAGE, SPR_ABORDS_PARC, SPR_ABORDS_PLAGE };
static u8 terrain_courant;

/* Morceaux de bordure : 16 inclinaisons de -80° à +80° depuis la verticale.
   SEUILS : pente écran (pixels par ligne, x256) entre deux inclinaisons voisines ;
   COS : cosinus de l'inclinaison (x256), pour espacer les morceaux le long de la ligne. */
static const s16 SEUILS[15] = { -934, -525, -344, -236, -160, -100, -48, 0, 48, 100, 160, 236, 344, 525, 934 };
static const u8 COS[16] = { 44, 90, 133, 171, 204, 229, 246, 255, 255, 246, 229, 204, 171, 133, 90, 44 };
#define NB_MORCEAUX 64

void scene_decor(int terrain)
{
    terrain_courant = (u8)terrain;
    video_sprite(HW_DECOR, DECORS[terrain], 0, HORIZON - 112, ZOOM_PLEIN);
    video_sprite(HW_SOL, SOLS3D[terrain], 0, HORIZON, ZOOM_PLEIN);
    video_masquer(HW_ABORDS, HW_MONDE);
}

void scene_terrain(const Camera *c, fx demi_largeur, fx longueur)
{
    fx avance = c->sens > 0 ? c->y : -c->y;
    fx fin = c->sens > 0 ? longueur : 0;
    s16 sx, sy;
    u16 hw = HW_BORDS;
    int cote;

    /* Le sol défile : une image par 1/16 m parcouru par la caméra. */
    video_sprite(HW_SOL, SOLS3D[terrain_courant] + (u16)((avance >> 12) & 15), 0, HORIZON, ZOOM_PLEIN);

    /* Bout du terrain : les abords jusqu'à l'horizon, puis la poutre posée sur la ligne de fin. */
    {
        fx d = camera_projeter(c, 0, fin, 0, &sx, &sy);
        if (d && sy > HORIZON && sy < ECRAN_H + 8) {
            s16 h = (s16)(sy - HORIZON);
            u8 vz = h >= 128 ? 255 : (u8)(h * 2 - 1 < 0 ? 0 : h * 2 - 1);
            video_sprite_hv(HW_ABORDS, ABORDS[terrain_courant], 0, HORIZON, 15, vz);
            video_sprite_ancre(HW_POUTRE, SPR_POUTRE, sx, (s16)(sy + 2), camera_zoom(FX(4.4), d, 320));
        } else {
            video_masquer(HW_ABORDS, HW_BORDS);
        }
    }

    /* Bordures : planches le long des deux côtés, du bout du terrain jusqu'en bas de l'écran.
       La ligne de côté est droite à l'écran : on la parcourt par petits pas, un morceau de
       planche à chaque pas, réduit selon la distance. */
    for (cote = -1; cote <= 1; cote += 2) {
        s16 x1, y1, x2, y2, k = 0;
        s32 pente, py8, depart8;
        fx xs = cote < 0 ? -demi_largeur : demi_largeur;
        if (!camera_projeter(c, xs, fin, 0, &x1, &y1)) continue;
        if (!camera_projeter(c, xs, c->y + (c->sens > 0 ? FX(3.0) : -FX(3.0)), 0, &x2, &y2)) continue;
        if (y2 <= y1) continue;
        pente = ((s32)(x2 - x1) << 8) / (s32)(y2 - y1);       /* pixels par ligne, x256 */
        while (k < 15 && pente > SEUILS[k]) k++;
        depart8 = py8 = (s32)y1 << 8;
        while (hw < HW_BORDS + NB_MORCEAUX) {
            s16 py = (s16)(py8 >> 8), px;
            u16 z = (u16)((py - HORIZON) * 6);
            s32 pas;
            if (py >= ECRAN_H + 8) break;
            if (z > 255) z = 255;
            if (z < 24) z = 24;
            px = (s16)(x1 + (((py8 - depart8) * pente) >> 16));
            if ((pente >= 0 && px > ECRAN_L + 16) || (pente < 0 && px < -16)) break;
            if (px > -16 && px < ECRAN_L + 16) {
                s16 w = (s16)((z >> 4) + 1), h = (s16)((16 * (z + 1)) >> 8);
                hw = video_sprite(hw, SPR_BORD_0 + k, (s16)(px - w / 2), (s16)(py - h / 2), (u8)z);
            }
            pas = (s32)(1 + (11 * z) / 255) * COS[k];         /* ~70 % d'un morceau, en lignes x256 */
            py8 += pas < 64 ? 64 : pas;
        }
    }
    video_masquer(hw, HW_BORDS + NB_MORCEAUX);
}

void scene_cacher_decor(void)
{
    video_masquer(HW_DECOR, HW_MONDE);
}

void scene_debut(void)
{
    nb = 0;
}

void scene_ajouter(u16 def, s16 x, s16 y, u8 zoom, fx d)
{
    Element *e;
    if (nb >= MAX_ELEMENTS) return;
    e = &elements[nb];
    e->def = def; e->x = x; e->y = y; e->zoom = zoom; e->d = d;
    ordre[nb] = nb;
    nb++;
}

void scene_afficher(void)
{
    u16 hw = HW_MONDE;
    u8 i, j;
    /* Tri par insertion, du plus loin au plus proche. */
    for (i = 1; i < nb; i++) {
        u8 k = ordre[i];
        j = i;
        while (j > 0 && elements[ordre[j - 1]].d < elements[k].d) {
            ordre[j] = ordre[j - 1];
            j--;
        }
        ordre[j] = k;
    }
    for (i = 0; i < nb; i++) {
        const Element *e = &elements[ordre[i]];
        if (hw + SPRITES[e->def & ~SCENE_MIROIR].larg > HW_HUD) break;
        video_miroir(e->def & SCENE_MIROIR ? 1 : 0);
        hw = video_sprite_ancre(hw, e->def & ~SCENE_MIROIR, e->x, e->y, e->zoom);
    }
    video_miroir(0);
    if (hw < hw_avant) video_masquer(hw, hw_avant);
    hw_avant = hw;
}

void scene_vider(void)
{
    nb = 0;
    video_masquer(HW_FOND_ANIM, HW_SOL);
    video_masquer(HW_MONDE, HW_MAX);
    hw_avant = HW_MONDE;
}
