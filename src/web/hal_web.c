/* Couche matérielle WebAssembly (HAL) pour Neo Pétanque.
   Remplace video.c, son.c, horloge.c et les appels BIOS/FIX ngdevkit par un moteur
   de rendu logiciel 320x224 ultra-rapide (zéro émulation 68000/Z80/YM2610 -> 60 FPS sur TV LG). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ngdevkit/neogeo.h>
#include <ngdevkit/bios-ram.h>
#include <ngdevkit/backup-ram.h>
#include <ngdevkit/ng-fix.h>
#include "video.h"
#include "son.h"
#include "horloge.h"
#include "prefs.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

#define FB_W 320
#define FB_H 224
#define FIX_COLS 40
#define FIX_ROWS 32

/* Registres et variables BIOS simulés */
u16 ng_palbank1[4096];
volatile u8 web_reg_p1cnt = 0xff;
volatile u8 web_reg_p2cnt = 0xff;
volatile u8 bios_p1current = 0;
volatile u8 bios_p1change = 0;
volatile u8 bios_p1repeat = 0;
volatile u8 bios_p2current = 0;
volatile u8 bios_p2change = 0;
volatile u8 bios_p2repeat = 0;
volatile u8 bios_statchange = 0;
volatile u8 bios_mvs_flag = 0;          /* 0 = AES (Console) : menu principal complet, pas de pièces */
volatile u8 bios_user_mode = 0;
volatile u8 bios_start_flag = 0;
volatile u8 bios_player_mod1 = 0;
volatile u8 bios_player_mod2 = 0;
volatile u8 bios_credit_dec1 = 0;
volatile u8 web_credits_bcd = 0;
volatile u32 images = 0;

/* Entrées brutes envoyées par JS */
static u8 js_in_p1 = 0;
static u8 js_in_p2 = 0;
static u8 js_in_stat = 0;
static u8 prev_p1 = 0;
static u8 prev_p2 = 0;
static u8 prev_stat = 0;
static u16 hold_p1 = 0;
static u16 hold_p2 = 0;

/* Données graphiques chargées par JS */
static u8 *tiles_bin = NULL;
static u32 tiles_count = 0;
static u8 font_bin[96 * 64];
static u8 font_loaded = 0;

/* Framebuffer 320x224 RGBA8888 (little-endian : R, G, B, A) */
static u32 framebuffer[FB_W * FB_H];
static u32 pal_rgba[4096];

/* Calque fixe 40x32 (lignes 2..29 visibles sur écran 320x224) */
static u8 fix_ch[FIX_ROWS][FIX_COLS];
static u8 fix_pal[FIX_ROWS][FIX_COLS];

/* Table des 384 sprites matériels virtuels */
typedef struct {
    u16 def;
    s16 x, y;
    u8 hz;
    u8 zoom;
    u8 miroir;
    u8 visible;
    u8 head;
} HwSprite;

static HwSprite hw_spr[HW_SPRITES];
static u8 cur_miroir = 0;

/* ---------------------------------------------------------------- pont JS */
#ifdef __EMSCRIPTEN__
EM_JS(void, js_son_jouer, (int cmd), {
    if (window.__neoPlaySound) window.__neoPlaySound(cmd);
});

EM_JS(void, js_present_frame, (void), {
    if (window.__neoPresentFrame) window.__neoPresentFrame();
});

EM_ASYNC_JS(int, js_wait_vblank, (void), {
    return await new Promise((resolve) => {
        window.__neoNextFrame = resolve;
    });
});

EM_JS(void, js_backup_save, (const char *cle_ptr, const uint8_t *data, int len), {
    try {
        const key = 'neopetanque_' + UTF8ToString(cle_ptr);
        let hex = '';
        for (let i = 0; i < len; i++) {
            hex += HEAPU8[data + i].toString(16).padStart(2, '0');
        }
        window.localStorage.setItem(key, hex);
    } catch (e) {}
});

EM_JS(int, js_backup_load, (const char *cle_ptr, uint8_t *dst, int len), {
    try {
        const key = 'neopetanque_' + UTF8ToString(cle_ptr);
        const hex = window.localStorage.getItem(key);
        if (!hex || hex.length !== len * 2) return 0;
        for (let i = 0; i < len; i++) {
            HEAPU8[dst + i] = parseInt(hex.substr(i * 2, 2), 16) & 0xff;
        }
        return 1;
    } catch (e) {
        return 0;
    }
});
#else
static void js_son_jouer(int cmd) { (void)cmd; }
static void js_present_frame(void) {}
static int  js_wait_vblank(void) { return 0; }
static void js_backup_save(const char *cle, const uint8_t *data, int len) { (void)cle; (void)data; (void)len; }
static int  js_backup_load(const char *cle, uint8_t *dst, int len) { (void)cle; (void)dst; (void)len; return 0; }
#endif

void web_backup_load(const char *cle, void *dst, unsigned int taille)
{
    js_backup_load(cle, (uint8_t *)dst, (int)taille);
}

void web_backup_save(const char *cle, const void *src, unsigned int taille)
{
    js_backup_save(cle, (const uint8_t *)src, (int)taille);
}

/* ---------------------------------------------------------------- vidéo */

static inline u32 neogeo_vers_rgba(u16 mot)
{
    u32 r5 = (((u32)(mot >> 8) & 15u) << 1) | ((u32)(mot >> 14) & 1u);
    u32 g5 = (((u32)(mot >> 4) & 15u) << 1) | ((u32)(mot >> 13) & 1u);
    u32 b5 = (((u32)mot & 15u) << 1) | ((u32)(mot >> 12) & 1u);
    u32 r8 = (r5 << 3) | (r5 >> 2);
    u32 g8 = (g5 << 3) | (g5 >> 2);
    u32 b8 = (b5 << 3) | (b5 >> 2);
    return 0xFF000000u | (b8 << 16) | (g8 << 8) | r8;
}

void video_charger_palettes(void)
{
    u16 i, c;
    for (i = 0; i < NB_PALETTES_SPRITES; i++)
        for (c = 0; c < 16; c++)
            MMAP_PALBANK1[(PAL_SPRITES_BASE + i) * 16 + c] = PALETTES_SPRITES[i][c];
}

void video_miroir(u8 oui)
{
    cur_miroir = oui ? 1 : 0;
}

u16 video_sprite(u16 hw, u16 def, s16 x, s16 y, u8 zoom)
{
    return video_sprite_hv(hw, def, x, y, (u8)(zoom >> 4), zoom);
}

u16 video_sprite_hv(u16 hw, u16 def, s16 x, s16 y, u8 hz, u8 zoom)
{
    const SpriteDef *d;
    u16 col;
    if (def >= NB_SPRITES || hw >= HW_SPRITES) return hw;
    d = &SPRITES[def];
    for (col = 0; col < d->larg && (hw + col) < HW_SPRITES; col++) {
        hw_spr[hw + col].visible = 0;
        hw_spr[hw + col].head = 0;
    }
    hw_spr[hw].def = def;
    hw_spr[hw].x = x;
    hw_spr[hw].y = y;
    hw_spr[hw].hz = hz & 15;
    hw_spr[hw].zoom = zoom;
    hw_spr[hw].miroir = cur_miroir;
    hw_spr[hw].visible = 1;
    hw_spr[hw].head = 1;
    return (u16)(hw + d->larg);
}

u16 video_sprite_ancre(u16 hw, u16 def, s16 x, s16 y, u8 zoom)
{
    const SpriteDef *d;
    s16 larg, haut;
    if (def >= NB_SPRITES) return hw;
    d = &SPRITES[def];
    larg = (s16)(d->larg * ((zoom >> 4) + 1));
    haut = (s16)(((u32)d->haut * 16u * ((u16)zoom + 1u)) >> 8);
    return video_sprite(hw, def, (s16)(x - larg / 2), (s16)(y - haut), zoom);
}

void video_masquer(u16 hw, u16 fin)
{
    if (fin > HW_SPRITES) fin = HW_SPRITES;
    for (; hw < fin; hw++) {
        hw_spr[hw].visible = 0;
        hw_spr[hw].head = 0;
    }
}

/* ---------------------------------------------------------------- calque fixe */

void ng_cls(void)
{
    memset(fix_ch, ' ', sizeof(fix_ch));
    memset(fix_pal, 0, sizeof(fix_pal));
}

void ng_text(u8 x, u8 y, u8 pal, const char *texte)
{
    if (y >= FIX_ROWS || !texte) return;
    while (*texte && x < FIX_COLS) {
        fix_ch[y][x] = (u8)*texte++;
        fix_pal[y][x] = pal & 15;
        x++;
    }
}

/* ---------------------------------------------------------------- rendu logiciel 320x224 */

static void web_render_frame(void)
{
    u32 bg;
    int i, s;
    u16 col_base_map[FB_W];
    u8  tx_map[FB_W];

    /* Synchroniser les palettes actives (reflet du logo + texte + sprites) */
    for (i = 0; i < (PAL_SPRITES_BASE + NB_PALETTES_SPRITES) * 16; i++)
        pal_rgba[i] = neogeo_vers_rgba(MMAP_PALBANK1[i]);

    bg = neogeo_vers_rgba(MMAP_PALBANK1[4095]);
    for (i = 0; i < FB_W * FB_H; i++)
        framebuffer[i] = bg;

    /* Sprites matériels du plus petit au plus grand (ordre LSPC Neo Geo) */
    if (tiles_bin && tiles_count > 0) {
        for (s = 0; s < HW_SPRITES; s++) {
            const HwSprite *sp = &hw_spr[s];
            const SpriteDef *d;
            int out_w, out_h, src_w, src_h;
            int x0, x1, y0, y1, x, y;
            u32 pal_base;
            if (!sp->visible || !sp->head) continue;
            d = &SPRITES[sp->def];
            out_w = (int)d->larg * ((int)sp->hz + 1);
            out_h = (int)(((u32)d->haut * 16u * ((u32)sp->zoom + 1u)) >> 8);
            if (out_w <= 0 || out_h <= 0) continue;
            x0 = sp->x < 0 ? 0 : sp->x;
            x1 = sp->x + out_w > FB_W ? FB_W : sp->x + out_w;
            y0 = sp->y < 0 ? 0 : sp->y;
            y1 = sp->y + out_h > FB_H ? FB_H : sp->y + out_h;
            if (x0 >= x1 || y0 >= y1) continue;

            src_w = (int)d->larg * 16;
            src_h = (int)d->haut * 16;
            pal_base = (u32)(PAL_SPRITES_BASE + d->palette) * 16u;

            for (x = x0; x < x1; x++) {
                int sx = ((x - sp->x) * src_w) / out_w;
                if (sx >= src_w) sx = src_w - 1;
                if (sp->miroir) sx = src_w - 1 - sx;
                col_base_map[x] = (u16)(d->tuile + (sx >> 4) * d->haut);
                tx_map[x] = (u8)(sx & 15);
            }

            for (y = y0; y < y1; y++) {
                int sy = ((y - sp->y) * src_h) / out_h;
                int ty_tile, ty;
                u32 *dst_row = &framebuffer[y * FB_W];
                if (sy >= src_h) sy = src_h - 1;
                ty_tile = sy >> 4;
                ty = sy & 15;
                for (x = x0; x < x1; x++) {
                    u16 tid = TUILES_SPRITES[col_base_map[x] + ty_tile];
                    u8 tx, byte, c;
                    if (tid == 0 || tid >= tiles_count) continue;
                    tx = tx_map[x];
                    byte = tiles_bin[(u32)tid * 128u + (u32)ty * 8u + (u32)(tx >> 1)];
                    c = (tx & 1) ? (byte >> 4) : (byte & 0x0Fu);
                    if (c) dst_row[x] = pal_rgba[pal_base + c];
                }
            }
        }
    }

    /* Calque fixe 40x28 par-dessus tout (lignes Neo Geo 2..29 -> y = 0..216) */
    if (font_loaded) {
        int row, col, gy, gx;
        for (row = 2; row < 30; row++) {
            int sy0 = (row - 2) * 8;
            for (col = 0; col < FIX_COLS; col++) {
                u8 ch = fix_ch[row][col];
                u32 c1, c2;
                const u8 *gl;
                int sx0;
                if (ch <= 32 || ch >= 128) continue;
                gl = &font_bin[(ch - 32) * 64];
                c1 = pal_rgba[fix_pal[row][col] * 16 + 1];
                c2 = pal_rgba[fix_pal[row][col] * 16 + 2];
                sx0 = col * 8;
                for (gy = 0; gy < 8; gy++) {
                    u32 *dst = &framebuffer[(sy0 + gy) * FB_W + sx0];
                    const u8 *g = &gl[gy * 8];
                    for (gx = 0; gx < 8; gx++) {
                        if (g[gx] == 1) dst[gx] = c1;
                        else if (g[gx] == 2) dst[gx] = c2;
                    }
                }
            }
        }
    }
}

/* ---------------------------------------------------------------- son */

void son_init(void)
{
    js_son_jouer(3);
}

void son_jouer(unsigned char commande)
{
    const Prefs *p = prefs_get();
    if (commande >= SND_MUSIQUE_PROVENCE && commande <= SND_MUSIQUE_TITRE) {
        if (!p->musique) return;
    } else if (commande >= SND_CHOC && commande <= SND_VALIDE) {
        if (!p->bruitages) return;
    }
    js_son_jouer((int)commande);
}

/* ---------------------------------------------------------------- horloge & entrées */

static void maj_entrees(void)
{
    u8 p1 = js_in_p1;
    u8 p2 = js_in_p2;
    u8 st = js_in_stat;

    bios_p1current = p1;
    bios_p1change = (u8)(p1 & ~prev_p1);
    bios_p2current = p2;
    bios_p2change = (u8)(p2 & ~prev_p2);
    bios_statchange = (u8)(st & ~prev_stat);

    if (p1 && p1 == prev_p1) {
        hold_p1++;
        bios_p1repeat = (hold_p1 >= 20 && ((hold_p1 - 20) % 6) == 0) ? p1 : 0;
    } else {
        hold_p1 = 0;
        bios_p1repeat = 0;
    }

    if (p2 && p2 == prev_p2) {
        hold_p2++;
        bios_p2repeat = (hold_p2 >= 20 && ((hold_p2 - 20) % 6) == 0) ? p2 : 0;
    } else {
        hold_p2 = 0;
        bios_p2repeat = 0;
    }

    web_reg_p1cnt = (u8)~p1;
    web_reg_p2cnt = (u8)~p2;
    prev_p1 = p1;
    prev_p2 = p2;
    prev_stat = st;
}

void attendre_image(void)
{
    int packed;
    web_render_frame();
    js_present_frame();
    packed = js_wait_vblank();
    js_in_p1 = (u8)(packed & 0xff);
    js_in_p2 = (u8)((packed >> 8) & 0xff);
    js_in_stat = (u8)((packed >> 16) & 0xff);
    images++;
    maj_entrees();
}

/* ---------------------------------------------------------------- exports WASM */

extern int neopetanque_main(void);

EMSCRIPTEN_KEEPALIVE
int web_load_tiles(const u8 *ptr, int len)
{
    if (!ptr || len < 128) return 0;
    if (tiles_bin) free(tiles_bin);
    tiles_bin = (u8 *)malloc((size_t)len);
    if (!tiles_bin) return 0;
    memcpy(tiles_bin, ptr, (size_t)len);
    tiles_count = (u32)(len / 128);
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int web_load_font(const u8 *ptr, int len)
{
    if (!ptr || len < (int)sizeof(font_bin)) return 0;
    memcpy(font_bin, ptr, sizeof(font_bin));
    font_loaded = 1;
    return 1;
}

EMSCRIPTEN_KEEPALIVE
void web_set_input(int p1, int p2, int stat)
{
    js_in_p1 = (u8)(p1 & 0xff);
    js_in_p2 = (u8)(p2 & 0xff);
    js_in_stat = (u8)(stat & 0xff);
}

EMSCRIPTEN_KEEPALIVE
u32 *web_get_framebuffer(void)
{
    return framebuffer;
}

EMSCRIPTEN_KEEPALIVE
void web_start_game(void)
{
    neopetanque_main();
}
