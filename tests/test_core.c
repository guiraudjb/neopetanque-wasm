/* Tests du moteur, compilés avec le gcc du PC (make test). */
#include <stdio.h>
#include <stdlib.h>
#include "../src/core/regles.h"
#include "../src/core/ia.h"

static int echecs = 0, total = 0;
#define VERIF(c) do { total++; if (!(c)) { echecs++; \
    printf("  ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); } } while (0)
#define M(v) ((double)(v) / 65536.0)

/* Pose un objet arrêté à (x, y). */
static void poser(Monde *m, int i, double x, double y)
{
    m->obj[i].x = FX(x); m->obj[i].y = FX(y); m->obj[i].z = 0;
    m->obj[i].vx = m->obj[i].vy = m->obj[i].vz = 0;
    m->obj[i].etat = ETAT_ARRET;
}

static void nouvelle_mene(Mene *mn, Partie *p, Formation f)
{
    partie_init(p, f, 13, 0);
    mene_init(mn, p, &TERRAINS[TERRAIN_TERRE], 42);
    poser(&mn->monde, 0, 0.0, 9.0);   /* but à 7,5 m du cercle */
}

static int jouer(Mene *mn, int e, double x, double y)
{
    int i = mene_prendre_boule(mn, e);
    poser(&mn->monde, i, x, y);
    return i;
}

static void test_formations(void)
{
    printf("formations (art. 1)\n");
    VERIF(boules_par_equipe(FORMATION_TAT) == 3);
    VERIF(boules_par_equipe(FORMATION_DOUBLETTE) == 6);
    VERIF(boules_par_equipe(FORMATION_TRIPLETTE) == 6);
}

static void test_ordre_et_comptage(void)
{
    Mene mn; Partie p; ResultatMene r;
    printf("ordre de jeu et comptage (art. 15)\n");
    nouvelle_mene(&mn, &p, FORMATION_TAT);
    VERIF(equipe_suivante(&mn) == 0);                 /* l'équipe du but commence */
    jouer(&mn, 0, 0.0, 9.20);                         /* 0 à 20 cm */
    VERIF(equipe_au_point(&mn) == 0);
    VERIF(equipe_suivante(&mn) == 1);
    jouer(&mn, 1, 0.0, 9.50);                         /* 1 à 50 cm, 0 garde le point */
    VERIF(equipe_suivante(&mn) == 1);
    jouer(&mn, 1, 0.10, 9.0);                         /* 1 à 10 cm, prend le point */
    VERIF(equipe_au_point(&mn) == 1);
    VERIF(equipe_suivante(&mn) == 0);
    jouer(&mn, 0, 0.0, 8.70);                         /* 30 cm */
    jouer(&mn, 0, -0.5, 9.0);                         /* 50 cm, 0 n'a plus de boules */
    VERIF(equipe_suivante(&mn) == 1);
    jouer(&mn, 1, 0.0, 9.15);                         /* 15 cm */
    VERIF(equipe_suivante(&mn) == AUCUNE_EQUIPE);
    r = compter_mene(&mn);
    VERIF(r.equipe == 1 && r.points == 2);            /* 10 et 15 cm < 20 cm */
    VERIF(partie_appliquer(&p, &mn, r) == AUCUNE_EQUIPE);
    VERIF(p.score[1] == 2 && p.equipe_but == 1);
}

static void test_adversaire_sans_boule(void)
{
    Mene mn; Partie p; ResultatMene r; int i;
    printf("adversaire sans boule en jeu\n");
    nouvelle_mene(&mn, &p, FORMATION_TAT);
    jouer(&mn, 0, 0.0, 9.3);
    i = jouer(&mn, 1, 0.0, 9.6);
    mn.monde.obj[i].etat = ETAT_NULLE;               /* boule sortie */
    VERIF(equipe_au_point(&mn) == 0);
    while (mn.en_main[1]) { i = jouer(&mn, 1, 3.0, 9.0); mn.monde.obj[i].etat = ETAT_NULLE; }
    jouer(&mn, 0, 0.2, 9.0); jouer(&mn, 0, 1.0, 12.0);
    r = compter_mene(&mn);
    VERIF(r.equipe == 0 && r.points == 3);
}

static void test_egalite(void)
{
    Mene mn; Partie p; ResultatMene r;
    printf("égalité (art. 28)\n");
    nouvelle_mene(&mn, &p, FORMATION_TAT);
    jouer(&mn, 0, 0.3, 9.0);
    jouer(&mn, 1, -0.3, 9.0);
    VERIF(equipe_au_point(&mn) == EGALITE);
    VERIF(equipe_suivante(&mn) == 1);                 /* qui a joué en dernier rejoue */
    jouer(&mn, 1, 0.0, 10.0);                         /* 1 m, ne change rien */
    VERIF(equipe_suivante(&mn) == 0);                 /* puis alternance */
    jouer(&mn, 0, 0.0, 10.5);
    jouer(&mn, 1, 0.0, 11.0);
    jouer(&mn, 0, 0.0, 11.5);
    VERIF(equipe_suivante(&mn) == AUCUNE_EQUIPE);
    r = compter_mene(&mn);
    VERIF(r.equipe == AUCUNE_EQUIPE);                 /* mène nulle */
    VERIF(partie_appliquer(&p, &mn, r) == AUCUNE_EQUIPE);
    VERIF(p.equipe_but == 0);                         /* le but revient à son lanceur */
}

static void test_but_nul(void)
{
    Mene mn; Partie p; ResultatMene r;
    printf("but nul (art. 9 et 13)\n");
    nouvelle_mene(&mn, &p, FORMATION_TAT);
    jouer(&mn, 0, 0.0, 9.2); jouer(&mn, 1, 0.0, 9.4);
    mn.monde.obj[0].etat = ETAT_NULLE;
    VERIF(but_nul(&mn));
    VERIF(equipe_suivante(&mn) == AUCUNE_EQUIPE);
    r = compter_mene(&mn);
    VERIF(r.equipe == AUCUNE_EQUIPE);                 /* chaque équipe a des boules */

    nouvelle_mene(&mn, &p, FORMATION_TAT);
    jouer(&mn, 0, 0.0, 9.2); jouer(&mn, 1, 0.0, 9.4);
    jouer(&mn, 1, 0.0, 9.5); jouer(&mn, 1, 0.0, 9.6);
    mn.monde.obj[0].etat = ETAT_NULLE;
    r = compter_mene(&mn);
    VERIF(r.equipe == 0 && r.points == 2);            /* 0 a encore 2 boules en main */

    nouvelle_mene(&mn, &p, FORMATION_TAT);
    poser(&mn.monde, 0, 0.0, 3.5);                    /* à 2 m du cercle */
    VERIF(but_nul(&mn));
}

static void test_but_valide(void)
{
    Mene mn; Partie p;
    printf("lancer du but (art. 7)\n");
    nouvelle_mene(&mn, &p, FORMATION_TAT);
    VERIF(but_valide(&mn, FX(0.0), FX(9.0)));         /* 7,25 m */
    VERIF(!but_valide(&mn, FX(0.0), FX(6.0)));        /* 4,25 m */
    VERIF(!but_valide(&mn, FX(0.0), FX(12.5)));       /* 10,75 m */
    VERIF(!but_valide(&mn, FX(1.5), FX(9.0)));        /* à 0,5 m de la ligne */
}

static void test_cercle_suivant(void)
{
    Mene mn; Partie p;
    printf("cercle de la mène suivante (art. 7)\n");
    partie_init(&p, FORMATION_TAT, 13, 0);
    p.num_mene = 1; p.dernier_but_x = FX(0.3); p.dernier_but_y = FX(10.0);
    mene_init(&mn, &p, &TERRAINS[0], 1);
    VERIF(mn.sens == -1);
    VERIF(mn.cercle_y >= FX(10.0) && mn.cercle_y <= FX(14.5));
    VERIF(mn.cercle_y - RAYON_CERCLE - BUT_MAX >= MARGE_BUT);
}

static void test_roulement(void)
{
    Monde m; int i, t;
    printf("roulement : distance d'arrêt ≈ v²/(2μg) + visqueux\n");
    for (t = 0; t < NB_TERRAINS; t++) {
        double v0 = 3.0, mu = M(TERRAINS[t].mu), d, theorie;
        monde_init(&m, &TERRAINS[t], 7);
        i = monde_ajouter(&m, OBJ_BOULE, 0);
        m.obj[i].x = 0; m.obj[i].y = FX(1.0); m.obj[i].z = 0;
        m.obj[i].vx = 0; m.obj[i].vy = FX(v0); m.obj[i].vz = 0;
        m.obj[i].etat = ETAT_ROULE;
        physique_jusqu_arret(&m, 3000);
        d = M(m.obj[i].y) - 1.0;
        theorie = v0 * v0 / (2 * mu * 9.81);
        printf("  %-13s d=%.2f m (sans visqueux : %.2f m), dérive x=%.3f\n",
               TERRAINS[t].nom, d, theorie, M(m.obj[i].x));
        VERIF(d > 0.4 * theorie && d <= theorie * 1.01);
        VERIF(m.obj[i].etat == ETAT_ARRET);
    }
}

static void test_choc_frontal(void)
{
    Monde m; int a, b;
    double avant, apres;
    printf("choc frontal entre boules : élan conservé, quasi carreau\n");
    monde_init(&m, &TERRAINS[0], 3);
    a = monde_ajouter(&m, OBJ_BOULE, 0);
    b = monde_ajouter(&m, OBJ_BOULE, 1);
    poser(&m, b, 0.0, 9.0);
    m.obj[a].x = 0; m.obj[a].y = FX(8.5); m.obj[a].z = 0;
    m.obj[a].vy = FX(4.0); m.obj[a].etat = ETAT_ROULE;
    avant = 700 * 4.0;
    physique_image(&m); physique_image(&m); physique_image(&m); physique_image(&m);
    physique_image(&m); physique_image(&m); physique_image(&m); physique_image(&m);
    apres = 700 * (M(m.obj[a].vy) + M(m.obj[b].vy));
    printf("  va=%.3f vb=%.3f m/s, élan %.0f -> %.0f\n", M(m.obj[a].vy), M(m.obj[b].vy), avant, apres);
    VERIF(m.obj[a].touche && m.obj[b].touche);
    VERIF(M(m.obj[a].vy) < 0.4);                      /* la tireuse s'arrête presque */
    VERIF(M(m.obj[b].vy) > 3.0);
    VERIF(apres > avant * 0.9);                       /* le frottement ôte un peu d'élan */
    physique_jusqu_arret(&m, 3000);
    VERIF(M(m.obj[a].y) < 9.3);                       /* carreau : reste près de la place */
}

static void test_but_chasse(void)
{
    Monde m; int a, b;
    printf("boule contre but : le but léger part loin\n");
    monde_init(&m, &TERRAINS[0], 3);
    b = monde_ajouter(&m, OBJ_BUT, -1);
    a = monde_ajouter(&m, OBJ_BOULE, 0);
    poser(&m, b, 0.0, 9.0);
    m.obj[a].y = FX(8.7); m.obj[a].vy = FX(1.0); m.obj[a].etat = ETAT_ROULE;
    physique_jusqu_arret(&m, 3000);
    printf("  boule y=%.2f, but y=%.2f\n", M(m.obj[a].y), M(m.obj[b].y));
    VERIF(M(m.obj[b].y) > 9.5);
    VERIF(M(m.obj[a].y) < M(m.obj[b].y));
}

static void test_sortie(void)
{
    Monde m; int a;
    printf("boule nulle hors limites (art. 18)\n");
    monde_init(&m, &TERRAINS[0], 3);
    a = monde_ajouter(&m, OBJ_BOULE, 0);
    m.obj[a].x = FX(1.9); m.obj[a].y = FX(8.0); m.obj[a].vx = FX(2.0);
    m.obj[a].etat = ETAT_ROULE;
    physique_jusqu_arret(&m, 3000);
    VERIF(m.obj[a].etat == ETAT_NULLE);
    VERIF(!objet_en_jeu(&m.obj[a]));
}

static void test_lancers(void)
{
    int l;
    printf("portée des lancers à 8 m/s (terre battue)\n");
    for (l = 0; l < NB_LANCERS; l++) {
        Monde m; int a, img;
        double chute = -1;
        monde_init(&m, &TERRAINS[0], 9);
        a = monde_ajouter(&m, OBJ_BOULE, 0);
        physique_lancer(&m, a, 0, FX(1.5), 0, FX_UN, FX(7.0), (TypeLancer)l, 0);
        for (img = 0; img < 3000 && physique_image(&m); img++)
            if (chute < 0 && m.obj[a].rebonds > 0) chute = M(m.obj[a].y) - 1.5;
        printf("  %-12s 1re chute %.2f m, arrêt %.2f m (%d images)\n",
               PARAM_LANCERS[l].nom, chute, M(m.obj[a].y) - 1.5, img);
        VERIF(m.obj[a].etat == ETAT_ARRET || m.obj[a].etat == ETAT_NULLE);
    }
}

static void test_ia_pointe(void)
{
    int t, k;
    printf("IA niveau 3 : pointe au but (8 essais par terrain)\n");
    for (t = 0; t < NB_TERRAINS; t++) {
        double somme = 0, pire = 0;
        uint32_t alea = 77;
        for (k = 0; k < 8; k++) {
            Mene mn; Partie p; DecisionIA d; fx x0, y0; int i; double dd;
            partie_init(&p, FORMATION_TAT, 13, 0);
            mene_init(&mn, &p, &TERRAINS[t], 5 + k);
            poser(&mn.monde, 0, 0.3 * (k % 3 - 1), 8.0 + 0.25 * k);
            ia_boule(&mn, 0, 3, &alea, &d);
            depart_lancer(&mn, &x0, &y0);
            i = mene_prendre_boule(&mn, 0);
            coup_jouer(&mn.monde, i, x0, y0, &d.coup, d.puissance, d.ecart);
            physique_jusqu_arret(&mn.monde, 4000);
            dd = M(distance_au_but(&mn, i));
            somme += dd; if (dd > pire) pire = dd;
        }
        printf("  %-13s distance moyenne %.2f m, pire %.2f m\n", TERRAINS[t].nom, somme / 8, pire);
        VERIF(somme / 8 < 0.6);
    }
}

static void test_ia_tir(void)
{
    Mene mn; Partie p; DecisionIA d; fx x0, y0; int i, adv, touche = 0, k;
    uint32_t alea = 3;
    printf("IA niveau 3 : tir au fer sur la boule adverse collée au but\n");
    for (k = 0; k < 6; k++) {
        partie_init(&p, FORMATION_TAT, 13, 0);
        mene_init(&mn, &p, &TERRAINS[TERRAIN_TERRE], 11 + k);
        poser(&mn.monde, 0, 0.0, 9.0);
        adv = jouer(&mn, 1, 0.06, 9.12);
        do { ia_boule(&mn, 0, 3, &alea, &d); } while (d.coup.lancer != LANCER_FER);
        VERIF(d.coup.cible_obj == adv);
        depart_lancer(&mn, &x0, &y0);
        i = mene_prendre_boule(&mn, 0);
        coup_jouer(&mn.monde, i, x0, y0, &d.coup, d.puissance, d.ecart);
        physique_jusqu_arret(&mn.monde, 4000);
        if (mn.monde.obj[adv].touche) touche++;
    }
    printf("  %d tirs sur 6 ont touché\n", touche);
    VERIF(touche >= 3);
}

/* Le ralenti rejoue la physique depuis une copie du monde : elle doit être déterministe,
   gravier bruité compris. */
static void test_ralenti_deterministe(void)
{
    Mene mn; Partie p; DecisionIA d; fx x0, y0; uint32_t a = 77;
    Monde depart, fin; int i, k, egal = 1;
    partie_init(&p, FORMATION_TAT, 13, 0);
    mene_init(&mn, &p, &TERRAINS[TERRAIN_GRAVIER], 5);
    ia_but(&mn, 3, &a, &d); depart_lancer(&mn, &x0, &y0);
    coup_jouer(&mn.monde, 0, x0, y0, &d.coup, d.puissance, d.ecart);
    physique_jusqu_arret(&mn.monde, 4000);
    for (k = 0; k < 3; k++) {
        ia_boule(&mn, k & 1, 3, &a, &d);
        i = mene_prendre_boule(&mn, k & 1);
        coup_jouer(&mn.monde, i, x0, y0, &d.coup, d.puissance, d.ecart);
        depart = mn.monde;
        physique_jusqu_arret(&mn.monde, 4000);
        fin = mn.monde;
        mn.monde = depart;
        physique_jusqu_arret(&mn.monde, 4000);
        for (i = 0; i < mn.monde.n; i++)
            if (mn.monde.obj[i].x != fin.obj[i].x || mn.monde.obj[i].y != fin.obj[i].y) egal = 0;
    }
    VERIF(egal);
}

/* Une boule qui roule doucement jusqu'au but le pousse (choc dans le plan du sol). */
static void test_pousse_but(void)
{
    Monde m; int b, o;
    printf("boule qui pousse le but\n");
    monde_init(&m, &TERRAINS[TERRAIN_TERRE], 1);
    b = monde_ajouter(&m, OBJ_BUT, -1);
    o = monde_ajouter(&m, OBJ_BOULE, 0);
    poser(&m, b, 0.0, 8.0);
    poser(&m, o, 0.0, 7.8);
    m.obj[o].etat = ETAT_ROULE;
    m.obj[o].vy = FX(1.0);
    physique_jusqu_arret(&m, 2000);
    VERIF(m.obj[b].touche);
    VERIF(M(m.obj[b].y) > 8.3);                       /* le but part nettement */
    VERIF(m.obj[o].etat == ETAT_ARRET && m.obj[o].z == 0);   /* la boule ne saute pas */
}

/* Pointer au-delà du but avec une demi-portée : le but est emmené. */
static void test_pointe_pousse(void)
{
    Monde m; int b, o; Coup c = { LANCER_DEMI_PORTEE, PORTEE_ARRET, -1, 0, FX(8.4), 0 };
    printf("pointer au-delà du but le pousse\n");
    monde_init(&m, &TERRAINS[TERRAIN_TERRE], 3);
    b = monde_ajouter(&m, OBJ_BUT, -1);
    o = monde_ajouter(&m, OBJ_BOULE, 0);
    poser(&m, b, 0.0, 8.0);
    coup_jouer(&m, o, 0, FX(0.3), &c, FX_UN, 0);
    physique_jusqu_arret(&m, 3000);
    VERIF(m.obj[b].touche && M(m.obj[b].y) > 8.3);
}

/* Rétro : même point d'arrêt, mais la boule tombe bien plus près de sa cible. */
static void test_retro(void)
{
    int t;
    printf("rétro\n");
    for (t = 0; t < NB_TERRAINS; t++) {
        fx sans = chute_pour_portee(t, LANCER_DEMI_PORTEE, PORTEE_ARRET, FX(8.0));
        fx avec = chute_pour_portee(t, LANCER_DEMI_PORTEE, PORTEE_RETRO, FX(8.0));
        Monde m; int o; Coup c = { LANCER_DEMI_PORTEE, PORTEE_RETRO, -1, 0, FX(8.3), 0 };
        VERIF(avec > sans + FX(1.0));
        VERIF(avec < FX(8.0));
        monde_init(&m, &TERRAINS[t], 5);
        o = monde_ajouter(&m, OBJ_BOULE, 0);
        coup_jouer(&m, o, 0, FX(0.3), &c, FX_UN, 0);
        physique_jusqu_arret(&m, 3000);
        VERIF(M(m.obj[o].y) > 8.0 && M(m.obj[o].y) < 8.6);  /* arrêt au point visé */
    }
}

/* IA : une boule devant le but, dans l'axe : l'IA passe par-dessus (plombée). */
static void test_ia_obstacle(void)
{
    Mene mn; Partie p; DecisionIA d; uint32_t alea = 9;
    printf("IA : obstacle devant le but\n");
    nouvelle_mene(&mn, &p, FORMATION_TAT);
    jouer(&mn, 0, 0.0, 9.25);                         /* 0 tient le point, à 25 cm */
    jouer(&mn, 1, 0.0, 8.7);                          /* boule 1 devant le but, dans l'axe */
    ia_boule(&mn, 0, 1, &alea, &d);
    VERIF(d.coup.lancer == LANCER_PLOMBEE);
}

int main(void)
{
    test_formations();
    test_ordre_et_comptage();
    test_adversaire_sans_boule();
    test_egalite();
    test_but_nul();
    test_but_valide();
    test_cercle_suivant();
    test_roulement();
    test_choc_frontal();
    test_but_chasse();
    test_sortie();
    test_lancers();
    test_ia_pointe();
    test_ia_tir();
    test_ralenti_deterministe();
    test_pousse_but();
    test_pointe_pousse();
    test_retro();
    test_ia_obstacle();
    printf("\n%d/%d vérifications réussies\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
