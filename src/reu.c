/* reu.c - the memory expansion, 1750 with 16 MB: $DF00-$DF0A
 *
 * While it copies, the 6510 is stopped, so for c64_line() it is a processor that
 * is halted, and c64_trap() comes here: what fits until the end of the line, or
 * until the VIC or an interrupt want something, and all at once if it is memory.
 * A byte takes one cycle, two to exchange, and it waits while the VIC has the
 * bus. It never copies ahead of the line that is drawn.
 * If it has to wait for a write to $FF00, the core that tells about the writes
 * there is used meanwhile: the others are as fast as they were. */
#include <string.h>
#include "c64.h"
#define X C.reu
enum { TO_REU, TO_C64, SWAP, VERIFY };
#define MASK 0xffffff

static void line(void) { int on = X.mask & 0x80 && X.st & X.mask & 0x60; if (on && !X.irq) X.irq_t = C.clk; if (on != X.irq) { X.irq = on; c64_irqsched(); } }
static void start(void)
{
	int was = X.armed;
	X.on = 1; X.half = 0; X.armed = 0; C.cpu.halt = 1;
	if (was) { C.core = cpu6502_run; bank(); }
	C.end -= C.cpu.cycles; C.cpu.cycles = 0;        /* after this opcode */
}
void reu_reset(void) { u8 *m = X.mem; memset(&X, 0, sizeof X); X.mem = m; X.st = 0x10; X.cmd = 0x10; X.len = X.slen = 0xffff; }
/* a write to $8000-$9FFF or $E000-$FFFF while it waits */
void reu_high(int a, int v) { C.ram[a] = v; if (a == 0xff00) start(); }
int reu_read(int a)
{
	int v;
	switch (a & 31) {
	case 0: v = X.st | (X.irq ? 0x80 : 0); X.st &= ~0x60; line(); return v;
	case 1: return X.cmd;
	case 2: return X.ca & 255; case 3: return X.ca >> 8;
	case 4: return X.ra & 255; case 5: return X.ra >> 8 & 255; case 6: return X.ra >> 16;
	case 7: return X.len & 255; case 8: return X.len >> 8 & 255;
	case 9: return X.mask | 0x1f; case 10: return X.ctl | 0x3f;
	}
	return 0xff;
}
void reu_write(int a, int v)
{
	if (X.on) return;
	switch (a & 31) {       /* a half that is written brings the other one as it was written before */
	case 1:
		X.cmd = v;
		if (v & 0x80) { if (v & 0x10) start(); else { X.armed = 1; bank(); c64_resched(); } }
		else if (X.armed) { X.armed = 0; C.core = cpu6502_run; bank(); c64_resched(); }
		break;
	case 2: X.ca = X.sca = (X.sca & 0xff00) | v; break;
	case 3: X.ca = X.sca = (X.sca & 0xff) | v << 8; break;
	case 4: X.sra = (X.sra & 0xffff00) | v; X.ra = (X.ra & 0xff0000) | (X.sra & 0xffff); break;
	case 5: X.sra = (X.sra & 0xff00ff) | v << 8; X.ra = (X.ra & 0xff0000) | (X.sra & 0xffff); break;
	case 6: X.sra = (X.sra & 0xffff) | v << 16; X.ra = (X.ra & 0xffff) | v << 16; break;
	case 7: X.len = X.slen = (X.slen & 0xff00) | v; break;
	case 8: X.len = X.slen = (X.slen & 0xff) | v << 8; break;
	case 9: X.mask = v & 0xe0; line(); break;
	case 10: X.ctl = v & 0xc0; break;
	}
}

static void end(int bad)
{
	X.on = 0; X.cmd = (X.cmd & 0x7f) | 0x10; C.cpu.halt = 0;
	X.st |= bad ? 0x20 : 0; if (!bad || !X.len) X.st |= 0x40;
	if (X.cmd & 0x20) { X.ca = X.sca; X.ra = X.sra; X.len = X.slen; } else if (!X.len) X.len = 1;
	line();
}
/* up to n bytes, that do not leave their 4K; how many were done. All of them have to be done now */
static u32 copy(u32 n, u32 cost)
{
	int a = X.ca, page = a >> 12, how = X.cmd & 3, ic = !(X.ctl & 0x80), ir = !(X.ctl & 0x40), bad = 0, io = page == 13 && C.cpu.io; u32 i, left = X.len ? X.len : 65536, m = 0; u8 *r = X.mem + X.ra, *c, *w;
	if (n > left) n = left;
	if (ic && n > 0x1000 - (a & 0xfff)) n = 0x1000 - (a & 0xfff);
	if (ir && n > MASK + 1 - X.ra) n = MASK + 1 - X.ra;
	if (io && a >= 0xd800 && a < 0xdc00) {          /* the colours */
		u8 *k = C.colram + (a & 1023);
		if (ic && n > (u32)(0xdc00 - a)) n = 0xdc00 - a;
		for (i = 0; i < n; i++) {
			int v = *k | 0xf0;
			if (how == VERIFY) { if (v != *r) { bad = 1; i++; break; } } else { if (how != TO_REU) *k = *r & 15; if (how != TO_C64) *r = v; }
			k += ic; r += ir;
		}
		n = i; C.clk += n * cost;
	} else if (io) {        /* the registers: each one at its time */
		for (i = 0; i < n; ) {
			int v = 0;
			C.end = C.clk + 1; C.cpu.cycles = 0;
			if (how != TO_C64) v = c64_rd(a);
			if (how == VERIFY) bad = v != *r;
			if (cost == 2) { C.clk++; C.end = C.clk + 1; C.cpu.cycles = 0; }
			if (how == TO_C64 || how == SWAP) c64_wr(a, *r);
			if (how == TO_REU || how == SWAP) *r = v;
			C.clk++; i++; a += ic; r += ir;
			if (bad || !C.blok || !C.evok || C.v.exact || (ic && a == 0xd800)) break;      /* the bus or the interrupts may be different now */
		}
		n = i;
	} else {
		if (page >= 8) { m = C.cpu.rdmap[page - 8]; if (m & 1) m = 0; }
		c = C.ram + a + m; w = C.ram + a;
		if (how == TO_C64) { if (a < 2 && ic) for (i = 0; i < n; i++, r += ir) { if (a + i > 1) w[i] = *r; } else if (ic && ir) memcpy(w, r, n); else if (ic) memset(w, *r, n); else if (a > 1) *w = r[ir ? n - 1 : 0]; }
		else if (how == TO_REU) { if (ic && ir) memcpy(r, c, n); else if (ir) memset(r, *c, n); else *r = c[ic ? n - 1 : 0]; }
		else for (i = 0; i < n; i++) {
			if (how == SWAP) { int v = *c; if (w > C.ram + 1) *w = *r; *r = v; } else if (*c != *r) { bad = 1; n = i + 1; break; }
			c += ic; w += ic; r += ir;
		}
		C.clk += n * cost;
	}
	if (ic) X.ca = (X.ca + n) & 0xffff;
	if (ir) X.ra = (X.ra + n) & MASK;
	X.len = left - n;
	if (bad || X.len == 0) end(bad);
	return n;
}
/* the 6510 is stopped: what can be done until the end of this line, or the next event */
void reu_dma(void)
{
	struct vic *v = &C.v; u32 e, from = C.clk; int cost = (X.cmd & 3) == SWAP ? 2 : 1;
	vic_sync(C.clk);
	e = v->t - (v->cyc - 1) + LCYC + 1; while ((s32)(e - C.clk) <= 0) e += LCYC;
	if ((s32)(C.ev - e) < 0) e = C.ev;
	do {
		int i; u32 n, z = e;
		for (i = 0; i < C.nbl && (s32)(C.bl[i].e - C.clk) <= 0; i++);
		if (i < C.nbl && (s32)(C.bl[i].s - C.clk) <= 0) { u32 b = C.bl[i].e; vic_halt(C.clk, b); C.clk = b; continue; }
		if (i < C.nbl && (s32)(C.bl[i].s - z) < 0) z = C.bl[i].s;
		n = z - C.clk;
		if (cost == 2) { n += X.half; X.half = n & 1; n >>= 1; if (X.half) C.clk++; if (!n) continue; }
		while (n && X.on) { u32 k = copy(n, cost); n -= k; if (!C.blok || !C.evok || v->exact) break; }
	} while (X.on && C.blok && C.evok && !v->exact && (s32)(e - C.clk) > 0);
	c64_stolen(from, C.clk);
}
