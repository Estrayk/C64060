/* drive.c - the 1541: its 6502, two VIA 6522, and the disk that turns
 *
 * It only runs when somebody looks: when the C64 reads or writes the serial
 * bus, all the time since the last look is done at once, up to that very
 * cycle. So it is exact, and most of the time it runs a long way without a
 * stop. And when its DOS has nothing to do it sleeps, and it costs nothing:
 * see disk.c, that answers to the KERNAL then.
 *
 * All the times here are cycles of the drive, that has a clock of 1 MHz. */
#include <string.h>
#include "c64.h"
struct drive D15; struct buslines C15;
#define D D15
#define IMG C.disk
enum { ORB, ORA, DDRB, DDRA, T1L, T1H, T1LL, T1LH, T2L, T2H, SR, ACR, PCR, IFR, IER, ORA2 };

/*---------------------------------------------------------------- the disk */
static const u8 gcr4[16] = { 10, 11, 18, 19, 14, 15, 22, 23, 9, 25, 26, 27, 13, 29, 30, 21 };
static u8 ungcr[32];
static const u16 tracklen[4] = { 6250, 6666, 7142, 7692 };
static int zone(int t) { return t < 18 ? 3 : t < 25 ? 2 : t < 31 ? 1 : 0; }
static int nsect(int t) { static const u8 n[4] = { 17, 18, 19, 21 }; return n[zone(t)]; }
static u8 *sect(int t, int s) { int i, o = 0; for (i = 1; i < t; i++) o += nsect(i); o = (o + s) * 256; return IMG.img && IMG.kind != 81 && t <= (IMG.kind == 71 ? 35 : IMG.tracks) ? IMG.img + o : 0; }
static u16 gcr8[256];           /* a byte, in 10 bits */
static inline u8 *enc(u8 *p, u32 v)    /* 4 bytes in 5 */
{
	u32 h = gcr8[v >> 24] << 10 | gcr8[v >> 16 & 255], l = gcr8[v >> 8 & 255] << 10 | gcr8[v & 255];
	*(u32 *)p = h << 12 | l >> 8; p[4] = l; return p + 5;
}
static void load_track(void)
{
	int t = D.half >> 1, n = nsect(t), len = tracklen[zone(t)], gap = (len - n * 354) / n, s, i; u8 *p = D.gcr, *bam = sect(18, 0), id1, id2;
	D.pos = D.len ? D.pos * len / D.len : 0; D.len = len; D.loaded = D.half; D.gdirty = 0;
	if (!sect(t, 0)) { memset(p, 0x55, len + 1); return; }
	id1 = bam[0xa2]; id2 = bam[0xa3];
	for (s = 0; s < n; s++) {
		const u8 *d = sect(t, s); u8 c = 0; u32 v;
		memset(p, 255, 5); p += 5;
		p = enc(p, 0x08000000 | (s ^ t ^ id1 ^ id2) << 16 | s << 8 | t); p = enc(p, (u32)id2 << 24 | id1 << 16 | 0x0f0f);
		memset(p, 0x55, 9); p += 9; memset(p, 255, 5); p += 5;
		for (i = 0; i < 256; i++) c ^= d[i];
		p = enc(p, 0x07000000 | d[0] << 16 | d[1] << 8 | d[2]);
		for (i = 3; i < 255; i += 4) { v = (u32)d[i] << 24 | d[i + 1] << 16 | d[i + 2] << 8 | d[i + 3]; p = enc(p, v); }
		p = enc(p, (u32)d[255] << 24 | c << 16);
		memset(p, 0x55, gap); p += gap;
	}
	while (p < D.gcr + len) *p++ = 0x55;
	D.gcr[len] = D.gcr[0];
}
static void dec(int q, u8 *o) { u32 a, b; int i; u8 g[5]; for (i = 0; i < 5; i++) g[i] = D.gcr[(q + i) % D.len];
	a = g[0] << 12 | g[1] << 4 | g[2] >> 4; b = (g[2] & 15) << 16 | g[3] << 8 | g[4];
	o[0] = ungcr[a >> 15] << 4 | ungcr[a >> 10 & 31]; o[1] = ungcr[a >> 5 & 31] << 4 | ungcr[a & 31]; o[2] = ungcr[b >> 15] << 4 | ungcr[b >> 10 & 31]; o[3] = ungcr[b >> 5 & 31] << 4 | ungcr[b & 31]; }
/* what it wrote on the track goes to the image */
void drive_flush(void)
{
	int i, k, sec = -1, trk = 0; u8 b[260], h[8];
	if (!D.gdirty || !IMG.img) return;
	D.gdirty = 0;
	for (i = 0; i < D.len + 400; i++) if (D.gcr[i % D.len] == 255 && D.gcr[(i + 1) % D.len] != 255 && D.gcr[(i + D.len - 1) % D.len] == 255) {
		dec(i + 1, h);
		if (h[0] == 8) { dec(i + 6, h + 4); sec = h[2]; trk = h[3]; }
		else if (h[0] == 7 && sec >= 0) { u8 *d; for (k = 0; k < 65; k++) dec(i + 1 + k * 5, b + k * 4); d = trk == D.loaded >> 1 && sec < nsect(trk) ? sect(trk, sec) : 0; if (d && memcmp(d, b + 1, 256)) { memcpy(d, b + 1, 256); IMG.dirty = 1; } sec = -1; }
	}
}
/* the image is not the same any more */
void drive_newdisk(void) { D.loaded = -1; D.wptime = D.t + 600000; }
/* the light that looks for the notch: a disk goes out, and then another one comes in. Some demos count both */
static int covered(s32 left) { return left > 0 && (left < 200000 || left > 400000); }

/* a byte has passed under the head */
static void byte(void)
{
	int was = D.sync, p = D.pos + 1; u8 b;
	if (D.loaded != D.half) { drive_flush(); load_track(); p = D.pos; }
	if (p >= D.len) p = 0;
	D.pos = p; D.next += D.period;
	if (D.writing) { D.gcr[p] = D.v2.ora; if (!p) D.gcr[D.len] = D.gcr[0]; D.gdirty = 1; D.sync = 0; was = 0; b = 0; }
	else { b = D.gcr[p]; D.sync = b == 255 && D.gcr[p + 1] == 255; }
	if (D.sync != was) D.cpu.idled = 0;
	if (was) return;
	D.latch = b; D.v2.ifr |= 2;
	if (D.so && !D.cpu.fv) { D.cpu.fv = 255; D.cpu.idled = 0; }
}

/*---------------------------------------------------------------- the VIAs */
static void via_sync(struct via *v, u32 t)
{
	if ((s32)(t - v->t1) >= 0) {
		u32 p = v->latch + 2, n = (t - v->t1) / p + 1;
		if (v->arm1) v->ifr |= 0x40;
		if (!(v->acr & 0x40)) v->arm1 = 0;
		v->t1 += n * p;
	}
	if ((s32)(t - v->t2) >= 0) { if (v->arm2) v->ifr |= 0x20; v->arm2 = 0; v->t2 += ((t - v->t2) / 65536 + 1) * 65536; }
}
static void irq(void) { D.cpu.irq = ((D.v1.ifr & D.v1.ier) | (D.v2.ifr & D.v2.ier)) & 0x7f ? 1 : 0; }
static u32 now(void) { return D.end - D.cpu.cycles - 1; }
/* from a handler: the plan is not good any more; end the run */
static void replan(void) { D.end -= D.cpu.cycles; D.cpu.cycles = 0; }
static void lines(void)
{
	int o = D.v1.orb | ~D.v1.ddrb;          /* a pin that nobody drives is high */
	D.clk = o >> 3 & 1; D.data = (o >> 1 & 1) | (D.atn ^ (o >> 4 & 1));
}
/* when a timer makes the next interrupt */
static void plan(void)
{
	u32 e = D.t + 0x3fffffff; struct via *v; int k;
	for (k = 0, v = &D.v1; k < 2; k++, v = &D.v2) {
		if (v->arm1 && v->ier & 0x40 && (s32)(e - v->t1) > 0) e = v->t1;
		if (v->arm2 && v->ier & 0x20 && (s32)(e - v->t2) > 0) e = v->t2;
	}
	D.vt = e;
}
static int via_read(struct via *v, int r, u32 t)
{
	switch (r) {
	case T1L: via_sync(v, t); v->ifr &= ~0x40; irq(); return (v->t1 - t - 2) & 255;
	case T1H: via_sync(v, t); return (v->t1 - t - 2) >> 8 & 255;
	case T1LL: return v->latch & 255; case T1LH: return v->latch >> 8;
	case T2L: via_sync(v, t); v->ifr &= ~0x20; irq(); return (v->t2 - t - 2) & 255;
	case T2H: via_sync(v, t); return (v->t2 - t - 2) >> 8 & 255;
	case ACR: return v->acr; case PCR: return v->pcr; case IER: return v->ier | 0x80;
	case IFR: via_sync(v, t); return v->ifr | (v->ifr & v->ier & 0x7f ? 0x80 : 0);
	case DDRB: return v->ddrb; case DDRA: return v->ddra;
	}
	return v->sr;
}
static void via_write(struct via *v, int r, int x, u32 t)
{
	via_sync(v, t);
	switch (r) {
	case T1L: case T1LL: v->latch = (v->latch & 0xff00) | x; return;
	case T1LH: v->latch = (v->latch & 255) | x << 8; v->ifr &= ~0x40; break;
	case T1H: v->latch = (v->latch & 255) | x << 8; v->ifr &= ~0x40; v->arm1 = 1; v->t1 = t + v->latch + 2; break;
	case T2L: v->t2l = x; return;
	case T2H: v->ifr &= ~0x20; v->arm2 = 1; v->t2 = t + (x << 8 | v->t2l) + 2; break;
	case SR: v->sr = x; return; case ACR: v->acr = x; break; case PCR: v->pcr = x; break;
	case IFR: v->ifr &= ~x; break; case IER: if (x & 0x80) v->ier |= x & 127; else v->ier &= ~x; break;
	case DDRA: v->ddra = x; return;
	}
	irq(); plan(); replan();
}
int drive_read(int a)
{
	u32 t = now(); int r = a & 15;
	if (a >= 0x2000) { a &= 0x1fff; if (a < 0x800) return D.mem[a]; }
	if (a < 0x1800) return a >> 8;
	if (a < 0x1c00) {
		if (r == ORB) { int i = (D.data | C15.data) | (D.clk | C15.clk) << 2 | D.atn << 7; D.v1.ifr &= ~0x18; return (D.v1.orb & D.v1.ddrb) | (i & ~D.v1.ddrb); }
		if (r == ORA || r == ORA2) { if (r == ORA && D.v1.ifr & 3) { D.v1.ifr &= ~3; irq(); } return 255; }
		return via_read(&D.v1, r, t);
	}
	if (r < 2 && !D.writing) { while ((s32)(t - D.next) >= 0 && D.motor) byte(); if (!r) { if (!D.watch) replan(); D.watch = 60; } }
	if (r == ORB) { int i = 0x6f | (D.sync ? 0 : 0x80) | (covered((s32)(D.wptime - D.t)) ? 0 : 0x10); return (D.v2.orb & D.v2.ddrb) | (i & ~D.v2.ddrb); }
	if (r == ORA || r == ORA2) { disk_busy++; if (r == ORA) D.v2.ifr &= ~3; return D.writing ? D.v2.ora : D.latch; }
	return via_read(&D.v2, r, t);
}
void drive_write(int a, int x)
{
	u32 t = now(); int r = a & 15;
	if (a >= 0x8000) return;
	if (a >= 0x2000) { a &= 0x1fff; if (a < 0x800) { D.mem[a] = x; return; } }
	if (a < 0x1800) return;
	if (a < 0x1c00) {
		if (r == ORB || r == DDRB) {
			int o = D.clk << 1 | D.data;
			if (r) D.v1.ddrb = x; else D.v1.orb = x;
			lines(); D.cpu.idled = 0;
			if (o != (D.clk << 1 | D.data)) { D.old = o; D.chgt = t; if (D.ahead) { D.changed = 1; replan(); } }
			return;
		}
		if (r == ORA) { D.v1.ora = x; if (D.v1.ifr & 3) { D.v1.ifr &= ~3; irq(); } return; }
		via_write(&D.v1, r, x, t); return;
	}
	if (r == ORB || r == DDRB) {
		int o = D.v2.orb & D.v2.ddrb, n, k;
		if (r) D.v2.ddrb = x; else D.v2.orb = x;
		n = D.v2.orb & D.v2.ddrb; k = (n - o) & 3;
		if (n & 4) { if (k == 1 && D.half < 83) D.half++; else if (k == 3 && D.half > 2) D.half--; }
		if ((n ^ o) & 0x64) { D.period = 32 - (n >> 5 & 3) * 2; if (!(n & 4)) D.motor = 0; else if (!D.motor) { D.motor = 1; D.next = t + D.period; } replan(); }
		return;
	}
	if (r == ORA || r == ORA2) { disk_busy++; D.v2.ora = x; if (r == ORA) D.v2.ifr &= ~3; return; }
	via_write(&D.v2, r, x, t);
	if (r == PCR) { D.so = (x & 14) == 14; D.writing = (x & 0xe0) == 0xc0; if (D.writing) D.sync = 0; }
}

/*---------------------------------------------------------------- time */
/* up to the cycle t, or until it moves its lines with D.ahead */
/* Some loaders (the new Bitfire) don't clear V with CLV, but with the sums that decode
 * the bytes. When a branch finds V like that, each byte comes in its cycle for some
 * seconds; without it, one that came before the sum could set V after it */
static int exact;
static void go(u32 t)
{
	u32 seen = D.t;         /* the events are done up to here: the CPU may be some cycles behind, with an opcode that is not to be done yet */
	while ((s32)(t - seen) > 0) {
		u32 e = t; int noev = 1;
		if ((s32)(seen - D.vt) >= 0) { via_sync(&D.v1, seen); via_sync(&D.v2, seen); irq(); plan(); }
		if ((s32)(e - D.vt) > 0) e = D.vt;
		if (D.motor) {
			int had = D.cpu.fv;
			while ((s32)(seen - D.next) >= 0) { byte(); if (exact) exact--; }
			/* the program waits for the byte, or it has just come and it will wait for the next one */
			if (D.writing || D.watch || (D.so && (!D.cpu.fv || !had || exact))) { noev = 0; if ((s32)(e - D.next) > 0) e = D.next; if (D.watch && !--D.watch) D.cpu.idled = 0; }        /* a loop that is skipped does not read: it has to ask again, or it would not see SYNC */
		}
		if (D.cpu.halt) { D.t = seen = e; continue; }
		D.cpu.noev = noev && D.motor && D.so; D.end = e; D.cpu.cycles = e - D.t; cpud_run(&D.cpu);
		if (D.cpu.cut) { D.end -= D.cpu.cut; D.cpu.cut = 0; }
		D.t = D.end - D.cpu.cycles;
		if (D.cpu.noev == 2) exact = 200000;
		else if (D.cpu.noev == 3) { while ((s32)(D.t - 2 - D.next) >= 0) byte(); D.cpu.fv = 0; }        /* the bytes that came before CLV: it has cleared them */
		seen = D.end; if ((s32)(D.t - seen) > 0) seen = D.t;
		if (D.changed) return;
	}
}
/* its DOS waits for orders */
static int idle(void) { int i, p = D.cpu.pc; if (p < 0xebff || p > 0xec9e || D.atn || D.v1.ifr & 2 || D.mem[0x7c] || D.mem[0x255]) return 0; for (i = 0; i < 6; i++) if (D.mem[i] & 0x80) return 0; return 1; }
static void awake(int on) { on |= D.always; if (D.awake == on) return; D.awake = on; bank(); }
/* bits 6 and 7 of $DD00, in the cycle w of the drive */
static int seen_at(u32 w)
{
	if ((s32)(w - D.chgt) <= 0) return (D.old & 2 || C15.clk ? 0 : 0x40) | (D.old & 1 || C15.data ? 0 : 0x80);
	return (D.clk | C15.clk ? 0 : 0x40) | (D.data | C15.data ? 0 : 0x80);
}
int drive_lines(void) { int v = seen_at(D.want); if (v != D.seen) { D.seen = v; C.cpu.idled = 0; } return v; }     /* it is not in the same round of its loop any more */
/* cycles of the drive in one of the C64, * 65536 */
#define SPEED (C.ntsc ? 64080 : 66517)
/* up to the cycle t of the C64 */
void drive_sync(u32 t)
{
	u32 d = t - D.last;
	if (!D.awake || (s32)d <= 0) return;
	D.last = t;
	while (d > 60000) { D.want += C.ntsc ? 58666 : 60898; D.frac += C.ntsc ? 0xaaab : 0x4fe5; D.want += D.frac >> 16; D.frac &= 65535; d -= 60000; }        /* 1000000 / C.hz */
	d = d * SPEED + D.frac; D.frac = d & 65535; D.want += d >> 16;
	if ((s32)(D.want - D.t) > 0) go(D.want);
	if (idle() && (s32)(D.want - D.chgt) > 0) { D.want = D.t; awake(0); }
}
/* The C64 is in a loop that only looks at its lines, for n cycles at least. For
 * how long will it see the same? The drive goes ahead alone: nothing that it can
 * see will change meanwhile, and it stops when it moves a line */
u32 c64_ahead(int n)
{
	u32 now = C.end - n, d = now - D.last, w; s32 k;
	if (!D.awake) return n;
	if (C.stepping || (s32)d < 0 || d > 60000 || n > 60000) return 0;
	w = D.want + ((d * SPEED + D.frac) >> 16);
	if (seen_at(w) != D.seen) return 0;     /* it has not seen the last change yet */
	if ((s32)(D.chgt - w) < 0) { D.ahead = 1; D.changed = 0; go(D.want + (((d + n) * SPEED + D.frac) >> 16)); D.ahead = 0; if (!D.changed) return n; D.changed = 0; }
	k = ((s32)(D.chgt - w) * (C.ntsc ? 261 : 252) >> 8) - 2;         /* in cycles of the C64, and not one too many */
	return k < 0 ? 0 : k > n ? n : k;
}
/* the C64 moves its lines: 1 = it pulls it down */
void drive_bus(int atn, int clk, int data)
{
	C15.clk = clk; C15.data = data; D.cpu.idled = 0;
	if (atn != D.atn) {
		if (atn && !D.awake && D.on) { D.last = c64_now(); awake(1); }
		D.atn = atn; lines();
		if ((D.v1.pcr & 1) == atn) { D.v1.ifr |= 2; irq(); }
	}
}

/* It takes a second to start, so that is done when a disk comes in, and it is kept */
static int booted;
int drive_boot(void)
{
	static u8 mem[65536 + 260]; u32 e; int i;
	if (D.on || booted) return 1;
	if (!D.rom || !IMG.img || IMG.kind == 81) return 0;
	memset(&D.cpu, 0, (u8 *)&D.gcr - (u8 *)&D.cpu); for (i = 0; i < 16; i++) ungcr[gcr4[i]] = i; for (i = 0; i < 256; i++) gcr8[i] = gcr4[i >> 4] << 5 | gcr4[i & 15];
	D.mem = (u8 *)(((unsigned long)mem + 255) & ~255UL); memset(D.mem, 0, 32768); memcpy(D.mem + 32768, D.rom, 16384); memcpy(D.mem + 49152, D.rom, 16384);
	D.cpu.mem = D.mem; D.cpu.read = drive_read; D.cpu.write = drive_write; D.cpu.s = 0x1ff; D.cpu.p = 4; cpud_setp(&D.cpu); D.cpu.pc = D.mem[0xfffc] | D.mem[0xfffd] << 8;
	D.half = 37; D.loaded = -1; D.period = 26; D.v1.t1 = D.v1.t2 = D.v2.t1 = D.v2.t2 = 65536; D.chgt = -1000; D.vt = 0; D.latch = 0x55; C15.clk = C15.data = 0;
	for (e = 0; e < 200; e++) { go(D.t + 20000); if (idle() && e > 20) break; }
	return booted = 1;
}
int drive_on(void)
{
	if (D.on) return 1;
	if (!IMG.img || IMG.kind == 81 || !drive_boot()) return 0;
	booted = 0; D.want = D.t; D.on = 1; D.last = c64_now(); awake(0);
	return 1;
}
void drive_off(void)            /* and nothing is kept: the next game finds it as new */
{
	const u8 *rom = D.rom; int was = D.awake;
	drive_flush(); memset(&D, 0, sizeof D); D.rom = rom; D.loaded = -1; booted = exact = 0; memset(&C15, 0, sizeof C15); if (was) bank();
}

/*---------------------------------------------------------------- disk.c talks to it */
/* As the KERNAL would, but with the C64 stopped, and quicker */
/* It runs until it moves a line, or for so many cycles; the last ones may be too few
 * for the opcode that it is going to do */
static void move(int max) { D.ahead = 1; D.changed = 0; go(D.t + max); D.ahead = D.changed = 0; }
static int waitfor(int level, int max) { u32 e = D.t + max; while ((D.data | C15.data) != level) { if ((s32)(e - D.t) < 8) return 0; move(e - D.t); } return 1; }
static int send(int v, int eoi)
{
	int i;
	C15.data = 0; C15.clk = 0; D.cpu.idled = 0;
	if (!waitfor(0, 200000)) return 0;
	if (eoi) { if (!waitfor(1, 2000)) return 0; waitfor(0, 2000); }
	go(D.t + 20); C15.clk = 1; D.cpu.idled = 0; go(D.t + 20);
	for (i = 0; i < 8; i++) { C15.data = !(v >> i & 1); D.cpu.idled = 0; go(D.t + 40); C15.clk = 0; D.cpu.idled = 0; go(D.t + 40); C15.clk = 1; C15.data = 0; D.cpu.idled = 0; go(D.t + 20); }
	i = waitfor(1, 5000); go(D.t + 60); return i;
}
static void atn(int on) { D.cpu.idled = 0; D.atn = on; lines(); if ((D.v1.pcr & 1) == on) { D.v1.ifr |= 2; irq(); } }
int drive_command(int sec, const u8 *p, int n)
{
	int i, ok, c = C15.clk, d = C15.data;
	awake(1); C15.data = 0; C15.clk = 1; atn(1); waitfor(1, 5000); go(D.t + 1000);
	ok = send(0x28, 0) && send(sec, 0); atn(0); go(D.t + 100);
	for (i = 0; i < n && ok; i++) ok = send(p[i], i == n - 1);
	C15.clk = 1; atn(1); go(D.t + 1000); send(0x3f, 0); C15.clk = c; C15.data = d; atn(0);
	for (i = 0; i < 30 && (i < 5 || D.data); i++) go(D.t + 20);     /* the KERNAL waits a little here; the drive lets the bus go */
	D.want = D.t; D.last = c64_now(); return ok;
}
/* what a program did with a file, without the drive: now the drive does it too */
static void head(int a, int b) { C15.data = 0; C15.clk = 1; atn(1); waitfor(1, 5000); go(D.t + 1000); if (send(a, 0) && b) send(b, 0); }
static void tail(void) { atn(0); C15.clk = 0; C15.data = 0; D.cpu.idled = 0; go(D.t + 200); }
static int waitclk(int level, int max) { u32 e = D.t + max; while (D.clk != level) { if ((s32)(e - D.t) < 8) return 0; move(e - D.t); } return 1; }
void drive_replay(int sa, const u8 *name, int n, u32 want, int closed)
{
	int i, eoi = 0, k; u32 bytes = 0;
	awake(1); head(0x28, 0xf0 | sa); atn(0); go(D.t + 100);
	for (i = 0; i < n; i++) if (!send(name[i], i == n - 1)) break;
	C15.clk = 1; atn(1); go(D.t + 1000); send(0x3f, 0); tail();
	for (i = 0; i < 6000 && (i < 4 || !idle()); i++) go(D.t + 500);         /* it looks for it */
	if (want) { head(0x48, 0x60 | sa); C15.data = 1; C15.clk = 0; D.cpu.idled = 0; atn(0); waitclk(1, 400000);
	while (!eoi && bytes < want) {
		if (!waitclk(0, 3000000)) break;
		C15.data = 0; D.cpu.idled = 0;
		if (!waitclk(1, 400)) { eoi = 1; C15.data = 1; D.cpu.idled = 0; go(D.t + 300); C15.data = 0; D.cpu.idled = 0; if (!waitclk(1, 5000)) break; }
		for (k = 0; k < 8; k++) if (!waitclk(0, 5000) || !waitclk(1, 5000)) break;
		if (k < 8) break;
		C15.data = 1; D.cpu.idled = 0; go(D.t + 30); bytes++;
	}
	head(0x5f, 0); tail(); }
	if (closed) { head(0x28, 0xe0 | sa); C15.clk = 1; send(0x3f, 0); tail(); }
	drive_wait(2000000);
}
/* until its DOS is ready */
void drive_wait(u32 max) { u32 e = D.t + max; while ((s32)(e - D.t) > 0 && !idle()) go(D.t + 500); D.want = D.t; if (idle()) awake(0); }
/* links of the image are not the same: read this track again */
void drive_newtrack(void) { drive_flush(); D.loaded = -1; }
void drive_poke(int a, int v) { D.end = D.t + 1; D.cpu.cycles = 0; if (a < 0x800) D.mem[a] = v; else drive_write(a, v); }
/* the drive; the track that it has under the head is read again from the disk */
void drive_state(void)
{
	int on = D.mem != 0, loaded = D.loaded, half; ST(on); { u32 c = c64_now(); ST(c); if (st_load) ctime_set(c); } ST(C15);
	if (!on) { if (st_load && D.mem) { const u8 *rom = D.rom; int a = D.always; memset(&D, 0, sizeof D); D.rom = rom; D.always = a; D.loaded = -1; booted = 0; } return; }
	st_cpu(&D.cpu, cpud_getp, cpud_setp); st(D.mem, 0x800);
	ST(D.t); ST(D.end); ST(D.want); ST(D.last); ST(D.frac); ST(D.next); ST(D.period); ST(D.pos); ST(D.len); ST(D.motor); ST(D.sync); ST(D.so); ST(D.half); ST(loaded); ST(D.latch); ST(D.v1); ST(D.v2); ST(D.wptime);
	ST(D.atn); ST(D.clk); ST(D.data); ST(D.on); ST(D.awake); ST(D.seen); ST(D.watch); ST(D.ahead); ST(D.changed); ST(D.vt); ST(D.chgt); ST(D.old); ST(exact); ST(booted);
	if (!st_load) return;
	D.writing = D.gdirty = 0; D.loaded = -1;
	if (loaded > 0 && IMG.img) { half = D.half; D.half = loaded; load_track(); D.half = half; }
}
