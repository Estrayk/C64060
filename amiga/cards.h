/* cards.h - USBSID-Pico, SIDBlaster-USB and AmigaSID */
int  card_open(int how); void card_close(void);
void card_start(const u8 *regs); void card_silence(void);
void card_frame(const struct sidev *volumes, int n, u32 anchor_c, u32 anchor_e, u32 k);
int  zorro_open(void); void zorro_write(const u8 *pairs);
u32  snd_now(void);
int  card_report(void);                                 /* write down what happens */
extern char *card_log; extern int card_logn; extern const char *card_why; extern volatile int card_gone;
extern u32 card_sent, card_bytes, card_errors, card_gaps, card_late, card_ahead;
