/* c64.c - memory, time and the bus */
#include <stdlib.h>
#include <string.h>
#include "c64.h"
struct c64 C;
/* When the VIC has the bus on this line and at the start of the next one: a sorted list */
#define bl C.bl
#define nbl C.nbl
static void addsteal(u32 s, u32 e) { if (nbl && (s32)(s - bl[nbl - 1].e) <= 0) { if ((s32)(e - bl[nbl - 1].e) > 0) bl[nbl - 1].e = e; } else { bl[nbl].s = s; bl[nbl++].e = e; } }
#ifdef CSCHED
static int isbad(int y) { struct vic *v = &C.v; return y >= 0x30 && y <= 0xf7 && (y & 7) == (v->r[0x11] & 7) && (v->den || (y == 0x30 && v->r[0x11] & 0x10)); }
static void steals(void)
{
	struct vic *v = &C.v; u32 l = v->t - (v->cyc - 1); int k, x = C.clk - l, dma = v->dma, y = v->raster + (v->cyc == 1);
	nbl = 0; if (y == LINES) y = 0;
	if (x < 11) for (k = x < 0 ? 0 : 3; k < 8; k++) if (dma >> k & 1) addsteal(l + 54 + C.ntsc - LCYC + 2 * k, l + 59 + C.ntsc - LCYC + 2 * k);
	if (x < 54 && isbad(y)) { int s = v->bafrom != 99 ? v->bafrom - 1 : x > 11 ? x : 11; addsteal(l + s, l + 54); }
	if (v->cyc < 16) dma &= ~(v->ends & v->expf);     /* their last line ends in cycle 16 */
	if (v->cyc < 56 + C.ntsc && (k = v->r[0x15] & v->ysel[y & 255])) dma |= k;    /* on in cycle 55 */
	if (dma) for (k = 0; k < 8; k++) if (dma >> k & 1) addsteal(l + 54 + C.ntsc + 2 * k, l + 59 + C.ntsc + 2 * k);
	if (isbad(y + 1)) addsteal(l + LCYC + 11, l + LCYC + 54);
}

#endif
static void stolen(u32 s, u32 e);
/* The opcode in progress: which of its cycles write, bit 0 = the last one */
#define st_mask C.st_mask
#define st_left C.st_left
/* r cycles from C.st_from on, the last one with `left' more to come: when does it end? */
static u32 stretch(int r, int left, int final)
{
	u32 t = C.st_from; int k, i = 0;
	for (k = r - 1; k >= 0; k--) {
		while (i < nbl && (s32)(t - bl[i].e) >= 0) i++;
		while (i < nbl && (s32)(t - bl[i].s) >= 0) {
			if ((st_mask >> (k + left) & 1) && t - bl[i].s < 3) break;
			if (final) stolen(t, bl[i].e);
			t = bl[i++].e;
		}
		t++;
	}
	return t;
}
u32 c64_time(void)
{
	u32 e = C.end - C.cpu.cycles;           /* the access is in the last cycle done */
	if (C.stepping && (s32)(e - C.st_from) > 0) { int left = st_left; if (st_left) st_left--; return stretch(e - C.st_from, left, 0) - 1; }
	return e - 1;
}
static u32 ctime;
u32 c64_now(void) { return ctime; }
void ctime_set(u32 t) { ctime = t; }
void bank(void)
{
	int p = (C.port | ~C.ddr) & 7, i; struct cpu6502 *u = &C.cpu;
	for (i = 0; i < 8; i++) u->rdmap[i] = u->pcmap[i] = 0;
	if ((p & 3) == 3) for (i = 2; i < 4; i++) u->rdmap[i] = u->pcmap[i] = 65536;
	if (p & 2) for (i = 6; i < 8; i++) { u->rdmap[i] = 65536; u->pcmap[i] = C.disk.img && !D15.awake ? 131072 : 65536; }       /* with a disk, the one with traps */
	u->io = 0;
	if (p & 3) { if (p & 4) { u->rdmap[5] = 1; u->pcmap[5] = 131072; u->io = 1; } else u->rdmap[5] = u->pcmap[5] = 65536; }
	if (C.cart.type >= 0) { void (*o)(struct cpu6502 *) = C.core; cart_map(p); if (o != C.core) c64_resched(); }
	if (C.reu.armed) C.core = cpuf_run;     /* it tells about $FF00 */
	/* bits 3, 6 and 7 have nothing on the outside and keep their charge */
	C.float_ = (C.float_ & ~C.ddr) | (C.port & C.ddr);
	C.ram[0] = C.ddr; C.ram[1] = (C.port & C.ddr) | (~C.ddr & 0x17) | (~C.ddr & 0xc8 & C.float_);
}
static int c1pa(void) { u8 o = C.c1.pra | ~C.c1.ddra, b = C.c1.prb | ~C.c1.ddrb; int i; u8 v = o & C.joy2; b &= C.joy1; if (!(*(u32 *)C.keys | *(u32 *)(C.keys + 4))) return v; for (i = 0; i < 8; i++) if (!(b >> i & 1)) { int k; for (k = 0; k < 8; k++) if (C.keys[k] >> i & 1) v &= ~(1 << k); } return v; }
static int c1pb(void) { u8 o = C.c1.pra | ~C.c1.ddra, v = C.c1.prb | ~C.c1.ddrb; int k; o &= C.joy2; v &= C.joy1; if (!(*(u32 *)C.keys | *(u32 *)(C.keys + 4))) return v; for (k = 0; k < 8; k++) if (!(o >> k & 1)) v &= ~C.keys[k]; return v; }
static int pbtimers(struct cia *c, int v)
{
	if (c->cra & 2) v = (v & ~0x40) | ((c->cra & 4) ? c->t[0].pb : c->t[0].run) << 6;
	if (c->crb & 2) v = (v & ~0x80) | ((c->crb & 4) ? c->t[1].pb : c->t[1].run) << 7;
	return v;
}
int c64_rd(int a)
{
	u32 t = c64_time();
	if (a < 0xd000) return cart_id(a);
	if (a < 0xd400) return vic_read(a, t);
	if (a < 0xd800) { C.rnd = C.rnd * 1103515245 + 12345; a &= 31; return a == 0x1b ? (C.rnd >> 16) & 255 : a == 0x1c ? 0 : a >= 0x19 && a < 0x1b ? 0xff : 0; }
	if (a < 0xdc00) return C.colram[a & 1023] | (C.rnd >> 8 & 0xf0);
	if (a < 0xdd00) { a &= 15; if (a == 0) return c1pa(); if (a == 1) { if (!((C.c1.cra | C.c1.crb) & 2)) return c1pb(); cia_sync(&C.c1, t); return pbtimers(&C.c1, c1pb()); } if (a == 2) return C.c1.ddra; if (a == 3) return C.c1.ddrb; return cia_read(&C.c1, a, t); }
	if (a < 0xde00) { a &= 15; if (a == 0) { u8 o = C.c2.pra | ~C.c2.ddra; if (D15.awake) drive_sync(t); return (o & 0x3f) | (D15.on ? drive_lines() : (o & 0x10 ? 0 : 0x40) | (o & 0x20 ? 0 : 0x80)); } if (a == 1) { if ((C.c2.cra | C.c2.crb) & 2) cia_sync(&C.c2, t); return pbtimers(&C.c2, C.c2.prb | ~C.c2.ddrb); } if (a == 2) return C.c2.ddra; if (a == 3) return C.c2.ddrb; return cia_read(&C.c2, a, t); }
	if (C.reu.mem && a >= 0xdf00 && a < 0xe000 && C.cart.type != 32) return reu_read(a);
	return a < 0xe000 && a >= 0xde00 ? cart_read(a) : cart_id(a);
}
struct sidev volq[VOLQ]; int volq_n;
struct sidev sidq[SIDQ]; volatile u32 sidq_head, sidq_tail;
static void sid_write(int r, int v, u32 t)
{
	if (r == 24) { if (C.sidon && volq_n < VOLQ) { struct sidev *q = &volq[volq_n++]; q->t = t; q->val = v; } C.sid[r] = v; return; }
	if (C.sidon && r < 25 && C.sid[r] != v && sidq_head - sidq_tail < SIDQ) { struct sidev *q = &sidq[sidq_head & (SIDQ - 1)]; q->t = t; q->reg = r; q->val = v; q->pad = 0; sidq_head++; }
	C.sid[r] = v;
}
void c64_wr(int a, int v)
{
	u32 t = c64_time();
	if (a & 0x10000) {      /* indexed: first it reads there, maybe a page below */
		int d = (a & 0xffff) - (a & 0x20000 ? 256 : 0); a &= 0xffff;
		if ((d & 0xff0f) == 0xdc0d || (d & 0xff0f) == 0xdd0d) cia_read(d < 0xdd00 ? &C.c1 : &C.c2, 13, t - 1);
		else if (d >= 0xd000 && d < 0xd400 && (d & 63) >= 0x1e && (d & 63) <= 0x1f) vic_read(d, t - 1);
	}
	if (a < 2) { if (a) C.port = v; else C.ddr = v; bank(); return; }
	if (a < 0xa000 || a >= 0xe000) { if (C.reu.armed) reu_high(a, v); else cart_flash(a, v); return; }
	if (a < 0xd400) { vic_write(a, v, t); return; }
	if (a < 0xd800) { if (a == 0xd7ff && C.testing) { C.exitcode = v; C.cpu.cycles = 0; C.end = t + 1; } sid_write(a & 31, v, t); return; }
	if (a < 0xdc00) { C.colram[a & 1023] = v & 15; return; }
	if (a < 0xdd00) { cia_write(&C.c1, a, v, t); return; }
	if (a >= 0xde00) { if (C.reu.mem && a >= 0xdf00 && C.cart.type != 32) reu_write(a, v); else cart_write(a, v); return; }
	if (a & 13) { cia_write(&C.c2, a, v, t); return; }
	{
		int o, n;
		o = C.c2.pra | ~C.c2.ddra; cia_write(&C.c2, a, v, t); n = C.c2.pra | ~C.c2.ddra;
		vic_bank(~(C.c2.pra | ~C.c2.ddra) & 3, t);
		if ((o ^ n) & 0x38) { ctime = t; if (n & ~o & 8 && !D15.on && C.disk.img) disk_real(); if (D15.on) { drive_sync(t + 1); drive_bus(n >> 3 & 1, n >> 4 & 1, n >> 5 & 1); } }       /* the serial bus */
	}
}
/* from a handler: something about interrupts or the bus is different; end the slice */
void c64_resched(void) { C.evok = C.blok = 0; C.end -= C.cpu.cycles; C.cpu.cycles = 0; }

/* the same, but only the bus */
void c64_busresched(void) { C.blok = 0; C.end -= C.cpu.cycles; C.cpu.cycles = 0; }
/* and here the bus is as it was */
void c64_irqsched(void) { C.evok = 0; C.end -= C.cpu.cycles; C.cpu.cycles = 0; }

/* trailing write cycles of each opcode */
static void tables(void)
{
	int i, k;
	for (i = 1; i < 256; i++) {     /* when the VIC reads these sprites */
		u8 *p = C.sprbus[i]; int n = 0;
		for (k = 0; k < 8; k++) if (i >> k & 1) { int s = 54 + C.ntsc + 2 * k; if (n && s <= p[n * 2]) p[n * 2] = s + 5; else { n++; p[n * 2 - 1] = s; p[n * 2] = s + 5; } }
		p[0] = n;
	}
	for (i = 0; i < 256; i++) {
		int lo = i & 31, w = 0;
		if ((i & 0xe0) == 0x80) { if (lo == 1 || (lo >= 4 && lo <= 7) || (lo >= 0x0c && lo <= 0x0f) || lo == 0x11 || lo == 3 || (lo >= 0x13 && lo <= 0x17) || lo == 0x19 || lo == 0x1b || lo >= 0x1c) w = 1; }
		else if ((i & 0xe0) != 0xa0) { if ((lo & 3) == 3 && lo != 0x0b) w = 2; if ((i & 7) == 6 && lo != 0x1a) w = 2; }
		if (i == 0x48 || i == 0x08) w = 1;
		{ static const u8 st[32] = { 0,5,0,5,2,2,2,2,0,0,0,0,3,3,3,3,0,5,0,5,3,3,3,3,0,4,0,4,4,4,4,4 }, rm[32] = { 0,0,0,6,0,0,3,3,0,0,0,0,0,0,4,4,0,0,0,6,0,0,4,4,0,0,0,5,0,0,5,5 };
		  C.wreads[i] = i == 0 || i == 0x48 || i == 0x08 ? 2 : i == 0x20 ? 3 : !w ? 0 : (i & 0xe0) == 0x80 ? st[lo] : rm[lo]; if (w && !C.wreads[i]) C.wreads[i] = 2; }
		C.wmask[i][0] = i == 0 ? 0x1c : i == 0x20 ? 6 : (1 << w) - 1; C.wmask[i][1] = w == 2 ? 2 : 0;
	}
}
#ifdef CSCHED
static int peek(int a) { return a >= 0x8000 && !(C.cpu.pcmap[(a >> 12) - 8] & 1) ? C.ram[a + C.cpu.pcmap[(a >> 12) - 8]] : C.ram[a]; }

static void run(int n) { C.cpu.brtk = C.cpu.intf = 0; C.end = C.clk + n; C.cpu.cycles = n; C.core(&C.cpu); C.clk = C.end - C.cpu.cycles; }

#endif
/* Cycles that the CPU has done since t. The ones that the VIC took do not
 * count, but if t is among them they are worth one */
static s32 since(u32 t)
{
	s32 d = C.clk - t; int i;
	if (d <= 0 || d > 200) return d;
	for (i = 0; i < 4; i++) {
		u32 s = C.st[i].s, e = C.st[i].e;
		if ((s32)(e - t) <= 0) continue;
		if ((s32)(t - s) < 0) d -= e - s; else d -= e - t - 1;
	}
	return d;
}
void c64_stolen(u32 s, u32 e) { int i = (C.nst + 3) & 3; if (C.st[i].e == s) C.st[i].e = e; else stolen(s, e); }    /* by the REU */
static void stolen(u32 s, u32 e) { C.st[C.nst].s = s; C.st[C.nst].e = e; C.nst = (C.nst + 1) & 3; }

/* The interrupt lines. An interrupt is seen if it came two cycles before the end of an opcode */
u32 c64_lines(void)
{
	s32 n = NEVER, d; int irq = 0, w = 2 + C.cpu.brtk; u32 a;
	if (!C.c1.nxtok || (s32)(C.clk - C.c1.nxt) >= 0) { cia_sync(&C.c1, C.clk); C.c1.nxt = cia_next(&C.c1); C.c1.nxtok = 1; }
	if (!C.c2.nxtok || (s32)(C.clk - C.c2.nxt) >= 0) { cia_sync(&C.c2, C.clk); C.c2.nxt = cia_next(&C.c2); C.c2.nxtok = 1; }
	if (C.c1.line) { if ((d = since(C.c1.line_t)) >= w) irq = 1; else n = w - d; }
	if (C.reu.irq) { if ((d = since(C.reu.irq_t)) >= w) irq = 1; else if (w - d < n) n = w - d; }
	if (C.v.irq & 0x80) { if ((d = since(C.v.irq_t)) >= w) irq = 1; else if (w - d < n) n = w - d; }
	C.cpu.irq = irq;
	if (C.restore && !C.nmi_old && !C.c2.line) { C.nmi_t = C.clk; C.nmi = 1; } C.nmi_old = C.restore;
	if (C.nmi) { d = since(C.nmi_t);
		if (C.cpu.intf && d >= 4) { u8 *v = C.ram + 0xfffa + C.cpu.rdmap[7]; C.cpu.pc = v[0] | v[1] << 8; C.nmi = 0; }        /* it takes over the vector */
		else if (C.cpu.intf && d >= 2) n = 1;
		else if (d >= w) { C.cpu.nmi = 1; C.nmi = 0; } else if (w - d < n) n = w - d; }
	a = C.c1.nxt - C.clk; if ((s32)a < n) n = a; a = C.c2.nxt - C.clk; if ((s32)a < n) n = a;
	a = vic_nextirq() + 1 - C.clk; if ((s32)a < n) n = a;
	return C.clk + (n < 1 ? 1 : n);
}

#ifdef CSCHED
/* One opcode, that may be stopped by the VIC: reads wait, up to three writes do not */
static void step(void)
{
	int d, pre, op = peek(C.cpu.pc), r, intr = C.cpu.nmi || (C.cpu.irq && (C.cpu.noint == 2 || (!(C.cpu.p & 4) && !C.cpu.noint)));
	st_mask = intr ? 0x1c : C.wmask[op][0]; st_left = intr ? 0 : C.wmask[op][1];
	d = C.bs - C.clk; pre = (intr ? 2 : C.wreads[op]) > d; if (pre) vic_halt(C.bs, C.be);
	C.stepping = 1; C.st_from = C.bs;
	run(1); C.stepping = 0;
	if ((r = C.clk - C.bs) > 0 && !pre) vic_halt(C.bs, C.be);
	if (r > 0) C.clk = stretch(r, 0, 1);
}

/* The list for this line is good until the next one, or until a write to the
 * registers that count. So is the time of the next interrupt event */
/* t: when this line ends. In the border above and below, with no sprites, the
 * bus is always free: several lines at once */
static u32 lineend(void)
{
	struct vic *v = &C.v; u32 l = v->t - (v->cyc - 1) + LCYC + 1; int y = v->raster + (v->cyc == 1), e = v->r[0x15];
	if (y == LINES) y = 0;
	if (nbl || C.single || !v->vborder || v->exact || v->dma || v->disp || !y) return l;
	if (y < 47) { while (y < 46 && !(v->ysel[++y] & e)) l += LCYC; }
	else if (y > 251) while (y < LINES - 1 && !(v->ysel[++y & 255] & e)) l += LCYC;
	return l;
}
void c64_line(void)
{
	u32 t = 0;
	if (C.restore != C.nmi_old) C.evok = 0;
	C.blok = 0;
	do {
		u32 n; s32 d; int i;
		if (!C.blok || C.v.exact || C.v.raster <= 0) { vic_sync(C.clk); steals(); C.blok = 1; if (!t) t = lineend(); else { u32 l = C.v.t - (C.v.cyc - 1) + LCYC + 1; if ((s32)(t - l) > 0) t = l; } }
		for (i = 0; i < nbl; i++) if ((s32)(bl[i].e - C.clk) > 0) break;
		if (i < nbl) { C.bs = (s32)(bl[i].s - C.clk) > 0 ? bl[i].s : C.clk; C.be = bl[i].e; } else C.bs = C.be = C.clk + NEVER;
		if (!C.evok || (s32)(C.ev - C.clk) <= 0) { vic_sync(C.clk); C.evok = 1; C.ev = c64_lines(); }
		n = C.ev;
		if ((s32)(n - t) > 0) n = t;
		if (C.cpu.halt) { if (!c64_trap()) C.clk = n; continue; }
		d = C.bs - C.clk;
		if (d <= 0) { vic_halt(C.clk, C.be); stolen(C.clk, C.be); C.clk = C.be; continue; }    /* between two opcodes */
		if (d <= 7) { step(); continue; }
		if ((s32)(n - C.clk) > d - 7) n = C.clk + d - 7;
		d = n - C.clk; if (d < 1) d = 1; run(d);
	} while ((s32)(t - C.clk) > 0 && C.exitcode < 0);
	vic_sync(C.clk);
}
#endif

void c64_reset(void)
{
	C.ddr = 0; C.port = 0x37; C.core = cpu6502_run; if (C.cart.type >= 0) cart_reset(); bank(); C.exitcode = -1; C.joy1 = C.joy2 = 0xff;
	cia_reset(&C.c1); cia_reset(&C.c2); vic_reset();
	C.cpu.s = 0x1ff; C.cpu.p = 0x24; C.cpu.halt = 0; C.cpu.irq = C.cpu.nmi = 0; C.nmi = C.nmi_old = 0; { u8 *v = C.ram + 0xfffc + C.cpu.rdmap[7]; C.cpu.pc = v[0] | v[1] << 8; } cpu6502_setp(&C.cpu);
	memset(C.sid, 0, 32); C.evok = C.blok = 0; reu_reset();
}
void c64_standard(int ntsc)
{
	C.ntsc = ntsc != 0; C.lcyc = ntsc ? 65 : 63; C.lines = ntsc ? 263 : 312; C.hz = ntsc ? 1022727 : 985248; C.mains = ntsc ? 17045 : 19656;
}
/* As when it is switched on: nothing of the last program may be left. A reset is
 * not enough, the KERNAL does not clear the memory */
void c64_power(void)
{
	u8 *base = C.base; const u8 *bas = C.bas, *ker = C.ker, *chr = C.chr; int i, test = C.testing, ntsc = C.ntsc;
	memset(&C, 0, sizeof C); C.testing = test; c64_standard(ntsc); tables(); C.base = base; C.bas = bas; C.ker = ker; C.chr = chr;
	C.ram = (u8 *)(((unsigned long)base + 255) & ~255UL);
	for (i = 0; i < 65536; i++) C.ram[i] = (i >> 7 & 1) ? 0xff : 0;
	memset(C.ram + 65536, 0, 131072); memset(C.ram + 131072 + 0xd000, 2, 4096); memcpy(C.ram + 65536 + 0xa000, bas, 8192); memcpy(C.ram + 65536 + 0xd000, chr, 4096); memcpy(C.ram + 65536 + 0xe000, ker, 8192);
	C.cart.type = -1; C.cpu.mem = C.ram; C.cpu.read = c64_read; C.cpu.write = c64_write; C.rnd = 1;
	c64_reset();
}
int c64_init(const u8 *bas, const u8 *ker, const u8 *chr)
{
	memset(&C, 0, sizeof C);
	if (!(C.base = malloc(196608 + 512))) return 0;
	C.bas = bas; C.ker = ker; C.chr = chr; c64_power(); return 1;
}
