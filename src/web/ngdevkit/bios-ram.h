#ifndef NGDEVKIT_BIOS_RAM_H
#define NGDEVKIT_BIOS_RAM_H
#include <ngdevkit/types.h>

extern volatile u8 bios_p1current;
extern volatile u8 bios_p1change;
extern volatile u8 bios_p1repeat;
extern volatile u8 bios_p2current;
extern volatile u8 bios_p2change;
extern volatile u8 bios_p2repeat;
extern volatile u8 bios_statchange;
extern volatile u8 bios_mvs_flag;
extern volatile u8 bios_user_mode;
extern volatile u8 bios_start_flag;
extern volatile u8 bios_player_mod1;
extern volatile u8 bios_player_mod2;
extern volatile u8 bios_credit_dec1;
extern volatile u8 web_credits_bcd;
#endif
