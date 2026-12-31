/* c64.h - the Commodore 64, PAL or NTSC. Reference version in C: right first, fast later */
#ifndef C64_H
#define C64_H
#include "cpu6502_060.h"
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef signed int s32;
#define LCYC C.lcyc              /* cycles of a line: 63, NTSC 65 */
#define LINES C.lines            /* 312, NTSC 263 */
#define MAXLINES 312
#define NLUT 8          /* tables of colours, 4K each */
#define NEVER 0x3fffffff

struct cia {
	u8 pra, prb, ddra, ddrb, icr, mask, cra, crb, sdr, line, old; /* line: the interrupt output */
	struct citimer { u16 latch, cnt; u8 delay, feed, load; u8 run, pb; } t[2];
	u32 now;                /* everything is done up to this cycle */
	u32 line_t;             /* when the line went active */
	u8 icr1;                /* ICR as the interrupt logic sees it, one cycle later */
	u8 tod[4], alarm[4], todl[4]; u8 todlatch, todstop; int todtick;
	u8 sdrsh; int sdrbits, cnt1; u32 todnext;
	u32 nxt; int nxtok;     /* cia_next(), if it is still good */
};
struct vic {
	u8 r[64];               /* as the program sees them */
	u32 t, t0;              /* done up to this cycle; start of the line */
	int raster, cyc;        /* cyc 1-63 (NTSC 65) is the next to do */
	int vc, vcbase, rc, vmli, display, den, bad, idle, latch, dirty, exact, zero;
	u8 lr[64]; int lbank, bank;     /* the same, as the line that is drawn sees them */
	struct { u8 cyc, reg, val, pad; } log[64]; int nlog, done;
	u8 cbuf[40], kbuf[40]; u8 irq, vborder, mborder, dma, disp, disp57, expf, coll_ss, coll_sb;
	u8 mc[8] __attribute__((aligned(4))), mcbase[8], sdat[8][4]; int rasterhit; u32 irq_t;
	int bafrom;
	u8 bpx[384]; u8 ysel[256], ylin[256]; u8 solid[MAXLINES], ends, always, mok, hard, log20;     /* hard: the log has something that vicfast.asm can not do */
	void *wl;
	/* vlut.asm: 0 = no, 1 = characters, 2 = with multicolour, 3 and 4 with the second table... */
	int lutmode, lutkey[NLUT], lutlast, lutn, lutcool, flatch, fmode; u32 (*lut)[2]; u32 *fcells; struct { u32 *cells; const u8 *font; u32 *dst; u16 *changed; u32 scroll, bg; } lv; u8 hot[MAXLINES];
	/* What was drawn on each line: a sum of all that makes its picture, or 0 */
	const u8 *sigbase; int keybad; u32 rowsig, regkey, linesig[MAXLINES], seen[MAXLINES];
	/* ready for vicfast.asm: they are good until a register is different */
	u8 kind[MAXLINES];         /* not 0: something is special on that line */
	const u8 *fontbase, *bmpbase, *sprbase; u32 *lbuf, *fg, *spm; void *vl; u32 bord; int xs, wide, vcmax; const u8 *idleptr, *idle8, *idle320; int idleval;
	u32 desc[16][12];       /* for v_sprite(): 0-7, and 8-15 the right half of the wide ones */
	int sprok, sprset, sprlo, sprhi; u8 sprvis, sprvis2, sprwide, sprmc; const u16 *xmc, *xhi;
	u32 *shadow; u16 *changed; int top, height;      /* where show() would put it: if it is not 0, it is done here */  /* ends: sprites in their last line */   /* the sprites that start on each line: for the program, for the line that is drawn */
	void (*show)(int y, const u32 *cells);  /* 48 cells of 8 pixels, packed; the window is cells 4-43 */
	u32 frames, slow;
};
struct cart { int type, banks, bank; u8 game, exrom, hgame, hexrom, fstate[2], fid[2], dirty[2][128]; u8 *base, *mem; };
struct disk { u8 *img; u32 size; int kind, tracks, dirty, needs, used, autorun; };        /* needs: it sent programs to the drive */
struct via { u8 orb, ora, ddrb, ddra, acr, pcr, ifr, ier, sr, t2l, arm1, arm2; u16 latch; u32 t1, t2; };    /* t1, t2: when they get to the end */
struct drive {
	struct cpu6502 cpu; u8 *mem;
	u32 t, end, want, last, frac;   /* done up to t; last: in cycles of the C64 */
	u32 next; int period, pos, len, motor, sync, so, writing, half, loaded, gdirty; u8 latch;       /* next: the time of the next byte */
	struct via v1, v2; u32 wptime;
	int atn, clk, data;             /* 1 = low: ATN, and the lines that the drive pulls */
	int on, awake, seen, watch, ahead, changed; u32 vt, chgt; u8 old;        /* watch: a program looks for SYNC; vt: the next interrupt of a timer; chgt: when the lines changed, old: how they were before */
	u8 gcr[7700]; const u8 *rom; int always;   /* always: the KERNAL talks to it too */
};
struct buslines { int clk, data; };     /* the ones that the C64 pulls */
/* the memory expansion: a program is stopped while it copies (on), or it waits for a write to $FF00 (armed).
 * ca, ra, len: the C64, the REU, how many; s: as they were written */
struct reu { u8 *mem; u32 ra, sra, ca, sca, len, slen, irq_t; int irq; u8 st, cmd, mask, ctl, on, armed, half; };
struct c64 {
	struct cpu6502 cpu;
	u8 *ram, *base; const u8 *bas, *ker, *chr; u8 colram[1024];
	void (*core)(struct cpu6502 *); struct cart cart; struct disk disk;
	u32 clk, end;           /* clk: between slices; end: of the slice */
	struct { u32 s, e; } st[4]; int nst;    /* the last times that it took it */
	u32 bs, be;             /* the next time that the VIC takes the bus */
	int blok, evok; u32 ev; /* the list of steals is good; so is the next interrupt event */
	int single;             /* tests: no more than one line each time */
	struct { u32 s, e; } bl[12]; int nbl;   /* when the VIC has the bus on this line */
	int st_mask, st_left;   /* the opcode in progress: which of its cycles write, bit 0 = the last one */
	u8 wreads[256];         /* the cycles before the first one that writes, or 0 */
	u8 wmask[256][2], sprbus[256][8];       /* tables: these for each opcode; the bus for each set of sprites */
	int stepping; u32 st_from;
	u8 ddr, port, float_; int exitcode, testing; /* -1: running; testing: $D7FF ends it */
	u8 nmi; u32 nmi_t; u8 nmi_old;
	u8 keys[8], joy1, joy2, restore; struct cia c1, c2; struct vic v; u8 sid[32]; u32 rnd; int sidon;
	u8 vn16, vside, vmb, vlate;     /* writes that vic_sides() has to see; 1 + 2 = a border at the left, 4 = at the right; if it stays closed; 1 = $D016, 2 = $D011, 4 = $D018 for the next line, 8 = is it a bad line at the end? */
	u8 vl16, vl11, vl18, vb11, sumbad, vlb;         /* the values (16 = the bank, vlb); the sum of the row is not done */
	u8 vop, collw;  /* collw: frames until nobody cares about the collisions */
	                                /* what was on the bus when a bad line began late: the opcode that had to wait, + 128 */
	u8 vpre, vn17, vm17, vv17;      /* the log of the VIC has: writes before cycle 12; simple ones to $D017, and what they do */
	struct reu reu;
	/* what is not the same on an NTSC machine: c64_standard() */
	int ntsc, lcyc, lines; u32 hz, mains;    /* ntsc: also the cycles that the sprites are read later. hz: of its clock; mains: cycles of 1/50 or 1/60 of a second, for the clocks of the CIA */
};
extern u32 disk_busy;   /* it counts what is read and written, for a light */
/* what the program writes in the SID, with its time */
#define SIDQ 8192
struct sidev { u32 t; u8 reg, val; u16 pad; /* 1: not for the card; 2: as 8, silence */ }; extern struct sidev sidq[SIDQ]; extern volatile u32 sidq_head, sidq_tail;
#define VOLQ 2048       /* the volume goes apart: some programs talk with it */
extern struct sidev volq[VOLQ]; extern int volq_n;
extern struct c64 C; extern struct drive D15; extern struct buslines C15;
void c64_standard(int ntsc);      /* before c64_power() */
void c64_power(void);             /* off and on; without disks nor cartridge */
int  c64_init(const u8 *bas, const u8 *ker, const u8 *chr);
void c64_reset(void);
void c64_line(void);
u32  c64_lines(void); u32 c64_time(void);            /* of the access in progress */
void c64_resched(void); void c64_busresched(void); void c64_irqsched(void);
void cia_reset(struct cia *c); void cia_sync(struct cia *c, u32 t);
int  cia_read(struct cia *c, int r, u32 t); void cia_write(struct cia *c, int r, int v, u32 t); u32 cia_next(struct cia *c);
void vic_sync(u32 t); void vic_sync_c(u32 t); void vic_halt(u32 s, u32 e); void vic_rowsum(void); int vic_read(int r, u32 t); void vic_write(int r, int v, u32 t); void vic_reset(void); u32 vic_nextirq(void); void vic_bank(int bank, u32 t);
void bank(void);
void cpu6502_run(struct cpu6502 *); void c64_stolen(u32 s, u32 e);
void reu_reset(void); int reu_read(int a); void reu_write(int a, int v); void reu_high(int a, int v); void reu_dma(void);
int  disk_mount(u8 *image, u32 size); void disk_eject(void); void disk_start(void); void disk_autorun(void); void disk_eject_files(void); int c64_trap(void);
void cpud_run(struct cpu6502 *); void cpud_setp(struct cpu6502 *); void cpud_getp(struct cpu6502 *);
int  drive_boot(void); int drive_on(void); void drive_off(void); void drive_sync(u32 t); void drive_bus(int atn, int clk, int data); int drive_lines(void); u32 c64_ahead(int n); int drive_command(int sec, const u8 *p, int n); void drive_wait(u32 max); void drive_replay(int sa, const u8 *name, int n, u32 want, int closed); void drive_newtrack(void); void drive_poke(int a, int v); void drive_newdisk(void); void drive_flush(void); int drive_read(int a); void drive_write(int a, int v); u32 c64_now(void); void ctime_set(u32 t); int disk_real(void);
int  cart_load(const u8 *d, u32 size); void cart_free(void); void cart_reset(void); void cart_map(int p);
void cart_write(int a, int v); int cart_read(int a); int cart_half(int a); u8 *cart_piece(int h, int l, u8 **dirty); void cart_flash(int a, int v); int c64_read(int a); void c64_write(int a, int v); int c64_rd(int a); void c64_wr(int a, int v); int cart_id(int a); u8 *cart_data(int chip, int bank);
/* state.c. In a list: st() keeps it, or brings it back if st_load */
extern int st_load; void st(void *p, u32 n);
#define ST(v) st(&(v), sizeof(v))
void st_cpu(struct cpu6502 *u, void (*getp)(struct cpu6502 *), void (*setp)(struct cpu6502 *));
void vic_state(void); void cia_state(struct cia *c); void cart_state(void); void disk_state(void); void drive_state(void); int cart_same(const u8 *p);
int state_save(const char *disk, int (*put)(const void *, u32)); const char *state_check(const u8 *b, u32 z, const char **disk); const char *state_load(const u8 *b, u32 z);
#endif
