/* Menus hiérarchisés de Neo Pétanque : navigation unifiée (A:Valider, B:Retour, START:Lancer). */
#include <ngdevkit/neogeo.h>
#include <ngdevkit/bios-ram.h>
#include "horloge.h"
#include "video.h"
#include "son.h"
#include "scene.h"
#include "ihm.h"
#include "aide.h"
#include "classement.h"
#include "prefs.h"
#include "menu.h"

#define HW_MENU_SPR HW_MONDE

static const char *const FORMATIONS[3] = { "TETE-A-TETE", "DOUBLETTE  ", "TRIPLETTE  " };
static const char *const NIVEAUX[4]    = { "DEBUTANT   ", "AMATEUR    ", "CONFIRME   ", "CHAMPION   " };
static const char *const EQUIPES[4]    = { "FANNY  (TIREUSE) ", "MARIUS (POINTEUR)", "KADER  (TIREUR)  ", "LUCIEN (POINTEUR)" };
static const char *const FORMATS[NB_FORMATS] = { "13 POINTS  ", "11 POINTS  ", "5 MENES    " };
static const char *const NOMS_EPREUVES[NB_EPREUVES] = { "TIR DE PRECISION ", "TIR SUR LA SOUCHE", "TIR DE L'OEUF    " };
static const char *const DESC_EPREUVES[NB_EPREUVES] = {
    "TOUCHER LA BOULE DANS LE CERCLE",
    "FAIRE TOMBER LA BOULE DE LA SOUCHE",
    "CASSER L'OEUF POSE SUR LA BUCHE"
};

static u8 lire_front(u8 manette_j2)
{
    return manette_j2 ? bios_p2change : (u8)(bios_p1change | bios_p2change);
}

static void vider_ecran_menu(void)
{
    ihm_effacer();
    scene_vider();
    video_masquer(HW_MONDE, HW_MAX);
}

/* ---------------------------------------------------------------- Options (4 onglets) */

static void options_dessiner(u8 onglet, u8 ligne, u8 confirm)
{
    static const char *const ONGLETS[4] = { "AUDIO", "GAMEPLAY", "AFFICHAGE", "DONNEES" };
    static const u8 ONGLET_X[4] = { 2, 10, 21, 32 };
    const Prefs *p = prefs_get();
    u8 i;

    ihm_effacer();
    ihm_centre(2, PAL_JAUNE, "=== OPTIONS ===");
    for (i = 0; i < 4; i++) {
        u8 pal = (i == onglet) ? (ligne == 0 ? PAL_JAUNE : PAL_BLEU) : PAL_BLANC;
        if (i == onglet) ihm_texte((u8)(ONGLET_X[i] - 1), 5, pal, "[");
        ihm_texte(ONGLET_X[i], 5, pal, ONGLETS[i]);
        {
            u8 n = 0;
            while (ONGLETS[i][n]) n++;
            if (i == onglet) ihm_texte((u8)(ONGLET_X[i] + n), 5, pal, "]");
        }
    }

    if (onglet == 0) {
        static const char *const LIB[2] = { "MUSIQUE", "BRUITAGES" };
        const char *val[2];
        val[0] = p->musique ? "OUI" : "NON";
        val[1] = p->bruitages ? "OUI" : "NON";
        for (i = 0; i < 2; i++) {
            u8 y = (u8)(10 + i * 3);
            u8 pal = (ligne == i + 1) ? PAL_JAUNE : PAL_BLANC;
            ihm_texte(6, y, pal, LIB[i]);
            ihm_texte(24, y, pal, "<");
            ihm_texte(27, y, pal, val[i]);
            ihm_texte(33, y, pal, ">");
        }
    } else if (onglet == 1) {
        static const char *const LIB[4] = { "FORMAT DEFAUT", "CHRONO COUP", "VITESSE JAUGE", "DEFI J2 EN 1J" };
        static const char *const CHR[NB_CHRONOS] = { "20 SEC ", "12 SEC ", "SANS   " };
        static const char *const JAU[NB_JAUGES]  = { "LENTE  ", "NORMALE", "RAPIDE " };
        const char *val[4];
        val[0] = FORMATS[p->format];
        val[1] = CHR[p->chrono];
        val[2] = JAU[p->jauge];
        val[3] = p->defi_1j ? "OUI    " : "NON    ";
        for (i = 0; i < 4; i++) {
            u8 y = (u8)(9 + i * 3);
            u8 pal = (ligne == i + 1) ? PAL_JAUNE : PAL_BLANC;
            ihm_texte(4, y, pal, LIB[i]);
            ihm_texte(21, y, pal, "<");
            ihm_texte(23, y, pal, val[i]);
            ihm_texte(36, y, pal, ">");
        }
    } else if (onglet == 2) {
        static const char *const LIB[4] = { "CINEMATIQUES", "RALENTI CARREAU", "AIDES VISEE", "REDUCTION FLASHS" };
        static const char *const AID[NB_AIDES] = { "COMPLETES  ", "CARTE SEULE", "AUCUNE     " };
        const char *val[4];
        val[0] = p->cinematiques ? "OUI        " : "NON        ";
        val[1] = p->ralenti ? "OUI        " : "NON        ";
        val[2] = AID[p->aides_visee];
        val[3] = p->reduire_flashs ? "OUI        " : "NON        ";
        for (i = 0; i < 4; i++) {
            u8 y = (u8)(9 + i * 3);
            u8 pal = (ligne == i + 1) ? PAL_JAUNE : PAL_BLANC;
            ihm_texte(3, y, pal, LIB[i]);
            ihm_texte(22, y, pal, "<");
            ihm_texte(24, y, pal, val[i]);
            ihm_texte(36, y, pal, ">");
        }
    } else {
        static const char *const LIB[2] = { "EFFACER LE CLASSEMENT", "REINITIALISER OPTIONS" };
        for (i = 0; i < 2; i++) {
            u8 y = (u8)(10 + i * 4);
            u8 pal = (ligne == i + 1) ? PAL_JAUNE : PAL_BLANC;
            ihm_centre(y, pal, LIB[i]);
            if (ligne == i + 1) ihm_texte(6, y, PAL_JAUNE, ">");
        }
        if (confirm == 1)
            ihm_centre(19, PAL_ROUGE, "CONFIRMER ?  A:OUI   B:NON");
        else if (confirm == 2)
            ihm_centre(19, PAL_JAUNE, "OPERATION EFFECTUEE !");
    }

    ihm_centre(24, PAL_BLEU, "C D:ONGLET   GAUCHE DROITE:REGLER");
    ihm_centre(26, PAL_BLEU, "B : SAUVEGARDER ET RETOUR");
}

static u8 options_nb_lignes(u8 onglet)
{
    return (onglet == 0 || onglet == 3) ? 2 : 4;
}

void menu_options(void)
{
    u8 onglet = 0, ligne = 1, confirm = 0;
    vider_ecran_menu();
    scene_cacher_decor();
    options_dessiner(onglet, ligne, confirm);
    attendre_image();

    for (;;) {
        u8 c = lire_front(0);
        u8 max_l = options_nb_lignes(onglet);
        if (confirm == 1) {
            if (c & CNT_A) {
                if (ligne == 1) classement_reinitialiser();
                else {
                    prefs_reinitialiser();
                    son_jouer(SND_MUSIQUE_TITRE);
                }
                son_jouer(SND_VALIDE);
                confirm = 2;
                options_dessiner(onglet, ligne, confirm);
            } else if (c & CNT_B) {
                son_jouer(SND_BIP);
                confirm = 0;
                options_dessiner(onglet, ligne, confirm);
            }
            attendre_image();
            continue;
        }
        if (c & CNT_B) {
            prefs_sauvegarder();
            son_jouer(SND_BIP);
            break;
        }
        if (c & (CNT_C | CNT_D)) {
            onglet = (u8)((onglet + 4 + ((c & CNT_D) ? 1 : -1)) % 4);
            ligne = 1;
            confirm = 0;
            son_jouer(SND_BIP);
            options_dessiner(onglet, ligne, confirm);
        } else if (c & CNT_UP) {
            ligne = ligne == 0 ? max_l : (u8)(ligne - 1);
            confirm = 0;
            son_jouer(SND_BIP);
            options_dessiner(onglet, ligne, confirm);
        } else if (c & CNT_DOWN) {
            ligne = ligne >= max_l ? 0 : (u8)(ligne + 1);
            confirm = 0;
            son_jouer(SND_BIP);
            options_dessiner(onglet, ligne, confirm);
        } else if (c & (CNT_LEFT | CNT_RIGHT | CNT_A)) {
            int sens = (c & CNT_LEFT) ? -1 : 1;
            confirm = 0;
            if (ligne == 0) {
                if (c & (CNT_LEFT | CNT_RIGHT)) {
                    onglet = (u8)((onglet + 4 + sens) % 4);
                    son_jouer(SND_BIP);
                    options_dessiner(onglet, ligne, confirm);
                }
            } else if (onglet == 3) {
                if (c & CNT_A) {
                    confirm = 1;
                    son_jouer(SND_BIP);
                    options_dessiner(onglet, ligne, confirm);
                }
            } else {
                Prefs *p = prefs_edit();
                if (onglet == 0) {
                    if (ligne == 1) {
                        p->musique = !p->musique;
                        if (p->musique) son_jouer(SND_MUSIQUE_TITRE);
                        else son_jouer(SND_MUSIQUE_STOP);
                    } else {
                        p->bruitages = !p->bruitages;
                    }
                } else if (onglet == 1) {
                    if (ligne == 1) p->format = (u8)((p->format + NB_FORMATS + sens) % NB_FORMATS);
                    else if (ligne == 2) p->chrono = (u8)((p->chrono + NB_CHRONOS + sens) % NB_CHRONOS);
                    else if (ligne == 3) p->jauge = (u8)((p->jauge + NB_JAUGES + sens) % NB_JAUGES);
                    else p->defi_1j = !p->defi_1j;
                } else {
                    if (ligne == 1) p->cinematiques = !p->cinematiques;
                    else if (ligne == 2) p->ralenti = !p->ralenti;
                    else if (ligne == 3) p->aides_visee = (u8)((p->aides_visee + NB_AIDES + sens) % NB_AIDES);
                    else p->reduire_flashs = !p->reduire_flashs;
                }
                prefs_sauvegarder();
                if (!(onglet == 0 && ligne == 1)) son_jouer(SND_BIP);
                options_dessiner(onglet, ligne, confirm);
            }
        }
        attendre_image();
    }
    vider_ecran_menu();
}

/* ---------------------------------------------------------------- Classement & Joueurs (2 onglets) */

static void classement_joueurs_dessiner(u8 onglet, u8 perso)
{
    static const char *const NOMS[NB_PERSOS] = { "FANNY", "MARIUS", "KADER", "LUCIEN" };
    static const char *const STYLES[NB_PERSOS] = { "TIREUSE POLYVALENTE", "POINTEUR DE PRECISION", "TIREUR D'ELITE", "POINTEUR REGULIER" };
    static const char *const STAT_PT[NB_PERSOS] = { "***--  (X 1.1)", "*****  (X 0.7)", "**---  (X 1.3)", "****-  (X 0.8)" };
    static const char *const STAT_TR[NB_PERSOS] = { "****-  (X 0.9)", "**---  (X 1.3)", "*****  (X 0.7)", "***--  (X 1.2)" };
    static const char *const BIO[NB_PERSOS] = {
        "EQUILIBREE, A L'AISE AU TIR AU FER",
        "REDOUTABLE AU POINT PRES DU BUT",
        "FRAPPE SECHE POUR LES CARREAUX",
        "REGULIER SUR TOUS LES TERRAINS"
    };
    u16 hw = (u16)(HW_MENU_SPR + 28);
    u8 i;

    ihm_effacer();
    video_masquer(hw, HW_MAX);
    ihm_centre(2, PAL_JAUNE, "=== CLASSEMENT ET JOUEURS ===");
    ihm_texte(6,  4, onglet == 0 ? PAL_JAUNE : PAL_BLANC, onglet == 0 ? "[TOP 10 HISTOIRE]" : " TOP 10 HISTOIRE ");
    ihm_texte(24, 4, onglet == 1 ? PAL_JAUNE : PAL_BLANC, onglet == 1 ? "[PERSONNAGES]" : " PERSONNAGES ");

    if (onglet == 0) {
        classement_dessiner_lignes(6, -1);
        ihm_centre(27, PAL_BLEU, "C D OU DROITE:JOUEURS   B:RETOUR");
    } else {
        for (i = 0; i < 4; i++) {
            u8 z = (i == perso) ? 168 : 112;
            s16 y = (i == perso) ? 46 : 56;
            hw = video_sprite(hw, (u16)(SPR_PORTRAIT_FANNY + i), (s16)(22 + i * 74), y, z);
            ihm_texte((u8)(4 + i * 9), 15, i == perso ? PAL_JAUNE : PAL_BLANC, NOMS[i]);
        }
        ihm_centre(17, PAL_JAUNE, STYLES[perso]);
        ihm_texte(7, 19, PAL_BLEU,  "POINT :"); ihm_texte(16, 19, PAL_BLANC, STAT_PT[perso]);
        ihm_texte(7, 21, PAL_ROUGE, "TIR   :"); ihm_texte(16, 21, PAL_BLANC, STAT_TR[perso]);
        ihm_centre(23, PAL_BLANC, BIO[perso]);
        ihm_centre(26, PAL_BLEU, "< >:PERSO  C D:ONGLET  B:RETOUR");
    }
}

void menu_classement_joueurs(void)
{
    u8 onglet = 0, perso = 0;
    u32 t = 0;
    vider_ecran_menu();
    classement_fond_init();
    classement_joueurs_dessiner(onglet, perso);
    attendre_image();

    for (;;) {
        u8 c = lire_front(0);
        classement_fond_animer(t++, HW_MENU_SPR);
        if (c & CNT_B) {
            son_jouer(SND_BIP);
            break;
        }
        if (c & (CNT_C | CNT_D)) {
            onglet = !onglet;
            son_jouer(SND_BIP);
            classement_joueurs_dessiner(onglet, perso);
        } else if (onglet == 0 && (c & (CNT_LEFT | CNT_RIGHT))) {
            onglet = 1;
            son_jouer(SND_BIP);
            classement_joueurs_dessiner(onglet, perso);
        } else if (onglet == 1 && (c & (CNT_LEFT | CNT_RIGHT))) {
            perso = (u8)((perso + 4 + ((c & CNT_RIGHT) ? 1 : -1)) % 4);
            son_jouer(SND_BIP);
            classement_joueurs_dessiner(onglet, perso);
        }
        attendre_image();
    }
    vider_ecran_menu();
}

/* ---------------------------------------------------------------- Épreuves Bonus */

static void epreuves_dessiner(const OptionsJeu *opt, u8 ligne)
{
    u8 i;
    ihm_effacer();
    ihm_centre(3, PAL_JAUNE, "=== EPREUVES BONUS ===");
    ihm_centre(6, PAL_BLANC, DESC_EPREUVES[opt->epreuve % NB_EPREUVES]);
    for (i = 0; i < 3; i++) {
        u8 y = (u8)(13 + i * 3);
        u8 pal = i == ligne ? PAL_JAUNE : PAL_BLANC;
        if (i == 0) {
            ihm_texte(4, y, pal, "EPREUVE");
            ihm_texte(15, y, pal, "<");
            ihm_texte(17, y, pal, NOMS_EPREUVES[opt->epreuve % NB_EPREUVES]);
            ihm_texte(35, y, pal, ">");
        } else if (i == 1) {
            ihm_texte(4, y, pal, "TERRAIN");
            ihm_texte(15, y, pal, "<");
            ihm_texte(17, y, pal, TERRAINS[opt->terrain % NB_TERRAINS].nom);
            ihm_texte(35, y, pal, ">");
        } else {
            ihm_centre(y, pal, i == ligne ? "> LANCER L'EPREUVE <" : "  LANCER L'EPREUVE  ");
        }
    }
    ihm_centre(25, PAL_BLEU, "A OU START:LANCER   B:RETOUR");
}

int menu_epreuves(OptionsJeu *opt, u8 arcade, u8 manette_j2, uint32_t *graine_out)
{
    u8 ligne = 0;
    u32 t = 0;
    vider_ecran_menu();
    if (opt->epreuve >= NB_EPREUVES) opt->epreuve = 0;
    scene_decor(opt->terrain);
    epreuves_dessiner(opt, ligne);
    attendre_image();

    for (;;) {
        u8 c = lire_front(manette_j2);
        u8 st = bios_statchange;
        t++;
        if (arcade) ihm_credits(t, 0);
        if (c & CNT_B) {
            son_jouer(SND_BIP);
            vider_ecran_menu();
            return 0;
        }
        if (c & CNT_UP)   { ligne = ligne == 0 ? 2 : (u8)(ligne - 1); son_jouer(SND_BIP); epreuves_dessiner(opt, ligne); }
        if (c & CNT_DOWN) { ligne = ligne == 2 ? 0 : (u8)(ligne + 1); son_jouer(SND_BIP); epreuves_dessiner(opt, ligne); }
        if (c & (CNT_LEFT | CNT_RIGHT)) {
            int sens = (c & CNT_RIGHT) ? 1 : -1;
            if (ligne == 0) opt->epreuve = (u8)((opt->epreuve + NB_EPREUVES + sens) % NB_EPREUVES);
            else if (ligne == 1) {
                opt->terrain = (u8)((opt->terrain + NB_TERRAINS + sens) % NB_TERRAINS);
                scene_decor(opt->terrain);
            }
            son_jouer(SND_BIP);
            epreuves_dessiner(opt, ligne);
        }
        if ((c & CNT_A) || (!arcade && (st & (CNT_START1 | CNT_START2)))) {
            if (ligne == 2 || (st & (CNT_START1 | CNT_START2))) {
                son_jouer(SND_VALIDE);
                if (graine_out) *graine_out = t * 2654435761u + 7;
                vider_ecran_menu();
                return 1;
            }
            /* Sur une ligne d'option, A avance vers le bouton LANCER pour éviter les clics superflus. */
            ligne = 2;
            son_jouer(SND_BIP);
            epreuves_dessiner(opt, ligne);
        }
        attendre_image();
    }
}

/* ---------------------------------------------------------------- Partie Libre contextuelle */

static u8 libre_format_courant(const OptionsJeu *opt)
{
    if (opt->aux_points && opt->menes_max) return FORMAT_5MENES;
    if (opt->cible == 11) return FORMAT_11PTS;
    return FORMAT_13PTS;
}

static void libre_appliquer_format(OptionsJeu *opt, u8 fmt)
{
    if (fmt == FORMAT_5MENES) {
        opt->cible = 13;
        opt->menes_max = 5;
        opt->aux_points = 1;
        opt->vif = 1;
    } else {
        opt->cible = fmt == FORMAT_11PTS ? 11 : 13;
        opt->menes_max = 0;
        opt->aux_points = 0;
        opt->vif = 0;
    }
}

static void libre_dessiner(const OptionsJeu *opt, u8 ligne, u8 mvs_2j)
{
    static const char *const LIB[7] = {
        "ADVERSAIRE", "FORMATION", "EQUIPE", "TERRAIN", "NIVEAU CPU", "FORMAT", "LANCER"
    };
    u8 deux_j = opt->mode == MODE_2J;
    u8 fmt = libre_format_courant(opt);
    u8 i, y = 10;

    ihm_effacer();
    video_masquer(HW_MONDE, HW_MAX);
    ihm_centre(3, PAL_JAUNE, mvs_2j ? "=== MATCH 2 JOUEURS ===" : "=== PARTIE LIBRE ===");
    /* Portrait du capitaine de l'équipe Bleue (distribution choisie). */
    video_sprite(HW_MENU_SPR, (u16)(SPR_PORTRAIT_FANNY + (opt->distribution & 3)), 256, 36, 112);

    for (i = 0; i < 7; i++) {
        u8 pal = i == ligne ? PAL_JAUNE : PAL_BLANC;
        if (i == 0 && mvs_2j) continue;
        if (i == 4 && deux_j) continue;             /* NIVEAU CPU masqué en 2 JOUEURS */
        if (i == 6) {
            ihm_centre((u8)(y + 1), pal, i == ligne ? "> LANCER LA PARTIE <" : "  LANCER LA PARTIE  ");
            break;
        }
        ihm_texte(3, y, pal, LIB[i]);
        ihm_texte(15, y, pal, "<");
        switch (i) {
        case 0: ihm_texte(17, y, pal, deux_j ? "2 JOUEURS        " : "1J VS CPU        "); break;
        case 1: ihm_texte(17, y, pal, FORMATIONS[opt->formation % 3]); break;
        case 2: ihm_texte(17, y, pal, EQUIPES[opt->distribution & 3]); break;
        case 3: ihm_texte(17, y, pal, TERRAINS[opt->terrain % NB_TERRAINS].nom); break;
        case 4: ihm_texte(17, y, pal, NIVEAUX[opt->niveau & 3]); break;
        case 5: ihm_texte(17, y, pal, FORMATS[fmt]); break;
        }
        ihm_texte(35, y, pal, ">");
        y += 2;
    }
    ihm_centre(25, PAL_BLEU, "A OU START:LANCER   B:RETOUR");
}

static u8 libre_sauter(u8 ligne, int sens, u8 mvs_2j, u8 deux_j)
{
    for (;;) {
        if ((ligne == 0 && mvs_2j) || (ligne == 4 && deux_j)) {
            ligne = (u8)((ligne + 7 + sens) % 7);
            continue;
        }
        return ligne;
    }
}

int menu_partie_libre(OptionsJeu *opt, u8 arcade, u8 mvs_2j, u8 manette_j2, uint32_t *graine_out)
{
    u8 ligne;
    u32 t = 0;
    const Prefs *p = prefs_get();

    vider_ecran_menu();
    if (mvs_2j) opt->mode = MODE_2J;
    else if (opt->mode != MODE_1J && opt->mode != MODE_2J) opt->mode = MODE_1J;
    libre_appliquer_format(opt, arcade ? FORMAT_5MENES : p->format);
    opt->jauge = arcade ? 55 : prefs_vitesse_jauge(p->jauge);
    opt->sans_chrono = (!arcade && p->chrono == CHRONO_SANS) ? 1 : 0;
    if (!arcade && p->chrono == CHRONO_12S) opt->vif = 1;

    ligne = libre_sauter(0, 1, mvs_2j, opt->mode == MODE_2J);
    scene_decor(opt->terrain);
    libre_dessiner(opt, ligne, mvs_2j);
    attendre_image();

    for (;;) {
        u8 c = lire_front(manette_j2);
        u8 st = bios_statchange;
        u8 deux_j = opt->mode == MODE_2J;
        t++;
        if (arcade) ihm_credits(t, 0);
        if (c & CNT_B) {
            son_jouer(SND_BIP);
            vider_ecran_menu();
            return 0;
        }
        if (c & CNT_UP) {
            ligne = libre_sauter((u8)((ligne + 6) % 7), -1, mvs_2j, deux_j);
            son_jouer(SND_BIP);
            libre_dessiner(opt, ligne, mvs_2j);
        } else if (c & CNT_DOWN) {
            ligne = libre_sauter((u8)((ligne + 1) % 7), 1, mvs_2j, deux_j);
            son_jouer(SND_BIP);
            libre_dessiner(opt, ligne, mvs_2j);
        } else if (c & (CNT_LEFT | CNT_RIGHT)) {
            int sens = (c & CNT_RIGHT) ? 1 : -1;
            switch (ligne) {
            case 0:
                opt->mode = opt->mode == MODE_1J ? MODE_2J : MODE_1J;
                break;
            case 1:
                opt->formation = (u8)((opt->formation + 3 + sens) % 3);
                break;
            case 2:
                opt->distribution = (u8)((opt->distribution + 4 + sens) % 4);
                break;
            case 3:
                opt->terrain = (u8)((opt->terrain + NB_TERRAINS + sens) % NB_TERRAINS);
                scene_decor(opt->terrain);
                break;
            case 4:
                opt->niveau = (u8)((opt->niveau + 4 + sens) % 4);
                break;
            case 5: {
                u8 fmt = (u8)((libre_format_courant(opt) + NB_FORMATS + sens) % NB_FORMATS);
                libre_appliquer_format(opt, fmt);
                if (!arcade && p->chrono == CHRONO_12S) opt->vif = 1;
                break;
            }
            }
            son_jouer(SND_BIP);
            libre_dessiner(opt, ligne, mvs_2j);
        } else if ((c & CNT_A) || (!arcade && (st & (CNT_START1 | CNT_START2))) || (arcade && (c & CNT_A))) {
            if (ligne == 6 || (st & (CNT_START1 | CNT_START2))) {
                son_jouer(SND_VALIDE);
                if (graine_out) *graine_out = t * 2654435761u + 13;
                vider_ecran_menu();
                return 1;
            }
            ligne = 6;
            son_jouer(SND_BIP);
            libre_dessiner(opt, ligne, mvs_2j);
        }
        attendre_image();
    }
}

/* ---------------------------------------------------------------- Menu Principal AES */

static void principal_dessiner(u8 ligne)
{
    static const char *const ITEMS[6] = {
        "MODE HISTOIRE",
        "PARTIE LIBRE",
        "EPREUVES BONUS",
        "CLASSEMENT ET JOUEURS",
        "COMMENT JOUER",
        "OPTIONS"
    };
    static const char *const AIDES[6] = {
        "CAMPAGNE 3 ADVERSAIRES + BONUS + TOP 10",
        "1J VS CPU OU 2J : TERRAIN ET REGLES",
        "PRECISION, SOUCHE, OEUF : 5 BOULES",
        "MEILLEURS SCORES ET FICHES DES JOUEURS",
        "APPRENDRE LES COMMANDES ET LES REGLES",
        "AUDIO, GAMEPLAY, AFFICHAGE ET DONNEES"
    };
    u8 i;

    ihm_effacer();
    ihm_centre(3, PAL_JAUNE, "=== MENU PRINCIPAL ===");
    for (i = 0; i < 6; i++) {
        u8 y = (u8)(9 + i * 2);
        u8 pal = i == ligne ? PAL_JAUNE : PAL_BLANC;
        ihm_centre(y, pal, ITEMS[i]);
        if (i == ligne) ihm_texte(7, y, PAL_JAUNE, ">");
    }
    ihm_centre(23, PAL_BLANC, AIDES[ligne]);
    ihm_centre(26, PAL_BLEU, "A OU START:VALIDER   B:ECRAN TITRE");
}

MenuAction menu_principal_aes(OptionsJeu *opt, uint32_t *graine_out)
{
    static u8 ligne = 0;
    u32 t = 0;

    vider_ecran_menu();
    scene_decor(opt->terrain);
    principal_dessiner(ligne);
    attendre_image();

    for (;;) {
        u8 c = lire_front(0);
        u8 st = bios_statchange;
        t++;
        if (c & CNT_B) {
            son_jouer(SND_BIP);
            vider_ecran_menu();
            return MENU_RETOUR_TITRE;
        }
        if (c & CNT_UP)   { ligne = ligne == 0 ? 5 : (u8)(ligne - 1); son_jouer(SND_BIP); principal_dessiner(ligne); }
        if (c & CNT_DOWN) { ligne = ligne == 5 ? 0 : (u8)(ligne + 1); son_jouer(SND_BIP); principal_dessiner(ligne); }
        if ((c & CNT_A) || (st & (CNT_START1 | CNT_START2))) {
            son_jouer(SND_VALIDE);
            if (graine_out) *graine_out = t * 2654435761u + 1;
            switch (ligne) {
            case 0:
                opt->mode = MODE_HISTOIRE;
                vider_ecran_menu();
                return MENU_HISTOIRE;
            case 1:
                if (menu_partie_libre(opt, 0, 0, 0, graine_out)) return MENU_PARTIE_LIBRE;
                scene_decor(opt->terrain);
                principal_dessiner(ligne);
                break;
            case 2:
                if (menu_epreuves(opt, 0, 0, graine_out)) return MENU_EPREUVE_BONUS;
                scene_decor(opt->terrain);
                principal_dessiner(ligne);
                break;
            case 3:
                menu_classement_joueurs();
                scene_decor(opt->terrain);
                principal_dessiner(ligne);
                break;
            case 4:
                aide_jouer(1, 1);
                scene_decor(opt->terrain);
                principal_dessiner(ligne);
                break;
            case 5:
                menu_options();
                scene_decor(opt->terrain);
                principal_dessiner(ligne);
                break;
            }
        }
        attendre_image();
    }
}
