#ifndef NGDEVKIT_NEOGEO_H
#define NGDEVKIT_NEOGEO_H
#include <ngdevkit/types.h>

extern u16 ng_palbank1[4096];
#define MMAP_PALBANK1 ng_palbank1

#define CNT_UP     0x01
#define CNT_DOWN   0x02
#define CNT_LEFT   0x04
#define CNT_RIGHT  0x08
#define CNT_A      0x10
#define CNT_B      0x20
#define CNT_C      0x40
#define CNT_D      0x80

#define CNT_START1  0x01
#define CNT_SELECT1 0x02
#define CNT_START2  0x04
#define CNT_SELECT2 0x08

extern volatile u8 web_reg_p1cnt;
extern volatile u8 web_reg_p2cnt;
#define REG_P1CNT (&web_reg_p1cnt)
#define REG_P2CNT (&web_reg_p2cnt)
#endif
