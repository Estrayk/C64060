/* cart.c - cartridges: normal ones, Ocean, Magic Desk, System 3, Dinamic, EasyFlash
 * and GMod2
 *
 * Each bank has 64K of memory of its own, although it only fills the part where
 * the processor sees it ($8000, $A000 or $E000). So an address in it and one in
 * the memory of the C64 have the same low word, as the CPU core needs, and to
 * change the bank is to change some pointers: nothing is copied. */
#include <stdlib.h>
#include <string.h>
#include "c64.h"
#define K C.cart
enum { NORMAL = 0, OCEAN = 5, SYSTEM3 = 15, DINAMIC = 17, MAGIC = 19, EASY = 32, GMOD2 = 60 };

static u8 *slot(int bank, int a) { return K.mem + ((u32)bank << 16) + a; }
static void setbank(int b) { K.bank = b < K.banks ? b : K.banks; bank(); c64_resched(); }  /* the last page is empty */

/* The EEPROM of the GMod2 where games save: a M93C86, 1024 words of 16 bits, one bit at
 * a time. A command is a one, two bits, and an address of ten. It lives in the page
 * after the last one, which this cartridge never shows */
static struct { u8 cs, clk, out, on; int n, cmd, left; u32 in; } E;
static void word(int a, int v) { u8 *p = slot(K.banks, 0xa000) + (a & 1023) * 2; if (!E.on) return; p[0] = v >> 8; p[1] = v; K.dirty[1][K.banks] = 1; }
static void eeprom(int cs, int clk, int in)
{
	int up = clk && !E.clk, i; E.clk = clk;
	if (!cs) { E.cs = 0; return; }
	if (!E.cs) { E.cs = 1; E.n = E.left = 0; E.in = 0; E.cmd = -1; E.out = 1; }     /* it never makes anybody wait: ready */
	if (!up) return;
	if (E.cmd < 0) {
		if (!E.n && !in) return;                /* until the first one */
		E.in = E.in << 1 | in; if (++E.n < 13) return;
		E.cmd = E.in & 0xfff; E.n = 0; E.in = 0;
		switch (E.cmd >> 10) {
		case 2: E.out = 0; return;              /* read: a zero, and then the bits */
		case 1: E.left = 16; return;
		case 3: word(E.cmd, 0xffff); return;
		}
		switch (E.cmd >> 8 & 3) { case 0: E.on = 0; break; case 1: E.left = 16; break; case 2: for (i = 0; i < 1024; i++) word(i, 0xffff); break; case 3: E.on = 1; }
	} else if (E.cmd >> 10 == 2) {
		u8 *p = slot(K.banks, 0xa000) + ((E.cmd + (E.n >> 4)) & 1023) * 2; i = E.n++ & 15; E.out = p[i >> 3] >> (7 - (i & 7)) & 1;
	} else if (E.left) {
		E.in = E.in << 1 | in; if (--E.left) return;
		if (E.cmd >> 10 == 1) word(E.cmd, E.in & 0xffff); else for (i = 0; i < 1024; i++) word(i, E.in & 0xffff);
	}
}

void cart_reset(void)
{
	memset(&E, 0, sizeof E); E.out = 1;
	K.bank = 0; K.game = K.hgame; K.exrom = K.hexrom; K.fstate[0] = K.fstate[1] = K.fid[0] = K.fid[1] = 0;
	if (K.type == EASY) { K.game = 0; K.exrom = 1; }        /* it starts in ultimax mode */
}
void cart_free(void) { if (K.base) free(K.base); memset(&K, 0, sizeof K); K.type = -1; K.game = K.exrom = 1; }

#define W(p) ((p)[0] << 8 | (p)[1])
#define L(p) ((u32)W(p) << 16 | W((p) + 2))
/* 0: it is there. 1: not a cartridge, 2: a kind that is not known, 3: no memory */
int cart_load(const u8 *d, u32 z)
{
	u32 p, n = 0, hl; int t, pass;
	cart_free();
	if (z < 80 || memcmp(d, "C64 CARTRIDGE   ", 16)) return 1;
	hl = L(d + 16); t = W(d + 22); if (hl < 0x20) hl = 0x40;
	if (t != NORMAL && t != OCEAN && t != SYSTEM3 && t != DINAMIC && t != MAGIC && t != EASY && t != GMOD2) return 2;
	for (pass = 0; pass < 2; pass++) {
		for (p = hl; p + 16 <= z && !memcmp(d + p, "CHIP", 4); ) {
			u32 l = L(d + p + 4), b = W(d + p + 10), a = W(d + p + 12), s = W(d + p + 14); const u8 *q = d + p + 16;
			if (l < 16) l = s + 16;
			if (b > 127 || p + 16 + s > z || a < 0x8000 || a + s > 65536) return 1;
			if (!pass) { if (b >= n) n = b + 1; }
			else {
				memcpy(slot(b, a), q, s);
				if (t == EASY && a >= 0xe000) memcpy(slot(b, a - 0x4000), q, s);
				if (t == EASY && a >= 0xa000 && a < 0xc000) memcpy(slot(b, a + 0x4000), q, s);
				if (t == OCEAN) { if (a < 0xa000 && s <= 8192) memcpy(slot(b, a + 0x2000), q, s); else if (a >= 0xa000 && s <= 8192) memcpy(slot(b, a - 0x2000), q, s); }
			}
			p += l;
		}
		if (!pass) {
			if (!n) return 1;
			if (t == GMOD2) { if (n > 64) return 1; n = 64; }
			if (t == EASY) n = (n + 7) & ~7;                /* its flash is erased by eights */
			if (!(K.base = malloc((n + 2) << 16))) return 3;
			K.mem = K.base + (((unsigned long)C.ram - (unsigned long)K.base) & 0xffff); K.banks = n;
			memset(K.mem, 0xff, ((n + 1) << 16) - 2);
			memset(slot(0, 0xdf00), 0, 256);
		}
	}
	K.type = t; K.hexrom = d[24] != 0; K.hgame = d[25] != 0; return 0;
}

/* what the CPU sees; p: the three bits of the port. 1: an area of the I/O runs code */
void cart_map(int p)
{
	struct cpu6502 *u = &C.cpu; u32 m = slot(K.bank, 0) - C.ram; int i;
	C.core = cpu6502_run;
	if (!K.game && K.exrom) {       /* ultimax */
		for (i = 2; i < 5; i++) u->rdmap[i] = u->pcmap[i] = 0;
		u->rdmap[0] = u->rdmap[1] = u->pcmap[0] = u->pcmap[1] = u->rdmap[6] = u->rdmap[7] = u->pcmap[6] = u->pcmap[7] = m;
		if (K.type == EASY) for (i = 0; i < 2; i++) if (K.fid[i]) u->rdmap[i ? 6 : 0] = u->rdmap[i ? 7 : 1] = 1;
		u->rdmap[5] = 1; u->pcmap[5] = 131072; u->io = 1; C.core = cpuf_run;
	} else if (!K.exrom) {
		if ((p & 3) == 3) { u->rdmap[0] = u->rdmap[1] = u->pcmap[0] = u->pcmap[1] = m; C.core = cpuc_run; }
		if (!K.game && p & 2) u->rdmap[2] = u->rdmap[3] = u->pcmap[2] = u->pcmap[3] = m;
	}
	if (K.type == EASY && u->io) u->pcmap[5] = K.mem - C.ram;       /* programs run in its RAM, at $DF00 */
}

u8 *cart_data(int chip, int b) { return slot(b, chip ? 0xa000 : 0x8000); }

/* AM29F040, two of them: 0 at $8000, 1 at $E000 (or $A000) */
static void erase(int c, int b) { int i; for (i = b & ~7; i < (b & ~7) + 8 && i < K.banks; i++) { memset(slot(i, c ? 0xa000 : 0x8000), 0xff, 8192); if (c) memset(slot(i, 0xe000), 0xff, 8192); K.dirty[c][i] = 1; } }
void cart_flash(int a, int v)
{
	int c = a >= 0xe000, o = a & 0x7ff, s = K.fstate[c];
	if (K.type != EASY && (K.type != GMOD2 || c)) return;
	if (s == 3) {           /* program a byte: it can only clear bits */
		K.fstate[c] = 0;
		if (K.bank < K.banks) { u8 *p = slot(K.bank, (c ? 0xa000 : 0x8000) | (a & 0x1fff)); *p &= v; if (c) p[0x4000] = *p; K.dirty[c][K.bank] = 1; }
		return;
	}
	if (v == 0xf0) { K.fstate[c] = 0; if (K.fid[c]) { K.fid[c] = 0; setbank(K.bank); } return; }
	switch (s) {
	case 0: K.fstate[c] = o == 0x555 && v == 0xaa ? 1 : 0; break;
	case 1: K.fstate[c] = o == 0x2aa && v == 0x55 ? 2 : 0; break;
	case 2: K.fstate[c] = 0; if (o == 0x555) { if (v == 0xa0) K.fstate[c] = 3; else if (v == 0x80) K.fstate[c] = 4; else if (v == 0x90) { K.fid[c] = 1; setbank(K.bank); } } break;
	case 4: K.fstate[c] = o == 0x555 && v == 0xaa ? 5 : 0; break;
	case 5: K.fstate[c] = o == 0x2aa && v == 0x55 ? 6 : 0; break;
	case 6: K.fstate[c] = 0; if (v == 0x30) erase(c, K.bank); else if (v == 0x10 && o == 0x555) { int i; for (i = 0; i < K.banks; i += 8) erase(c, i); } break;
	}
}
int cart_id(int a) { a &= 0xff; return a == 0 ? 1 : a == 1 ? 0xa4 : 0; }

void cart_write(int a, int v)   /* $DE00-$DFFF */
{
	switch (K.type) {
	case OCEAN: if (a < 0xdf00) setbank(v & 63); break;
	case SYSTEM3: if (a < 0xdf00) setbank(a & 63); break;
	case MAGIC: if (a < 0xdf00) { K.exrom = v >> 7; setbank(v & 127); } break;
	case GMOD2:
		if (a >= 0xdf00) break;
		eeprom(v >> 6 & 1, v >> 5 & 1, v >> 4 & 1); K.exrom = v >> 6 & 1; K.game = (v & 0xc0) != 0xc0; setbank(v & 63); break;
	case EASY:
		if (a >= 0xdf00) { slot(0, 0)[a] = v; break; }
		if (a & 2) { K.game = v & 4 ? !(v & 1) : 0; K.exrom = !(v & 2); setbank(K.bank); }
		else setbank(v & 63);
		break;
	}
}
int cart_read(int a)
{
	if (K.type == EASY && a >= 0xdf00) return slot(0, 0)[a];
	if (K.type == GMOD2 && a < 0xdf00) return E.out << 7 | 0x7f;
	if ((K.type == DINAMIC || K.type == SYSTEM3) && a < 0xdf00) { setbank(a & 63); return 0; }
	return 0xff;
}
