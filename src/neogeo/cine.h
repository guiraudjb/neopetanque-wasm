#ifndef CINE_H
#define CINE_H
/* Cinématiques plein écran, style manga : tirs réussis et beaux points. */
enum { CINE_AUCUNE, CINE_CARREAU, CINE_PATINE, CINE_CHOC, CINE_BIBERON, CINE_PARFAIT, CINE_DEVANT };
/* carreau : 1 si le tir est un carreau (texte « CARREAU ! », sinon « TIR REUSSI ! »).
   interruptible : A ou START l'abrège. */
void cine_tir(u8 type, u8 carreau, u8 interruptible);
/* Beau point : CINE_BIBERON (la boule touche le cochonnet), CINE_PARFAIT (à un souffle),
   CINE_DEVANT (devant de boule qui prend le point). */
void cine_point(u8 type, u8 interruptible);
#endif
