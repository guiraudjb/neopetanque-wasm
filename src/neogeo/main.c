/* NeoPétanque : écran titre et menu, puis la partie (jeu.c).

   Le BIOS choisit le fonctionnement (réglage MVS ou AES du BIOS, bios_mvs_flag) :
   - AES (console) : main() ne rend jamais la main. Écran titre avec menu ; A ou START lance
     la partie ; démo après 5 s sans rien toucher.
   - MVS (arcade) : main() est le mode attraction (intro de Fanny, titre sans menu, « INSERT COIN », COMMENT JOUER, démo),
     puis rend la main au BIOS. Quand une pièce est insérée, le BIOS appelle main_mvs_title() :
     menu, crédits, compte à rebours ; START prend un crédit (player_start) et lance la partie,
     à un joueur contre le CPU, ou à deux si les deux joueurs ont appuyé. Fin de partie :
     retour au BIOS, qui repart en mode attraction. */
#include <ngdevkit/neogeo.h>
#include "horloge.h"
#include <ngdevkit/bios-ram.h>
#include "video.h"
#include "son.h"
#include "scene.h"
#include "ihm.h"
#include "jeu.h"
#include "aide.h"
#include "intro.h"
#include "cine.h"
#include "classement.h"
#include "prefs.h"
#include "menu.h"
#include <ngdevkit/bios-calls.h>

#define HW_PORTRAITS HW_MONDE           /* 4 portraits de 6 colonnes */
#define HW_LOGO      (HW_MONDE + 24)    /* logo : 18 colonnes */
#define HW_LOGO_BOULE (HW_MONDE + 42)   /* boule qui fait le O de NEO : 2 colonnes */
#define HW_TITRE_ANIM (HW_MONDE + 44)  /* petite scène au sol en bas du titre : 12 colonnes */
#define HW_TITRE_FIN (HW_MONDE + 56)
#define LOGO_X 16
#define LOGO_Y 4
#define SYSTEME_MVS 0x80
#define USER_DEMO 1
#define USER_JEU 2
#ifdef WEB_WASM
#define CREDITS_BCD web_credits_bcd
#else
#define CREDITS_BCD (*(volatile u8 *)0xd00034)     /* crédits du joueur 1 (RAM sauvegardée MVS) */
#endif
#define TEMPS_TITRE (8 * 60)    /* écran titre sans rien toucher avant l'attract mode (8 s) */
#define DEMO_COUPS_MATCH 4      /* démo match : but + 3 boules (rapide) */
#define DEMO_JAUGE 52           /* vitesse de la jauge en démo (dynamique) */
#define DEPART_AUTO 30          /* s : après une pièce, la partie démarre seule (joueur 1) */
#define JAUGE_NORMALE 70        /* images pour remplir la jauge de puissance (1,2 s) */

static volatile u8 depart;      /* START reçu du BIOS : bit 0 joueur 1, bit 1 joueur 2 */
static volatile u8 en_partie;

/* Appelée par le BIOS quand un joueur appuie sur START (sur MVS : seulement s'il a un crédit).
   Les bits laissés dans bios_start_flag font payer un crédit au retour. */
void player_start(void)
{
    if (en_partie) {
        /* Nouveau challenger : le joueur 2 entre pendant une partie à un joueur (il paie son
           crédit : on laisse son bit). Sinon, pas d'entrée en cours de partie. */
        if ((bios_start_flag & 2) && jeu_defi_possible() && !bios_player_mod2) {
            bios_start_flag &= 2;
            bios_player_mod2 = 1;
            jeu_defi();
        } else bios_start_flag = 0;
        return;
    }
    depart |= bios_start_flag & 3;
    if (bios_start_flag & 1) bios_player_mod1 = 1;
    if (bios_start_flag & 2) bios_player_mod2 = 1;
    bios_user_mode = USER_JEU;
}

/* Appelée par le BIOS à chaque pièce insérée. */
void coin_sound(void) { son_jouer(SND_VALIDE); }

static int arcade(void) { return bios_mvs_flag == SYSTEME_MVS; }

/* ---------------------------------------------------------------- logo animé */

/* Couleur Neo Geo éclaircie de k (sur 4 bits par composante). */
static u16 eclaircir(u16 c, u16 k)
{
    u16 r = (u16)((c >> 8) & 15) + k, g = (u16)((c >> 4) & 15) + k, b = (u16)(c & 15) + k;
    if (r > 15) r = 15;
    if (g > 15) g = 15;
    if (b > 15) b = 15;
    return (u16)((c & 0x7000) | (r << 8) | (g << 4) | b);
}

/* Reflet : une bande de lumière descend le long des dégradés du logo (acier de NEO puis or
   de PETANQUE), en éclaircissant leurs couleurs tour à tour. Toutes les 3 s. */
static void logo_reflet(u32 t)
{
    static const u8 BANDES[10] = { 11, 12, 13, 14, 4, 5, 6, 7, 8, 9 };
    u16 pal = (u16)(PAL_SPRITES_BASE + SPRITES[SPR_LOGO_TITRE].palette);
    s16 pos = (s16)(t % 180) / 3 - 2;              /* de -2 à 57 : le reflet passe vite */
    u8 j;
    for (j = 0; j < 10; j++) {
        s16 dist = (s16)j - pos;
        u16 k = 0;
        if (dist < 0) dist = (s16)-dist;
        if (dist < 3) k = (u16)(9 - 3 * dist);
        MMAP_PALBANK1[pal * 16 + BANDES[j]] = eclaircir(PALETTES_SPRITES[SPRITES[SPR_LOGO_TITRE].palette][BANDES[j]], k);
    }
}

/* Logo à l'image t de l'écran titre : il tombe, s'écrase un peu en touchant, rebondit,
   puis flotte doucement ; la boule arrive en roulant et devient le O de NEO. */
static void logo_animer(u32 t)
{
    static const s8 FLOTTE[16] = { 0, 1, 1, 2, 2, 2, 1, 1, 0, -1, -1, -2, -2, -2, -1, -1 };
    s16 y = LOGO_Y, bx;
    u8 vz = 255;
    if (t < 30) {                                   /* chute */
        s32 k = (s32)t * t;
        y = (s16)(-84 + (s32)(LOGO_Y + 84) * k / 900);
    } else if (t < 46) {                            /* écrasement au contact puis retour */
        static const u8 ECRASE[16] = { 200, 185, 180, 190, 205, 220, 240, 255, 255, 250, 246, 244, 246, 250, 255, 255 };
        vz = ECRASE[t - 30];
        y = (s16)(LOGO_Y + ((80 * (255 - vz)) >> 8));   /* le bas du logo reste posé */
    } else {
        y = (s16)(LOGO_Y + FLOTTE[(t / 6) % 16]);
    }
    video_sprite_hv(HW_LOGO, SPR_LOGO_TITRE, LOGO_X, y, 15, vz);

    /* Boule : roule de la gauche à sa place (x = LOGO_X + 62), en tournant. */
    if (t < 40) { video_masquer(HW_LOGO_BOULE, HW_LOGO_BOULE + 2); }
    else {
        u16 phase;
        bx = (s16)(-30 + (s16)(t - 40) * 3);
        if (bx > LOGO_X + 62) bx = LOGO_X + 62;
        phase = (u16)(bx < LOGO_X + 62 ? (u16)(bx + 64) / 5 : (t / 20)) & 3;
        video_sprite(HW_LOGO_BOULE, SPR_LOGO_BOULE_0 + phase, bx, (s16)(y - 1), 191);
    }
    if (t > 60) logo_reflet(t - 60);
}

/* Petite scène au sol, en bas de l'écran titre, qui se répète toutes les 20 s : un cochonnet
   et une boule posés ; une boule arrive en roulant et s'arrête près du but ; un pigeon picore,
   s'envole quand elle approche et revient se poser ; une fois sur deux, un chat traverse.
   Sobre exprès : le bas de l'écran reste lisible quand le menu y est affiché. */
#define SCENE_CYCLE 1200
#define BUT_X 200
#define SOL_Y 212
static void titre_scene(u32 horloge)
{
    u16 hw = HW_TITRE_ANIM, t = (u16)(horloge % SCENE_CYCLE);
    u8 tour = (u8)((horloge / SCENE_CYCLE) & 1);
    s16 bx, px, py;
    /* le but et une boule déjà jouée, avec leur ombre */
    hw = video_sprite_ancre(hw, SPR_OMBRE, BUT_X, SOL_Y + 3, 80);
    hw = video_sprite_ancre(hw, SPR_COCHONNET, BUT_X, SOL_Y, 150);
    hw = video_sprite_ancre(hw, SPR_OMBRE, BUT_X + 34, SOL_Y + 4, 120);
    hw = video_sprite_ancre(hw, SPR_BOULE, BUT_X + 34, SOL_Y + 1, 130);
    /* la boule qui roule : entre à t = 120, freine et s'arrête juste devant le but à t = 300 */
    if (t >= 120 && t < SCENE_CYCLE - 60) {
        u16 u = (u16)(t < 300 ? t - 120 : 180);
        u32 reste = (u32)(180 - u) * (180 - u);           /* freinage : distance restante en carré */
        bx = (s16)(BUT_X - 18 - (s16)((reste * 230) / (180u * 180u)));
        hw = video_sprite_ancre(hw, SPR_OMBRE, bx, SOL_Y + 6, 120);
        hw = video_sprite_ancre(hw, SPR_BOULE, bx, SOL_Y + 3, 130);
    }
    /* le pigeon : picore près du but ; s'envole à t = 250, revient de t = 760 à 860 */
    if (t < 250 || t >= 860) {
        px = (s16)(BUT_X + 70 + ((t / 90) & 1 ? 6 : 0));
        hw = video_sprite_ancre(hw, ((t / 18) & 1) ? SPR_PIGEON_2 : SPR_PIGEON_1, px, SOL_Y + 2, ZOOM_PLEIN);
    } else if (t < 400 || t >= 760) {
        u16 v = t < 400 ? (u16)(t - 250) : (u16)(860 - t);  /* 0 au sol, 150 au loin */
        px = (s16)(BUT_X + 70 + v * 2);
        py = (s16)(SOL_Y - 10 - (s16)(v * 4 / 3));
        hw = video_sprite_ancre(hw, ((t / 6) & 1) ? SPR_OISEAU_VOL_2 : SPR_OISEAU_VOL_1, px, py, ZOOM_PLEIN);
    }
    /* le chat, un cycle sur deux : traverse de gauche à droite en bas de l'écran */
    if (tour && t >= 450 && t < 950) {
        bx = (s16)(-30 + (s16)((t - 450) * 3 / 4));
        hw = video_sprite_ancre(hw, ((t / 12) & 1) ? SPR_CHAT_2 : SPR_CHAT_1, bx, SOL_Y + 10, ZOOM_PLEIN);
    }
    video_masquer(hw, HW_TITRE_FIN);
}

static OptionsJeu options = { MODE_1J, FORMATION_TAT, TERRAIN_TERRE, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 13, 0, 0, 0 };
static u8 choix_mvs = 0;        /* 0: MODE HISTOIRE, 1: MATCH LIBRE, 2: EPREUVE BONUS */

static void afficher_menu_mvs(void)
{
    static const char *const CHOIX_MVS[3] = { "MODE HISTOIRE", "MATCH LIBRE", "EPREUVE BONUS" };
    u8 i;
    for (i = 0; i < 3; i++) {
        u8 y = (u8)(19 + i * 2);
        u8 pal = i == choix_mvs ? PAL_JAUNE : PAL_BLANC;
        ihm_centre(y, pal, CHOIX_MVS[i]);
        if (i == choix_mvs) ihm_texte(11, y, PAL_JAUNE, ">");
    }
}

/* Écran titre épuré.
   - AES (menu=1) : logo, 4 portraits, scène au sol, « APPUYEZ SUR START OU A » (15 s -> attraction).
   - MVS attraction (menu=0) : « INSERT COIN » / « PRESS START » (15 s -> attraction).
   - MVS crédité (menu=1) : 3 choix arcade valides + compte à rebours 30 s.
   Renvoie 1 si le joueur valide, 0 si inactivité (attraction). */
static int ecran_titre(u8 menu)
{
    u8 titre_arcade = menu && arcade();
    u16 hw = HW_PORTRAITS, i;
    u32 horloge = 0, inactif = 0;
    son_jouer(SND_MUSIQUE_TITRE);              /* « Partie de plaisir », en boucle */
    ihm_effacer();
    scene_vider();
    scene_decor(options.terrain);
    for (i = 0; i < 4; i++)                    /* Fanny, Marius, Kader, Lucien */
        hw = video_sprite(hw, SPR_PORTRAIT_FANNY + i, (s16)(24 + i * 76), 81, 143);
    depart = 0;
    if (titre_arcade) {
        choix_mvs = 0;
        afficher_menu_mvs();
    }
    attendre_image();

    for (;;) {
        u8 a = menu ? (u8)(bios_p1change | bios_p2change) : 0;
        logo_animer(horloge);
        horloge++;
        if (menu && !arcade()) {                   /* AES : START ou A ouvre le Menu Principal */
            u8 st = bios_statchange;
            if (st & CNT_START1) depart |= 1;
            if (st & CNT_START2) depart |= 2;
        }
        if (depart) { son_jouer(SND_VALIDE); break; }
        if (!titre_arcade) {                       /* texte clignotant épuré sur l'écran titre */
            if (horloge % 60 == 1)
                ihm_centre(22, PAL_JAUNE,
                           !menu ? (CREDITS_BCD ? "PRESS START" : "INSERT COIN")
                                 : "APPUYEZ SUR START OU A");
            if (horloge % 60 == 31) ihm_effacer_ligne(22);
        }
        titre_scene(horloge);
        /* CREDIT n ; INSERT COIN clignotant, sauf en attraction où il est déjà au centre */
        if (arcade()) ihm_credits(horloge, menu);
        if (titre_arcade && horloge % 60 == 1) {   /* compte à rebours avant le départ automatique */
            char buf[32], *q = buf;
            const char *e = "START : JOUER   ";
            u32 reste = DEPART_AUTO - horloge / 60;
            while (*e) *q++ = *e++;
            ihm_entier(q, (int32_t)reste, 2);
            ihm_centre(26, reste <= 5 ? PAL_ROUGE : PAL_BLEU, buf);
            if (reste <= 5 && reste) son_jouer(SND_BIP);
        }
        if (titre_arcade && horloge >= DEPART_AUTO * 60u) {
            /* Temps écoulé : le joueur 1 part sur son crédit, comme s'il avait appuyé sur START. */
            if (CREDITS_BCD) { bios_credit_dec1 = 0x01; bios_credit_down(); }
            depart = 1;
            bios_player_mod1 = 1;
            bios_user_mode = USER_JEU;
        }
        if (a) inactif = 0;
        else if (!titre_arcade && ++inactif > TEMPS_TITRE) break;   /* 15 s sans rien : attraction */
        if (titre_arcade) {
            if (a & CNT_UP)   { choix_mvs = choix_mvs == 0 ? 2 : (u8)(choix_mvs - 1); afficher_menu_mvs(); son_jouer(SND_BIP); }
            if (a & CNT_DOWN) { choix_mvs = choix_mvs == 2 ? 0 : (u8)(choix_mvs + 1); afficher_menu_mvs(); son_jouer(SND_BIP); }
        }
        if ((a & CNT_A) && !arcade()) { son_jouer(SND_VALIDE); break; }
        attendre_image();
    }
    options.graine = horloge * 2654435761u + 1;
    video_masquer(HW_PORTRAITS, HW_TITRE_FIN);
    ihm_effacer();
    return depart || (menu && !arcade() && inactif <= TEMPS_TITRE);
}

#ifndef DEMO_DEPART
#define DEMO_DEPART 0       /* make rom DEMO=n : commence la revue des démos à la n-ième */
#endif
static u16 num_demo = DEMO_DEPART;

static void initialiser(void)
{
    MMAP_PALBANK1[4095] = 0x0000;
    prefs_init();
    video_charger_palettes();
    son_init();
    attendre_image();          /* une commande son par image au plus */
    video_masquer(1, HW_MAX);
    ihm_init();
}

/* Une partie jusqu'au bout (sans libérer les joueurs : voir liberer). */
static void jouer(const OptionsJeu *o)
{
    en_partie = !(o->mode == MODE_DEMO || o->demo_auto);
    if (en_partie) bios_user_mode = USER_JEU;
    jeu_demarrer(o);
    while (!jeu_image()) attendre_image();
    en_partie = 0;
}

/* Fin de la session de jeu : les joueurs sont libérés auprès du BIOS. */
static void liberer(void)
{
    bios_player_mod1 = bios_player_mod2 = 0;
    bios_user_mode = USER_DEMO;
}

/* Démo courte et dynamique :
   1) 1 séquence rapide de match pétanque (but + 3 boules, en tournant terrain/formation/équipes) ;
   2) les 3 niveaux bonus à la suite (Tir de précision, Tir sur la souche, Tir de l'œuf),
      1 coup spectaculaire chacun sur les 3 terrains.
   A (ou START en AES) interrompt immédiatement. */
static void demo(void)
{
    u8 e;
    {
        OptionsJeu d = options;
        d.mode = MODE_DEMO;
        d.demo_auto = 1;
        d.coups_max = DEMO_COUPS_MATCH;
        d.niveau = 2;
        d.terrain = (u8)(num_demo % NB_TERRAINS);
        d.formation = (u8)((num_demo / NB_TERRAINS + num_demo) % 3);
        d.distribution = (u8)(num_demo % 4);
        d.menes_max = 1;
        d.manette_j2 = 0;
        d.vif = 1;
        d.aux_points = d.challenger = d.sans_chrono = 0;
        d.cible = 13;
        d.jauge = DEMO_JAUGE;
        d.arcade = (u8)arcade();
        d.graine = options.graine + num_demo * 977u;
        num_demo++;
        jouer(&d);
        if (jeu_interrompu()) return;
    }
    for (e = 0; e < NB_EPREUVES; e++) {
        OptionsJeu b = options;
        b.mode = MODE_BONUS;
        b.epreuve = e;
        b.demo_auto = 1;
        b.coups_max = 1;
        b.formation = FORMATION_TAT;
        b.terrain = (u8)(e % NB_TERRAINS);
        b.manette_j2 = 0;
        b.vif = 1;
        b.aux_points = b.challenger = b.sans_chrono = 0;
        b.menes_max = 0;
        b.cible = 13;
        b.jauge = DEMO_JAUGE;
        b.arcade = (u8)arcade();
        b.graine = options.graine + (num_demo + e) * 4099u;
        jouer(&b);
        if (jeu_interrompu()) return;
    }
}

/* ---------------------------------------------------------------- mode histoire

   Arcade à un joueur (et mode HISTOIRE du menu sur AES) : Fanny affronte les adversaires l'un
   après l'autre, du plus facile au plus fort, chacun sur son terrain. Un match se joue en
   5 mènes au plus : il faut faire 13 points ou mener au score après la 5e mène (égalité : mène
   décisive). Chaque adversaire a son gros plan animé avant le match ; la jauge de puissance
   va plus vite à chaque adversaire. Perdu : on peut continuer (crédit sur MVS). Le joueur 2
   peut entrer à tout moment (START) : panneau « NOUVEAU CHALLENGER ! » et match à deux. */
#define MENES_ARCADE   5
#define JAUGE_DEUX     55           /* arcade à deux joueurs */
#define NB_ADVERSAIRES 3
static const u8 ADVERSAIRES[NB_ADVERSAIRES] = { MARIUS, LUCIEN, KADER };
static const u8 TERRAINS_HISTOIRE[NB_ADVERSAIRES] = { TERRAIN_TERRE, TERRAIN_GRAVIER, TERRAIN_SABLE };
static const u8 JAUGES_HISTOIRE[NB_ADVERSAIRES] = { 60, 50, 42 };
static const char *const NOMS_PERSOS[NB_PERSOS] = { "FANNY", "MARIUS", "KADER", "LUCIEN" };

static void copier(char **q, const char *t) { while (*t) *(*q)++ = *t++; **q = 0; }

static void options_arcade(OptionsJeu *o)
{
    o->vif = 1;
    o->menes_max = MENES_ARCADE;
    o->aux_points = 1;
    o->challenger = 0;
    o->cible = 13;
    o->sans_chrono = 0;
    o->demo_auto = 0;
    o->coups_max = 0;
}

/* Le joueur 2 a appuyé sur START : match à deux, il prend le personnage de l'adversaire.
   Renvoie le gagnant (0 : le joueur 1). */
static int match_challenger(u8 adversaire)
{
    OptionsJeu o = options;
    intro_challenger();
    options_arcade(&o);
    o.mode = MODE_2J;
    o.formation = FORMATION_TAT;
    o.challenger = (u8)(adversaire + 1);
    o.manette_j2 = 0;
    o.jauge = JAUGE_DEUX;
    o.arcade = (u8)arcade();
    jouer(&o);
    return jeu_resultat();
}

/* Perdu : 10 s pour continuer (START avec un crédit sur MVS ; A ou START sur AES). */
static int continuer(void)
{
    u16 t;
    ihm_effacer();
    scene_vider();
    scene_cacher_decor();
    depart = 0;
    son_jouer(SND_DECEPTION);
    for (t = 0; t < 600; t++) {
        if (t % 60 == 0) {
            char buf[24], *q = buf;
            copier(&q, "CONTINUER ? ");
            ihm_entier(q, 9 - t / 60, 1);
            ihm_centre(12, PAL_JAUNE, buf);
            ihm_centre(15, PAL_BLANC, arcade() ? (CREDITS_BCD ? "START : CONTINUER" : "INSERT COIN") : "A OU START : CONTINUER");
            if (t) son_jouer(SND_BIP);
        }
        if (arcade()) ihm_credits(t, 1);
        if (arcade() ? (depart != 0) : ((bios_p1change & CNT_A) || (bios_statchange & (CNT_START1 | CNT_START2)))) {
            son_jouer(SND_VALIDE);
            ihm_effacer();
            return 1;
        }
        attendre_image();
    }
    ihm_centre(12, PAL_ROUGE, "GAME OVER");
    ihm_effacer_ligne(15);
    for (t = 0; t < 180; t++) attendre_image();
    ihm_effacer();
    return 0;
}

/* Tous les adversaires battus : Fanny championne. */
static void victoire_finale(void)
{
    u16 t;
    intro_perso(FANNY, "TOUS LES ADVERSAIRES SONT BATTUS !", "FANNY EST LA CHAMPIONNE");
    scene_vider();
    son_jouer(SND_OVATION);
    for (t = 0; t < 240; t++) {
        video_sprite(HW_MONDE, SPR_CINE_TXT_CHAMPION, 32, (s16)(t < 20 ? -48 + t * 4 : 32), ZOOM_PLEIN);
        if (t == 30) ihm_centre(12, PAL_JAUNE, "BRAVO !");
        if (t == 40) ihm_centre(15, PAL_BLANC, "MERCI D'AVOIR JOUE");
        attendre_image();
    }
    video_masquer(HW_MONDE, HW_HUD);
    ihm_effacer();
}

/* ---------------------------------------------------------------- score de la partie

   100 points par point de pétanque marqué, moins 100 par point encaissé, à chaque match
   joué (perdu compris) ; plus les bonus des beaux coups et des épreuves. Jamais négatif. */
#define POINTS_PAR_POINT 100
static s32 score_partie;

static void ajouter_score(s32 v)
{
    score_partie += v;
    if (score_partie < 0) score_partie = 0;
}

/* Une ligne « LIBELLE ........ VALEUR » du bilan. */
static void ligne_bilan(u8 y, u8 pal, const char *libelle, s32 v, u8 signe)
{
    char buf[16], *q = buf;
    if (signe && v >= 0) *q++ = '+';
    if (v < 0) { *q++ = '-'; v = -v; }
    ihm_entier(q, v, 1);
    ihm_texte(6, y, pal, libelle);
    {
        u8 n = 0;
        while (buf[n]) n++;
        ihm_texte((u8)(34 - n), y, pal, buf);
    }
}

/* Bilan après un match : points marqués et encaissés, bonus, score du match et total. */
static void bilan_match(u8 adv, u8 marques, u8 encaisses, u16 bonus, u8 gagne)
{
    u16 t;
    s32 match = (s32)marques * POINTS_PAR_POINT - (s32)encaisses * POINTS_PAR_POINT + bonus;
    char buf[32], *q = buf;
    ajouter_score(match);
    ihm_effacer();
    scene_vider();
    scene_cacher_decor();
    video_masquer(HW_MONDE, HW_MAX);
    copier(&q, "FANNY ");
    q = ihm_entier(q, marques, 1);
    copier(&q, " - ");
    q = ihm_entier(q, encaisses, 1);
    copier(&q, " ");
    copier(&q, NOMS_PERSOS[adv]);
    ihm_centre(4, gagne ? PAL_JAUNE : PAL_ROUGE, gagne ? "MATCH GAGNE !" : "MATCH PERDU");
    ihm_centre(7, PAL_BLANC, buf);
    for (t = 0; t < 330; t++) {
        if (t == 20) { ligne_bilan(11, PAL_BLANC, "POINTS MARQUES", (s32)marques * POINTS_PAR_POINT, 1); son_jouer(SND_BIP); }
        if (t == 40) { ligne_bilan(13, PAL_BLANC, "POINTS ENCAISSES", -(s32)encaisses * POINTS_PAR_POINT, 1); son_jouer(SND_BIP); }
        if (t == 60) { ligne_bilan(15, PAL_BLEU, "BONUS DES BEAUX COUPS", bonus, 1); son_jouer(SND_BIP); }
        if (t == 90) { ligne_bilan(18, PAL_JAUNE, "SCORE DU MATCH", match, 1); son_jouer(SND_VALIDE); }
        if (t == 110) ligne_bilan(21, PAL_JAUNE, "SCORE TOTAL", score_partie, 0);
        if (t > 120 && ((bios_p1change | bios_p2change) & CNT_A)) break;
        attendre_image();
    }
    ihm_effacer();
}

/* Épreuve bonus entre deux adversaires : présentation, 5 boules, points au total. */
static const u8 EPREUVES[NB_ADVERSAIRES] = { EPREUVE_PRECISION, EPREUVE_SOUCHE, EPREUVE_OEUF };
static const char *const EXPLICATIONS[NB_EPREUVES][2] = {
    { "TIR DE PRECISION", "TOUCHER LA BOULE DANS LE CERCLE" },
    { "TIR SUR LA SOUCHE", "FAIRE TOMBER LA BOULE POSEE DESSUS" },
    { "TIR DE L'OEUF", "CASSER L'OEUF POSE SUR LA BUCHE" },
};
static void epreuve_bonus(u8 rang)
{
    OptionsJeu o = options;
    u8 e = EPREUVES[rang % NB_ADVERSAIRES];
    u16 t;
    char buf[32], *q;
    ihm_effacer();
    scene_vider();
    scene_cacher_decor();
    son_jouer(SND_MUSIQUE_INTRO);
    for (t = 0; t < 220; t++) {
        s16 x = t < 24 ? (s16)(320 - t * 12) : 32;
        video_masquer(video_sprite(HW_MONDE, SPR_CINE_TXT_BONUS, x, 40, ZOOM_PLEIN), HW_HUD);
        if (t == 30) ihm_centre(15, PAL_JAUNE, EXPLICATIONS[e][0]);
        if (t == 40) ihm_centre(17, PAL_BLANC, EXPLICATIONS[e][1]);
        if (t == 50) ihm_centre(20, PAL_BLEU, "5 BOULES AU FER : VISEZ UN PEU AU-DELA");
        if (t > 60 && ((bios_p1change | bios_p2change) & CNT_A)) break;
        attendre_image();
    }
    video_masquer(HW_MONDE, HW_HUD);
    ihm_effacer();
    options_arcade(&o);
    o.mode = MODE_BONUS;
    o.epreuve = e;
    o.formation = FORMATION_TAT;
    o.terrain = TERRAINS_HISTOIRE[rang % NB_ADVERSAIRES];
    o.jauge = JAUGES_HISTOIRE[rang % NB_ADVERSAIRES];
    o.arcade = (u8)arcade();
    o.graine = options.graine + rang * 104729u;
    jouer(&o);
    if (jeu_resultat() == RES_QUITTER) return;
    ajouter_score(jeu_bonus());
    q = buf;
    copier(&q, "SCORE TOTAL ");
    ihm_entier(q, score_partie, 1);
    ihm_centre(21, PAL_JAUNE, buf);
    for (t = 0; t < 120; t++) {
        if (t > 20 && (((bios_p1change | bios_p2change) & (CNT_A | CNT_B)) || (bios_statchange & (CNT_START1 | CNT_START2))))
            break;
        attendre_image();
    }
    ihm_effacer();
}

/* Épreuve bonus jouée librement depuis le menu (hors Mode Histoire). */
static void epreuve_libre(void)
{
    OptionsJeu o = options;
    u16 t;
    u8 e = o.epreuve % NB_EPREUVES;
    ihm_effacer();
    scene_vider();
    scene_cacher_decor();
    son_jouer(SND_MUSIQUE_INTRO);
    for (t = 0; t < 200; t++) {
        s16 x = t < 24 ? (s16)(320 - t * 12) : 32;
        video_masquer(video_sprite(HW_MONDE, SPR_CINE_TXT_BONUS, x, 40, ZOOM_PLEIN), HW_HUD);
        if (t == 25) ihm_centre(15, PAL_JAUNE, EXPLICATIONS[e][0]);
        if (t == 35) ihm_centre(17, PAL_BLANC, EXPLICATIONS[e][1]);
        if (t == 45) ihm_centre(20, PAL_BLEU, "5 BOULES AU FER : VISEZ UN PEU AU-DELA");
        if (t > 45 && (((bios_p1change | bios_p2change) & CNT_A) || (bios_statchange & (CNT_START1 | CNT_START2))))
            break;
        attendre_image();
    }
    video_masquer(HW_MONDE, HW_HUD);
    ihm_effacer();
    options_arcade(&o);
    o.mode = MODE_BONUS;
    o.epreuve = e;
    o.formation = FORMATION_TAT;
    o.jauge = arcade() ? 55 : prefs_vitesse_jauge(prefs_get()->jauge);
    o.sans_chrono = (!arcade() && prefs_get()->chrono == CHRONO_SANS) ? 1 : 0;
    o.arcade = (u8)arcade();
    jouer(&o);
}

static void histoire(void)
{
    u8 rang = 0;
    score_partie = 0;
    while (rang < NB_ADVERSAIRES) {
        u8 adv = ADVERSAIRES[rang];
        char l1[24], l2[32], *q;
        OptionsJeu o = options;
        int r;
        q = l1; copier(&q, "MATCH "); q = ihm_entier(q, rang + 1, 1); copier(&q, " / 3");
        q = l2; copier(&q, "FANNY CONTRE "); copier(&q, NOMS_PERSOS[adv]);
        intro_perso(adv, l1, l2);
        options_arcade(&o);
        o.mode = MODE_HISTOIRE;
        o.formation = FORMATION_TAT;
        o.adversaire = adv;
        o.niveau = (u8)(rang + 1);
        o.terrain = TERRAINS_HISTOIRE[rang];
        o.jauge = JAUGES_HISTOIRE[rang];
        o.arcade = (u8)arcade();
        o.graine = options.graine + rang * 7919u;
        jouer(&o);
        r = jeu_resultat();
        if (r == RES_QUITTER) return;
        if (r == RES_DEFI) {
            int mr = match_challenger(adv);
            if (mr == RES_QUITTER) return;
            if (mr != 0 && !continuer()) break;      /* défaite face au challenger : proposer Continuer */
            continue;                                /* reprend son match contre adv */
        }
        bilan_match(adv, jeu_points(0), jeu_points(1), jeu_bonus(), r == 0);
        if (r == 0) {
            epreuve_bonus(rang);                     /* épreuve bonus après chaque victoire */
            if (jeu_resultat() == RES_QUITTER) return;
            rang++;
            continue;
        }
        if (!continuer()) break;
    }
    if (rang >= NB_ADVERSAIRES) victoire_finale();
    classement_fin_partie((u32)score_partie, options.manette_j2);
}

/* Partie libre (1J ou 2J) avec gestion propre du Nouveau Challenger (RES_DEFI). */
static void partie_libre(void)
{
    OptionsJeu o = options;
    o.challenger = 0;
    o.arcade = (u8)arcade();
    jouer(&o);
    if (jeu_resultat() == RES_DEFI)
        match_challenger(LUCIEN);
}

static void executer_action(MenuAction act)
{
    if (act == MENU_HISTOIRE) histoire();
    else if (act == MENU_PARTIE_LIBRE) partie_libre();
    else if (act == MENU_EPREUVE_BONUS) epreuve_libre();
    liberer();
}

#ifdef WEB_WASM
int neopetanque_main(void)
#else
int main(void)
#endif
{
    initialiser();
    bios_user_mode = USER_DEMO;
    if (arcade()) {
        /* MVS, mode attraction : intro, titre, aide, classement, démo, puis retour au BIOS. */
        intro_fanny();
        ecran_titre(0);
        aide_jouer(0, 0);
        classement_afficher(240, -1, 0);
        demo();
        return 0;
    }
#ifdef CINE_ESSAI
    scene_decor(0);
    cine_tir(CINE_CARREAU, 1, 0);
    cine_tir(CINE_PATINE, 0, 0);
    cine_tir(CINE_CHOC, 0, 0);
    cine_point(CINE_BIBERON, 0);
    cine_point(CINE_PARFAIT, 0);
    cine_point(CINE_DEVANT, 0);
#endif
#ifdef EPREUVE_ESSAI
    options.graine = 1234;
    score_partie = 0;
    if (EPREUVE_ESSAI < NB_EPREUVES) epreuve_bonus(EPREUVE_ESSAI);
    else score_partie = 12345;          /* make rom EPREUVE=9 : saisie des initiales directement */
    classement_fin_partie((u32)score_partie, 0);
#endif
    intro_fanny();              /* AES : l'intro une fois, à l'allumage */
    for (;;) {                  /* AES : boucle sans fin */
        if (ecran_titre(1)) {
            for (;;) {
                MenuAction act = menu_principal_aes(&options, &options.graine);
                if (act == MENU_RETOUR_TITRE) break;
                executer_action(act);
                son_jouer(SND_MUSIQUE_TITRE);
            }
        } else if (!aide_jouer(1, 0) && !classement_afficher(240, -1, 1)) {
            demo();             /* COMMENT JOUER, le classement, puis la démo ; A/B/START : retour au titre */
        }
    }
    return 0;
}

/* MVS : appelée par le BIOS après l'insertion d'une pièce. */
int main_mvs_title(void)
{
    initialiser();
    ecran_titre(1);             /* 3 choix arcade valides + START ou compte à rebours 30 s */
    options.manette_j2 = depart == 2;
    options.arcade = 1;
    if ((depart & 3) == 3) {
        if (menu_partie_libre(&options, 1, 1, 0, &options.graine))
            executer_action(MENU_PARTIE_LIBRE);
        else
            liberer();
    } else if (choix_mvs == 1) {
        if (menu_partie_libre(&options, 1, 0, options.manette_j2, &options.graine))
            executer_action(MENU_PARTIE_LIBRE);
        else
            executer_action(MENU_HISTOIRE);
    } else if (choix_mvs == 2) {
        if (menu_epreuves(&options, 1, options.manette_j2, &options.graine))
            executer_action(MENU_EPREUVE_BONUS);
        else
            executer_action(MENU_HISTOIRE);
    } else {
        executer_action(MENU_HISTOIRE);
    }
    return 0;
}
