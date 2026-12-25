/* ahi.h - 16 bit sound through AHI */
#ifndef AHI_H
#define AHI_H
#include <exec/types.h>
extern int ahi_len;             /* samples in a block, a frame of the C64 */
int    ahi_open(void);          /* the rate, or 0 */
void   ahi_close(void);
short *ahi_block(void);         /* 0: there is no free block */
void   ahi_send(void);          /* queues that block */
int    ahi_waiting(void);       /* blocks that play or wait */
extern volatile ULONG ahi_silent;       /* times that there was nothing to play */
#endif
