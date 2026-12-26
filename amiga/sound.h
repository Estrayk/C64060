/* sound.h */
enum { SND_OFF, SND_TRINITY, SND_PAULA, SND_AHI, SND_ASID, SND_PICO, SND_BLASTER, SND_COUNT };      /* saved by number */
int  snd_open(ULONG eclock, int m8580, int how); void snd_close(void);   /* 0 = it can't */
int  snd_trinity(void);          /* is there one? */
void snd_start(void); void snd_stop(void); void snd_silence(void);
void snd_frame(unsigned int cycle, unsigned int eclock);
void snd_done(unsigned int from, unsigned int to);
extern int snd_volume;          /* 0 to 15 */
extern unsigned int snd_events, snd_ints, snd_late, snd_digi, snd_gaps;
