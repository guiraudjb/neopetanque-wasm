#include <ngdevkit/neogeo.h>
#include "horloge.h"
#include <ngdevkit/bios-ram.h>
#include "jeu.h"
#include "ia.h"
#include "camera.h"
#include "scene.h"
#include "ihm.h"
#include "video.h"
#include "son.h"
#include "ambiance.h"
#include "cine.h"
#include "prefs.h"

enum {
    E_INTRO_MENE, E_VISEE, E_JAUGE, E_VOL, E_ARRET, E_RALENTI, E_FIN_MENE, E_FIN_PARTIE, E_PAUSE
};

/* Poses de chaque personnage, dans l'ordre du catalogue des sprites (7 par personnage) :
   de dos dans le cercle (attente, élan et lâcher), de face pour les réactions. */
/* Sprites d'un personnage, dans l'ordre de assets/sprites.json : attente, joie, déception, puis
   les NB_IMG_GESTE images du pointé et celles du tir (tirées d'une vidéo, voir anim_vers_sprites.py).
   L'image IMG_LACHER est celle où la boule quitte la main. */
#define NB_IMG_GESTE 9
#define IMG_LACHER   6
enum { POSE_ATTENTE = 0, POSE_JOIE, POSE_DECEPTION, POSE_POINTE,
       POSE_TIR = POSE_POINTE + NB_IMG_GESTE, NB_POSES = POSE_TIR + NB_IMG_GESTE };
#define IMG_DUREE  4                /* images (1/60 s) par image d'animation */
#define DUREE_ELAN (IMG_LACHER * IMG_DUREE)   /* élan avant que la boule parte */
#define SPR_PERSO(perso, pose) (SPR_FANNY_ATTENTE + (perso) * NB_POSES + (pose))

#ifndef POINTS_PARTIE
#define POINTS_PARTIE 13          /* essais : make rom POINTS=1 */
#endif
#define DUREE_FIN 360               /* écran de fin de partie : 6 s, le temps du jingle (≈ 5,3 s) */

/* Compositions des équipes (capitaine d'abord). La 0 est celle des parties ; la démo les
   fait tourner pour montrer tous les personnages, de chaque côté. */
static const u8 DISTRIBUTIONS[4][2][3] = {
    { { FANNY, MARIUS, KADER },  { LUCIEN, KADER, MARIUS } },
    { { MARIUS, FANNY, LUCIEN }, { KADER, LUCIEN, FANNY } },
    { { KADER, LUCIEN, FANNY },  { MARIUS, FANNY, LUCIEN } },
    { { LUCIEN, MARIUS, KADER }, { FANNY, KADER, MARIUS } },
};
#define EQUIPIERS J.equipes
static const char *const NOMS[NB_PERSOS] = { "FANNY", "MARIUS", "KADER", "LUCIEN" };
static const char *const NOMS_EQUIPE[2] = { "BLEUS", "ROUGES" };

/* Caractéristiques des personnages : multiplicateur des erreurs (puissance et écart)
   au point et au tir. Moins de 1 : plus précis. La somme est la même pour tous. */
typedef struct { fx point, tir; const char *style; } Carac;
static const Carac CARAC[NB_PERSOS] = {
    { FX(1.10), FX(0.90), "TIREUSE" },      /* Fanny */
    { FX(0.70), FX(1.30), "POINTEUR" },     /* Marius */
    { FX(1.30), FX(0.70), "TIREUR" },       /* Kader */
    { FX(0.80), FX(1.20), "POINTEUR" },     /* Lucien */
};
/* Effets : latéral (la boule tourne en roulant) ou rétro (elle mord le sol à la chute
   et s'arrête près de la donnée : pour passer par-dessus un obstacle). */
enum { EFFET_SANS = 0, EFFET_GAUCHE, EFFET_DROITE, EFFET_RETRO, NB_EFFETS };
static const fx EFFETS[NB_EFFETS] = { 0, FX(-0.8), FX(0.8), 0 };
static const char *const NOMS_EFFET[NB_EFFETS] = { "SANS EFFET  ", "EFFET GAUCHE", "EFFET DROITE", "RETRO       " };
/* Taille affichée des boules et du but. Plus grande que la vraie (7,5 et 3 cm) pour rester
   visible à 8 m, mais pas trop : au-delà, une boule qui passe à côté du but ou au-dessus
   semble le traverser. */
#define TAILLE_BOULE FX(0.16)
#define TAILLE_BUT   FX(0.08)
#define TEMPS_COUP (20 * 60)        /* 20 s pour jouer chaque coup (joueur humain) */
#define TEMPS_COUP_VIF (12 * 60)    /* arcade : 12 s */
/* Durées des temps morts (images) : normales, puis en arcade (J.opt.vif). */
#define VIF(lent, rapide) (J.opt.vif ? (rapide) : (lent))
#define NB_TRACE 7                  /* points de la trajectoire prévue */

static struct {
    OptionsJeu opt;
    u8 equipes[2][3];   /* personnages de chaque équipe, capitaine d'abord */
    s8 resultat;            /* jeu_resultat() */
    volatile u8 defi;       /* START du joueur 2 en cours de partie à un joueur */
    Partie partie;
    Mene mene;
    Camera cam;
    u8 etat;
    u16 minuteur;
    int8_t equipe;          /* équipe qui joue */
    u8 lance_but;           /* 1 : on lance le but */
    u8 essais_but;
    u8 lancer, effet;       /* choix du joueur humain */
    u8 dernier_lancer[2];   /* dernier lancer choisi par chaque équipe (conservé d'une boule à l'autre) */
    u8 dernier_effet[2];    /* dernier effet choisi par chaque équipe */
    fx vx, vy;              /* viseur (point visé au sol) */
    fx wx, wy;              /* point réellement visé : le viseur avec le tremblement de la main */
    u8 calme;               /* images sans toucher la direction : la main se stabilise */
    u8 maintien;            /* images depuis lesquelles une direction est tenue (accélération) */
    int8_t saut;            /* bouton D : dernier objet sur lequel le viseur a sauté */
    u8 phase;               /* jauge : 0 montée, 2 descente */
    fx jauge, puissance, ecart;
    int obj;                /* objet lancé */
    int8_t cible;           /* boule visée par un tir */
    fx cible_x, cible_y;
    u8 pose, ia_pret;
    u8 tir;                 /* 1 : le lancer en cours est un tir (poses de tir) */
    /* Gros plan de réaction au premier plan (NB_POSES : aucun) ; reac2 : second personnage */
    u8 reac, reac_perso, reac2, reac2_perso;
    u16 reac_t;
    DecisionIA ia;
    uint32_t alea;
    Monde replay, fin;      /* ralenti : monde au départ du lancer, puis à l'arrivée */
    Camera replay_cam;
    /* Trajectoire prévue du coup en préparation (mise à jour à chaque image de visée). */
    u8 apercu;
    fx chute_x, chute_y;
    fx trace_x[NB_TRACE], trace_y[NB_TRACE], trace_z[NB_TRACE];
    u8 vive;                /* trajectoire selon la puissance en cours sur la jauge */
    fx vive_x, vive_y;
    fx vtrace_x[NB_TRACE], vtrace_y[NB_TRACE], vtrace_z[NB_TRACE];
    u8 ralenti;             /* 1 : le dernier lancer mérite un ralenti (carreau) */
    s8 bilan_avant;         /* points de la mène pour l'équipe qui joue, avant ce lancer */
    u8 lanceur;             /* personnage qui a lancé la boule en cours */
    u32 images;             /* compteur d'images de la partie */
    u8 interrompu;          /* A pendant la démo */
    u16 chrono;             /* temps restant pour jouer le coup, en images */
    u16 bonus;              /* points bonus de l'équipe 0 (humain) : beaux coups, épreuve */
    /* Épreuve bonus (MODE_BONUS) : cible (au sol en tx, ty ; objet posé à la hauteur tz). */
    u8 essai;               /* boule en cours, 0 à BOULES_EPREUVE - 1 */
    u8 touche_cible;        /* 1 : la cible de l'essai a été touchée */
    int8_t obj_cible;       /* précision : boule visée (objet du monde) */
    fx tx, ty, tz;          /* souche, bûche : pied de la cible au sol et hauteur du dessus */
    fx ox, oy, oz, ovx, ovy, ovz;   /* objet posé dessus (boule, œuf) : position, vitesse s'il s'envole */
    Monde modele;           /* monde de départ de chaque essai */
    /* Démonstration (MODE_DEMO) : visée progressive, choix lancer/effet, jauge animée. */
    u8 demo_phase;          /* 0: init, 1: déplacement viseur, 2: choix lancer/effet, 3: stabilisation */
    fx demo_x0, demo_y0;
    fx demo_jauge_cible;
    u8 coups_joues;         /* coups terminés (pour limiter la durée de la démo) */
    u8 demo_quitte;         /* 1 : fin de démo courte (coups_max atteint) */
    /* Menu Pause en jeu (E_PAUSE). */
    u8 etat_pause;          /* état sauvegardé avant la pause */
    u8 pause_sous;          /* 0: menu, 1: commandes, 2: options rapides, 3: confirm recommencer, 4: confirm quitter */
    u8 pause_ligne;
    u8 pause_confirm;       /* 0: NON, 1: OUI */
    u8 quitter_partie;      /* 1 : sortie demandée depuis Pause */
} J;

#define MODE_EPREUVE (J.opt.mode == MODE_BONUS)
static void maj_score(void);
static int retro_possible(u8 lancer);

/* ---------------------------------------------------------------- entrées */

static int est_demo(void)
{
    return J.opt.mode == MODE_DEMO || J.opt.demo_auto;
}

static int humain(int e)
{
    if (est_demo()) return 0;
    return e == 0 || J.opt.mode == MODE_2J;
}

/* 1 si l'IHM complète de visée/jauge doit être affichée (humain ou démonstration attract). */
static int visuel_joueur(int e)
{
    return humain(e) || est_demo();
}

/* Nom affiché d'une équipe : le personnage en tête-à-tête imposé (histoire, challenger), sinon la couleur. */
static const char *nom_equipe(int e)
{
    if (J.opt.mode == MODE_HISTOIRE || (J.opt.mode == MODE_2J && J.opt.challenger))
        return NOMS[J.equipes[e][0]];
    return NOMS_EQUIPE[e];
}

int jeu_resultat(void) { return J.resultat; }
u16 jeu_bonus(void) { return J.bonus; }
u8 jeu_points(int e) { return J.partie.score[e & 1]; }
int jeu_defi_possible(void)
{
    if (J.opt.mode == MODE_HISTOIRE) return 1;
    if (J.opt.mode == MODE_1J) return prefs_get()->defi_1j;
    return 0;
}
void jeu_defi(void) { if (jeu_defi_possible()) J.defi = 1; }

/* Appuis : on calcule nous-mêmes les boutons nouvellement enfoncés, en comparant l'état
   tenu d'une boucle à la suivante. Les drapeaux du BIOS (bios_p1change) ne durent qu'une
   image vidéo : quand une boucle du jeu dépasse une image (jauge et trajectoires à
   calculer), l'appui tombait entre deux lectures et était perdu. */
static u8 tenus_avant[2], fronts[2];

static void lire_manettes(void)
{
    u8 c0 = bios_p1current, c1 = bios_p2current;
    fronts[0] = (u8)(c0 & ~tenus_avant[0]);
    fronts[1] = (u8)(c1 & ~tenus_avant[1]);
    tenus_avant[0] = c0;
    tenus_avant[1] = c1;
}

static u8 appui(int e) { return (e == 0 && !J.opt.manette_j2) ? fronts[0] : fronts[1]; }
static u8 tenu(int e)  { return (e == 0 && !J.opt.manette_j2) ? bios_p1current : bios_p2current; }

/* ---------------------------------------------------------------- outils */

static int perso_courant(int e)
{
    return EQUIPIERS[e][joueur_courant(&J.mene, (Formation)J.opt.formation, e)];
}

static const char *nom_joueur(int e)
{
    return NOMS[perso_courant(e)];
}

static void placer_camera(void)
{
    camera_placer(&J.cam, J.mene.cercle_x, J.mene.cercle_y, J.mene.sens);
}

static void viseur_defaut(void)
{
    const Objet *b = &J.mene.monde.obj[0];
    if (MODE_EPREUVE) { J.vx = J.tx; J.vy = J.ty; return; }
    if (J.lance_but || !objet_en_jeu(b)) {
        J.vx = J.mene.cercle_x;
        J.vy = J.mene.cercle_y + (J.mene.sens > 0 ? FX(7.5) : -FX(7.5));
    } else {
        J.vx = b->x;
        J.vy = b->y;
    }
}

/* Bouton D : le viseur saute exactement sur le but, puis sur chaque boule en jeu, de la plus
   proche du cercle à la plus lointaine, et recommence. Pour viser une boule à tirer ou se
   placer juste devant le but, puis ajuster finement avec la croix. */
static void viseur_suivant(void)
{
    int i, n = J.mene.monde.n, pris = -1;
    fx dmin = 0, dprec = J.saut >= 0 && J.saut < n ? fx_abs(J.mene.monde.obj[J.saut].y - J.mene.cercle_y) : -1;
    for (i = 0; i < n; i++) {                /* le suivant par distance au cercle */
        const Objet *o = &J.mene.monde.obj[i];
        fx d;
        if (!objet_en_jeu(o) || i == J.saut) continue;
        d = fx_abs(o->y - J.mene.cercle_y);
        if (d < dprec || (d == dprec && i < J.saut)) continue;
        if (pris < 0 || d < dmin) { pris = i; dmin = d; }
    }
    if (pris < 0)                            /* au bout : on repart du plus proche */
        for (i = 0; i < n; i++) {
            const Objet *o = &J.mene.monde.obj[i];
            fx d;
            if (!objet_en_jeu(o)) continue;
            d = fx_abs(o->y - J.mene.cercle_y);
            if (pris < 0 || d < dmin) { pris = i; dmin = d; }
        }
    if (pris < 0) return;
    J.saut = (int8_t)pris;
    J.vx = J.mene.monde.obj[pris].x;
    J.vy = J.mene.monde.obj[pris].y;
    son_jouer(SND_BIP);
}

static void preparer_tour(void)
{
    J.etat = E_VISEE;
    J.minuteur = 0;
    J.ia_pret = 0;
    J.demo_phase = 0;
    J.pose = POSE_ATTENTE;
    J.reac = J.reac2 = NB_POSES;
    if (J.lance_but) {
        J.lancer = LANCER_DEMI_PORTEE;
        J.effet = EFFET_SANS;
    } else if (MODE_EPREUVE) {
        J.lancer = LANCER_FER;
        J.effet = EFFET_SANS;
    } else if (humain(J.equipe)) {
        J.lancer = J.dernier_lancer[J.equipe];
        J.effet = J.dernier_effet[J.equipe];
        if (J.effet == EFFET_RETRO && !retro_possible(J.lancer)) J.effet = EFFET_SANS;
    } else {
        J.lancer = LANCER_DEMI_PORTEE;
        J.effet = EFFET_SANS;
    }
    J.chrono = VIF(TEMPS_COUP, TEMPS_COUP_VIF);
    J.maintien = 0;
    J.calme = 0;
    J.saut = -1;
    viseur_defaut();
    placer_camera();
    ihm_bandeau_effacer();
    ihm_effacer_ligne(11);
    ihm_effacer_ligne(12);
    maj_score();
    /* Qui joue : en haut, sous le score, pour ne pas couvrir le personnage. */
    ihm_ligne(6, J.equipe == 0 ? PAL_BLEU : PAL_ROUGE, nom_joueur(J.equipe));
    ihm_texte(8, 6, PAL_BLANC, J.lance_but ? "LANCE LE BUT" : "JOUE");
    ihm_texte(1, 7, PAL_BLANC, CARAC[perso_courant(J.equipe)].style);
    if (MODE_EPREUVE) {                       /* épreuve : tir au fer imposé */
        J.lancer = LANCER_FER;
        ihm_ligne(7, PAL_BLANC, "D : VISER LA CIBLE");
    }
    if (est_demo())
        ihm_texte(24, 6, PAL_JAUNE, "DEMO  A:TITRE");
}

static void nouvelle_mene(void)
{
    mene_init(&J.mene, &J.partie, &TERRAINS[J.opt.terrain], alea_suivant(&J.alea));
    J.equipe = J.mene.equipe_but;
    J.lance_but = 1;
    J.essais_but = 0;
    J.reac = J.reac2 = NB_POSES;
    J.etat = E_INTRO_MENE;
    J.minuteur = VIF(90, 40);
    son_jouer(SND_CIGALES);
    placer_camera();
    maj_score();
    {
        char buf[16], *q = buf;
        *q++ = 'M'; *q++ = 'E'; *q++ = 'N'; *q++ = 'E'; *q++ = ' ';
        q = ihm_entier(q, J.partie.num_mene + 1, 1);
        if (J.opt.aux_points && J.opt.menes_max && J.partie.num_mene < J.opt.menes_max) {   /* « MENE 2 / 5 » */
            *q++ = ' '; *q++ = '/'; *q++ = ' ';
            ihm_entier(q, J.opt.menes_max, 1);
        }
        ihm_bandeau(PAL_JAUNE, buf);
    }
    ihm_effacer_ligne(6);
    ihm_effacer_ligne(7);
    ihm_effacer_ligne(8);
    ihm_effacer_ligne(12);
    ihm_effacer_ligne(26);
    ihm_effacer_ligne(27);
}

static void epreuve_debut(void);

void jeu_demarrer(const OptionsJeu *o)
{
    J.opt = *o;
    J.interrompu = 0;
    J.defi = 0;
    J.quitter_partie = 0;
    J.coups_joues = 0;
    J.demo_quitte = 0;
    J.resultat = RES_INTERROMPUE;
    J.bonus = 0;
    if (!J.opt.jauge) J.opt.jauge = 90;
    if (!J.opt.cible) J.opt.cible = POINTS_PARTIE;
    {
        u8 e, k;
        for (e = 0; e < 2; e++)
            for (k = 0; k < 3; k++) J.equipes[e][k] = DISTRIBUTIONS[o->distribution & 3][e][k];
        if (o->mode == MODE_BONUS) J.equipes[0][0] = FANNY;
        if (o->mode == MODE_HISTOIRE) {             /* Fanny contre l'adversaire du moment */
            J.equipes[0][0] = FANNY;
            J.equipes[1][0] = o->adversaire;
        }
        if (o->mode == MODE_2J && o->challenger) {  /* challenger : il prend l'adversaire de Fanny */
            J.equipes[0][0] = FANNY;
            J.equipes[1][0] = (u8)(o->challenger - 1);
        }
    }
    tenus_avant[0] = bios_p1current;    /* le bouton qui a lancé la partie ne compte pas */
    tenus_avant[1] = bios_p2current;
    J.alea = o->graine ? o->graine : 1;
    /* Musique calme pendant la partie. Une image d'écart avec la commande précédente
       (bip de validation) et la suivante (cigales de la mène). */
    attendre_image();
    son_jouer(SND_MUSIQUE_SIESTE);
    attendre_image();
    partie_init(&J.partie, (Formation)o->formation, J.opt.cible, (int8_t)(alea_suivant(&J.alea) & 1));
    J.lancer = LANCER_DEMI_PORTEE;
    J.effet = EFFET_SANS;
    J.dernier_lancer[0] = J.dernier_lancer[1] = LANCER_DEMI_PORTEE;
    J.dernier_effet[0] = J.dernier_effet[1] = EFFET_SANS;
    ihm_effacer();
    scene_vider();
    scene_decor(o->terrain);
    ambiance_init(o->terrain, J.alea);
    if (o->mode == MODE_BONUS) epreuve_debut();
    else nouvelle_mene();
}

/* ---------------------------------------------------------------- lancer */

/* Points que marquerait l'équipe e si la mène s'arrêtait maintenant (négatif : points de
   l'adversaire). C'est ce que le lancer doit améliorer pour mériter une célébration. */
static s8 bilan(int e)
{
    ResultatMene r = compter_mene(&J.mene);
    if (r.equipe == e) return (s8)r.points;
    if (r.equipe == 1 - e) return (s8)-r.points;
    return 0;
}

static int retro_possible(u8 lancer)
{
    return lancer == LANCER_DEMI_PORTEE || lancer == LANCER_PLOMBEE;
}

static u8 mode_coup(u8 lancer, u8 effet)
{
    if (lancer == LANCER_FER) return PORTEE_CHUTE;
    return effet == EFFET_RETRO && retro_possible(lancer) ? PORTEE_RETRO : PORTEE_ARRET;
}

/* Arc de vol d'une boule lancée à la vitesse v (m/s) dans la direction (ux, uy), qui
   touche le sol à « chute » m du départ : NB_TRACE points régulièrement espacés. */
static void tracer_arc(const ParamLancer *p, fx x0, fx y0, fx ux, fx uy, fx v, fx chute,
                       fx *tx, fx *ty, fx *tz)
{
    fx vh = fx_mul(v, p->cos_angle), vz = fx_mul(v, p->sin_angle);
    u8 k;
    if (vh < FX(0.1)) vh = FX(0.1);
    for (k = 0; k < NB_TRACE; k++) {
        fx s = (fx)(((int32_t)chute / (NB_TRACE + 1)) * (k + 1));
        fx tt = fx_div(s, vh), z;
        z = HAUTEUR_LACHER + fx_mul(vz, tt) - fx_mul(FX(4.905), fx_mul(tt, tt));
        tx[k] = x0 + fx_mul(ux, s);
        ty[k] = y0 + fx_mul(uy, s);
        tz[k] = z > 0 ? z : 0;
    }
}

/* Tremblement de la visée, comme la lunette d'un tireur : le point réellement visé décrit
   un huit autour du viseur et repasse régulièrement par son centre. L'amplitude grandit avec
   la distance (5 à 6 cm à 7 m pour un pointeur moyen), est plus forte pour un tir, dépend du
   talent du personnage et de l'adversaire en mode histoire. La main se calme quand on ne
   touche plus la direction (jusqu'à -35 % en 1,5 s ; changer de cible avec D la remue),
   tremble plus quand on bouge le viseur ; un petit frémissement rapide ne s'arrête jamais.
   Le premier appui sur A fige le point visé là où il est à cet instant ; le second appui
   dose la puissance (jauge). B pendant la jauge revient à la visée, qui retremble. */
static const s8 SINUS[256] = {
    0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46,
    49, 51, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88,
    90, 92, 94, 96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
    117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
    127, 127, 127, 127, 126, 126, 126, 125, 125, 124, 123, 122, 122, 121, 120, 118,
    117, 116, 115, 113, 112, 111, 109, 107, 106, 104, 102, 100, 98, 96, 94, 92,
    90, 88, 85, 83, 81, 78, 76, 73, 71, 68, 65, 63, 60, 57, 54, 51,
    49, 46, 43, 40, 37, 34, 31, 28, 25, 22, 19, 16, 12, 9, 6, 3,
    0, -3, -6, -9, -12, -16, -19, -22, -25, -28, -31, -34, -37, -40, -43, -46,
    -49, -51, -54, -57, -60, -63, -65, -68, -71, -73, -76, -78, -81, -83, -85, -88,
    -90, -92, -94, -96, -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
    -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
    -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
    -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100, -98, -96, -94, -92,
    -90, -88, -85, -83, -81, -78, -76, -73, -71, -68, -65, -63, -60, -57, -54, -51,
    -49, -46, -43, -40, -37, -34, -31, -28, -25, -22, -19, -16, -12, -9, -6, -3
};

static void trembler(void)
{
    fx x0, y0, a;
    u32 t = J.images;
    s16 sx, sy;
    if (J.etat == E_JAUGE && visuel_joueur(J.equipe)) return;     /* visée figée par le premier A */
    if (!visuel_joueur(J.equipe) || J.etat != E_VISEE) { J.wx = J.vx; J.wy = J.vy; return; }
    depart_lancer(&J.mene, &x0, &y0);
    a = fx_mul(fx_norme(J.vx - x0, J.vy - y0), FX(0.008));
    {
        const Carac *k = &CARAC[perso_courant(J.equipe)];
        u8 tir = J.lancer == LANCER_FER || J.lancer == LANCER_RAFLE;
        a = fx_mul(a, tir ? k->tir : k->point);
        if (tir) a = fx_mul(a, FX(1.4));
    }
    if (J.lance_but) a /= 2;
    if (J.opt.mode == MODE_HISTOIRE) a = a * (3 + J.opt.niveau) / 4;     /* niveau 1 à 3 : x1 à x1,5 */
    if (J.opt.mode == MODE_BONUS) a = a * 5 / 4;
    if (J.maintien) { a = a * 3 / 2; J.calme = 0; }
    else {
        if (J.calme < 90) J.calme++;
        a -= a * J.calme * 7 / 1800;                 /* jusqu'à -35 % */
    }
    /* Huit couché (Lissajous 1:2) autour du viseur : le point visé repasse par le centre deux
       fois par tour (environ toutes les 1,4 s), à une allure qui varie un peu ; plus un petit
       frémissement rapide : la main ne s'immobilise jamais tout à fait. */
    {
        u16 ph = (u16)(t * 3 / 2 + SINUS[(t / 2) & 255] / 6);
        sx = (s16)(4 * SINUS[ph & 255] + SINUS[(t * 7 + 20) & 255] / 2);
        sy = (s16)(4 * SINUS[(2 * ph) & 255] + SINUS[(t * 6 + 200) & 255] / 2);
    }
    J.wx = J.vx + a * sx / 572;                     /* 572 = 4,5 x 127 */
    J.wy = J.vy + a * sy / 572;
}

/* Trajectoire prévue du coup en préparation : donnée (point de chute) et arc de vol pour
   un lancer parfait (en bleu). Pendant la jauge, la même chose pour la puissance en cours
   (en jaune) : on lâche quand l'anneau jaune recouvre l'anneau bleu. */
static void calculer_apercu(void)
{
    const ParamLancer *p;
    fx x0, y0, ux, uy, dist, chute, v;
    u8 lancer = J.lancer, mode;
    int t = terrain_index(J.mene.monde.terrain);
    if (!visuel_joueur(J.equipe)) { lancer = J.ia.coup.lancer; mode = J.ia.coup.mode; }
    else mode = mode_coup(lancer, J.effet);
    if (J.lance_but) { lancer = LANCER_DEMI_PORTEE; mode = PORTEE_ARRET; }
    depart_lancer(&J.mene, &x0, &y0);
    ux = J.wx - x0; uy = J.wy - y0;
    dist = fx_norme(ux, uy);
    J.apercu = dist > FX(0.5);
    J.vive = 0;
    if (!J.apercu) return;
    ux = fx_div(ux, dist); uy = fx_div(uy, dist);
    p = &PARAM_LANCERS[lancer];
    v = vitesse_pour_portee(t, lancer, mode, dist);
    chute = mode == PORTEE_CHUTE ? dist : chute_pour_portee(t, lancer, mode, dist);
    if (chute > dist) chute = dist;
    J.chute_x = x0 + fx_mul(ux, chute);
    J.chute_y = y0 + fx_mul(uy, chute);
    tracer_arc(p, x0, y0, ux, uy, v, chute, J.trace_x, J.trace_y, J.trace_z);

    /* Puissance en cours sur la jauge (même calcul que lancer(), talent du joueur compris). */
    if (J.etat == E_JAUGE && visuel_joueur(J.equipe)) {
        const Carac *k = &CARAC[perso_courant(J.equipe)];
        fx m = (lancer == LANCER_FER || lancer == LANCER_RAFLE) ? k->tir : k->point;
        fx f = fx_div(J.jauge > 0 ? J.jauge : 0, FX(0.8));
        fx vv;
        f = FX_UN + fx_mul(f - FX_UN, m);
        vv = fx_mul(v, f);
        chute = portee_pour_vitesse(t, lancer, PORTEE_CHUTE, vv);
        J.vive = 1;
        J.vive_x = x0 + fx_mul(ux, chute);
        J.vive_y = y0 + fx_mul(uy, chute);
        tracer_arc(p, x0, y0, ux, uy, vv, chute, J.vtrace_x, J.vtrace_y, J.vtrace_z);
    }
}

static void lancer(fx puissance, fx ecart)
{
    Coup c;
    fx x0, y0;
    depart_lancer(&J.mene, &x0, &y0);
    c.lancer = J.lancer;
    c.mode = mode_coup(J.lancer, J.effet);
    c.cible_x = J.wx;
    c.cible_y = J.wy;
    c.effet = EFFETS[J.effet];
    c.cible_obj = -1;
    if (!humain(J.equipe)) {
        c = J.ia.coup;
        J.lancer = c.lancer;
    }

    /* Boule visée par un tir : la plus proche du viseur, à moins de 40 cm. */
    J.cible = -1;
    if (!J.lance_but && (c.lancer == LANCER_FER || c.lancer == LANCER_RAFLE)) {
        u8 i;
        fx best = FX(0.4);
        for (i = 1; i < J.mene.monde.n; i++) {
            const Objet *o = &J.mene.monde.obj[i];
            fx d;
            if (!objet_en_jeu(o) || o->equipe == J.equipe) continue;   /* on tire l'adversaire */
            d = fx_norme(o->x - c.cible_x, o->y - c.cible_y);
            if (d < best) { best = d; J.cible = (int8_t)i; }
        }
        if (J.cible >= 0) {
            J.cible_x = J.mene.monde.obj[J.cible].x;
            J.cible_y = J.mene.monde.obj[J.cible].y;
        }
    }

    /* Le talent du personnage réduit ou grossit l'erreur de puissance et d'écart. */
    {
        const Carac *k = &CARAC[perso_courant(J.equipe)];
        fx m = (c.lancer == LANCER_FER || c.lancer == LANCER_RAFLE) ? k->tir : k->point;
        puissance = FX_UN + fx_mul(puissance - FX_UN, m);
        ecart = fx_mul(ecart, m);
    }

    J.bilan_avant = J.lance_but ? 0 : bilan(J.equipe);
    J.lanceur = (u8)perso_courant(J.equipe);         /* avant de prendre la boule */
    if (J.lance_but) J.obj = 0;
    else J.obj = mene_prendre_boule(&J.mene, J.equipe);
    {   /* « touchée » vaut pour ce lancer seulement : sinon une boule heurtée plus tôt dans la
           mène ferait passer un tir manqué pour un tir réussi (verdict, cinématique). */
        u8 i;
        for (i = 0; i < J.mene.monde.n; i++) J.mene.monde.obj[i].touche = 0;
    }
    coup_jouer(&J.mene.monde, J.obj, x0, y0, &c, puissance, ecart);
    J.replay = J.mene.monde;
    J.replay_cam = J.cam;
    J.ralenti = 0;
    J.tir = c.lancer == LANCER_FER || c.lancer == LANCER_RAFLE;
    J.pose = J.tir ? POSE_TIR : POSE_POINTE;               /* la boule part après l'élan */
    J.etat = E_VOL;
    J.minuteur = 0;
    ihm_jauge_cacher();
    ihm_icone_cacher();
    ihm_effacer_ligne(6);
    ihm_effacer_ligne(7);
    ihm_effacer_ligne(8);
    ihm_effacer_ligne(26);
    ihm_effacer_ligne(27);
    maj_score();
}

/* ---------------------------------------------------------------- états */

/* Qui tient le point, et à quelle distance du but : ce qu'il faut battre. */
static void afficher_point(void)
{
    char buf[16];
    if (!J.lance_but) {
        int p = equipe_au_point(&J.mene);
        ihm_effacer_ligne(8);
        if (p == 0 || p == 1) {
            u8 i;
            fx best = FX(100.0);
            char *q = buf;
            for (i = 1; i < J.mene.monde.n; i++)
                if (objet_en_jeu(&J.mene.monde.obj[i]) && J.mene.monde.obj[i].equipe == p) {
                    fx dd = distance_au_but(&J.mene, i);
                    if (dd < best) best = dd;
                }
            *q++ = 'P'; *q++ = 'O'; *q++ = 'I'; *q++ = 'N'; *q++ = 'T'; *q = 0;
            ihm_texte(1, 8, PAL_BLANC, buf);
            ihm_texte(7, 8, p == 0 ? PAL_BLEU : PAL_ROUGE, NOMS_EQUIPE[p]);
            ihm_metres(buf, best);
            ihm_texte(14, 8, PAL_BLANC, buf);
        }
    }

}

/* Chronomètre du coup (humain) : affiché en bas à droite, bips sur les 5 dernières
   secondes. Renvoie 1 quand le temps est écoulé : le coup part tel quel. */
static int chrono_ecoule(void)
{
    if (!humain(J.equipe) || (J.opt.sans_chrono && !J.opt.arcade)) return 0;
    if (J.chrono) J.chrono--;
    if (J.chrono % 60 == 59 || J.chrono == TEMPS_COUP - 1) {
        char buf[12], *q = buf;
        u16 sec = (u16)((J.chrono + 59) / 60);
        *q++ = 'T'; *q++ = 'E'; *q++ = 'M'; *q++ = 'P'; *q++ = 'S'; *q++ = ' ';
        ihm_entier(q, sec, 2);
        ihm_texte(30, 26, sec <= 5 ? PAL_ROUGE : PAL_BLANC, buf);
        if (sec <= 5) son_jouer(SND_BIP);
    }
    return J.chrono == 0;
}

static void afficher_hud_visee(void)
{
    char buf[24];
    fx x0, y0;
    depart_lancer(&J.mene, &x0, &y0);
    ihm_effacer_ligne(27);
    ihm_texte(1, 27, PAL_BLANC, PARAM_LANCERS[J.lancer].nom);
    if (!J.lance_but) ihm_texte(14, 27, PAL_BLANC, NOMS_EFFET[J.effet]);
    ihm_metres(buf, fx_norme(J.vx - x0, J.vy - y0));
    ihm_texte(30, 27, PAL_JAUNE, buf);
    ihm_icone_lancer(J.lancer);
    if (!MODE_EPREUVE) afficher_point();
    if (!J.lance_but && !MODE_EPREUVE)
        ihm_texte(1, 26, PAL_BLEU, "B:TIR C:EFFET D:CIBLE");
}

static void etat_visee(void)
{
    int e = J.equipe;
    if (!humain(e)) {
        if (!J.ia_pret) {
            if (MODE_EPREUVE) {
                static const fx AU_DELA[NB_EPREUVES] = { FX(0.0), FX(0.52), FX(0.26) };
                fx dy = AU_DELA[J.opt.epreuve % NB_EPREUVES];
                J.ia.coup.lancer = LANCER_FER;
                J.ia.coup.mode = PORTEE_CHUTE;
                J.ia.coup.cible_obj = -1;
                J.ia.coup.cible_x = J.tx;
                J.ia.coup.cible_y = J.ty + (J.mene.sens > 0 ? dy : -dy);
                J.ia.coup.effet = 0;
                J.ia.puissance = FX_UN;
                J.ia.ecart = 0;
            } else if (J.lance_but) ia_but(&J.mene, J.opt.niveau, &J.alea, &J.ia);
            else ia_boule(&J.mene, e, J.opt.niveau, &J.alea, &J.ia);
            J.ia_pret = 1;
            if (est_demo()) {
                if (MODE_EPREUVE) {
                    J.vx = J.tx - FX(0.55);
                    J.vy = J.ty - (J.mene.sens > 0 ? FX(0.75) : -FX(0.75));
                }
                J.demo_x0 = J.vx;
                J.demo_y0 = J.vy;
                J.demo_phase = 1;
                J.minuteur = 0;
            } else {
                J.vx = J.ia.coup.cible_x;
                J.vy = J.ia.coup.cible_y;
            }
            afficher_point();
        }
        if (!est_demo()) {
            if (++J.minuteur > VIF(70, 35)) lancer(J.ia.puissance, J.ia.ecart);
            return;
        }
        /* Mode démo : montrer de façon rythmée le déplacement du viseur, la lunette,
           le choix du lancer/effet, puis la jauge de puissance. */
        J.minuteur++;
        if (J.demo_phase == 1) {
            u16 duree = 24;
            J.maintien = 25;
            if (J.minuteur < duree) {
                J.vx = J.demo_x0 + muldiv(J.ia.coup.cible_x - J.demo_x0, (int32_t)J.minuteur, duree);
                J.vy = J.demo_y0 + muldiv(J.ia.coup.cible_y - J.demo_y0, (int32_t)J.minuteur, duree);
            } else {
                J.vx = J.ia.coup.cible_x;
                J.vy = J.ia.coup.cible_y;
                J.maintien = 0;
                J.demo_phase = (J.lance_but || MODE_EPREUVE) ? 3 : 2;
                J.minuteur = 0;
            }
        } else if (J.demo_phase == 2) {
            J.maintien = 0;
            if (J.minuteur % 9 == 6) {
                if (J.lancer != J.ia.coup.lancer) {
                    J.lancer = (u8)((J.lancer + 1) % NB_LANCERS);
                    if (J.effet == EFFET_RETRO && !retro_possible(J.lancer)) J.effet = EFFET_SANS;
                    son_jouer(SND_BIP);
                } else if (J.ia.coup.mode == PORTEE_RETRO && J.effet != EFFET_RETRO) {
                    J.effet = (u8)((J.effet + 1) % NB_EFFETS);
                    if (J.effet == EFFET_RETRO && !retro_possible(J.lancer)) J.effet = EFFET_SANS;
                    son_jouer(SND_BIP);
                } else {
                    J.demo_phase = 3;
                    J.minuteur = 0;
                }
            }
        } else {
            J.maintien = 0;
            if (J.minuteur >= 14) {
                fx cible_j = fx_mul(FX(0.8), J.ia.puissance);
                if (cible_j < FX(0.25)) cible_j = FX(0.25);
                if (cible_j > FX(0.98)) cible_j = FX(0.98);
                if (MODE_EPREUVE) { J.wx = J.vx; J.wy = J.vy; }
                J.demo_jauge_cible = cible_j;
                J.etat = E_JAUGE;
                J.phase = 0;
                J.jauge = 0;
                ihm_effacer_ligne(26);
                ihm_texte(1, 26, PAL_BLEU, "A:LANCER  B:ANNULER");
                return;
            }
        }
        afficher_hud_visee();
        return;
    }

#ifdef PROMO
    if (MODE_EPREUVE) {     /* vidéo de promotion : Fanny vise d'elle-même (un essai trop court) */
        static const fx AU_DELA[NB_EPREUVES] = { FX(0.0), FX(0.52), FX(0.26) };
        fx dy = J.essai == 1 ? -FX(0.6) : AU_DELA[J.opt.epreuve % NB_EPREUVES];
        if (++J.minuteur == 70) { J.vx = J.tx; J.vy = J.ty + (J.mene.sens > 0 ? dy : -dy); }
        if (J.minuteur == 150) { J.wx = J.vx; J.wy = J.vy; lancer(FX_UN, 0); return; }
    }
#endif
    {
        u8 a = appui(e), t = tenu(e);
        fx avance, lat;
        /* Départ lent (3 mm, 2 mm de côté par image) pour placer le viseur au centimètre,
           puis accélération tant que la direction reste tenue (jusqu'à 4 cm et 1,5 cm). */
        if (t & (CNT_UP | CNT_DOWN | CNT_LEFT | CNT_RIGHT)) { if (J.maintien < 255) J.maintien++; }
        else J.maintien = 0;
        avance = J.maintien < 20 ? FX(0.003) : J.maintien < 50 ? FX(0.012) : FX(0.04);
        lat = J.maintien < 20 ? FX(0.002) : J.maintien < 50 ? FX(0.006) : FX(0.015);
        if (J.mene.sens < 0) { avance = -avance; lat = -lat; }
        if (a & CNT_D) {
            if (MODE_EPREUVE) { J.vx = J.tx; J.vy = J.ty; son_jouer(SND_BIP); }
            else viseur_suivant();
            J.calme = 0;                    /* changer de cible remue la main : elle repart de zéro */
        }
        if (t & CNT_UP)    J.vy += avance;
        if (t & CNT_DOWN)  J.vy -= avance;
        if (t & CNT_LEFT)  J.vx -= lat;
        if (t & CNT_RIGHT) J.vx += lat;
        if (J.vx < -FX(2.0)) J.vx = -FX(2.0);
        if (J.vx > FX(2.0)) J.vx = FX(2.0);
        if (J.vy < FX(0.0)) J.vy = 0;
        if (J.vy > J.mene.monde.longueur) J.vy = J.mene.monde.longueur;
        if (!J.lance_but && !MODE_EPREUVE && (a & CNT_B)) {
            J.lancer = (u8)((J.lancer + 1) % NB_LANCERS);
            if (J.effet == EFFET_RETRO && !retro_possible(J.lancer)) J.effet = EFFET_SANS;
            J.dernier_lancer[e] = J.lancer;
            J.dernier_effet[e] = J.effet;
            son_jouer(SND_BIP);
        }
        if (!J.lance_but && !MODE_EPREUVE && (a & CNT_C)) {
            J.effet = (u8)((J.effet + 1) % NB_EFFETS);
            if (J.effet == EFFET_RETRO && !retro_possible(J.lancer)) J.effet = EFFET_SANS;
            J.dernier_effet[e] = J.effet;
            son_jouer(SND_BIP);
        }
        if (a & CNT_A) {
            J.etat = E_JAUGE;
            J.phase = 0;
            J.jauge = 0;
            ihm_texte(1, 26, PAL_BLEU, "A:LANCER  B:ANNULER  ");
            return;
        }
        if (chrono_ecoule()) {
            /* Temps écoulé pendant la visée : la boule part vers la croix, à la va-vite. */
            ihm_bandeau(PAL_ROUGE, "TEMPS ECOULE");
            lancer(FX_UN + alea_fx(&J.alea, FX(0.12)), alea_fx(&J.alea, FX(0.03)));
            return;
        }
    }
    afficher_hud_visee();
}

/* Deuxième appui : la puissance est choisie et la boule part tout de suite.
   Dans la zone encadrée de la jauge (± 2 % autour de la bonne puissance), la puissance
   est ramenée exactement à la bonne valeur. L'écart latéral est un petit aléa (la main
   n'est jamais parfaite), réduit par une bonne puissance ; le talent du personnage
   l'agrandit ou le réduit ensuite dans lancer(). */
static void valider_puissance(void)
{
    fx ecart;
    J.puissance = J.jauge;
    if (fx_abs(J.jauge - FX(0.8)) <= FX(0.02)) {
        J.puissance = FX(0.8);
        ecart = alea_fx(&J.alea, FX(0.004));
        ihm_bandeau(PAL_JAUNE, "BONNE PUISSANCE");
        son_jouer(SND_VALIDE);
    } else {
        ecart = alea_fx(&J.alea, FX(0.012));
    }
    lancer(fx_div(J.puissance, FX(0.8)), ecart);
}

/* Jauge : le curseur monte jusqu'au bout puis redescend ; un appui sur A choisit la
   puissance et lance. Revenu à zéro sans appui : on revient à la visée. B annule. */
static void etat_jauge(void)
{
    int e = J.equipe;
    if (est_demo()) {
        J.jauge += FX_UN / J.opt.jauge;
        if (J.jauge >= J.demo_jauge_cible || J.jauge >= FX_UN) {
            if (J.jauge > FX_UN) J.jauge = FX_UN;
            ihm_jauge(J.jauge);
            if (fx_abs(J.jauge - FX(0.8)) <= FX(0.02)) {
                ihm_bandeau(PAL_JAUNE, "BONNE PUISSANCE");
                son_jouer(SND_VALIDE);
            }
            lancer(J.ia.puissance, J.ia.ecart);
            return;
        }
        ihm_jauge(J.jauge);
        return;
    }
    {
        u8 a = appui(e);
        if ((a & CNT_A) || chrono_ecoule()) {
            if (!(a & CNT_A)) ihm_bandeau(PAL_ROUGE, "TEMPS ECOULE");
            valider_puissance();
            return;
        }
        if (a & CNT_B) { J.etat = E_VISEE; ihm_jauge_cacher(); return; }
        if (J.phase == 0) {
            J.jauge += FX_UN / J.opt.jauge;
            if (J.jauge >= FX_UN) { J.jauge = FX_UN; J.phase = 2; }      /* redescend */
        } else {
            J.jauge -= FX_UN / J.opt.jauge;
            if (J.jauge <= 0) { J.etat = E_VISEE; ihm_jauge_cacher(); return; }
        }
        ihm_jauge(J.jauge);
    }
}

static int carreau(void)
{
    const Objet *o = &J.mene.monde.obj[J.obj];
    const Objet *c;
    if (J.cible < 0) return 0;
    c = &J.mene.monde.obj[J.cible];
    return c->touche && objet_en_jeu(o) &&
           fx_norme(o->x - J.cible_x, o->y - J.cible_y) < FX(0.15) &&   /* reste à sa place (deux diamètres) */
           (!objet_en_jeu(c) || fx_norme(c->x - J.cible_x, c->y - J.cible_y) > FX(0.5));
}

/* Cinématique après un tir réussi (cine.c) : carreau, boule qui patine en arrière, ou choc.
   « En arrière » : la boule du tireur finit en deçà de l'endroit où était la boule visée. */
static u8 type_cine(const Objet *o)
{
    s8 apres, gain;
    fx dy;
    int recul;
    if (!J.tir || o->etat == ETAT_NULLE || J.cible <= 0 || but_nul(&J.mene)) return CINE_AUCUNE;
    if (!J.mene.monde.obj[J.cible].touche) return CINE_AUCUNE;
#ifdef CINE_TOUJOURS
    return CINE_CHOC;               /* essai : chaque tir qui touche a sa cinématique */
#endif
    apres = bilan(J.equipe);
    gain = (s8)(apres - J.bilan_avant);
    dy = o->y - J.cible_y;
    recul = J.mene.sens > 0 ? dy < -FX(0.05) : dy > FX(0.05);
    if (carreau()) return recul ? CINE_PATINE : CINE_CARREAU;
    if (gain > 0 && apres > 0) return recul ? CINE_PATINE : CINE_CHOC;
    return CINE_AUCUNE;
}

/* Verdict après un lancer : message, bruitage et gros plan du joueur. On ne célèbre que
   ce qui améliore la mène pour son équipe (points gagnés, point repris, carreau) ; une
   boule qui ne change rien n'a pas droit à la joie, même si l'équipe garde le point grâce
   à une boule précédente. */
static void verdict(const Objet *o)
{
    int e = J.equipe;
    s8 apres = bilan(e), gain = (s8)(apres - J.bilan_avant);
    int touche = J.cible >= 0 && J.mene.monde.obj[J.cible].touche;
    char buf[20];

    if (o->etat == ETAT_NULLE) {
        ihm_bandeau(PAL_ROUGE, "BOULE NULLE"); son_jouer(SND_DECEPTION); J.reac = POSE_DECEPTION;
        return;
    }
    if (but_nul(&J.mene)) {                     /* art. 13 : peut profiter à l'équipe qui joue */
        if (apres > 0) { ihm_bandeau(PAL_JAUNE, "BUT NUL ! A VOTRE AVANTAGE"); son_jouer(SND_APPLAUDISSEMENTS); }
        else { ihm_bandeau(PAL_ROUGE, "BUT NUL !"); son_jouer(SND_DECEPTION); J.reac = POSE_DECEPTION; }
        return;
    }
    if (carreau()) {
        ihm_bandeau(PAL_JAUNE, "CARREAU !"); son_jouer(SND_APPLAUDISSEMENTS); J.ralenti = 1;
        return;
    }
    if (gain > 0 && apres > 0) {
        /* Première boule de la mène loin du but : elle a le point, sans exploit. */
        int seule = J.bilan_avant == 0 && equipe_au_point(&J.mene) == e && compter_mene(&J.mene).points == 1 &&
                    distance_au_but(&J.mene, J.obj) > FX(0.5);
        char *q = buf;
        const char *t = touche ? "TOUCHE ! +" : "POINT ! +";
        while (*t) *q++ = *t++;
        ihm_entier(q, apres, 1);
        if (seule) { ihm_bandeau(PAL_BLANC, "POINT"); J.reac = NB_POSES; return; }
        ihm_bandeau(PAL_JAUNE, buf); son_jouer(SND_APPLAUDISSEMENTS_COURTS);
        return;
    }
    if (apres > 0) {                            /* l'équipe garde le point, sans gain */
        ihm_bandeau(PAL_BLANC, touche ? "TOUCHE, POINT GARDE" : "POINT GARDE");
        J.reac = gain < 0 ? POSE_DECEPTION : NB_POSES;
        return;
    }
    if (gain > 0 && apres == 0) {               /* plus de retard : égalité au but */
        ihm_bandeau(PAL_BLANC, "EGALITE");
        J.reac = NB_POSES;
        return;
    }
    ihm_bandeau(PAL_BLANC, touche ? "TOUCHE, PAS LE POINT" : "PAS LE POINT");
    J.reac = POSE_DECEPTION;
}


/* ---------------------------------------------------------------- beaux coups et bonus */

/* Beau point (boule pointée qui prend le point) : CINE_BIBERON si elle touche le cochonnet,
   CINE_PARFAIT à 3 cm au plus, CINE_DEVANT si elle s'arrête juste devant (5 à 40 cm en deçà,
   10 cm de côté au plus) en reprenant le point à l'adversaire. */
static u8 beau_point(const Objet *o)
{
    const Objet *b = &J.mene.monde.obj[0];
    s8 apres, gain;
    fx dd, lon, lat;
    if (J.tir || J.lance_but || o->etat == ETAT_NULLE || !objet_en_jeu(b) || but_nul(&J.mene)) return CINE_AUCUNE;
    apres = bilan(J.equipe);
    gain = (s8)(apres - J.bilan_avant);
    if (gain <= 0 || apres <= 0 || equipe_au_point(&J.mene) != J.equipe) return CINE_AUCUNE;
    dd = fx_norme(o->x - b->x, o->y - b->y) - o->rayon - b->rayon;
    if (dd <= FX(0.004)) return CINE_BIBERON;
    if (dd <= FX(0.03)) return CINE_PARFAIT;
    lon = J.mene.sens > 0 ? b->y - o->y : o->y - b->y;
    lat = fx_abs(o->x - b->x);
    if (J.bilan_avant < 0 && lon >= FX(0.06) && lon <= FX(0.40) && lat <= FX(0.10)) return CINE_DEVANT;
    return CINE_AUCUNE;
}

static char *copier_txt(char *q, const char *t) { while (*t) *q++ = *t++; *q = 0; return q; }

/* « BONUS +300 » sous le bandeau, et au total du joueur (mode histoire, équipe 0). */
static void afficher_gain(u16 gain)
{
    char buf[20], *q = buf;
    q = copier_txt(q, "BONUS +");
    ihm_entier(q, gain, 1);
    ihm_centre(12, PAL_JAUNE, buf);
}

static void donner_bonus(u8 cine, u8 point)
{
    u16 gain = 0;
    if (J.equipe != 0 || !humain(0) || J.opt.mode != MODE_HISTOIRE) return;
    if (cine != CINE_AUCUNE) gain = carreau() ? BONUS_CARREAU : BONUS_TIR;
    else if (point == CINE_BIBERON) gain = BONUS_BIBERON;
    else if (point == CINE_PARFAIT) gain = BONUS_PARFAIT;
    else if (point == CINE_DEVANT) gain = BONUS_DEVANT;
    if (!gain) return;
    J.bonus += gain;
    afficher_gain(gain);
}

/* ---------------------------------------------------------------- épreuves bonus

   Fanny seule, 5 boules au fer, une cible par boule, de plus en plus loin :
   - PRECISION : une boule posée dans un cercle ; touchée 300, carreau 500 ;
   - SOUCHE    : une boule posée sur une souche (47 cm) ; la faire tomber 400 ;
   - OEUF      : un œuf posé sur une bûche couchée (24 cm) ; le casser 500.
   La souche et la bûche arrêtent la boule qui les heurte. La boule passe au-dessus de la
   cible si elle tombe trop loin : il faut viser un peu au-delà pour la cueillir en vol. */
static const fx DIST_EPREUVE[BOULES_EPREUVE] = { FX(6.0), FX(7.0), FX(7.5), FX(8.5), FX(9.5) };
static const fx X_EPREUVE[BOULES_EPREUVE] = { FX(0.0), FX(-0.6), FX(0.5), FX(-0.3), FX(0.7) };
static const char *const NOMS_EPREUVE[NB_EPREUVES] = { "TIR DE PRECISION", "TIR SUR LA SOUCHE", "TIR DE L'OEUF" };
#define SOUCHE_HAUT  FX(0.47)
#define SOUCHE_R     FX(0.17)
#define BUCHE_HAUT   FX(0.24)
#define BUCHE_DEMI   FX(0.33)       /* demi-longueur, en travers du terrain */
#define BUCHE_PROF   FX(0.12)       /* demi-épaisseur, dans le sens du jeu */
#define R_OEUF       FX(0.03)
#define GAIN_TOUCHE  300
#define GAIN_CARREAU 500
#define GAIN_SOUCHE  400
#define GAIN_OEUF    500

static void maj_score(void)
{
    if (MODE_EPREUVE) {
        char buf[40], *q = buf;
        ihm_effacer_ligne(3);
        ihm_effacer_ligne(4);
        ihm_centre(3, PAL_JAUNE, NOMS_EPREUVE[J.opt.epreuve % NB_EPREUVES]);
        q = copier_txt(q, "BOULE ");
        q = ihm_entier(q, J.essai + 1, 1);
        q = copier_txt(q, " / 5     BONUS ");
        ihm_entier(q, J.bonus, 1);
        ihm_centre(4, PAL_BLANC, buf);
        return;
    }
    ihm_score(&J.partie, &J.mene, nom_equipe(0), nom_equipe(1));
}

static void epreuve_essai(void)
{
    J.mene.monde = J.modele;
    J.mene.en_main[0] = (u8)(BOULES_EPREUVE - J.essai);
    J.mene.en_main[1] = 0;
    J.tx = X_EPREUVE[J.essai];
    J.ty = J.mene.cercle_y + (J.mene.sens > 0 ? DIST_EPREUVE[J.essai] : -DIST_EPREUVE[J.essai]);
    J.touche_cible = 0;
    J.obj_cible = -1;
    J.ovx = J.ovy = J.ovz = 0;
    if (J.opt.epreuve == EPREUVE_PRECISION) {
        int i = monde_ajouter(&J.mene.monde, OBJ_BOULE, 1);
        Objet *c = &J.mene.monde.obj[i];
        c->x = J.tx; c->y = J.ty; c->z = 0;
        c->etat = ETAT_ARRET;
        J.obj_cible = (int8_t)i;
        J.tz = 0;
    } else {
        J.tz = J.opt.epreuve == EPREUVE_SOUCHE ? SOUCHE_HAUT : BUCHE_HAUT;
        J.ox = J.tx; J.oy = J.ty; J.oz = J.tz;
    }
    J.equipe = 0;
    J.lance_but = 0;
    preparer_tour();
}

static void epreuve_debut(void)
{
    mene_init(&J.mene, &J.partie, &TERRAINS[J.opt.terrain], alea_suivant(&J.alea));
    J.mene.monde.obj[0].etat = ETAT_NULLE;      /* pas de cochonnet */
    J.modele = J.mene.monde;
    J.essai = 0;
    J.reac = J.reac2 = NB_POSES;
    son_jouer(SND_CIGALES);
    epreuve_essai();
    J.etat = E_INTRO_MENE;
    if (J.opt.demo_auto) {
        static const char *const BANDEAUX[NB_EPREUVES] = {
            "BONUS : TIR DE PRECISION",
            "BONUS : TIR SUR LA SOUCHE",
            "BONUS : TIR DE L'OEUF"
        };
        J.minuteur = 70;
        ihm_bandeau(PAL_JAUNE, BANDEAUX[J.opt.epreuve % NB_EPREUVES]);
    } else {
        J.minuteur = 120;
        ihm_bandeau(PAL_JAUNE, "EPREUVE BONUS : 5 BOULES");
    }
}

/* Pendant le vol : la boule cueille-t-elle l'objet posé ? heurte-t-elle la souche, la bûche ? */
static void epreuve_vol(Objet *o)
{
    fx dx, dy, dz, r;
    if (J.opt.epreuve == EPREUVE_PRECISION || J.touche_cible || o->etat == ETAT_NULLE) return;
    dx = o->x - J.ox;
    dy = o->y - J.oy;
    if (J.opt.epreuve == EPREUVE_SOUCHE) { dz = o->z - J.oz; r = 2 * RAYON_BOULE + FX(0.03); }
    else { dz = o->z + RAYON_BOULE - (J.oz + R_OEUF); r = RAYON_BOULE + R_OEUF + FX(0.02); }
    if (fx_abs(dx) < r && fx_abs(dy) < r && fx_abs(dz) < r && fx_norme(fx_norme(dx, dy), dz) < r) {
        J.touche_cible = 1;
        son_jouer(SND_CHOC);
        J.ovx = o->vx / 2;
        J.ovy = (o->vy * 3) / 4;
        J.ovz = FX(2.2);
        o->vx /= 3;
        o->vy /= 3;
        return;
    }
    if (J.opt.epreuve == EPREUVE_SOUCHE
            ? (o->z < J.tz && fx_norme(o->x - J.tx, o->y - J.ty) < SOUCHE_R + RAYON_BOULE)
            : (o->z < J.tz && fx_abs(o->x - J.tx) < BUCHE_DEMI && fx_abs(o->y - J.ty) < BUCHE_PROF + RAYON_BOULE)) {
        fx recul = (J.opt.epreuve == EPREUVE_SOUCHE ? SOUCHE_R : BUCHE_PROF) + RAYON_BOULE + FX(0.02);
        o->vx = o->vy = o->vz = 0;
        o->z = 0;
        o->y = J.ty + (J.mene.sens > 0 ? -recul : recul);      /* elle retombe au pied, côté joueur */
        o->etat = ETAT_ARRET;
        son_jouer(SND_CHOC);
    }
}

/* La boule tombée de la souche suit sa trajectoire jusqu'au sol. */
static void epreuve_animer(void)
{
    if (!J.touche_cible || J.opt.epreuve != EPREUVE_SOUCHE || (J.oz <= 0 && J.ovz <= 0)) return;
    J.ox += J.ovx / 60;
    J.oy += J.ovy / 60;
    J.oz += J.ovz / 60;
    J.ovz -= GRAVITE / 60;
    if (J.oz < 0) { J.oz = 0; J.ovz = 0; son_jouer(SND_CHUTE); }
}

static void epreuve_resultat(void)
{
    u16 gain = 0;
    const char *t = "RATE";
    char buf[32], *q = buf;
    if (J.opt.epreuve == EPREUVE_PRECISION) {
        const Objet *c = &J.mene.monde.obj[J.obj_cible], *o = &J.mene.monde.obj[J.obj];
        if (c->touche) {
            int car = objet_en_jeu(o) && fx_norme(o->x - J.tx, o->y - J.ty) < FX(0.15) &&
                      (!objet_en_jeu(c) || fx_norme(c->x - J.tx, c->y - J.ty) > FX(0.5));
            gain = car ? GAIN_CARREAU : GAIN_TOUCHE;
            t = car ? "CARREAU !" : "TOUCHE !";
            if (car && (prefs_get()->cinematiques || est_demo())) cine_tir(CINE_CARREAU, 1, !est_demo());
        }
    } else if (J.touche_cible) {
        gain = J.opt.epreuve == EPREUVE_SOUCHE ? GAIN_SOUCHE : GAIN_OEUF;
        t = J.opt.epreuve == EPREUVE_SOUCHE ? "LA BOULE TOMBE !" : "OEUF CASSE !";
    }
    J.reac_perso = FANNY;
    J.reac_t = 0;
    if (gain) {
        J.bonus += gain;
        q = copier_txt(q, t);
        q = copier_txt(q, " +");
        ihm_entier(q, gain, 1);
        ihm_bandeau(PAL_JAUNE, buf);
        son_jouer(SND_APPLAUDISSEMENTS);
        J.reac = POSE_JOIE;
    } else {
        ihm_bandeau(PAL_ROUGE, t);
        son_jouer(SND_DECEPTION);
        J.reac = POSE_DECEPTION;
    }
    maj_score();
}

static void epreuve_fin(void)
{
    char buf[32], *q = buf;
    J.etat = E_FIN_PARTIE;
    J.minuteur = DUREE_FIN;
    J.resultat = 0;
    J.reac = J.bonus ? POSE_JOIE : POSE_DECEPTION;
    J.reac_perso = FANNY;
    J.reac2 = NB_POSES;
    J.reac_t = 0;
    ihm_bandeau_effacer();
    ihm_effacer_ligne(12);
    ihm_centre(13, PAL_JAUNE, "EPREUVE TERMINEE");
    q = copier_txt(q, "BONUS : ");
    q = ihm_entier(q, J.bonus, 1);
    copier_txt(q, " POINTS");
    ihm_centre(15, PAL_BLANC, buf);
}

/* Décor de l'épreuve : cercle de la cible, souche ou bûche, et l'objet posé dessus. */
static void dessiner_epreuve(void)
{
    s16 sx, sy;
    fx d;
    if (J.opt.epreuve == EPREUVE_PRECISION) {
        if ((d = camera_projeter(&J.cam, J.tx, J.ty, 0, &sx, &sy)))
            scene_ajouter(SPR_CERCLE, sx, (s16)(sy + 4), camera_zoom(FX(0.55), d, 64), d + FX(0.05));
        return;
    }
    if ((d = camera_projeter(&J.cam, J.tx, J.ty, 0, &sx, &sy))) {
        if (J.opt.epreuve == EPREUVE_SOUCHE)
            scene_ajouter(SPR_CINE_SOUCHE, sx, (s16)(sy + 3), camera_zoom(FX(0.40), d, 64), d + FX(0.03));
        else
            scene_ajouter(SPR_CINE_BUCHE, sx, (s16)(sy + 2), camera_zoom(FX(0.70), d, 112), d + FX(0.03));
    }
    if ((d = camera_projeter(&J.cam, J.ox, J.oy, J.oz, &sx, &sy))) {
        if (J.opt.epreuve == EPREUVE_SOUCHE)
            scene_ajouter(SPR_BOULE_ROUGE, sx, sy, camera_zoom(TAILLE_BOULE, d, 32), d - FX(0.02));
        else if (J.touche_cible)
            scene_ajouter(SPR_CINE_OEUF_CASSE, sx, (s16)(sy + 2), camera_zoom(FX(0.18), d, 48), d - FX(0.02));
        else
            scene_ajouter(SPR_CINE_OEUF, sx, sy, camera_zoom(FX(0.12), d, 32), d - FX(0.02));
    }
}

static void etat_vol(void)
{
    const Objet *o = &J.mene.monde.obj[J.obj];
    uint8_t rebonds[MAX_OBJ], touche[MAX_OBJ], etat_av = o->etat;
    int i, n = J.mene.monde.n, bouge;
    u8 geste = J.tir ? POSE_TIR : POSE_POINTE;
    if (J.minuteur < DUREE_ELAN) {                  /* élan : la boule reste en main */
        J.minuteur++;
        J.pose = (u8)(geste + J.minuteur / IMG_DUREE);   /* atteint IMG_LACHER quand la boule part */
        return;
    }
    for (i = 0; i < n; i++) { rebonds[i] = J.mene.monde.obj[i].rebonds; touche[i] = J.mene.monde.obj[i].touche; }
    bouge = physique_image(&J.mene.monde);
    if (MODE_EPREUVE) epreuve_vol(&J.mene.monde.obj[J.obj]);
    /* Bruitages : choc entre objets, chute au sol, début du roulement de l'objet lancé. */
    for (i = 0; i < n; i++)
        if (J.mene.monde.obj[i].touche && !touche[i]) { son_jouer(SND_CHOC); break; }
    if (i == n) {
        for (i = 0; i < n; i++)
            if (J.mene.monde.obj[i].rebonds > rebonds[i]) { son_jouer(SND_CHUTE); break; }
        if (i == n && etat_av == ETAT_VOL && o->etat == ETAT_ROULE) son_jouer(SND_ROULE);
    }
    if (o->etat != ETAT_NULLE) camera_suivre(&J.cam, o->y);
    J.minuteur++;
    if (J.minuteur > DUREE_ELAN + 40) J.pose = POSE_ATTENTE;      /* fin du geste tenue un moment */
    else {                                          /* accompagnement après le lâcher */
        u16 k = (u16)(IMG_LACHER + (J.minuteur - DUREE_ELAN) / (IMG_DUREE + 1));
        if (k > NB_IMG_GESTE - 1) k = NB_IMG_GESTE - 1;
        J.pose = (u8)(geste + k);
    }
    if (bouge) return;

    J.etat = E_ARRET;
    J.minuteur = VIF(100, 55);
    J.reac_perso = J.lanceur;
    J.reac_t = 0;
    J.reac = POSE_JOIE;
    if (MODE_EPREUVE) { epreuve_resultat(); return; }
    if (J.lance_but) {
        if (but_valide(&J.mene, o->x, o->y)) {
            ihm_bandeau(PAL_JAUNE, "BUT VALABLE"); son_jouer(SND_APPLAUDISSEMENTS_COURTS);
            J.reac = NB_POSES;                      /* rien de spécial : pas de gros plan */
        } else {
            ihm_bandeau(PAL_ROUGE, "BUT NON VALABLE"); son_jouer(SND_DECEPTION); J.reac = POSE_DECEPTION;
        }
        return;
    }
    if (!J.tir && o->etat != ETAT_NULLE && objet_en_jeu(&J.mene.monde.obj[0])) {
        /* Mesure : la boule jouée par rapport au but, et le point. */
        char buf[24], *q = buf;
        fx dd = fx_norme(o->x - J.mene.monde.obj[0].x, o->y - J.mene.monde.obj[0].y) - o->rayon - J.mene.monde.obj[0].rayon;
        int32_t cm = (int32_t)(((int64_t)(dd > 0 ? dd : 0) * 100) >> 16);
        q = ihm_entier(q, cm, 1);
        *q++ = ' '; *q++ = 'C'; *q++ = 'M'; *q++ = ' '; *q++ = 'D'; *q++ = 'U'; *q++ = ' ';
        *q++ = 'B'; *q++ = 'U'; *q++ = 'T'; *q = 0;
        ihm_centre(11, PAL_BLANC, buf);
    }
    {
        u8 c = type_cine(o);
        u8 bp = c == CINE_AUCUNE ? beau_point(o) : CINE_AUCUNE;
        u8 inter = !est_demo();
        if (prefs_get()->cinematiques || est_demo()) {
            if (c != CINE_AUCUNE) cine_tir(c, (u8)carreau(), inter);
            else if (bp != CINE_AUCUNE) cine_point(bp, inter);
        }
        verdict(o);
        if (!prefs_get()->ralenti && !est_demo()) J.ralenti = 0;
        if (bp != CINE_AUCUNE) {
            ihm_bandeau(PAL_JAUNE, bp == CINE_BIBERON ? "BIBERON !" : bp == CINE_PARFAIT ? "POINT PARFAIT !" : "DEVANT DE BOULE !");
            son_jouer(SND_APPLAUDISSEMENTS);
            J.reac = POSE_JOIE;
        }
        donner_bonus(c, bp);
    }
}

/* Ralenti du dernier lancer : on rejoue la physique depuis le départ, une image sur trois.
   Le moteur est déterministe (même graine de bruit), l'arrivée est donc identique. */
static void etat_ralenti(void)
{
    const Objet *o = &J.mene.monde.obj[J.obj];
    if (!est_demo() && J.minuteur > 15 &&
        ((fronts[0] | fronts[1]) & (CNT_A | CNT_B))) {
        J.mene.monde = J.fin;
        J.etat = E_ARRET;
        J.minuteur = 20;
        return;
    }
    if (++J.minuteur % 3) return;
    if (o->etat != ETAT_NULLE) camera_suivre(&J.cam, o->y);
    if (physique_image(&J.mene.monde)) return;
    J.mene.monde = J.fin;
    J.etat = E_ARRET;
    J.minuteur = 60;
}

static void etat_arret(void)
{
    if (--J.minuteur) return;
    if (J.ralenti) {
        J.ralenti = 0;
        J.fin = J.mene.monde;
        J.mene.monde = J.replay;
        J.cam = J.replay_cam;
        J.etat = E_RALENTI;
        J.minuteur = 0;
        J.reac_t = 0;
        ihm_bandeau(PAL_BLANC, "RALENTI");
        return;
    }
    if (J.opt.coups_max && ++J.coups_joues >= J.opt.coups_max) {
        J.demo_quitte = 1;
        return;
    }
    if (MODE_EPREUVE) {
        if (++J.essai < BOULES_EPREUVE) epreuve_essai();
        else epreuve_fin();
        return;
    }
    if (J.lance_but) {
        Objet *b = &J.mene.monde.obj[0];
        if (but_valide(&J.mene, b->x, b->y)) {
            J.lance_but = 0;
            J.equipe = (int8_t)equipe_suivante(&J.mene);
            preparer_tour();
            return;
        }
        /* Art. 7 : trois essais ; ensuite l'équipe adverse place le but à la main, à un
           endroit réglementaire, et l'équipe qui a manqué ses essais joue la première boule. */
        b->etat = ETAT_EN_MAIN;
        if (++J.essais_but >= 3) {
            static const fx DISTANCES[3] = { FX(7.5), FX(6.8), FX(8.5) };
            u8 k;
            J.essais_but = 0;
            for (k = 0; k < 3; k++) {
                fx x = J.mene.cercle_x / 2;
                fx y = J.mene.cercle_y + (J.mene.sens > 0 ? DISTANCES[k] : -DISTANCES[k]);
                if (but_valide(&J.mene, x, y)) {
                    b->x = x; b->y = y; b->z = 0;
                    b->vx = b->vy = b->vz = 0;
                    b->etat = ETAT_ARRET;
                    break;
                }
            }
            if (b->etat == ETAT_ARRET) {
                J.lance_but = 0;
                J.equipe = (int8_t)equipe_suivante(&J.mene);
                preparer_tour();
                ihm_bandeau(PAL_BLANC, J.mene.equipe_but == 0 ? "BUT PLACE PAR LES ROUGES" : "BUT PLACE PAR LES BLEUS");
                return;
            }
            J.equipe = (int8_t)(1 - J.equipe);       /* aucun endroit valable : l'adversaire lance */
        }
        preparer_tour();
        return;
    }
    J.equipe = (int8_t)equipe_suivante(&J.mene);
    if (J.equipe == AUCUNE_EQUIPE) {
        ResultatMene r = compter_mene(&J.mene);
        int gagnant;
        char buf[32], *q = buf;
        const char *n;
        J.etat = E_FIN_MENE;
        J.minuteur = VIF(180, 90);
        if (!but_nul(&J.mene)) camera_viser(&J.cam, J.mene.monde.obj[0].y);
        J.reac = J.reac2 = NB_POSES;
        if (r.equipe < 0) {
            ihm_bandeau(PAL_BLANC, "MENE NULLE");
        } else {
            for (n = NOMS_EQUIPE[r.equipe]; *n; ) *q++ = *n++;
            *q++ = ' '; *q++ = '+';
            q = ihm_entier(q, r.points, 1);
            ihm_bandeau(r.equipe == 0 ? PAL_BLEU : PAL_ROUGE, buf);
            son_jouer(SND_APPLAUDISSEMENTS);
            J.reac = POSE_JOIE;                     /* le capitaine de l'équipe qui marque */
            J.reac_perso = EQUIPIERS[r.equipe][0];
            J.reac_t = 0;
        }
        gagnant = partie_appliquer(&J.partie, &J.mene, r);
        if (gagnant < 0 && J.opt.aux_points && J.opt.menes_max && J.partie.num_mene >= J.opt.menes_max &&
            J.partie.score[0] != J.partie.score[1])         /* arcade : 5 mènes, l'équipe qui mène gagne */
            gagnant = J.partie.score[0] > J.partie.score[1] ? 0 : 1;
        maj_score();
        if (gagnant >= 0) {
            J.resultat = (s8)gagnant;
            J.etat = E_FIN_PARTIE;
            J.minuteur = DUREE_FIN;     /* le jingle part à l'image suivante (après les applaudissements) */
            J.reac = POSE_JOIE;          J.reac_perso = EQUIPIERS[gagnant][0];
            J.reac2 = POSE_DECEPTION;    J.reac2_perso = EQUIPIERS[1 - gagnant][0];
            J.reac_t = 0;
            if (nom_equipe(0) != NOMS_EQUIPE[0]) {        /* « FANNY GAGNE ! » */
                char *q2 = buf;
                const char *n2;
                for (n2 = nom_equipe(gagnant); *n2; ) *q2++ = *n2++;
                for (n2 = " GAGNE !"; *n2; ) *q2++ = *n2++;
                *q2 = 0;
                ihm_centre(13, gagnant == 0 ? PAL_BLEU : PAL_ROUGE, buf);
            } else
                ihm_centre(13, gagnant == 0 ? PAL_BLEU : PAL_ROUGE,
                           gagnant == 0 ? "LES BLEUS GAGNENT !" : "LES ROUGES GAGNENT !");
            if (J.opt.aux_points && J.partie.score[0] < J.partie.cible &&
                J.partie.score[1] < J.partie.cible)
                ihm_centre(15, PAL_BLANC, "VICTOIRE AUX POINTS");
            if (J.opt.mode != MODE_DEMO && J.opt.mode != MODE_HISTOIRE)
                ihm_centre(26, PAL_BLANC, J.opt.arcade ? "GAME OVER" : "A OU START : CONTINUER");
        }
        return;
    }
    preparer_tour();
}

/* ---------------------------------------------------------------- dessin */

static void dessiner(void)
{
    const Monde *m = &J.mene.monde;
    s16 sx, sy;
    fx d;
    u8 i;

    camera_animer(&J.cam);
    scene_debut();

    /* Sol qui défile, bordures en bois et bout du terrain. */
    scene_terrain(&J.cam, m->demi_largeur, m->longueur);
    if ((d = camera_projeter(&J.cam, J.mene.cercle_x, J.mene.cercle_y - FX(0.0), 0, &sx, &sy)))
        scene_ajouter(SPR_CERCLE, sx, (s16)(sy + 4), camera_zoom(FX(0.55), d, 64), d + FX(0.05));

    for (i = 0; i < m->n; i++) {
        const Objet *o = &m->obj[i];
        if (!objet_en_jeu(o)) continue;
        if (!(d = camera_projeter(&J.cam, o->x, o->y, o->z, &sx, &sy))) continue;
        if (o->type == OBJ_BUT) {
            scene_ajouter(SPR_COCHONNET, sx, sy, camera_zoom(TAILLE_BUT, d, 16), d);
        } else {
            scene_ajouter(o->equipe == 0 ? SPR_BOULE : SPR_BOULE_ROUGE, sx, sy,
                          camera_zoom(TAILLE_BOULE, d, 32), d);
            if (o->z > FX(0.01)) {          /* en l'air : l'ombre montre où elle passe au sol */
                s16 ox, oy;
                fx od = camera_projeter(&J.cam, o->x, o->y, 0, &ox, &oy);
                if (od) scene_ajouter(SPR_OMBRE, ox, (s16)(oy + 2), camera_zoom(TAILLE_BOULE, od, 32), od + FX(0.02));
            }
        }
    }

    /* Le joueur qui lance, dans le cercle. */
    if ((d = camera_projeter(&J.cam, J.mene.cercle_x, J.mene.cercle_y, 0, &sx, &sy))) {
        int e = J.equipe >= 0 ? J.equipe : 0;
        /* Pendant le vol et jusqu'au verdict : celui qui a lancé, pas le suivant de l'équipe. */
        u8 perso = (J.etat == E_VOL || J.etat == E_ARRET || J.etat == E_RALENTI) ? J.lanceur
                   : EQUIPIERS[e][joueur_courant(&J.mene, (Formation)J.opt.formation, e)];
        u8 pose = (J.etat == E_VOL || J.etat == E_ARRET || J.etat == E_RALENTI) ? J.pose : POSE_ATTENTE;
        scene_ajouter(SPR_PERSO(perso, pose), sx, sy,
                      camera_zoom(FX(1.75), d, 112), d - FX(0.05));
    }

    /* Gros plan de réaction, au premier plan en bas de l'écran (pas pendant le ralenti).
       Joie : le personnage sautille ; déception : il s'affaisse un peu. */
    if (J.reac < NB_POSES && J.etat != E_RALENTI) {
        s16 dy;
        u16 t = J.reac_t++;
        if (J.reac == POSE_JOIE) { u16 k = t % 20; dy = (s16)-(k < 10 ? k : 20 - k) * 2; }
        else dy = t < 12 ? (s16)(t / 3) : 4;
        /* entrée par le bas pendant les 8 premières images */
        if (t < 8) dy += (s16)((8 - t) * 14);
        scene_ajouter(SPR_PERSO(J.reac_perso, J.reac), J.reac2 < NB_POSES ? 72 : 52,
                      (s16)(228 + dy), ZOOM_PLEIN, FX(0.01));
        if (J.reac2 < NB_POSES)
            scene_ajouter(SPR_PERSO(J.reac2_perso, J.reac2), 232,
                          (s16)(228 + (t < 12 ? t / 3 : 4) + (t < 8 ? (8 - t) * 14 : 0)), ZOOM_PLEIN, FX(0.01));
    }

    if (MODE_EPREUVE) dessiner_epreuve();

    /* Passants dans le décor, animaux au bord du terrain. */
    ambiance_fond();
    ambiance_bord(&J.cam, m);

    /* Viseur au sol, donnée et trajectoire prévue. */
    {
        u8 aides = est_demo() ? AIDES_COMPLETES : prefs_get()->aides_visee;
        if (J.etat == E_VISEE || J.etat == E_JAUGE) {
            calculer_apercu();
            if ((d = camera_projeter(&J.cam, J.wx, J.wy, 0, &sx, &sy)))
                scene_ajouter(SPR_VISEUR, sx, (s16)(sy + 8), camera_zoom(FX(0.30), d, 16), FX(0.7));
            if (aides == AIDES_COMPLETES && J.apercu) {
                if ((d = camera_projeter(&J.cam, J.chute_x, J.chute_y, 0, &sx, &sy)))
                    scene_ajouter(SPR_CHUTE, sx, (s16)(sy + 8), camera_zoom(FX(0.45), d, 32), FX(0.69));
                for (i = 0; i < NB_TRACE; i++)
                    if ((d = camera_projeter(&J.cam, J.trace_x[i], J.trace_y[i], J.trace_z[i], &sx, &sy)))
                        scene_ajouter(SPR_TRACE, sx, (s16)(sy + 8), camera_zoom(FX(0.22), d, 16), FX(0.68));
            }
            if (aides == AIDES_COMPLETES && J.vive) {
                if ((d = camera_projeter(&J.cam, J.vive_x, J.vive_y, 0, &sx, &sy)))
                    scene_ajouter(SPR_CHUTE_VIVE, sx, (s16)(sy + 8), camera_zoom(FX(0.45), d, 32), FX(0.66));
                for (i = 0; i < NB_TRACE; i++)
                    if ((d = camera_projeter(&J.cam, J.vtrace_x[i], J.vtrace_y[i], J.vtrace_z[i], &sx, &sy)))
                        scene_ajouter(SPR_TRACE_VIVE, sx, (s16)(sy + 8), camera_zoom(FX(0.22), d, 16), FX(0.65));
            }
        } else J.apercu = J.vive = 0;

        scene_afficher();
        if (aides != AIDES_AUCUNE)
            ihm_carte(&J.mene, J.etat == E_VISEE || J.etat == E_JAUGE, J.wx, J.wy,
                      aides == AIDES_COMPLETES && J.apercu, J.chute_x, J.chute_y);
        else ihm_carte_cacher();
        if (aides == AIDES_COMPLETES && (J.etat == E_VISEE || J.etat == E_JAUGE) && visuel_joueur(J.equipe)) {
            u16 ex = 0;
            u8 ez = ZOOM_PLEIN;
            s16 et = 0;
            if (MODE_EPREUVE && J.opt.epreuve == EPREUVE_SOUCHE) { ex = SPR_BOULE_ROUGE; ez = 123; et = 15; }
            if (MODE_EPREUVE && J.opt.epreuve == EPREUVE_OEUF) { ex = SPR_CINE_OEUF; ez = 79; et = 10; }
            ihm_lunette(&J.mene, J.wx, J.wy, ex, J.ox, J.oy, ez, et);
        } else ihm_lunette_cacher();
    }
}

/* ---------------------------------------------------------------- menu pause */

static void pause_dessiner(void)
{
    u8 i;
    ihm_effacer();
    if (J.pause_sous == 0) {
        static const char *const ITEMS[5] = {
            "REPRENDRE", "COMMANDES", "OPTIONS RAPIDES", "RECOMMENCER", "QUITTER AU MENU"
        };
        ihm_centre(6, PAL_JAUNE, "=== PAUSE ===");
        for (i = 0; i < 5; i++) {
            u8 y = (u8)(10 + i * 2);
            if (i == 3 && J.opt.arcade) continue;   /* pas de restart gratuit sur MVS */
            ihm_centre(y, i == J.pause_ligne ? PAL_JAUNE : PAL_BLANC, ITEMS[i]);
            if (i == J.pause_ligne) ihm_texte(9, y, PAL_JAUNE, ">");
        }
        ihm_centre(23, PAL_BLEU, "A:VALIDER   B OU START:REPRENDRE");
    } else if (J.pause_sous == 1) {
        ihm_centre(5, PAL_JAUNE, "=== COMMANDES ===");
        ihm_texte(4, 8,  PAL_JAUNE, "STICK"); ihm_texte(12, 8,  PAL_BLANC, "DEPLACER LE VISEUR");
        ihm_texte(4, 10, PAL_JAUNE, "A");     ihm_texte(12, 10, PAL_BLANC, "JAUGE / LANCER LA BOULE");
        ihm_texte(4, 12, PAL_JAUNE, "B");     ihm_texte(12, 12, PAL_BLANC, "TYPE DE LANCER / ANNULER");
        ihm_texte(4, 14, PAL_JAUNE, "C");     ihm_texte(12, 14, PAL_BLANC, "EFFET (GAUCHE DROITE RETRO)");
        ihm_texte(4, 16, PAL_JAUNE, "D");     ihm_texte(12, 16, PAL_BLANC, "SAUTER SUR BUT / BOULE");
        ihm_texte(4, 18, PAL_JAUNE, "START"); ihm_texte(12, 18, PAL_BLANC, "PAUSE");
        ihm_centre(23, PAL_BLEU, "B : RETOUR");
    } else if (J.pause_sous == 2) {
        static const char *const LIB[5] = { "MUSIQUE", "BRUITAGES", "CINEMATIQUES", "RALENTI CARREAU", "AIDES VISEE" };
        static const char *const AIDES_TXT[NB_AIDES] = { "COMPLETES", "CARTE SEULE", "AUCUNE" };
        const Prefs *p = prefs_get();
        const char *val[5];
        val[0] = p->musique ? "OUI" : "NON";
        val[1] = p->bruitages ? "OUI" : "NON";
        val[2] = p->cinematiques ? "OUI" : "NON";
        val[3] = p->ralenti ? "OUI" : "NON";
        val[4] = AIDES_TXT[p->aides_visee];
        ihm_centre(5, PAL_JAUNE, "=== OPTIONS RAPIDES ===");
        for (i = 0; i < 5; i++) {
            u8 y = (u8)(9 + i * 2);
            u8 pal = i == J.pause_ligne ? PAL_JAUNE : PAL_BLANC;
            ihm_texte(5, y, pal, LIB[i]);
            ihm_texte(23, y, pal, "<");
            ihm_texte(25, y, pal, val[i]);
            ihm_texte(37, y, pal, ">");
        }
        ihm_centre(23, PAL_BLEU, "GAUCHE DROITE:CHANGER  B:RETOUR");
    } else {
        ihm_centre(10, PAL_JAUNE, J.pause_sous == 3 ? "RECOMMENCER LE MATCH ?" : "QUITTER VERS LE MENU ?");
        ihm_texte(14, 14, J.pause_confirm == 0 ? PAL_JAUNE : PAL_BLANC, J.pause_confirm == 0 ? "> NON" : "  NON");
        ihm_texte(22, 14, J.pause_confirm == 1 ? PAL_JAUNE : PAL_BLANC, J.pause_confirm == 1 ? "> OUI" : "  OUI");
        ihm_centre(22, PAL_BLEU, "A:VALIDER   B:ANNULER");
    }
}

static void pause_entrer(void)
{
    J.etat_pause = J.etat;
    J.etat = E_PAUSE;
    J.pause_sous = 0;
    J.pause_ligne = 0;
    J.pause_confirm = 0;
    ihm_carte_cacher();
    ihm_jauge_cacher();
    ihm_icone_cacher();
    son_jouer(SND_MUSIQUE_STOP);
    pause_dessiner();
}

static void pause_reprendre(void)
{
    J.etat = J.etat_pause;
    ihm_effacer();
    maj_score();
    if (J.etat == E_VISEE || J.etat == E_JAUGE) {
        ihm_ligne(6, J.equipe == 0 ? PAL_BLEU : PAL_ROUGE, nom_joueur(J.equipe));
        ihm_texte(8, 6, PAL_BLANC, J.lance_but ? "LANCE LE BUT" : "JOUE");
        ihm_texte(1, 7, PAL_BLANC, CARAC[perso_courant(J.equipe)].style);
        if (MODE_EPREUVE) ihm_ligne(7, PAL_BLANC, "D : VISER LA CIBLE");
        if (J.etat == E_JAUGE) {
            ihm_jauge(J.jauge);
            ihm_texte(1, 26, PAL_BLEU, "A:LANCER  B:ANNULER");
        } else {
            afficher_hud_visee();
        }
    }
    son_jouer(SND_MUSIQUE_SIESTE);
}

static void etat_pause(void)
{
    u8 a = (u8)(fronts[0] | (J.opt.mode == MODE_2J || J.opt.manette_j2 ? fronts[1] : 0));
    u8 st = bios_statchange;
    if (J.pause_sous == 0) {
        if ((a & CNT_B) || (st & (CNT_START1 | CNT_START2))) {
            son_jouer(SND_BIP);
            pause_reprendre();
            return;
        }
        if (a & CNT_UP) {
            J.pause_ligne = J.pause_ligne == 0 ? 4 : (u8)(J.pause_ligne - 1);
            if (J.pause_ligne == 3 && J.opt.arcade) J.pause_ligne = 2;
            son_jouer(SND_BIP);
            pause_dessiner();
        } else if (a & CNT_DOWN) {
            J.pause_ligne = J.pause_ligne == 4 ? 0 : (u8)(J.pause_ligne + 1);
            if (J.pause_ligne == 3 && J.opt.arcade) J.pause_ligne = 4;
            son_jouer(SND_BIP);
            pause_dessiner();
        } else if (a & CNT_A) {
            son_jouer(SND_VALIDE);
            if (J.pause_ligne == 0) { pause_reprendre(); return; }
            if (J.pause_ligne == 1) { J.pause_sous = 1; pause_dessiner(); }
            else if (J.pause_ligne == 2) { J.pause_sous = 2; J.pause_ligne = 0; pause_dessiner(); }
            else if (J.pause_ligne == 3) { J.pause_sous = 3; J.pause_confirm = 0; pause_dessiner(); }
            else if (J.pause_ligne == 4) { J.pause_sous = 4; J.pause_confirm = 0; pause_dessiner(); }
        }
    } else if (J.pause_sous == 1) {
        if (a & (CNT_B | CNT_A)) {
            son_jouer(SND_BIP);
            J.pause_sous = 0;
            J.pause_ligne = 1;
            pause_dessiner();
        }
    } else if (J.pause_sous == 2) {
        if (a & CNT_B) {
            prefs_sauvegarder();
            son_jouer(SND_BIP);
            J.pause_sous = 0;
            J.pause_ligne = 2;
            pause_dessiner();
            return;
        }
        if (a & CNT_UP) {
            J.pause_ligne = J.pause_ligne == 0 ? 4 : (u8)(J.pause_ligne - 1);
            son_jouer(SND_BIP);
            pause_dessiner();
        } else if (a & CNT_DOWN) {
            J.pause_ligne = J.pause_ligne == 4 ? 0 : (u8)(J.pause_ligne + 1);
            son_jouer(SND_BIP);
            pause_dessiner();
        } else if (a & (CNT_LEFT | CNT_RIGHT | CNT_A)) {
            Prefs *p = prefs_edit();
            int sens = (a & CNT_LEFT) ? -1 : 1;
            switch (J.pause_ligne) {
            case 0: p->musique = !p->musique; if (!p->musique) son_jouer(SND_MUSIQUE_STOP); break;
            case 1: p->bruitages = !p->bruitages; break;
            case 2: p->cinematiques = !p->cinematiques; break;
            case 3: p->ralenti = !p->ralenti; break;
            case 4: p->aides_visee = (u8)((p->aides_visee + NB_AIDES + sens) % NB_AIDES); break;
            }
            prefs_sauvegarder();
            son_jouer(SND_BIP);
            pause_dessiner();
        }
    } else {
        if (a & (CNT_LEFT | CNT_RIGHT)) {
            J.pause_confirm = !J.pause_confirm;
            son_jouer(SND_BIP);
            pause_dessiner();
        } else if (a & CNT_B) {
            son_jouer(SND_BIP);
            J.pause_ligne = J.pause_sous == 3 ? 3 : 4;
            J.pause_sous = 0;
            pause_dessiner();
        } else if (a & CNT_A) {
            if (!J.pause_confirm) {
                son_jouer(SND_BIP);
                J.pause_ligne = J.pause_sous == 3 ? 3 : 4;
                J.pause_sous = 0;
                pause_dessiner();
            } else if (J.pause_sous == 3) {
                OptionsJeu o = J.opt;
                son_jouer(SND_VALIDE);
                o.graine += J.images + 1;
                jeu_demarrer(&o);
            } else {
                son_jouer(SND_VALIDE);
                J.quitter_partie = 1;
            }
        }
    }
}

int jeu_interrompu(void) { return J.interrompu; }

int jeu_image(void)
{
    lire_manettes();
#ifdef DEBUG_MANETTES
    {   /* diagnostic : boutons Neo Geo reçus en direct sur chaque port (lettre allumée = bouton enfoncé) */
        static const char L[8] = { 'H', 'B', 'G', 'D', 'A', 'B', 'C', 'D' };
        u8 port, k;
        for (port = 0; port < 2; port++) {
            u8 c = port ? (u8)~*REG_P2CNT : (u8)~*REG_P1CNT;
            char t[2] = { 0, 0 };
            ihm_texte(10, (u8)(9 + port), PAL_BLANC, port ? "J2" : "J1");
            for (k = 0; k < 8; k++) {
                t[0] = (c & (1 << k)) ? L[k] : '.';
                ihm_texte((u8)(13 + k * 2 + (k >= 4 ? 1 : 0)), (u8)(9 + port), PAL_JAUNE, t);
            }
        }
    }
#endif
    if (J.etat == E_PAUSE) {
        etat_pause();
        if (J.quitter_partie) {
            J.resultat = RES_QUITTER;
            scene_vider();
            ihm_carte_cacher();
            ihm_jauge_cacher();
            ihm_icone_cacher();
            ihm_effacer();
            return 1;
        }
        return 0;
    }
    if (J.opt.arcade) ihm_credits(J.images, est_demo());   /* en partie : la ligne du bas sert à la jauge */
    J.images++;
    /* Nouveau challenger : START du joueur 2 pendant une partie à un joueur. Sur MVS le BIOS
       appelle player_start (main.c), qui appelle jeu_defi() ; sur AES on lit START ici. */
    if (!J.opt.arcade && jeu_defi_possible() && !J.opt.manette_j2 && (bios_statchange & CNT_START2)) J.defi = 1;
    if (J.defi && J.etat != E_FIN_PARTIE) {
        J.resultat = RES_DEFI;
        scene_vider();
        ihm_carte_cacher();
        ihm_jauge_cacher();
        ihm_icone_cacher();
        ihm_effacer();
        return 1;
    }
    /* Pause sur START du joueur actif (jamais en conflit avec START2 Nouveau Challenger). */
    if (!est_demo() && J.etat != E_FIN_PARTIE) {
        u8 st = bios_statchange;
        u8 pause_j1 = !J.opt.manette_j2 && (st & CNT_START1);
        u8 pause_j2 = (J.opt.mode == MODE_2J || J.opt.manette_j2) && (st & CNT_START2);
        if (pause_j1 || pause_j2) {
            pause_entrer();
            return 0;
        }
    }
    if (est_demo() &&
        (((fronts[0] | fronts[1]) & CNT_A) || (!J.opt.arcade && (bios_statchange & (CNT_START1 | CNT_START2))))) {
        J.interrompu = 1;
        J.resultat = RES_INTERROMPUE;
        scene_vider();
        ihm_carte_cacher();
        ihm_jauge_cacher();
        ihm_icone_cacher();
        ihm_effacer();
        return 1;
    }
    switch (J.etat) {
    case E_INTRO_MENE:
        if (--J.minuteur == 0) preparer_tour();
        break;
    case E_VISEE:  etat_visee(); break;
    case E_JAUGE:  etat_jauge(); break;
    case E_VOL:    etat_vol(); break;
    case E_ARRET:
        etat_arret();
        if (J.demo_quitte) {
            scene_vider();
            ihm_carte_cacher();
            ihm_jauge_cacher();
            ihm_icone_cacher();
            ihm_effacer();
            return 1;
        }
        break;
    case E_RALENTI: etat_ralenti(); break;
    case E_FIN_MENE:
        if (--J.minuteur == 0) {
            if (J.opt.menes_max && !J.opt.aux_points && J.partie.num_mene >= J.opt.menes_max) {   /* démo : séquence finie */
                scene_vider();
                ihm_carte_cacher();
                ihm_effacer();
                return 1;
            }
            nouvelle_mene();
            if (J.opt.aux_points && J.opt.menes_max && J.partie.num_mene >= J.opt.menes_max)
                ihm_bandeau(PAL_ROUGE, "EGALITE : MENE DECISIVE");
        }
        break;
    case E_FIN_PARTIE:
        if (J.minuteur == DUREE_FIN) son_jouer(SND_MUSIQUE_FIN);
        if (J.minuteur == DUREE_FIN - 1) son_jouer(SND_OVATION);     /* une commande par image */
        if (J.minuteur) J.minuteur--;
        /* A ou START permet de passer au bout d'une seconde ; la démo attend la fin du jingle. */
        if ((J.minuteur == 0 && (J.opt.mode == MODE_DEMO || J.opt.arcade || J.opt.mode == MODE_HISTOIRE || MODE_EPREUVE)) ||
            (J.minuteur < DUREE_FIN - 60 && J.opt.mode != MODE_DEMO &&
             (((fronts[0] | fronts[1]) & CNT_A) || (bios_statchange & (CNT_START1 | CNT_START2))))) {
            scene_vider();
            ihm_carte_cacher();
            ihm_effacer();
            return 1;
        }
        break;
    }
    if (MODE_EPREUVE) epreuve_animer();
    trembler();
    dessiner();
    return 0;
}
