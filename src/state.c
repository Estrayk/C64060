/* state.c - saved states
 *
 * Each part of the emulator has a function that gives all that it has to keep,
 * piece by piece, always in the same order: with the same list a state is
 * measured, saved and loaded. Only what the machine is goes in: no pointers and
 * nothing that can be made again, as the tables of the VIC. The disks and the
 * flash of the cartridges are not inside: they are files of the user.
 *
 * To change a list is to change the version, or old states would load as rubbish. */
#include <stdlib.h>
#include <string.h>
#include "c64.h"
#define MAGIC "C64060S1"
struct head { char magic[8]; u32 size, sum, sys, blocks; char disk[512]; };   /* sys: 1 NTSC, 2 the 1541 is there, 4 the REU; blocks: of the REU */
int st_load; static u8 *at; static u32 count;

static void measure(void *p, u32 n) { (void)p; count += n; }
static void save(void *p, u32 n) { if (p) memcpy(at, p, n); at += n; }
static void load(void *p, u32 n) { if (p) memcpy(p, at, n); at += n; }
static void nothing(void *p, u32 n) { (void)p; (void)n; }
static void (*how)(void *, u32) = nothing;
void st(void *p, u32 n) { how(p, n); }

/* a 6502, without what depends on where the program is loaded */
void st_cpu(struct cpu6502 *u, void (*getp)(struct cpu6502 *), void (*setp)(struct cpu6502 *))
{
	int d = u->defer;
	if (!st_load) getp(u);
	ST(d); ST(u->s); ST(u->pc); ST(u->p); ST(u->irq); ST(u->nmi); ST(u->halt); ST(u->a); ST(u->x); ST(u->y); ST(u->noint); ST(u->brtk); ST(u->intf); ST(u->noev);
	/* what it knew about the loops goes too, also when it is saved: so both go on in the same way */
	{ u->cycles = 0; u->cut = 0; u->fv = 0; memset(u->idle, 0, sizeof u->idle); u->idled = 0; u->idcnt = u->idio = 0; setp(u); u->defer = d; }
}
static void machine(void)
{
	cart_state();           /* it may put things in the memory: first */
	st(C.ram, 65536); ST(C.colram); st_cpu(&C.cpu, cpu6502_getp, cpu6502_setp);
	ST(C.clk); ST(C.end); ST(C.st); ST(C.nst); ST(C.st_mask); ST(C.st_left); ST(C.st_from);
	ST(C.ddr); ST(C.port); ST(C.float_); ST(C.nmi); ST(C.nmi_t); ST(C.nmi_old); ST(C.sid); ST(C.rnd);
	ST(C.vn16); ST(C.vside); ST(C.vmb); ST(C.vlate); ST(C.vl16); ST(C.vl11); ST(C.vl18); ST(C.vb11); ST(C.vlb); ST(C.vop); ST(C.collw); ST(C.vpre); ST(C.vn17); ST(C.vm17); ST(C.vv17);
	cia_state(&C.c1); cia_state(&C.c2);
	ST(C.reu.ra); ST(C.reu.sra); ST(C.reu.ca); ST(C.reu.sca); ST(C.reu.len); ST(C.reu.slen); ST(C.reu.irq_t); ST(C.reu.irq); ST(C.reu.st); ST(C.reu.cmd); ST(C.reu.mask); ST(C.reu.ctl); ST(C.reu.on); ST(C.reu.armed); ST(C.reu.half);
	vic_state(); disk_state(); drive_state();
}
static u32 sum(const u8 *p, u32 n) { u32 h = n; while (n--) h = (h << 5 | h >> 27) + *p++; return h; }

#define BLOCK 4096
#define BLOCKS (1 << 12)
static int empty(const u8 *p) { const u32 *q = (const u32 *)p, *e = q + BLOCK / 4; while (q < e) if (*q++) return 0; return 1; }

/* 0: it is saved, 1: not now, try with the next frame, 2: no memory, 3: it can not write.
 * disk: the image that is in the drive */
int state_save(const char *disk, int (*put)(const void *, u32))
{
	struct head *h; u8 *b; u32 z; int i, bad; u16 k;
	if (D15.awake && D15.writing) return 1;
	drive_flush(); st_load = 0; count = 0; how = measure; machine(); z = count;
	if (!(b = malloc(sizeof *h + z))) { how = nothing; return 2; }
	h = (struct head *)b; memset(h, 0, sizeof *h); memcpy(h->magic, MAGIC, 8); strncpy(h->disk, disk, sizeof h->disk - 1);
	at = b + sizeof *h; how = save; machine(); how = nothing;
	h->size = z; h->sum = sum(b + sizeof *h, z); h->sys = C.ntsc | (D15.mem ? 2 : 0);
	if (C.reu.mem) for (i = 0; i < BLOCKS; i++) if (!empty(C.reu.mem + i * BLOCK)) h->blocks++;
	if (C.reu.mem) h->sys |= 4;
	bad = !put(b, sizeof *h + z); free(b);
	if (C.reu.mem) for (i = 0; i < BLOCKS && !bad; i++) if (!empty(C.reu.mem + i * BLOCK)) { k = i; bad = !put(&k, 2) || !put(C.reu.mem + i * BLOCK, BLOCK); }
	return bad ? 3 : 0;
}
/* Is it a good one, for the machine that is running? The words are for the user, 0 if it is.
 * disk: which one has to be in the drive */
const char *state_check(const u8 *b, u32 z, const char **disk)
{
	const struct head *h = (const struct head *)b;
	if (z < sizeof *h || memcmp(h->magic, MAGIC, 8)) return "NOT A STATE OF THIS VERSION";
	if (h->size > z - sizeof *h || z - sizeof *h - h->size != h->blocks * (BLOCK + 2) || h->sum != sum(b + sizeof *h, h->size)) return "THE STATE IS DAMAGED";
	if ((h->sys & 1) != C.ntsc) return h->sys & 1 ? "THE STATE IS FOR NTSC" : "THE STATE IS FOR PAL";
	if (h->sys & 4 && !C.reu.mem) return "THE STATE NEEDS THE REU";
	if (!cart_same(b + sizeof *h)) return "THE STATE IS OF ANOTHER GAME";
	*disk = h->disk; return 0;
}
/* The disk is in the drive already */
const char *state_load(const u8 *b, u32 z)
{
	const struct head *h = (const struct head *)b; const u8 *p; u32 i; int k;
	if (h->sys & 2 && !drive_boot()) return "THE STATE NEEDS THE 1541 ROM";
	at = (u8 *)b + sizeof *h; st_load = 1; how = load; machine(); how = nothing; st_load = 0;
	if (C.reu.mem) { memset(C.reu.mem, 0, BLOCKS * BLOCK); for (p = b + sizeof *h + h->size, i = 0; i < h->blocks; i++, p += BLOCK + 2) { k = (p[0] << 8 | p[1]) & (BLOCKS - 1); memcpy(C.reu.mem + k * BLOCK, p + 2, BLOCK); } }
	C.core = cpu6502_run; C.c1.nxtok = C.c2.nxtok = C.evok = C.blok = C.stepping = C.nbl = 0; C.sumbad = 1; C.exitcode = -1; bank(); (void)z;
	return 0;
}
