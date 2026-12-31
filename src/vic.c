/* vic.c - MOS 6569 (PAL VIC-II) and 6567R8 (NTSC), as described in Christian Bauer's article
 *
 * The chip is always done late, a line at a time: what the program writes to
 * it is kept in a log with its cycle. Most lines are then drawn at once by
 * vicline.asm, that takes the writes in order. If something in the middle of
 * a line changes what the chip does (a new bad line, an open border...) that
 * line is done one cycle after another, by cycle(). Both give the same. */
#include <string.h>
#include "c64.h"
#include "vline.h"
/* one base register for everything: shorter code than with absolute addresses */
#define VP struct vic *vp = &C.v; asm("" : "+a"(vp))
#define V (*vp)
#define R V.lr                  /* the registers as the line sees them; V.r: as the program does */
#define BANK 0x40               /* in the log: the VIC bank, in $DD00 */

static u32 rep[16], tab[512][2], stab[512][4], cells_[164], *cells, lbuf_[80], *lbuf, fg_[80], *fg, spm[80];
static u16 xhi[256], xmc[256];
static void out(void) { VP; int y; if (!V.shadow) { V.show(V.raster, V.lbuf); return; } y = V.raster - V.top; if ((unsigned)y < (unsigned)V.height) V.changed[y] |= v_diff(V.lbuf + 4, V.shadow + y * 40); }
static u32 lut_[NLUT * 512 * 2 + 8], fcells_[40 * 3 + 8];
static u8 idle8[8], idle320[320], zero40[40];
static struct { u16 cyc; u8 reg, val; } wl[72];         /* the log for v_line() */
static struct vline vl; static const u8 *ptrs[16];

static const u8 *vptr(int a)
{ VP;
	int bank = V.lbank; a &= 0x3fff;
	if ((a & 0x3000) == 0x1000 && !(bank & 0x4000)) return C.chr + (a & 0xfff);
	return C.ram + (bank | a);
}
#define vmem(a) (*vptr(a))
static int isbadline(void) { VP; return V.raster >= 0x30 && V.raster <= 0xf7 && (V.raster & 7) == (R[0x11] & 7) && V.den; }
static int cmpline(void) { VP; return V.r[0x12] | (V.r[0x11] & 0x80) << 1; }
void vic_raise(u32 t) ;
static void raise_(int bit, u32 t) { VP; C.evok = 0; V.irq |= bit; if ((V.irq & V.r[0x1a] & 15) && !(V.irq & 0x80)) { V.irq |= 0x80; V.irq_t = t; } }
void vic_raise(u32 t) { raise_(1, t); }
static void rastercheck(u32 t) { VP; int h = V.raster == cmpline(); if (h && !V.rasterhit) raise_(1, t); V.rasterhit = h; }

static int collt, collreads;
void vic_reset(void)
{ VP;
	void (*o)(int, const u32 *) = V.show; u32 t = V.t, *sh = V.shadow; u16 *ch = V.changed; int tp = V.top, he = V.height; int i, j;
	memset(&V, 0, sizeof V); collreads = collt = 0; if (C.testing) C.collw = collt = 1, collreads = 20; V.show = o; V.shadow = sh; V.changed = ch; V.top = tp; V.height = he; V.t = t; V.cyc = 1; V.vborder = 1; V.mborder = 1; V.expf = 255; V.bafrom = 99; V.dirty = 1; V.latch = 1; memset(V.solid, 255, sizeof V.solid); V.ysel[0] = V.ylin[0] = 255;
	V.kind[0] = V.kind[0x30] = V.kind[51] = V.kind[55] = V.kind[247] = V.kind[251] = 1; V.xmc = xmc; V.xhi = xhi; V.vl = &vl; V.wl = wl; V.lut = (u32 (*)[2])(((unsigned long)lut_ + 15) & ~15UL); V.fcells = (u32 *)(((unsigned long)fcells_ + 15) & ~15UL); for (i = 0; i < NLUT; i++) V.lutkey[i] = -1; V.fmode = 0; V.idle8 = idle8; V.idle320 = idle320; V.idleval = -1;
	cells = (u32 *)(((unsigned long)cells_ + 15) & ~15UL); lbuf = (u32 *)(((unsigned long)lbuf_ + 15) & ~15UL); fg = (u32 *)(((unsigned long)fg_ + 15) & ~15UL); V.lbuf = lbuf; V.fg = fg; V.spm = spm;
	memset(tab, 0, sizeof tab); memset(stab, 0, sizeof stab);
	for (i = 0; i < 16; i++) rep[i] = i * 0x11111111U;
	for (i = 0; i < 256; i++) {
		u32 h = 0; int w = 0, m = 0;
		for (j = 0; j < 8; j++) if (i & (128 >> j)) { h |= 0xf0000000U >> (4 * j); w |= 0xc000 >> (2 * j); }
		tab[i][0] = tab[i][1] = stab[i][2] = stab[i][3] = h; xhi[i] = w;
		for (j = 0; j < 4; j++) { int p = (i >> (6 - 2 * j)) & 3; u32 k = 0xff000000U >> (8 * j); m |= (p * 5) << (12 - 4 * j); if (p & 2) tab[i + 256][0] |= k; if (p & 1) tab[i + 256][1] |= k; if (p) { stab[i + 256][p - 1] |= k; stab[i + 256][3] |= k; } }
		xmc[i] = m;
	}
}

/* The bit of $D017 is cleared in cycle 15, when the sprite is in the first of its
 * two lines: the counter gets a mixture, and the sprite may go on for much longer */
static void crunch(int m)
{ VP;
	int n; m &= V.dma & ~V.expf;
	for (n = 0; m >> n; n++) if (m >> n & 1) {
		int a = V.mcbase[n], b = V.mc[n]; b = (0x2a & a & b) | (0x15 & (a | b)); V.mc[n] = b; V.expf |= 1 << n;
		if (b == 63) V.ends |= 1 << n; else V.ends &= ~(1 << n);
	}
}
static void setreg(int r, int v, int cyc)
{ VP;
	if (r == BANK) { V.lbank = v << 14; V.dirty = 1; return; }
	if (r < 0x11) { if (r < 16 && r & 1) { V.ylin[R[r]] &= ~(1 << (r >> 1)); V.ylin[v] |= 1 << (r >> 1); } else V.sprok = 0; }
	else if (r == 0x17) { if (cyc == 15) crunch(~v & 255); V.expf |= ~v & R[0x17]; }
	else if ((r >= 0x1b && r <= 0x1d) || r >= 0x25) V.sprok = 0;
	else V.dirty = 1;
	R[r] = v;
}
/* the writes of the log done before cycle c have effect in it */
static void apply(int c)
{ VP;
	while (V.done < V.nlog && V.log[V.done].cyc < c) { setreg(V.log[V.done].reg, V.log[V.done].val, V.log[V.done].cyc); V.done++; }
}

/*---------------------------------------------------------------- sprites */
/* They go on a line of 48 cells, that starts 32 pixels before the window */
void vic_sprsetup(void)
{ VP;
	int n, lo = 48, hi = 0;
	V.sprok = 1; V.sprset = V.disp; V.sprwide = R[0x1d]; V.sprmc = R[0x1c]; V.sprvis = V.sprvis2 = 0;
	for (n = 0; n < 8; n++) if (V.disp >> n & 1) {
		struct vspr *s = (struct vspr *)V.desc[n], *q = (struct vspr *)V.desc[n + 8]; int x = (R[n * 2] | (R[0x10] >> n & 1) << 8) + 8, mc = R[0x1c] >> n & 1, w = R[0x1d] >> n & 1 ? 7 : 4;
		if (x >= 384) continue;
		V.sprvis |= 1 << n; if (x + 24 < 384) V.sprvis2 |= 1 << n;
		s->line = lbuf; s->fg = fg; s->spm = spm; s->data = V.sdat[n]; s->tab = stab[mc ? 256 : 0]; s->x = x;
		s->c1 = rep[R[0x25] & 15]; s->c2 = rep[R[0x27 + n] & 15]; s->c3 = mc ? rep[R[0x26] & 15] : s->c2; s->pri = R[0x1b] >> n & 1 ? ~0U : 0;
		*q = *s; q->x = x + 24;
		x >>= 3; if (x < lo) lo = x; if (x + w > hi) hi = x + w;
	}
	V.sprlo = lo; V.sprhi = hi;
}
/* The set m touches others, with a higher number: which? */
static void touch(int n, u32 *m)
{ VP;
	int k, x = (R[n * 2] | (R[0x10] >> n & 1) << 8) + 8, sh = (x & 7) * 4, t; const u32 (*tb)[4] = (const u32 (*)[4])&stab[R[0x1c] >> n & 1 ? 256 : 0]; const u8 *d = V.sdat[n];
	for (k = 0; k < 7; k++) m[k] = 0;
	for (k = 0; k < 6; k++) { u32 q;
		if (R[0x1d] >> n & 1) { t = (R[0x1c] >> n & 1 ? xmc : xhi)[d[k >> 1]]; q = tb[k & 1 ? t & 255 : t >> 8][3]; } else if (k > 2) break; else q = tb[d[k]][3];
		m[k] |= q >> sh; if (sh) m[k + 1] |= q << (32 - sh); }
}
void vic_touch(int m)
{ VP;
	int n, j, k, ss = 0; u32 a[7], b[7];
	for (n = 0; n < 8; n++) if (m >> n & 1) {
		int x = ((R[n * 2] | (R[0x10] >> n & 1) << 8) + 8) >> 3, ok = 0;
		for (j = n + 1; j < 8; j++) if (V.disp >> j & 1) {
			int y, z = 1 << n | 1 << j; if (((ss | V.coll_ss) & z) == z) continue;        /* known */
			y = ((R[j * 2] | (R[0x10] >> j & 1) << 8) + 8) >> 3; if (x - y > 6 || y - x > 6 || y >= 48) continue;
			if (!ok) { touch(n, a); ok = 1; } touch(j, b);
			for (k = 0; k < 7; k++) { int l = x + k - y; if (l >= 0 && l < 7 && (a[k] & b[l])) { ss |= z; break; } }
		}
	}
	if (ss) { if (!V.coll_ss) raise_(4, V.t0 + 56); V.coll_ss |= ss; }
}
void vic_hit(int sb) { VP; if (!V.coll_sb) raise_(2, V.t0 + 56); V.coll_sb |= sb; }
static void sprites(void) { VP; if (V.disp) v_sprites(); }

static void fetch(int n)
{ VP;
	if (V.dma >> n & 1) {
		const u8 *p = vptr(vmem((R[0x18] & 0xf0) << 6 | 0x3f8 | n) << 6); int i;
		for (i = 0; i < 3; i++) { V.sdat[n][i] = p[V.mc[n]]; V.mc[n] = (V.mc[n] + 1) & 63; }
	}
}
static void sprites16(void) { VP; int n; for (n = 0; n < 8; n++) if (V.expf >> n & 1) { V.mcbase[n] = V.mc[n]; if (V.mcbase[n] == 63) V.dma &= ~(1 << n); } }
static void sprites55(void)
{ VP;
	int n, e = R[0x15] & ~V.dma & V.ylin[V.raster & 255];
	if (e) for (n = 0; n < 8; n++) if (e >> n & 1) { V.dma |= 1 << n; V.mcbase[n] = 0; V.expf |= 1 << n; }
}
static void sprites58(void)
{ VP;
	int n, y = V.raster & 255; V.disp &= V.dma; V.ends = 0;
	for (n = 0; V.dma >> n; n++) if (V.dma >> n & 1) { if ((V.mc[n] = V.mcbase[n]) == 60) V.ends |= 1 << n; if (R[n * 2 + 1] == y) V.disp |= 1 << n; }
}
static void vertical(void) { VP; int tall = R[0x11] & 8; if (V.raster == (tall ? 251 : 247)) V.vborder = 1; else if (V.raster == (tall ? 51 : 55) && (R[0x11] & 0x10)) V.vborder = 0; }
static void rows(void)          /* cycle 58 */
{ VP;
	if (V.rc == 7) { V.vcbase = V.vc; if (!V.bad) V.display = 0; }
	if (V.display) V.rc = (V.rc + 1) & 7;
}

/* a part of the border in lbuf: pixels a to b, with the colour of each cycle */
static void hborder(int a, int b, int col) { for (; a < b && a & 7; a++) lbuf[a >> 3] = (lbuf[a >> 3] & ~(0xf0000000U >> 4 * (a & 7))) | (rep[col] & (0xf0000000U >> 4 * (a & 7))); for (; a + 8 <= b; a += 8) lbuf[a >> 3] = rep[col]; for (; a < b; a++) lbuf[a >> 3] = (lbuf[a >> 3] & ~(0xf0000000U >> 4 * (a & 7))) | (rep[col] & (0xf0000000U >> 4 * (a & 7))); }

/*---------------------------------------------------------------- one cycle */
/* Sprites 3-7 are read in cycles 1-10 of the next line, but the program can not do anything in between */
static void next37(void) { VP; int i; if (V.dma >> 3) for (i = 3; i < 8; i++) if (V.dma >> i & 1) fetch(i); }
/* What touches what takes time, and few programs ask for it: without them, only one frame in
 * sixteen looks, because the chip keeps it until somebody reads it. Somebody does: always, for
 * some seconds, or for ever if it is not only once or twice, as many do at the start */
static void collided(int n) { C.collw = 1; collt = 1000; if (collreads < 20) collreads += n; }
static void cycle1(void)
{ VP;
	if (V.raster == LINES - 1) { V.raster = 0; V.vcbase = 0; V.den = 0; V.frames++; if (V.r[0x1a] & 6) collided(0); else if (collt && collreads < 20) collt--; C.collw = collt || !(V.frames & 15); if (D15.awake) drive_sync(C.clk); if (C.disk.autorun && D15.always) disk_autorun(); V.linesig[V.frames * 5 % LINES] = 0; if (V.lutcool && !--V.lutcool) V.dirty = 1; V.lutn = 0; C.evok = C.c1.nxtok = C.c2.nxtok = 0; /* no CIA goes for too long without being done */ } else V.raster++;
	if (V.raster) rastercheck(V.t);
	V.t0 = V.t; V.t++; V.cyc = 2; V.mok = 0;
}
static void cycle(void)
{ VP;
	static int endx; int c = V.cyc, n, z = C.ntsc;        /* z: an NTSC chip does the sprites a cycle later */ static u8 px[48 * 8 + 16], fp[48 * 8 + 16], sd[8][4], sr[64];
	if (c == 1) { cycle1(); return; }
	apply(c);
	if (c == 2) { if (!V.raster) rastercheck(V.t); memset(fp, 0, sizeof fp); }
	if (V.raster == 0x30 && (R[0x11] & 0x10)) V.den = 1;
	V.bad = isbadline();
	if (V.bad) V.display = 1;
	if (V.bad && c >= 12 && c <= 54) { if (V.bafrom == 99) V.bafrom = c; } else V.bafrom = 99;
	if (c == 14) { V.vc = V.vcbase; V.vmli = 0; if (V.bad) V.rc = 0; }
	/* graphics: read in cycles 16-55, on the screen from x = 24 (cycle 17) on */
	if (c >= 16 && c <= 55) {
		int mode = (R[0x11] >> 4 & 6) | (R[0x16] >> 4 & 1), xs = R[0x16] & 7, g, ch = 0, k = 0, a = 0x3fff, i, base = (c - 16) * 8 + 32, mc; u8 bg = R[0x21] & 15;
		if (V.display) { ch = V.cbuf[V.vmli]; k = V.kbuf[V.vmli]; a = mode & 2 ? (R[0x18] & 8) << 10 | V.vc << 3 | V.rc : (R[0x18] & 14) << 10 | ch << 3 | V.rc; }
		if (mode & 4) a &= 0x39ff;
		g = vmem(a); mc = (mode & 1) && ((mode & 2) || (k & 8));
		for (i = c == 16 ? base : endx; i < base + xs; i++) { px[i] = bg; fp[i] = 0; }  /* nothing left to show */
		endx = base + xs + 8;
		for (i = 0; i < 8; i++) {
			int p = mc ? (g >> (6 - (i & ~1))) & 3 : (g >> (7 - i)) & 1, col;
			switch (mode) {
			case 0: col = p ? k : bg; break;
			case 1: col = mc ? (p == 0 ? bg : p == 1 ? R[0x22] : p == 2 ? R[0x23] : k & 7) : p ? k : bg; break;
			case 2: col = p ? ch >> 4 : ch; break;
			case 3: col = p == 0 ? bg : p == 1 ? ch >> 4 : p == 2 ? ch : k; break;
			case 4: col = p ? k : R[0x21 + (ch >> 6)]; break;
			default: col = 0;
			}
			px[base + i + xs] = col & 15; fp[base + i + xs] = V.vborder ? 0 : mc ? p >> 1 : p;
		}
		if (V.display) V.vc = (V.vc + 1) & 1023;
		V.vmli++;
	} else if (c >= 13 && c <= 60) { int i, a = c < 16 ? (c - 13) * 8 : (c - 16) * 8 + 32, b = c < 16 ? a + 8 : a + 8; if (c == 56) a += R[0x16] & 7; if (c == 15) b += 8; for (i = a; i < b && i < 384; i++) { px[i] = R[0x21] & 15; fp[i] = 0; } }
	/* matrix: read in the second half of cycles 15-54, for the graphics of the next one */
	if (V.bad && c >= 15 && c <= 54 && V.vmli < 40) {
		int i = V.vmli; V.latch = V.flatch = 1; V.rowsig = C.clk * 0x9e3779b1U;
		if (c - V.bafrom < 3) { V.cbuf[i] = 0xff; V.kbuf[i] = C.ram[C.cpu.pc] & 15; }
		else { V.cbuf[i] = vmem((R[0x18] & 0xf0) << 6 | V.vc); V.kbuf[i] = C.colram[V.vc]; }
	}
	/* The border opens at x = 24 or 31 and closes at 344 or 335: x = 24 is the first pixel of cycle 17 */
	{ int wide = R[0x16] & 8, was = V.mborder, at = 0, x = (c - 13) * 8, i, k = R[0x20] & 15;
	  if (c == LCYC || c == 17) vertical();
	  if (c == 17) { if (!V.vborder) V.mborder = 0; at = wide ? 0 : 7; }
	  else if (c == (wide ? 57 : 55)) { V.mborder = 1; at = wide ? 0 : 7; }
	  if (x >= 0 && x < 384) for (i = 0; i < 8; i++) V.bpx[x + i] = (i < at ? was : V.mborder) || V.vborder ? k : 255; }
	if (c == 16) sprites16();
	if (c == 55 + z || c == 56 + z) sprites55();
	if (c == 56) V.expf ^= R[0x17] & V.dma;
	if (c == 58) rows();
	if (c == 58 + z) sprites58();
	if (c == 61) {          /* everything on this line is known; what is written from cycle 57 on does not count for the sprites */
		int i; for (n = 0; n < 48; n++) { u32 a = 0, f = 0; for (i = 0; i < 8; i++) { a = a << 4 | px[n * 8 + i]; f = f << 4 | (fp[n * 8 + i] ? 15 : 0); } lbuf[n] = a; fg[n] = f; }
		{ u8 d = V.disp; u8 nx[8][4], nr[64]; memcpy(nx, V.sdat, sizeof nx); memcpy(V.sdat, sd, sizeof nx); V.disp = V.disp57; V.xs = 0; V.sprok = 0; memcpy(nr, V.lr, 64); memcpy(V.lr, sr, 0x11); memcpy(V.lr + 0x1b, sr + 0x1b, 3); memcpy(V.lr + 0x25, sr + 0x25, 10); sprites(); memcpy(V.lr, nr, 64); V.sprok = 0; V.dirty = 1; V.disp = d; memcpy(V.sdat, nx, sizeof nx); }
		for (n = 0; n < 384; n++) if (V.bpx[n] != 255) { int s = 4 * (7 - (n & 7)); lbuf[n >> 3] = (lbuf[n >> 3] & ~(15U << s)) | (u32)V.bpx[n] << s; }
		if (V.show) { V.solid[V.raster] = 255; V.linesig[V.raster] = 0; out(); }
	}
	if (c == 57) { V.disp57 = V.disp; memcpy(sd, V.sdat, sizeof sd); memcpy(sr, V.lr, 64); }     /* 0 and 1 are read for the next line before this one is drawn */
	if (c == 58 + z || c == 60 + z || c == 62 + z) fetch((c - 58 - z) >> 1);
	V.t++;
	if (++V.cyc > LCYC) { apply(LCYC + 1); next37(); V.cyc = 1; V.nlog = V.done = 0; V.hard = V.log20 = C.vpre = C.vn17 = C.vn16 = C.vside = C.vop = 0; V.exact = 0; V.dirty = 1; }
}


/* the colours of the background go in a table: it takes time, so not if they change all the time */
void vic_lut(void)
{ VP;
	int key = (R[0x21] & 15) | (R[0x22] & 15) << 4 | (R[0x23] & 15) << 8, i, k; u32 b0 = rep[R[0x21] & 15];
	V.lutmode = 0; if (R[0x11] & 0x60) return;
	for (k = NLUT - 1; k >= 0 && V.lutkey[k] != key; k--);
	if (k < 0) {
		u32 b1 = rep[R[0x22] & 15], b2 = rep[R[0x23] & 15], (*l)[2];
		if (V.lutcool) return;
		if (++V.lutn > 6) { V.lutcool = 60; return; }
		k = V.lutlast = (V.lutlast + 1) % NLUT; l = V.lut + k * 512;
		for (i = 0; i < 256; i++) {     /* hh, ll: the high and low bit of each pair */
			u32 h = tab[i][0], hh = tab[256 + i][0], ll = tab[256 + i][1];
			l[i][0] = b0 & ~h; l[i][1] = h;
			l[256 + i][0] = (b0 & ~(hh | ll)) | (b1 & ll & ~hh) | (b2 & hh & ~ll); l[256 + i][1] = hh & ll;
		}
		V.lutkey[k] = key;
	}
	V.lutmode = (R[0x16] & 0x10 ? 2 : 1) + 2 * k; V.lv.bg = b0; V.lv.scroll = (R[0x16] & 7) * 4; V.lv.cells = V.fcells;
}
void vic_flatch(void) { VP; v_flatch(V.cbuf, V.kbuf, V.fcells, rep, V.lut + (V.lutmode - 1) / 2 * 512, (V.lutmode - 1) & 1); V.flatch = 0; V.fmode = V.lutmode; }

void vic_key(void) { VP; V.regkey = ((R[0x11] & 0x78) | (R[0x16] & 31) << 7 | (R[0x18] & 14) << 12 | V.lbank << 2) * 0x9e3779b1U + ((R[0x21] & 15) | (R[0x22] & 15) << 4 | (R[0x23] & 15) << 8 | (R[0x24] & 15) << 12 | (R[0x20] & 15) << 16) * 0x85ebca77U; V.keybad = 0; }

/* the registers of the graphics are different: get ready */
void vic_setup(void)
{ VP;
	int i; vl.tab = tab[0]; vl.lat = cells; vl.fgm = fg + 4; vl.rep = rep; vl.dst = lbuf; V.bord = vl.bord = rep[R[0x20] & 15]; for (i = 0; i < 4; i++) vl.bg[i] = rep[R[0x21 + i] & 15];
	vl.r11 = R[0x11]; vl.r16 = R[0x16]; v_modes(&vl); V.xs = R[0x16] & 7; V.wide = R[0x16] & 8;
	V.fontbase = vptr((R[0x18] & 14) << 10); V.bmpbase = vptr((R[0x18] & 8) << 10);
	{ const u8 *g = R[0x11] & 0x20 ? V.bmpbase + 1 : V.fontbase; if (g != V.sigbase) { V.sigbase = g; C.sumbad = 1; } }       /* in the middle of a row */
	 V.sprbase = vptr((R[0x18] & 0xf0) << 6 | 0x3f8); V.dirty = 0;
	V.idleptr = vptr(R[0x11] & 0x40 ? 0x39ff : 0x3fff); V.vcmax = (R[0x11] & 0x20) && !(R[0x18] & 8) && !(V.lbank & 0x4000) ? 472 : 960;   /* the bitmap would go into the ROM */
	V.lutmode = -1; V.keybad = 1;   /* they are done when somebody asks for them */
}
void vic_idle(void) { VP; if (!V.idle) { v_latch(zero40, zero40, cells, rep); V.idle = 1; } V.idleval = *V.idleptr; memset(idle8, V.idleval, 8); memset(idle320, V.idleval, 320); }
void vic_latch(void) { VP; v_latch(V.cbuf, V.kbuf, cells, rep); V.latch = V.idle = 0; V.latch = 0; }

/* the bitmap of this line: its second half can be the character ROM */
static const u8 *bitmap(int r18)
{ VP;
	static u8 t[8][320]; static int k; int a = V.vc * 8, i;
	if ((a & 0xfff) > 4096 - 320 && (a > 8192 - 320 || !(r18 & 8 || V.lbank & 0x4000))) {   /* in the middle of this row it goes to the character ROM, or back to 0 */
		u8 *p = t[k = (k + 1) & 7];
		for (i = 0; i < 40; i++) p[i * 8] = *vptr((r18 & 8) << 10 | ((V.vc + i) & 1023) << 3 | V.rc);
		return p;
	}
	return vptr((r18 & 8) << 10 | (a & 0x1000)) + (a & 0xfff) + V.rc;
}

/*---------------------------------------------------------------- one line */
/* for vicfast.asm: what was written before cycle 12, or 16, is there from the beginning */
void vic_pre(void)
{ VP;
	int i, k, b, y = V.raster, in = V.den && y >= 0x30 && y <= 0xf7;
	b = in && !((R[0x11] ^ y) & 7);
	for (i = k = 0; i < V.nlog; i++) {
		int r = V.log[i].reg, v = V.log[i].val, c = V.log[i].cyc;
		if (c > 11 && !(c < 16 && (r >= 0x16 && r <= 0x18 || r == BANK || (r == 0x11 && c < 14)))) { V.log[k++] = V.log[i]; continue; }      /* the first letter is drawn in cycle 16 */
		if (r == 0x11) { if (in && !((v ^ y) & 7)) b = 1; if (!((v ^ R[0x11]) & 0x78)) { R[0x11] = v; continue; } }
		setreg(r, v, c);
	}
	if (b) V.display = 1;           /* a bad line, even if it is only for a while, shows characters */
	V.nlog = k; C.vpre = 0;
}
/* the graphics from the middle of a line on, with the bank and the $D018 of then; an idle line shows the same byte all along */
static int newptrs(int np, int m18)
{ VP;
	static u8 a[8][8], b[8][320]; int v;
	if (V.display) { ptrs[np] = vptr((m18 & 14) << 10) + V.rc; ptrs[np + 1] = bitmap(m18); return np + 2; }
	v = *vptr(R[0x11] & 0x40 ? 0x39ff : 0x3fff); np >>= 1; memset(a[np], v, 8); memset(b[np], v, 320); np *= 2;
	ptrs[np] = a[np >> 1]; ptrs[np + 1] = b[np >> 1]; return np + 2;
}
/* The border at the sides, if it was open or $D016 is written. What it does in
 * the window: the first or the last 7 or 9 pixels. The sides are not seen. And
 * what is written when the window is over, for the next line; and other letters
 * from the middle of the line on */
void vic_sides(void)
{ VP;
	int i, k = 0, v = R[0x16], wl = v & 8, w55 = wl, w57 = wl, nogfx = !V.show && !(V.disp && C.collw), m18 = R[0x18], np = 0; u32 keep = V.lbank;
	C.vlate = 0; V.vc = V.vcbase;
	if (C.vn16) {
		for (i = 0; i < V.nlog; i++) {
			int c = V.log[i].cyc, w = V.log[i].val, r = V.log[i].reg;
			if (r == 0x11) {
				C.vlate |= 2; C.vl11 = w; if (c < 58) { C.vlate |= 8; C.vb11 = w; }
				else if (c < LCYC && V.den && V.raster >= 0x30 && V.raster <= 0xf7 && !((w ^ V.raster) & 7)) C.vlate |= 32;      /* a bad line after all: the next one shows characters */
			}
			else if (r == 0x18 || r == BANK) {
				int o = m18;
				if (r == 0x18) { C.vlate |= 4; C.vl18 = m18 = w; } else { C.vlate |= 16; C.vlb = w; V.lbank = w << 14; }
				if (!nogfx && c < 55 && (r == BANK || (V.display && (w ^ o) & 14)) && np < 16) { V.log[k].cyc = c; V.log[k++].reg = 0x12; np = newptrs(np, m18); }
			}
			else if (r == 0x16) {
				if (c < 17) wl = w & 8; if (c < 55) w55 = w & 8; if (c < 57) w57 = w & 8;
				if (nogfx || c > 54 || !((v ^ w) & 0x17)) { C.vlate |= 1; C.vl16 = w; } else { V.log[k++] = V.log[i]; C.vlate &= ~1; }
				v = w;
			}
			else V.log[k++] = V.log[i];
		}
		V.nlog = k; C.vn16 = 0; vl.ptrs = ptrs; V.lbank = keep;
	}
	C.vside = 1 | (V.mborder && !wl ? 2 : 0) | (w55 ? 0 : 4); C.vmb = !w55 || w57;
}
/* 1: the display begins now, with the line done */
int vic_late(void)
{ VP;
	int f = C.vlate, n = 0; C.vside = 0; C.vlate = f & 32; V.mborder = C.vmb;
	if (f & 1 && R[0x16] != C.vl16) { R[0x16] = C.vl16; V.dirty = 1; }
	if (f & 8) { int y = V.raster; V.bad = V.den && y >= 0x30 && y <= 0xf7 && !((C.vb11 ^ y) & 7); if (V.bad && !V.display) V.display = n = 1; }
	if (f & 2) { if ((R[0x11] ^ C.vl11) & 0x78) V.dirty = 1; R[0x11] = C.vl11; }
	if (f & 16) { V.lbank = C.vlb << 14; V.dirty = 1; }
	if (f & 4) R[0x18] = C.vl18;
	if (f & 20) { V.dirty = 1; V.sprbase = vptr((R[0x18] & 0xf0) << 6 | 0x3f8); }
	return n;
}
void vic_edges(void)
{ VP;
	u32 c = V.bord;
	if (C.vside & 2) lbuf[4] = (lbuf[4] & 15) | (c & ~15U);
	if (C.vside & 4) { lbuf[42] = (lbuf[42] & ~15U) | (c & 15); lbuf[43] = c; }
}
/* the writes to $D017 in cycles 16 to 54 only count at the end of the line */
void vic_take17(void)
{ VP;
	int i, k = 0, p = R[0x17], m = 0;
	for (i = 0; i < V.nlog; i++) if (V.log[i].reg == 0x17) { m |= ~V.log[i].val & p; p = V.log[i].val; } else V.log[k++] = V.log[i];
	V.nlog = k; C.vm17 = m; C.vv17 = p;
}
/* What is left of the line after cycle 1. 0: it has to be done with cycle() */
int vic_fastline(void)
{ VP;
	int i, n = 0, vis, wide, wleft, drawn = 0, from = 12, scr, left, right; u32 c, sbank;
	if (V.exact || V.always || (V.nlog > V.done && V.log[V.nlog - 1].cyc > 200)) return 0;
	if (V.raster == 0x30 && !V.den) {       /* it is enough with one cycle */
		if (V.nlog) apply(2);
		if (R[0x11] & 0x10) V.den = 1;
	}
	if (V.nlog && V.log[V.done].cyc <= 14 && V.den && V.raster >= 0x30 && V.raster <= 0xf7) {        /* a bad line, even if it is only for a while, shows characters */
		int b; apply(2); b = isbadline();
		for (i = V.done; !b && i < V.nlog && V.log[i].cyc < 12; i++) if (V.log[i].reg == 0x11 && !((V.log[i].val ^ V.raster) & 7)) b = 1;
		if (b) V.display = 1;
	}
	if (V.nlog) { apply(12); if (V.done) V.dirty = 1; }
	for (i = V.done; i < V.nlog && V.log[i].cyc < 16; i++) if (V.log[i].reg == 0x17) { setreg(0x17, V.log[i].val, V.log[i].cyc); V.log[i].reg = 0x1e; }    /* before sprites16() */
	if (!V.raster) rastercheck(V.t0 + 1);
	if (V.raster == 0x30 && !V.den) for (i = 0; i < V.nlog && V.log[i].cyc <= 15; i++) if (V.log[i].reg == 0x11 && (V.log[i].val & 0x10)) V.den = 1;
	V.bad = isbadline(); scr = R[0x18]; sbank = V.lbank; if (V.bad) V.display = 1;
	for (i = V.done; i < V.nlog && (V.log[i].cyc <= 15 || (V.log[i].cyc < 54 && !V.bad && V.display)); i++) {       /* before it reads the screen, or while it does */
		int q = V.log[i].reg, w = V.log[i].val;
		if (q == 0x11 && !V.bad && V.den && V.raster >= 0x30 && V.raster <= 0xf7 && (V.raster & 7) == (w & 7)) { V.bad = 1; V.display = 1; from = V.log[i].cyc + 1; }
		else if (q == 0x11 && V.bad && ((V.raster ^ w) & 7)) { V.bad = 0; if (V.log[i].cyc == 14) V.rc = 0; }    /* it stops being one before it reads anything */
		else if (q == 0x18 && (V.log[i].cyc < 15 || !V.bad)) scr = w; else if (q == BANK && (V.log[i].cyc < 15 || !V.bad)) sbank = w << 14;
	}
	V.vc = V.vcbase;
	if (V.bad) {
		V.display = 1; if (from <= 14) V.rc = 0;
		if (!V.mok || from > 12) {
			u32 keep = V.lbank; const u8 *p; V.lbank = sbank; p = vptr((scr & 0xf0) << 6 | V.vcbase); V.lbank = keep;
			i = from < 16 ? 0 : from - 15;  /* it may begin in the middle: before that, the letters are the old ones */
			memcpy(V.cbuf + i, p + i, 40 - i); memcpy(V.kbuf + i, C.colram + V.vcbase + i, 40 - i);
			if (V.vcbase > 984) for (; i < 40; i++) if (V.vcbase + i > 1023) { V.cbuf[i] = p[i - 1024]; V.kbuf[i] = C.colram[V.vcbase + i - 1024]; }
			for (i = from < 15 ? 0 : from - 15; i < from + 3 - 15 && i < 40; i++) { V.cbuf[i] = 0xff; V.kbuf[i] = (C.vop ? C.vop : C.ram[C.cpu.pc]) & 15; }   /* it begins late: three cycles without the bus */
		}
		V.latch = V.flatch = C.sumbad = 1;
	}
	if (V.dma) sprites16();
	/* v_line() draws the 48 cells of cycles 13 to 60; it counts one less */
	if (V.vborder) {        /* only the bottom and top: it may open in cycle 17 */
		int e = V.done; while (e < V.nlog && V.log[e].cyc < 17) { if (V.log[e].reg == 0x11) R[0x11] = V.log[e].val; e++; }
		vertical();
	} else vertical();
	vis = !V.vborder; wide = wleft = R[0x16] & 8; left = !V.mborder; if (vis) V.mborder = 0;
	if (V.nlog) {   /* the border closes in cycle 55 with 38 columns, in 57 with 40 */
		int w55 = wide, w57 = wide;     /* and opens in 17 with 40, 7 pixels later with 38 */
		for (i = V.done; i < V.nlog; i++) if (V.log[i].reg == 0x16) { if (V.log[i].cyc < 17) wleft = V.log[i].val & 8; if (V.log[i].cyc < 55) w55 = V.log[i].val & 8; if (V.log[i].cyc < 57) w57 = V.log[i].val & 8; }
		if (!w55 || w57) V.mborder = 1;
		wide = w55;
	} else V.mborder = 1;
	right = !V.mborder; left &= vis; right &= vis;
	if (!vis && V.done == V.nlog && !V.disp) {      /* nothing but border: maybe it is there already */
		int col = V.r[0x20] & 15;
		if (V.show && V.solid[V.raster] != col) { V.solid[V.raster] = col; V.linesig[V.raster] = 0; for (i = 0; i < 48; i++) lbuf[i] = rep[col]; out(); }
		drawn = 1;
	} else if (V.show || (V.disp && C.collw)) {        /* the sprites of a frame that is not shown, only if somebody asks for the collisions */
		if (V.show) { V.solid[V.raster] = 255; V.linesig[V.raster] = 0; }
		if (V.dirty) vic_setup();
		if (vis) {
			if (V.display) {
				if (V.latch || V.idle) { v_latch(V.cbuf, V.kbuf, cells, rep); V.latch = V.idle = 0; V.latch = 0; }
				vl.font = vptr((R[0x18] & 14) << 10) + V.rc; vl.bmp = bitmap(R[0x18]);
			} else {
				V.idleptr = vptr(R[0x11] & 0x40 ? 0x39ff : 0x3fff); vic_idle();
				vl.font = idle8; vl.bmp = idle320;
			}
			if (V.done < V.nlog) {
				int m18 = R[0x18], np = 0; u32 keep = V.lbank;
				for (i = V.done; i < V.nlog; i++) {
					int r = V.log[i].reg, w = V.log[i].val;
					if (r == 0x18 || r == BANK) {
						if (r == 0x18) m18 = w; else V.lbank = w << 14;
						if ((!V.display && r == 0x18) || np > 14 || V.log[i].cyc > 55) continue;
						np = newptrs(np, m18); r = 0x12;
					} else if (!(r == 0x11 || r == 0x16 || (r >= 0x20 && r <= 0x24))) continue;
					wl[n].cyc = V.log[i].cyc + (r != 0x20); wl[n].reg = r; wl[n].val = w; n++;
				}
				V.lbank = keep; vl.ptrs = ptrs;
			}
			vl.log = wl; vl.logend = wl + n; v_line(&vl);
			if (!wide || !wleft) {
				if (n) { apply(18); if (!left && !wleft) hborder(32, 39, R[0x20] & 15); if (!wide) { apply(56); hborder(343, 344, R[0x20] & 15); apply(57); hborder(344, 352, R[0x20] & 15); } }
				else { c = rep[R[0x20] & 15]; if (!left && !wleft) lbuf[4] = (lbuf[4] & 15) | (c & ~15U); if (!wide) { lbuf[42] = (lbuf[42] & ~15U) | (c & 15); lbuf[43] = c; } }
			}
			if (left) for (i = 0; i < 4; i++) lbuf[i] = rep[R[0x21] & 15];
			if (right) for (i = 44; i < 48; i++) lbuf[i] = rep[V.r[0x21] & 15];
			if (left | right) for (i = 0; i < 4; i++) fg[i] = fg[44 + i] = 0;
		} else {                /* all border */
			int from = 0, col = R[0x20] & 15;
			for (i = V.done; i < V.nlog; i++) { int r = V.log[i].reg, k = V.log[i].cyc - 12; if (r == 0x11 || r == 0x16 || (r >= 0x21 && r <= 0x24)) V.dirty = 1; if (r == 0x20) { V.dirty = 1; if (k > from) { if (k > 48) k = 48; hborder(from * 8, k * 8, col); from = k; } col = V.log[i].val & 15; } }
			hborder(from * 8, 384, col);
			if (V.disp) memset(fg, 0, 48 * 4);
		}
	} else for (i = V.done; i < V.nlog; i++) V.dirty = 1;
	if (V.display) V.vc = (V.vc + 40) & 1023;
	if (V.nlog) apply(55);
	if (C.ntsc) { if (V.nlog) apply(56); sprites55(); V.expf ^= R[0x17] & V.dma; if (V.nlog) { apply(57); sprites55(); } }
	else { sprites55(); if (V.nlog) { apply(56); sprites55(); } V.expf ^= R[0x17] & V.dma; }
	if (V.disp && (V.show || C.collw)) {
		static u32 keep[48];
		if (V.nlog) apply(57);
		V.xs = R[0x16] & 7;
		if (V.vborder) { memcpy(keep, lbuf, sizeof keep); sprites(); memcpy(lbuf, keep, sizeof keep); }
		else {
			for (i = 0; i < 5; i++) keep[i] = lbuf[i]; for (i = 42; i < 48; i++) keep[i] = lbuf[i];
			sprites();
			if (!left) for (i = 0; i < 4; i++) lbuf[i] = keep[i]; if (!right) for (i = 44; i < 48; i++) lbuf[i] = keep[i];
			if (!wleft && !left) lbuf[4] = (lbuf[4] & 15) | (keep[4] & ~15U);
			if (!wide && !right) { lbuf[42] = (lbuf[42] & ~15U) | (keep[42] & 15); lbuf[43] = keep[43]; }
		}
	}
	if (V.show && !drawn) out();
	if (V.nlog) { apply(58); V.bad = isbadline(); if (V.bad) V.display = 1; if (C.ntsc) apply(59); }
	if (V.dma | V.disp) sprites58(); else V.ends = 0;
	rows();
	if (V.dma & 7) { fetch(0); if (V.nlog) apply(60 + C.ntsc); fetch(1); if (V.nlog) apply(62 + C.ntsc); fetch(2); }
	if (V.raster == 0x30 && !V.den) for (i = 0; i < V.nlog; i++) if (V.log[i].reg == 0x11 && (V.log[i].val & 0x10)) V.den = 1;
	if (V.den && V.raster >= 0x30 && V.raster <= 0xf7) for (i = V.done; i < V.nlog; i++) if (V.log[i].reg == 0x11 && V.log[i].cyc < LCYC && !((V.log[i].val ^ V.raster) & 7)) V.display = 1;
	if (V.nlog) { apply(LCYC + 1); V.nlog = V.done = 0; V.hard = V.log20 = C.vpre = C.vn17 = C.vn16 = C.vside = C.vop = 0; }
	vertical(); next37(); V.bafrom = 99; V.t = V.t0 + LCYC; V.cyc = 1;
	return 1;
}

/* The VIC stops the program from s to e. What it reads in that time has to be
 * read now: the opcode that waits may write there when it goes on */
void vic_halt_c(u32 s, u32 e)
{ VP;
	int i, x = e - V.t0;
	if (V.cyc == 1 || (s32)(s - V.t0) >= 74 || x < 12) return;
	if (V.cyc == 2 && !V.exact && !V.always) {
		if (x <= 54) {          /* only the characters of a bad line */
			if (!C.vop) C.vop = 128 | (C.ram[C.cpu.pc] & 15);
			u32 keep = V.lbank;
			if (V.vcbase > 960 || !isbadline() || (V.r[0x11] ^ R[0x11]) & 7) return;
			(void)i; V.lbank = V.bank << 14; memcpy(V.cbuf, vptr((V.r[0x18] & 0xf0) << 6 | V.vcbase), 40); memcpy(V.kbuf, C.colram + V.vcbase, 40);
			V.lbank = keep; V.mok = 1; return;
		}
		if (V.raster || V.zero) { V.zero = 0; if (vic_fastline()) return; }         /* sprites: all the line */
		V.exact = 1;
	}
	if ((s32)(s - V.t0) < 54 && ((V.r[0x11] ^ V.raster) & 7)) return;    /* it was a bad line, but not any more: nothing stops */
	V.exact = 1; while (V.cyc != 1 && (s32)(e - V.t) > 0) cycle();
	if (V.cyc == 1) V.slow++;
}

void vic_sync_c(u32 t)
{ VP;
	while ((s32)(t - V.t) > 0) {
		if (V.cyc == 1) { cycle1(); continue; }
		if (V.cyc > 2 || V.exact) { if (!V.exact) V.exact = 1; if ((s32)(t - V.t0) < LCYC) return; do cycle(); while (V.cyc != 1); V.slow++; continue; }
		if ((s32)(t - V.t0) < LCYC) { if (!V.raster && !V.zero && (s32)(t - V.t0) > 1) { V.zero = 1; rastercheck(V.t0 + 1); } return; }
		V.zero = 0;
		if (!vic_fastline()) V.exact = 1;
	}
}
/* now, up to a cycle in the middle of a line */
static void now(u32 t) { VP; vic_sync(t); if ((s32)(t - V.t) > 0) { V.exact = 1; while ((s32)(t - V.t) > 0) cycle(); } }

/* when the raster interrupt comes if nothing changes */
u32 vic_nextirq(void)
{ VP;
	int l = cmpline(), d; u32 start = V.t - (V.cyc - 1);
	if (!(V.r[0x1a] & 1) || (V.irq & 0x80) || l >= LINES) return V.t + NEVER;
	d = l - V.raster; if (d <= 0) d += LINES;
	if (V.cyc == 1) d--;
	if (V.cyc == 1 && V.raster == LINES - 1 && l == 0) d = 0;
	if (V.cyc == 2 && !V.raster && !l && !V.rasterhit) d = 0;       /* line 0 looks a cycle later than the others, and that has not come yet (Microprose Soccer) */
	return start + d * LCYC + (l == 0);
}

int vic_read(int r, u32 t)
{ VP;
	int v; r &= 63; vic_sync(t + 1);
	switch (r) {
	case 0x11: return (V.r[0x11] & 0x7f) | (V.raster & 0x100) >> 1;
	case 0x12: return V.raster & 255;
	case 0x13: case 0x14: return 0;
	case 0x16: return V.r[r] | 0xc0; case 0x18: return V.r[r] | 1;
	case 0x19: if (V.disp && (V.r[0x1a] & 6) && t + 1 - V.t0 >= 57) now(t + 1); return V.irq | 0x70;
	case 0x1a: return V.r[r] | 0xf0;
	case 0x1e: if (V.disp && t + 1 - V.t0 >= 61) now(t + 1); v = V.coll_ss; V.coll_ss = 0; collided(1); return v;
	case 0x1f: if (V.disp && t + 1 - V.t0 >= 61) now(t + 1); v = V.coll_sb; V.coll_sb = 0; collided(1); return v;
	}
	return r < 0x20 ? V.r[r] : r < 0x2f ? V.r[r] | 0xf0 : 0xff;
}

static void logwrite(int r, int v, u32 t)
{ VP;
	vic_sync(t + 1);
	if (V.cyc == 1) {       /* the line is done, but for the last cycles: it is for the next one */
		setreg(r, v, 0); return;
	}
	if (V.nlog == 64) { apply(V.log[63].cyc + 1); V.nlog = V.done = 0; V.dirty = 1; V.exact = 1; }
	if (r == 0x20) V.log20 = 1; V.log[V.nlog].cyc = t - V.t0 + 1; V.log[V.nlog].reg = r; V.log[V.nlog++].val = v;
}
/* the memory of the characters or of the screen is another from cycle x on: only a problem if the VIC is reading the screen */
static void pointers(int x)
{ VP;
	int y = V.raster;
	if (V.cyc == 1 || y < 0x30 || y > 0xfb) return;
	if (V.den && y <= 0xf7 && (y & 7) == (V.r[0x11] & 7) && x > 13 && x < 55) V.exact = 1;
}
void vic_bank(int bank, u32 t)
{ VP;
	int x, nobad;
	if (bank == V.bank) return;
	logwrite(BANK, bank, t); x = t - V.t0 + 1;
	nobad = !V.den || (V.r[0x11] ^ V.raster) & 7;
	if (x > 0 && V.cyc == 2 && x < 16 && (x < 12 || nobad)) C.vpre = 1;
	else if (V.cyc == 2 && x > 15 && x <= LCYC && V.shadow && (x > 54 ? x < 58 || !((V.dma | (V.ylin[V.raster & 255] & V.r[0x15])) & 7) : nobad)) C.vn16++;
	else V.hard = 1;
	if (x < 58) pointers(x);
	V.bank = bank;
}

void vic_write(int r, int v, u32 t)
{ VP;
	int d, x; r &= 63;
	if (r == 0x19) { vic_sync(t + 1); V.irq &= ~(v & 15); if (!(V.irq & V.r[0x1a] & 15)) V.irq &= 15; c64_resched(); return; }
	if (r == 0x1a) { vic_sync(t + 1); V.r[r] = v; if (v & 6) collided(0); if (V.irq & v & 15) { if (!(V.irq & 0x80)) { V.irq |= 0x80; V.irq_t = t + 1; } } else V.irq &= 15; c64_resched(); return; }
	if (r == 0x12) { if (v == V.r[r]) return; vic_sync(t + 1); V.r[r] = v; rastercheck(t + 1); c64_resched(); return; }
	if (r >= 0x2f || r == 0x13 || r == 0x14 || r == 0x1e || r == 0x1f || (d = v ^ V.r[r]) == 0) return;
	if (r == 0x11 && !(d & 0xf8) && !C.testing) vic_sync(t + 1);
	if (r == 0x11 && !(d & 0xf8) && V.cyc == 2 && !V.exact && !V.always && !C.testing) {     /* the scroll, in the middle of a line, and neither this one nor the next one is a bad line before or after: it does nothing now */
		int y = V.raster, o = v ^ d, i = 0; x = t - V.t0 + 1;
		if (x > 1 && x < 55 && y && y < LINES - 1 && !((y ^ o) & 7) + !((y ^ v) & 7) + !((y + 1 ^ o) & 7) + !((y + 1 ^ v) & 7) == 0) {
			while (i < V.nlog && V.log[i].reg != 0x11) i++;
			if (i == V.nlog) { V.r[0x11] = R[0x11] = v; return; }
		}
	}
	/* The sprites of this line are drawn when the end of the line comes: what is written
	 * there is for the next one. Y is compared until cycle 58 */
	if (V.cyc == 2 && t + 1 - V.t0 >= 54 && t + 1 - V.t0 <= LCYC && (r <= 0x10 || (r >= 0x1b && r <= 0x1d) || r >= 0x25) && V.raster && !V.exact && !V.always && !C.testing && !V.hard
		&& !(r < 16 && r & 1 && t + 1 - V.t0 < 59 + C.ntsc && (v == (V.raster & 255) || V.r[r] == (V.raster & 255)))) vic_early();
	logwrite(r, v, t); if (r < 16 && r & 1) { V.ysel[V.r[r]] &= ~(1 << (r >> 1)); V.ysel[v] |= 1 << (r >> 1); } V.r[r] = v; x = t - V.t0 + 1;
	if (V.nlog && (r == 0x11 || (r >= 0x16 && r <= 0x18) || r < 0x20 && x >= 54 || r >= 0x25 && x >= 54)) {
		if (x > 0 && V.cyc == 2 && x < 16 && (x < 12 || r == 0x16 || r == 0x17 || ((V.r[0x11] ^ V.raster) & 7 && (r == 0x18 || (r == 0x11 && x < 14))))) C.vpre = 1; else if (r == 0x17 && x > 15 && x < 55) C.vn17++; else if (x > 15 && x <= LCYC && V.shadow && V.cyc == 2 && (r == 0x16 || (r == 0x11 && x > 54)
			|| (r == 0x18 && (x > 54 ? x < 58 || !((V.dma | (V.ylin[V.raster & 255] & V.r[0x15])) & 7) : !V.den || (V.r[0x11] ^ V.raster) & 7)))) C.vn16++; else V.hard = 1; }
	/* what fastline() can not do in the middle of a line */
	if (r == 0x11) {
		int y = V.raster, o = v ^ d;
		if (V.cyc != 1 && x < 58 && y >= 0x2f && y <= 0xfb) {
			if (((d & 0x18) && (y == 51 || y == 55 || y == 247 || y == 251)) || ((d & 0x10) && y == 0x30)) V.exact = 1;
			if (x < 55 && V.den && y >= 0x30 && y <= 0xf7 && (((y & 7) == (o & 7) && x > 14) || ((y & 7) == (v & 7) && x > 15 && (!V.display || (x < 54 && V.raster == 0x30))))) V.exact = 1;     /* it stops being a bad line, or it begins too late */
		}
		if (d & 0x80) { rastercheck(t + 1); c64_resched(); }
		else if (d & 0x17) c64_busresched();
	}
	else if (r == 0x18) { if (x < 57) pointers(x); }
	else if (r <= 0x17) { if (r != 0x10 && r != 0x16 && !(r == 0x17 && x > 15) && !(r < 16 && !(r & 1))) c64_busresched(); }
}
/* what the chip is; all the rest is made again */
void vic_state(void)
{ VP;
	ST(V.r); ST(V.t); ST(V.t0); ST(V.raster); ST(V.cyc); ST(V.vc); ST(V.vcbase); ST(V.rc); ST(V.vmli); ST(V.display); ST(V.den); ST(V.bad); ST(V.exact); ST(V.zero); ST(V.lr); ST(V.lbank); ST(V.bank);
	ST(V.log); ST(V.nlog); ST(V.done); ST(V.cbuf); ST(V.kbuf); ST(V.irq); ST(V.vborder); ST(V.mborder); ST(V.dma); ST(V.disp); ST(V.disp57); ST(V.expf); ST(V.coll_ss); ST(V.coll_sb);
	ST(V.mc); ST(V.mcbase); ST(V.sdat); ST(V.rasterhit); ST(V.irq_t); ST(V.bafrom); ST(V.ysel); ST(V.ylin); ST(V.ends); ST(V.mok); ST(V.hard); ST(V.log20); ST(V.frames); ST(collt); ST(collreads);
	if (!st_load) return;
	V.dirty = V.latch = V.flatch = V.keybad = 1; V.idle = V.sprok = V.fmode = 0; V.idleval = V.lutmode = -1; V.sigbase = 0; V.rowsig = 0;
	memset(V.solid, 255, sizeof V.solid); memset(V.linesig, 0, sizeof V.linesig);
}
