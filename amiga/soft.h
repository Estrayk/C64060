/* soft.h - the SID made by the 68060 (src/sid.c), by Paula or by AHI */
int  soft_open(int ahi, int m8580);     /* 0: no sound */
void soft_start(void); void soft_stop(void); void soft_close(void);
void soft_frame(void);                  /* the C64 did a frame: make its sound */
extern ULONG soft_gaps, soft_drops, soft_blocks, soft_time, soft_queue[12];     /* how many frames found each quantity in the queue */
