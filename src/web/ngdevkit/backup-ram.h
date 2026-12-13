#ifndef NGDEVKIT_BACKUP_RAM_H
#define NGDEVKIT_BACKUP_RAM_H
#define _backup_ram
void web_backup_load(const char *cle, void *dst, unsigned int taille);
void web_backup_save(const char *cle, const void *src, unsigned int taille);
#endif
