/* Préférences du joueur : valeurs par défaut et stockage en _backup_ram.
   Bloc séparé de classement.c pour préserver les scores enregistrés. */
#include <ngdevkit/neogeo.h>
#include <ngdevkit/backup-ram.h>
#include "prefs.h"

#define SIGNATURE_PREFS 0x4E504F50u     /* « NPOP » */

static _backup_ram struct {
    u32 signature;
    Prefs p;
} bloc_prefs;

static u8 pret;

static void defauts(Prefs *p)
{
    p->musique = 1;
    p->bruitages = 1;
    p->format = FORMAT_13PTS;
    p->chrono = CHRONO_20S;
    p->jauge = JAUGE_NORMALE_OPT;
    p->defi_1j = 1;
    p->cinematiques = 1;
    p->ralenti = 1;
    p->aides_visee = AIDES_COMPLETES;
    p->reduire_flashs = 0;
}

static void borner(Prefs *p)
{
    p->musique = p->musique ? 1 : 0;
    p->bruitages = p->bruitages ? 1 : 0;
    if (p->format >= NB_FORMATS) p->format = FORMAT_13PTS;
    if (p->chrono >= NB_CHRONOS) p->chrono = CHRONO_20S;
    if (p->jauge >= NB_JAUGES) p->jauge = JAUGE_NORMALE_OPT;
    p->defi_1j = p->defi_1j ? 1 : 0;
    p->cinematiques = p->cinematiques ? 1 : 0;
    p->ralenti = p->ralenti ? 1 : 0;
    if (p->aides_visee >= NB_AIDES) p->aides_visee = AIDES_COMPLETES;
    p->reduire_flashs = p->reduire_flashs ? 1 : 0;
}

void prefs_init(void)
{
#ifdef WEB_WASM
    web_backup_load("prefs", &bloc_prefs, (unsigned int)sizeof(bloc_prefs));
#endif
    if (bloc_prefs.signature != SIGNATURE_PREFS) {
        defauts(&bloc_prefs.p);
        bloc_prefs.signature = SIGNATURE_PREFS;
    } else {
        borner(&bloc_prefs.p);
    }
    pret = 1;
}

const Prefs *prefs_get(void)
{
    if (!pret) prefs_init();
    return &bloc_prefs.p;
}

Prefs *prefs_edit(void)
{
    if (!pret) prefs_init();
    return &bloc_prefs.p;
}

void prefs_sauvegarder(void)
{
    if (!pret) prefs_init();
    borner(&bloc_prefs.p);
    bloc_prefs.signature = SIGNATURE_PREFS;
#ifdef WEB_WASM
    web_backup_save("prefs", &bloc_prefs, (unsigned int)sizeof(bloc_prefs));
#endif
}

void prefs_reinitialiser(void)
{
    defauts(&bloc_prefs.p);
    bloc_prefs.signature = SIGNATURE_PREFS;
    pret = 1;
#ifdef WEB_WASM
    web_backup_save("prefs", &bloc_prefs, (unsigned int)sizeof(bloc_prefs));
#endif
}

u8 prefs_vitesse_jauge(u8 code)
{
    static const u8 VITESSES[NB_JAUGES] = { 90, 70, 55 };
    return code < NB_JAUGES ? VITESSES[code] : 70;
}
