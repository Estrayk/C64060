/* cart.c - cartridges: normal ones, Ocean, Magic Desk, System 3, Dinamic, EasyFlash,
 * GMod2, GMod3, RGCD and Zaxxon
 *
 * Each bank has 64K of memory of its own, although it only fills the part where
 * the processor sees it ($8000, $A000 or $E000). So an address in it and one in
 * the memory of the C64 have the same low word, as the CPU core needs, and to
 * change the bank is to change some pointers: nothing is copied. */
#include <stdlib.h>
#include <string.h>
#include "c64.h"
#define K C.cart
enum { NORMAL = 0, OCEAN = 5, SYSTEM3 = 15, DINAMIC = 17, MAGIC = 19, ZAXXON = 18, EASY = 32, RGCD = 57, GMOD2 = 60, GMOD3 = 62 };

static int off, back;           /* RGCD: out until the next reset; its banks are back to front */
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

/* ---- GMod3: up to 2048 banks. With 64K for each one they would not fit, so they are in
 * a row, and the ones in use go to one of these places */
#define PLACES 64
static struct { u8 *data, dirty[2048]; int n, bank, tag[PLACES]; u8 ctl, vec, was[2][8]; } G;
static void g_bank(int b)
{
	int k; G.bank = b; b &= G.n - 1; k = b & (PLACES - 1);
	if (G.tag[k] != b) { memcpy(slot(k, 0x8000), G.data + (b << 13), 8192); G.tag[k] = b; c64_resched(); }
	setbank(k);
}
/* its interrupt vectors go to the page zero, whatever there is at $E000 */
static void g_vectors(int on)
{
	static const u8 v[8] = { 0x08, 0, 0x08, 0, 0x0c, 0x80, 0x0c, 0 }; u8 *a = C.ram + 0xfff8, *b = C.ram + 65536 + 0xfff8;
	if (on == G.vec) return;
	G.vec = on;
	if (on) { memcpy(G.was[0], a, 8); memcpy(G.was[1], b, 8); memcpy(a, v, 8); memcpy(b, v, 8); }
	else { memcpy(a, G.was[0], 8); memcpy(b, G.was[1], 8); }
}
/* its flash is a serial one, as the W25Q: a program can read it and write in it bit by bit */
static struct { u8 cs, clk, out, on, cmd, in, bits, left, byte, talks; int n; u32 a; } F;
static u8 f_out;                /* the byte that goes out */
static void g_changed(u32 a) { int b = a >> 13; G.dirty[b] = 1; if (G.tag[b & (PLACES - 1)] == b) { G.tag[b & (PLACES - 1)] = -1; if ((G.bank & (G.n - 1)) == b) g_bank(G.bank); } }
static void f_erase(u32 a, u32 z) { u32 i; a &= (G.n << 13) - 1; a &= ~(z - 1); memset(G.data + a, 0xff, z); for (i = 0; i < z; i += 8192) g_changed(a + i); if (z < 8192) g_changed(a); }
static int f_size(void) { return G.n == 256 ? 0x15 : G.n == 512 ? 0x16 : G.n == 1024 ? 0x17 : 0x18; }
static int f_next(void)
{
	int k = F.byte++;
	switch (F.cmd) {
	case 0x05: return F.on << 1;                    /* never busy */
	case 0x9f: k %= 3; return k == 0 ? 0xef : k == 1 ? 0x40 : f_size();
	case 0x90: return k & 1 ? f_size() - 1 : 0xef;
	case 0xab: return f_size() - 1;
	}
	return G.data[F.a++ & ((G.n << 13) - 1)];
}
static void f_byte(int b)
{
	int c = F.cmd;
	if (!F.n++) {
		F.cmd = b; F.a = 0; F.talks = b == 0x05 || b == 0x9f; F.byte = 0; F.left = 0;
		if (b == 0x06) F.on = 1; else if (b == 0x04) F.on = 0;
		return;
	}
	if (F.n <= 4) { F.a = F.a << 8 | b; if (F.n == 4 && (c == 0x03 || c == 0x90 || c == 0xab)) F.talks = 1; return; }
	if (c == 0x0b) F.talks = 1;
	else if (c == 0x02 && F.on) { u32 a = F.a & ((G.n << 13) - 1); G.data[a] &= b; g_changed(a); F.a = (F.a & ~255) | ((F.a + 1) & 255); }
}
static void flash(int cs, int clk, int in)
{
	int was = F.clk; F.clk = clk;
	if (!cs) {
		if (F.cs && F.on) {
			if (F.n == 4 && F.cmd == 0x20) f_erase(F.a, 4096), F.on = 0; else if (F.n == 4 && F.cmd == 0x52) f_erase(F.a, 32768), F.on = 0; else if (F.n == 4 && F.cmd == 0xd8) f_erase(F.a, 65536), F.on = 0;
			else if (F.n == 1 && (F.cmd == 0xc7 || F.cmd == 0x60)) f_erase(0, G.n << 13), F.on = 0; else if (F.n > 4 && F.cmd == 0x02) F.on = 0;
		}
		F.cs = F.talks = 0; F.out = 1; return;
	}
	if (!F.cs) { F.cs = 1; F.n = F.bits = F.left = F.talks = 0; was = clk; }
	if (clk && !was) { F.in = F.in << 1 | in; if (++F.bits == 8) { F.bits = 0; f_byte(F.in); } }
	else if (!clk && was && F.talks) { if (!F.left) { f_out = f_next(); F.left = 8; } F.left--; F.out = f_out >> F.left & 1; }
}

/* ---- what changes and has to be saved, in pieces of 8K with two numbers. 0: there is no such one */
u8 *cart_piece(int h, int l, u8 **dirty)
{
	int b = h * 128 + l;
	if (h < 0 || l < 0 || l > 127) return 0;
	if (K.type == GMOD3) { if (b >= G.n) return 0; *dirty = &G.dirty[b]; return G.data + (b << 13); }
	if (h > 1 || (K.type != EASY && K.type != GMOD2) || l >= K.banks + (K.type == GMOD2)) return 0;
	*dirty = &K.dirty[h][l]; return slot(l, h ? 0xa000 : 0x8000);
}

void cart_reset(void)
{
	int i;
	if (K.type == GMOD3) { memset(&F, 0, sizeof F); F.out = 1; G.ctl = 0; g_vectors(0); for (i = 0; i < PLACES; i++) G.tag[i] = -1; }
	memset(&E, 0, sizeof E); E.out = 1;
	off = 0; K.bank = K.type == RGCD && back ? K.banks - 1 : 0; K.game = K.hgame; K.exrom = K.hexrom; K.fstate[0] = K.fstate[1] = K.fid[0] = K.fid[1] = 0;
	if (K.type == EASY) { K.game = 0; K.exrom = 1; }        /* it starts in ultimax mode */
	if (K.type == ZAXXON) K.game = K.exrom = 0; else if (K.type == GMOD3 || K.type == RGCD) K.game = 1, K.exrom = 0;
	if (K.type == GMOD3) g_bank(0);
}
void cart_free(void) { if (G.vec) g_vectors(0); if (G.data) free(G.data); memset(&G, 0, sizeof G); if (K.base) free(K.base); memset(&K, 0, sizeof K); K.type = -1; K.game = K.exrom = 1; }

#define W(p) ((p)[0] << 8 | (p)[1])
#define L(p) ((u32)W(p) << 16 | W((p) + 2))
/* 0: it is there. 1: not a cartridge, 2: a kind that is not known, 3: no memory */
int cart_load(const u8 *d, u32 z)
{
	u32 p, n = 0, hl; int t, pass;
	cart_free();
	if (z < 80 || memcmp(d, "C64 CARTRIDGE   ", 16)) return 1;
	hl = L(d + 16); t = W(d + 22); if (hl < 0x20) hl = 0x40;
	if (t != NORMAL && t != OCEAN && t != SYSTEM3 && t != DINAMIC && t != MAGIC && t != EASY && t != GMOD2 && t != GMOD3 && t != RGCD && t != ZAXXON) return 2;
	for (pass = 0; pass < 2; pass++) {
		for (p = hl; p + 16 <= z && !memcmp(d + p, "CHIP", 4); ) {
			u32 l = L(d + p + 4), b = W(d + p + 10), a = W(d + p + 12), s = W(d + p + 14); const u8 *q = d + p + 16;
			if (l < 16) l = s + 16;
			if (b > (t == GMOD3 ? 2047 : 127) || p + 16 + s > z || a < 0x8000 || a + s > 65536) return 1;
			if (!pass) { if (b >= n) n = b + 1; }
			else if (t == GMOD3) { if (a != 0x8000 || s > 8192) return 1; memcpy(G.data + (b << 13), q, s); }
			else {
				memcpy(slot(b, a), q, s);
				if (t == ZAXXON && a < 0xa000) { int i; if (s > 4096) return 1; for (i = 0; i < 4; i++) memcpy(slot(i >> 1, 0x8000 + (i & 1) * 0x1000), q, s); }      /* 4K, four times */
				if (t == EASY && a >= 0xe000) memcpy(slot(b, a - 0x4000), q, s);
				if (t == EASY && a >= 0xa000 && a < 0xc000) memcpy(slot(b, a + 0x4000), q, s);
				if (t == OCEAN) { if (a < 0xa000 && s <= 8192) memcpy(slot(b, a + 0x2000), q, s); else if (a >= 0xa000 && s <= 8192) memcpy(slot(b, a - 0x2000), q, s); }
			}
			p += l;
		}
		if (!pass) {
			if (!n) return 1;
			if (t == GMOD2) { if (n > 64) return 1; n = 64; }
			if (t == RGCD) { if (n > 8) return 1; n = n > 4 ? 8 : n > 2 ? 4 : n; }
			if (t == ZAXXON) { if (n > 2) return 1; n = 2; memset(C.ram + 131072 + 0x8000, 2, 8192); }
			if (t == GMOD3) { u32 k = 256; while (k < n) k <<= 1; if (!(G.data = malloc(k << 13))) return 3; memset(G.data, 0xff, k << 13); G.n = k; n = PLACES; }
			if (t == EASY) n = (n + 7) & ~7;                /* its flash is erased by eights */
			if (!(K.base = malloc((n + 2) << 16))) return 3;
			K.mem = K.base + (((unsigned long)C.ram - (unsigned long)K.base) & 0xffff); K.banks = n;
			memset(K.mem, 0xff, ((n + 1) << 16) - 2);
			memset(slot(0, 0xdf00), 0, 256);
		}
	}
	K.type = t; back = d[26] == 1; K.hexrom = d[24] != 0; K.hgame = d[25] != 0; return 0;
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
		if (K.type == ZAXXON) {         /* to look at $8000 or at $9000 chooses what is at $A000: the half that would change it is watched */
			int o = !K.bank; if ((p & 3) == 3) { u->rdmap[!o] = u->pcmap[!o] = m; u->rdmap[o] = 1; u->pcmap[o] = 131072; C.core = cpuc_run; }
			if (p & 2) u->rdmap[2] = u->rdmap[3] = u->pcmap[2] = u->pcmap[3] = m;
			return;
		}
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
int cart_half(int a) { if (K.type != ZAXXON || a < 0x8000 || a >= 0xa000) return 0; setbank(a >> 12 & 1); return 1; }
int cart_id(int a) { if (cart_half(a)) return slot(0, a & 0xffff)[0]; a &= 0xff; return a == 0 ? 1 : a == 1 ? 0xa4 : 0; }

void cart_write(int a, int v)   /* $DE00-$DFFF */
{
	switch (K.type) {
	case OCEAN: if (a < 0xdf00) setbank(v & 63); break;
	case SYSTEM3: if (a < 0xdf00) setbank(a & 63); break;
	case MAGIC: if (a < 0xdf00) { K.exrom = v >> 7; setbank(v & 127); } break;
	case RGCD: if (a >= 0xdf00 || off) break; if (v & 8) off = K.exrom = 1; setbank((back ? ~v : v) & (K.banks - 1)); break;
	case GMOD3:
		if (a >= 0xdf00) break; a &= 0xff;
		if (a == 8) { G.ctl = v; g_vectors(v >> 5 & 1); K.exrom = v >> 6 & 1; setbank(K.bank); }
		else if (a < 8) { if (!(G.ctl & 0x80)) g_bank(v | a << 8); else if (!a) flash(!(v & 0x40), v >> 5 & 1, v >> 4 & 1); }
		break;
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
	if (K.type == GMOD3 && a < 0xdf00) { a &= 0xff; return a == 8 ? G.bank >> 8 : a ? 0xff : G.ctl & 0x80 ? F.out << 7 | 0x7f : G.bank & 255; }
	if ((K.type == DINAMIC || K.type == SYSTEM3) && a < 0xdf00) { setbank(a & 63); return 0; }
	return 0xff;
}
/* the kind of cartridge goes first, to know if a state is of this one */
int cart_same(const u8 *p) { int k[3]; memcpy(k, p, sizeof k); return k[0] == K.type && k[1] == K.banks && k[2] == G.n; }
void cart_state(void)
{
	int t = K.type, n = K.banks, g = G.n, vec, i;
	if (st_load) g_vectors(0);
	ST(t); ST(n); ST(g); if (K.type < 0) return;
	vec = G.vec; ST(off); ST(E); ST(K.bank); ST(K.game); ST(K.exrom); ST(K.fstate); ST(K.fid); ST(G.bank); ST(G.ctl); ST(vec); ST(G.was[0]); ST(F); ST(f_out);
	if (K.type == EASY) st(slot(0, 0xdf00), 256);
	if (!st_load || K.type != GMOD3) return;
	for (i = 0; i < PLACES; i++) G.tag[i] = -1;
	if (vec) { u8 w[8]; memcpy(w, G.was[0], 8); g_vectors(1); memcpy(G.was[0], w, 8); }     /* what was under them in the RAM; the RAM comes later */
	g_bank(G.bank);
}
