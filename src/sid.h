/* sid.h - the SID made by the 68060: no filters and no ring modulation */
void sid_open(u32 rate, int m8580);             /* samples per second */
void sid_state(const u8 *regs, u32 cycle);      /* start here, with these registers */
/* The sound up to the cycle c1, from the queues sidq and volq. volume: 0 to 15.
 * trim: 1 or -1 make a few samples less or more, to follow another clock.
 * Returns how many samples, always even, not more than SID_MOST. */
#define SID_MOST 1200
int sid_make(u32 c1, short *out, int volume, int trim);
u32  sid_follow(u32 c1, u32 from, u32 to, signed char *out, int n, int voices);
