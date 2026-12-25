/* vic.c - MOS 6569 (PAL VIC-II), as described in Christian Bauer's article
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
static u8 idle8[8], idle320[320], zero40[40];
static struct { u16 cyc; u8 reg, val; } wl[72];         /* the log for v_line() */
static struct vline vl;

static const u8 *vptr(int a)
{ VP;
	int bank = V.lbank; a &= 0x3fff;
	if ((a & 0x3000) == 0x1000 && !(bank & 0x4000)) return C.chr + (a & 0xfff);
	return C.ram + (bank | a);
}
#define vmem(a) (*vptr(a))
static int isbadline(void) { VP; return V.raster >= 0x30 && V.raster <= 0xf7 && (V.raster & 7) == (R[0x11] & 7) && V.den; }
static int cmpline(void) { VP; return V.r[0x12] | (V.r[0x11] & 0x80) << 1; }
static void raise_(int bit, u32 t) { VP; C.evok = 0; V.irq |= bit; if ((V.irq & V.r[0x1a] & 15) && !(V.irq & 0x80)) { V.irq |= 0x80; V.irq_t = t; } }
static void rastercheck(u32 t) { VP; int h = V.raster == cmpline(); if (h && !V.rasterhit) raise_(1, t); V.rasterhit = h; }

void vic_reset(void)
{ VP;
	void (*o)(int, const u32 *) = V.show; u32 t = V.t; int i, j;
	memset(&V, 0, sizeof V); V.show = o; V.t = t; V.cyc = 1; V.vborder = 1; V.mborder = 1; V.expf = 255; V.bafrom = 99; V.dirty = 1; V.latch = 1; memset(V.solid, 255, sizeof V.solid); V.ysel[0] = V.ylin[0] = 255;
	cells = (u32 *)(((unsigned long)cells_ + 15) & ~15UL); lbuf = (u32 *)(((unsigned long)lbuf_ + 15) & ~15UL); fg = (u32 *)(((unsigned long)fg_ + 15) & ~15UL);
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
/* the writes of the log done before cycle c have effect in it */
static void apply(int c)
{ VP;
	while (V.done < V.nlog && V.log[V.done].cyc < c) {
		int r = V.log[V.done].reg, v = V.log[V.done].val;
		if (r == BANK) V.lbank = v << 14; else { if (r < 16 && r & 1) { V.ylin[R[r]] &= ~(1 << (r >> 1)); V.ylin[v] |= 1 << (r >> 1); } else if (r == 0x17) { if (V.log[V.done].cyc == 15) crunch(~v & 255); V.expf |= ~v & R[0x17]; } R[r] = v; }
		V.done++;
	}
}

/*---------------------------------------------------------------- sprites */
/* They go on a line of 48 cells, that starts 32 pixels before the window */
static void sprites(void)
{ VP;
	struct vspr s; int n, all = 0, ss = 0, sb = 0, xs = R[0x16] & 7;
	u8 seen[8]; int ns = 0;
	if (!V.disp) return;
	{	/* only the cells where there are sprites. The scroll moves the foreground too */
		int lo = 48, hi = 0; u32 f, c;
		for (n = 0; V.disp >> n; n++) if (V.disp >> n & 1) { int x = ((R[n * 2] | (R[0x10] >> n & 1) << 8) + 8) >> 3, w = R[0x1d] >> n & 1 ? 7 : 4; if (x >= 48) continue; if (x < lo) lo = x; if (x + w > hi) hi = x + w; }
		for (n = lo; n < hi; n++) spm[n] = 0;
		if (lo < 4) lo = 4; if (hi > 44) hi = 44;
		if (xs && lo < hi) { c = lo > 4 ? fg[lo - 1] << (32 - 4 * xs) : 0; for (n = lo; n < hi; n++) { f = fg[n]; fg[n] = f >> (4 * xs) | c; c = f << (32 - 4 * xs); } }
	}
	s.line = lbuf; s.fg = fg; s.spm = spm; s.c1 = rep[R[0x25] & 15];
	for (n = 7; n >= 0; n--) if (V.disp >> n & 1) {
		int x = (R[n * 2] | (R[0x10] >> n & 1) << 8) + 8, mc = R[0x1c] >> n & 1; const u8 *d = V.sdat[n]; u8 e[6];
		if (!(d[0] | d[1] | d[2]) || x >= 384) continue;
		s.x = x; s.tab = stab[mc ? 256 : 0]; s.c2 = rep[R[0x27 + n] & 15]; s.c3 = mc ? rep[R[0x26] & 15] : s.c2; s.pri = R[0x1b] >> n & 1 ? ~0U : 0; s.fgc = s.spc = 0;
		if (R[0x1d] >> n & 1) {
			const u16 *t = mc ? xmc : xhi; int a = t[d[0]], b = t[d[1]], c = t[d[2]];
			e[0] = a >> 8; e[1] = a; e[2] = b >> 8; e[3] = b; e[4] = c >> 8; e[5] = c;
			s.data = e; v_sprite(&s); s.x += 24; s.data = e + 3; if (s.x < 384) v_sprite(&s);
		} else { s.data = d; v_sprite(&s); }
		if (s.fgc) sb |= 1 << n;
		if (s.spc) all = 1;
		seen[ns++] = n;
	}
	if (all) {      /* who touches whom */
		u32 m[8][7]; int i, j, k;
		for (i = 0; i < ns; i++) {
			int x, w, sh; const u8 *d; n = seen[i]; d = V.sdat[n]; x = (R[n * 2] | (R[0x10] >> n & 1) << 8) + 8; w = x >> 3; sh = (x & 7) * 4;
			memset(m[i], 0, sizeof m[i]);
			for (k = 0; k < 6; k++) { u32 q; int mc = R[0x1c] >> n & 1;
				if (R[0x1d] >> n & 1) { int t = (mc ? xmc : xhi)[d[k >> 1]]; q = stab[(mc ? 256 : 0) + (k & 1 ? t & 255 : t >> 8)][3]; } else if (k > 2) break; else q = stab[(mc ? 256 : 0) + d[k]][3];
				m[i][k] |= q >> sh; if (sh) m[i][k + 1] |= q << (32 - sh); }
			for (j = 0; j < i; j++) { int o = seen[j], y = ((R[o * 2] | (R[0x10] >> o & 1) << 8) + 8) >> 3;
				for (k = 0; k < 7; k++) { int l = w + k - y; if (l >= 0 && l < 7 && (m[i][k] & m[j][l])) { ss |= 1 << n | 1 << o; break; } } }
		}
	}
	if (ss) { if (!V.coll_ss) raise_(4, V.t0 + 56); V.coll_ss |= ss; }
	if (sb) { if (!V.coll_sb) raise_(2, V.t0 + 56); V.coll_sb |= sb; }
}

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
static void cycle1(void)
{ VP;
	if (V.raster == LINES - 1) { V.raster = 0; V.vcbase = 0; V.den = 0; V.frames++; C.evok = C.c1.nxtok = C.c2.nxtok = 0; /* no CIA goes for too long without being done */ } else V.raster++;
	if (V.raster) rastercheck(V.t);
	V.t0 = V.t; V.t++; V.cyc = 2; V.mok = 0;
}
static void cycle(void)
{ VP;
	int c = V.cyc, n; static u8 px[48 * 8 + 16], fp[48 * 8 + 16], sd[8][3];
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
		if (c == 16) for (i = 0; i < xs; i++) px[base + i] = bg;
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
			px[base + i + xs] = col & 15; fp[base + i + xs] = mc ? p >> 1 : p;
		}
		if (V.display) V.vc = (V.vc + 1) & 1023;
		V.vmli++;
	} else if (c >= 13 && c <= 60) { int i, a = c < 16 ? (c - 13) * 8 : (c - 16) * 8 + 32, b = c < 16 ? a + 8 : a + 8; if (c == 56) a += R[0x16] & 7; for (i = a; i < b && i < 384; i++) { px[i] = R[0x21] & 15; fp[i] = 0; } }
	/* matrix: read in the second half of cycles 15-54, for the graphics of the next one */
	if (V.bad && c >= 15 && c <= 54 && V.vmli < 40) {
		int i = V.vmli; V.latch = 1;
		if (c - V.bafrom < 3) { V.cbuf[i] = 0xff; V.kbuf[i] = C.ram[C.cpu.pc] & 15; }
		else { V.cbuf[i] = vmem((R[0x18] & 0xf0) << 6 | V.vc); V.kbuf[i] = C.colram[V.vc]; }
	}
	/* The border opens at x = 24 or 31 and closes at 344 or 335: x = 24 is the first pixel of cycle 17 */
	{ int wide = R[0x16] & 8, was = V.mborder, at = 0, x = (c - 13) * 8, i, k = R[0x20] & 15;
	  if (c == 63 || c == 17) vertical();
	  if (c == 17) { if (!V.vborder) V.mborder = 0; at = wide ? 0 : 7; }
	  else if (c == (wide ? 57 : 55)) { V.mborder = 1; at = wide ? 0 : 7; }
	  if (x >= 0 && x < 384) for (i = 0; i < 8; i++) V.bpx[x + i] = (i < at ? was : V.mborder) || V.vborder ? k : 255; }
	if (c == 16) sprites16();
	if (c == 55 || c == 56) sprites55();
	if (c == 56) V.expf ^= R[0x17] & V.dma;
	if (c == 58) { sprites58(); rows(); }
	if (c == 61) {          /* everything on this line is known; what is written from cycle 57 on does not count for the sprites */
		int i; for (n = 0; n < 48; n++) { u32 a = 0, f = 0; for (i = 0; i < 8; i++) { a = a << 4 | px[n * 8 + i]; f = f << 4 | (fp[n * 8 + i] ? 15 : 0); } lbuf[n] = a; fg[n] = f; }
		{ u8 xs = R[0x16]; u8 d = V.disp; R[0x16] &= ~7; u8 nx[8][3]; memcpy(nx, V.sdat, sizeof nx); memcpy(V.sdat, sd, sizeof nx); V.disp = V.disp57; sprites(); V.disp = d; memcpy(V.sdat, nx, sizeof nx); R[0x16] = xs; }
		for (n = 0; n < 384; n++) if (V.bpx[n] != 255) { int s = 4 * (7 - (n & 7)); lbuf[n >> 3] = (lbuf[n >> 3] & ~(15U << s)) | (u32)V.bpx[n] << s; }
		if (V.show) { V.solid[V.raster] = 255; V.show(V.raster, lbuf); }
	}
	if (c == 57) { V.disp57 = V.disp; memcpy(sd, V.sdat, sizeof sd); }     /* 0 and 1 are read for the next line before this one is drawn */
	if (c == 58 || c == 60 || c == 62) fetch((c - 58) >> 1); 
	V.t++;
	if (++V.cyc > 63) { apply(64); next37(); V.cyc = 1; V.nlog = V.done = 0; V.exact = 0; V.dirty = 1; }
}

static void matrix(void) { VP; const u8 *p = vptr((R[0x18] & 0xf0) << 6 | V.vcbase), *k = C.colram + V.vcbase; memcpy(V.cbuf, p, 40); memcpy(V.kbuf, k, 40); }

/*---------------------------------------------------------------- one line */
/* What is left of the line after cycle 1. 0: it has to be done with cycle() */
static int fastline(void)
{ VP;
	int i, n = 0, vis, wide, drawn = 0; u32 c;
	if (V.exact || V.always || V.mborder == 0 || (V.nlog > V.done && V.log[V.nlog - 1].cyc > 200)) return 0;
	if (V.nlog) { apply(2); if (V.done) V.dirty = 1; }
	if (V.vcbase > 960 && (V.display || isbadline())) return 0;
	if ((!(R[0x18] & 8) && (R[0x11] & 0x20) && !(V.lbank & 0x4000) && V.vcbase >= 0x200 - 40)) return 0;     /* the bitmap goes into the character ROM */
	if (!V.raster) rastercheck(V.t0 + 1);
	if (V.raster == 0x30 && (R[0x11] & 0x10)) V.den = 1;
	V.bad = isbadline(); if (V.bad) V.display = 1;
	V.vc = V.vcbase; if (V.bad) V.rc = 0;
	if (V.bad) {
		if (!V.mok) matrix();
		V.latch = 1;
	}
	if (V.dma) sprites16();
	/* v_line() draws the 48 cells of cycles 13 to 60; it counts one less */
	if (V.vborder) {        /* only the bottom and top: it may open in cycle 17 */
		int e = V.done; while (e < V.nlog && V.log[e].cyc < 17) { if (V.log[e].reg == 0x11) R[0x11] = V.log[e].val; e++; }
		vertical();
	} else vertical();
	vis = !V.vborder; wide = R[0x16] & 8;
	if (!vis && V.done == V.nlog && !V.disp) {      /* nothing but border: maybe it is there already */
		int col = V.r[0x20] & 15;
		if (V.show && V.solid[V.raster] != col) { V.solid[V.raster] = col; for (i = 0; i < 48; i++) lbuf[i] = rep[col]; V.show(V.raster, lbuf); }
		drawn = 1;
	} else if (V.show || V.disp) {
		if (V.show) V.solid[V.raster] = 255;
		if (V.dirty) { vl.tab = tab[0]; vl.lat = cells; vl.fgm = fg + 4; vl.rep = rep; vl.dst = lbuf; vl.bord = rep[R[0x20] & 15]; for (i = 0; i < 4; i++) vl.bg[i] = rep[R[0x21 + i] & 15]; vl.r11 = R[0x11]; vl.r16 = R[0x16]; v_modes(&vl); V.dirty = 0; }
		if (vis) {
			if (V.display) {
				if (V.latch || V.idle) { v_latch(V.cbuf, V.kbuf, cells, rep); V.latch = V.idle = 0; }
				vl.font = vptr((R[0x18] & 14) << 10) + V.rc; vl.bmp = vptr((R[0x18] & 8) << 10) + V.vc * 8 + V.rc;
			} else {
				int g = vmem(R[0x11] & 0x40 ? 0x39ff : 0x3fff);
				if (!V.idle) { v_latch(zero40, zero40, cells, rep); V.idle = 1; }
				if (g != idle8[0] || g != idle320[0]) { memset(idle8, g, 8); memset(idle320, g, 320); }
				vl.font = idle8; vl.bmp = idle320;
			}
			for (i = V.done; i < V.nlog; i++) { int r = V.log[i].reg; if (r == 0x11 || r == 0x16 || (r >= 0x20 && r <= 0x24)) { wl[n].cyc = V.log[i].cyc + (r != 0x20); wl[n].reg = r; wl[n].val = V.log[i].val; n++; } }
			vl.log = wl; vl.logend = wl + n; v_line(&vl);
			if (!wide) { c = vl.bord; if (n) { apply(18); hborder(32, 39, R[0x20] & 15); apply(56); hborder(343, 344, R[0x20] & 15); apply(57); hborder(344, 352, R[0x20] & 15); } else { c = rep[R[0x20] & 15]; lbuf[4] = (lbuf[4] & 15) | (c & ~15U); lbuf[42] = (lbuf[42] & ~15U) | (c & 15); lbuf[43] = c; } }
		} else {                /* all border */
			int from = 0, col = R[0x20] & 15;
			for (i = V.done; i < V.nlog; i++) { int r = V.log[i].reg, k = V.log[i].cyc - 12; if (r == 0x11 || r == 0x16 || (r >= 0x21 && r <= 0x24)) V.dirty = 1; if (r == 0x20) { V.dirty = 1; if (k > from) { if (k > 48) k = 48; hborder(from * 8, k * 8, col); from = k; } col = V.log[i].val & 15; } }
			hborder(from * 8, 384, col);
			if (V.disp) memset(fg, 0, 48 * 4);
		}
	} else for (i = V.done; i < V.nlog; i++) V.dirty = 1;
	if (V.display) V.vc = (V.vc + 40) & 1023;
	if (V.nlog) apply(55);
	sprites55(); if (V.nlog) { apply(56); sprites55(); }
	V.expf ^= R[0x17] & V.dma;
	if (V.disp) {
		static u32 keep[48];
		if (V.nlog) apply(57);
		if (V.vborder) { memcpy(keep, lbuf, sizeof keep); sprites(); memcpy(lbuf, keep, sizeof keep); }
		else {
			for (i = 0; i < 5; i++) keep[i] = lbuf[i]; for (i = 42; i < 48; i++) keep[i] = lbuf[i];
			sprites();
			for (i = 0; i < 4; i++) lbuf[i] = keep[i]; for (i = 44; i < 48; i++) lbuf[i] = keep[i];
			if (!wide) { lbuf[4] = (lbuf[4] & 15) | (keep[4] & ~15U); lbuf[42] = (lbuf[42] & ~15U) | (keep[42] & 15); lbuf[43] = keep[43]; }
		}
	}
	if (V.show && !drawn) V.show(V.raster, lbuf);
	if (V.nlog) apply(58);
	if (V.dma | V.disp) sprites58(); else V.ends = 0;
	rows();
	if (V.dma & 7) { fetch(0); if (V.nlog) apply(60); fetch(1); if (V.nlog) apply(62); fetch(2); }
	if (V.nlog) { apply(64); V.nlog = V.done = 0; }
	vertical(); next37(); V.bafrom = 99; V.t = V.t0 + 63; V.cyc = 1;
	return 1;
}

/* The VIC stops the program from s to e. What it reads in that time has to be
 * read now: the opcode that waits may write there when it goes on */
void vic_halt(u32 s, u32 e)
{ VP;
	int i, x = e - V.t0;
	if (V.cyc == 1 || (s32)(s - V.t0) >= 74 || x < 12) return;
	if (V.cyc == 2 && !V.exact && !V.always) {
		if (x <= 54) {          /* only the characters of a bad line */
			if (V.vcbase > 960 || !isbadline()) return;
			for (i = V.done; i < V.nlog; i++) if (V.log[i].reg == 0x18 || V.log[i].reg == 0x11 || V.log[i].reg == BANK) return;
			matrix(); V.mok = 1; return;
		}
		if (V.raster || V.zero) { V.zero = 0; if (fastline()) return; }         /* sprites: all the line */
		V.exact = 1;
	}
	V.exact = 1; while (V.cyc != 1 && (s32)(e - V.t) > 0) cycle();
	if (V.cyc == 1) V.slow++;
}

void vic_sync(u32 t)
{ VP;
	while ((s32)(t - V.t) > 0) {
		if (V.cyc == 1) { cycle1(); continue; }
		if (V.cyc > 2 || V.exact) { if (!V.exact) V.exact = 1; if ((s32)(t - V.t0) < 63) return; do cycle(); while (V.cyc != 1); V.slow++; continue; }
		if ((s32)(t - V.t0) < 63) { if (!V.raster && !V.zero && (s32)(t - V.t0) > 1) { V.zero = 1; rastercheck(V.t0 + 1); } return; }
		V.zero = 0;
		if (!fastline()) V.exact = 1;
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
	case 0x19: if (V.disp && (V.r[0x1a] & 6)) now(t + 1); return V.irq | 0x70;
	case 0x1a: return V.r[r] | 0xf0;
	case 0x1e: if (V.disp && t + 1 - V.t0 >= 61) now(t + 1); v = V.coll_ss; V.coll_ss = 0; return v;
	case 0x1f: if (V.disp && t + 1 - V.t0 >= 61) now(t + 1); v = V.coll_sb; V.coll_sb = 0; return v;
	}
	return r < 0x20 ? V.r[r] : r < 0x2f ? V.r[r] | 0xf0 : 0xff;
}

static void logwrite(int r, int v, u32 t)
{ VP;
	vic_sync(t + 1);
	if (V.cyc == 1) {       /* the line is done, but for the last cycles: it is for the next one */
		if (r == BANK) V.lbank = v << 14; else { if (r < 16 && r & 1) { V.ylin[R[r]] &= ~(1 << (r >> 1)); V.ylin[v] |= 1 << (r >> 1); } else if (r == 0x17) V.expf |= ~v & R[0x17]; R[r] = v; }
		V.dirty = 1; return;
	}
	if (V.nlog == 64) { apply(V.log[63].cyc + 1); V.nlog = V.done = 0; V.dirty = 1; V.exact = 1; }
	V.log[V.nlog].cyc = t - V.t0 + 1; V.log[V.nlog].reg = r; V.log[V.nlog++].val = v;
}
void vic_bank(int bank, u32 t) { VP; if (bank != V.bank) { logwrite(BANK, bank, t); if (t - V.t0 < 57) V.exact = 1; V.bank = bank; } }

void vic_write(int r, int v, u32 t)
{ VP;
	int d, x; r &= 63;
	if (r == 0x19) { vic_sync(t + 1); V.irq &= ~(v & 15); if (!(V.irq & V.r[0x1a] & 15)) V.irq &= 15; c64_resched(); return; }
	if (r == 0x1a) { vic_sync(t + 1); V.r[r] = v; if (V.irq & v & 15) { if (!(V.irq & 0x80)) { V.irq |= 0x80; V.irq_t = t + 1; } } else V.irq &= 15; c64_resched(); return; }
	if (r == 0x12) { if (v == V.r[r]) return; vic_sync(t + 1); V.r[r] = v; rastercheck(t + 1); c64_resched(); return; }
	if (r >= 0x2f || r == 0x13 || r == 0x14 || r == 0x1e || r == 0x1f || (d = v ^ V.r[r]) == 0) return;
	logwrite(r, v, t); if (r < 16 && r & 1) { V.ysel[V.r[r]] &= ~(1 << (r >> 1)); V.ysel[v] |= 1 << (r >> 1); } V.r[r] = v; x = t - V.t0 + 1;
	/* what fastline() can not do in the middle of a line */
	if (r == 0x11) { if ((d & 0x1f) && x < 58 && V.raster >= 0x2f && V.raster <= 0xfb) V.exact = 1; rastercheck(t + 1); c64_resched(); }
	else if (r == 0x16) { if ((d & 8) && x >= 16 && x < 58) V.exact = 1; }
	else if (r == 0x18) { if (x < 57 && (V.dma || (V.raster >= 0x30 && V.raster <= 0xfb))) V.exact = 1; }
	else if (r <= 0x17) { if (r == 0x17 && x <= 15 && V.dma) V.exact = 1; if (r != 0x10 && !(r < 16 && !(r & 1))) c64_resched(); }
}
