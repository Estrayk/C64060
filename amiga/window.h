/* window.h - the picture of the C64 in a window of the Workbench */
#ifndef WINDOW_H
#define WINDOW_H
#include "../src/c64.h"
#define WW 320
#define WH 240
/* `scale' times as big, smaller if the screen has no room. overlay: the graphics
 * card scales it, if it can, and the window can be resized */
struct Window *ww_open(int scale, int overlay, const UBYTE (*pal)[3], ULONG idcmp, const char *title);
void ww_close(void);
int  ww_begin(void);                                    /* 0: no drawing now */
void ww_line(int y, const u32 *src, u32 dirty);         /* dirty: blocks of 32 pixels, bit 9 is the first */
void ww_end(void);
void ww_idle(void);                                     /* each frame, drawn or not */
void ww_refresh(void);                                  /* after IDCMP_REFRESHWINDOW */
const char *ww_info(void);
#endif
