/* sound.h */
int  snd_open(unsigned long eclock, int m8580); void snd_close(void);   /* 0 = there is no SID */
void snd_start(void); void snd_stop(void); void snd_silence(void);
void snd_frame(unsigned int cycle, unsigned int eclock);
extern unsigned int snd_events, snd_ints, snd_late;
