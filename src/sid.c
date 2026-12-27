/* sid.c - the SID made by the 68060: three voices with their envelopes, no
 * filters and no ring modulation
 *
 * It makes a whole frame of sound at once, from what the program wrote and when.
 * Each voice is made in pieces as long as possible, those in which nothing
 * changes, by the loops of sidwave.asm: at four times the rate of the output, or
 * twice if it is high, to keep the edges clean. */
#include <string.h>
#include "c64.h"
#include "sid.h"
void sid_saw(s32 *, u32, u32 *, u32, u32); void sid_tri(s32 *, u32, u32 *, u32, u32);
void sid_pulse(s32 *, u32, u32 *, u32, u32, u32); void sid_noise(s32 *, u32, u32 *, u32, u32, u32 *);
void sid_mix4(const s32 *, short *, u32, s32, s32 *); void sid_mix2(const s32 *, short *, u32, s32, s32 *);

enum { ATTACK, DECAY, RELEASE };
static struct voice { u32 phase, inc, start, width, lfsr; int freq, ctl, ad, sr; int state, env, count, exp; } V[3];
static u32 cps, subcyc; static int over, model, vol; static u32 now, rest; static s32 dc; static s32 buf[64 * 4];
static const u16 rate[16] = { 9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251 };    /* cycles for a step */

/* ---- envelope ------------------------------------------------------------------ */
static inline int period(const struct voice *v) { return rate[v->state == ATTACK ? v->ad >> 4 : v->state == DECAY ? v->ad & 15 : v->sr & 15]; }
static inline int still(const struct voice *v) { return v->state != ATTACK && (!v->env || (v->state == DECAY && v->env == (v->sr >> 4) * 17)); }
/* cycles until the next step. The counter has 15 bits and only looks if it is equal:
 * if it is already further, it goes all the way round, as in the chip */
static inline int left(const struct voice *v) { int n = period(v) - v->count; return n > 0 ? n : n + 0x8000; }
static void envelope(struct voice *v, int cyc)
{
	int n, p, m, e, k, th, s;
	while (cyc >= (n = left(v))) {
		cyc -= n; v->count = 0; p = period(v);
		if (still(v)) { if (cyc >= p) cyc %= p; continue; }
		m = cyc < p ? 1 : cyc < 2 * p ? 2 : 1 + cyc / p;        /* the steps that there are, all at once until something is different */
		e = v->env;
		if (v->state == ATTACK) {
			s = 255 - e; if (s < 1) s = 1; if (s > m) s = m;
			v->exp = 0; e += s; if (e >= 255) { e = 255; v->state = DECAY; }
		} else {
			if (e > 93) k = 1, th = 93; else if (e > 54) k = 2, th = 54; else if (e > 26) k = 4, th = 26; else if (e > 14) k = 8, th = 14; else if (e > 6) k = 16, th = 6; else k = 30, th = 0;
			if (v->state == DECAY && (n = (v->sr >> 4) * 17) < e && n > th) th = n;
			if (v->exp >= k) v->exp = k - 1;
			s = (e - th) * k - v->exp; if (s < 1) s = 1; if (s > m) s = m;
			if (k == 1) e -= s, v->exp = 0; else { n = v->exp + s; if (n >= k) { e -= n / k; n %= k; } v->exp = n; }
		}
		v->env = e; cyc -= (s - 1) * p;
	}
	v->count += cyc;
}

/* ---- registers ------------------------------------------------------------------- */
static const u8 kind[21] = { 0,1,2,3,4,5,6,0,1,2,3,4,5,6,0,1,2,3,4,5,6 }, whose[21] = { 0,0,0,0,0,0,0,1,1,1,1,1,1,1,2,2,2,2,2,2,2 };      /* a division is slow */
static void set(int r, int x)
{
	struct voice *v; int k;
	if (r > 20) return;             /* the filter */
	v = V + whose[r]; k = kind[r];
	if (k == 4 && !((x ^ v->ctl) & 1) && !(x & 8) && x < 0xf0) { v->ctl = x; return; }
	switch (k) {
	case 0: case 1: v->freq = k ? (v->freq & 255) | x << 8 : (v->freq & 0xff00) | x; v->inc = (u32)v->freq * (subcyc >> 4) >> 4; break;
	case 2: v->width = (v->width & 0xf0000000) | (u32)x << 20; break;
	case 3: v->width = (v->width & 0x0ff00000) | (u32)x << 28; break;
	case 4:
		if ((x ^ v->ctl) & 1) v->state = x & 1 ? ATTACK : RELEASE;
		if (x & 8) { v->phase = 0; v->lfsr = 0x7ffff8; } else if (x >= 0xf0) v->lfsr = 0;       /* the noise with all the others: it goes dumb */
		v->ctl = x; break;
	case 5: v->ad = x; break;
	case 6: v->sr = x; break;
	}
}

/* ---- a voice ---------------------------------------------------------------------- */
static void both(struct voice *v, s32 *b, u32 n, u32 inc)       /* several waveforms: the bits that all have */
{
	u32 p = v->phase; int w = v->ctl >> 4, e = v->env;
	do {
		int x = 0xfff, s; p += inc; s = p >> 20;
		if (w & 1) x &= (s & 0x800 ? ~s << 1 : s << 1) & 0xfff;
		if (w & 2) x &= s;
		if ((w & 4) && p < v->width) x = 0;
		x &= model ? x : x >> 1;        /* the bits next to them pull, more in the old one */
		*b++ += ((x << 4) - 0x8000) * e;
	} while (--n);
	v->phase = p;
}
static void wave(struct voice *v, s32 *b, u32 n, u32 inc)
{
	int e = v->env;
	if (!e || !(v->ctl & 0xf0)) {   /* nothing to hear, but it goes on */
		if ((v->ctl & 0x80) && inc) { u32 k = (v->phase + 0x08000000) >> 28, m = n * (inc >> 8); m = ((v->phase + 0x08000000) >> 8) + m; k = (m >> 20) - k; while (k--) v->lfsr = v->lfsr << 1 | ((v->lfsr >> 22 ^ v->lfsr >> 17) & 1); }
		v->phase += n * inc; return;
	}
	switch (v->ctl >> 4) {
	case 1: sid_tri(b, n, &v->phase, inc, e); break;
	case 2: sid_saw(b, n, &v->phase, inc, e); break;
	case 4: if (v->ctl & 8) { do *b++ += e << 15; while (--n); break; } sid_pulse(b, n, &v->phase, inc, e, v->width); break;
	case 8: sid_noise(b, n, &v->phase, inc, e, &v->lfsr); break;
	case 3: case 5: case 6: case 7: both(v, b, n, inc); break;
	default: v->phase += n * inc;   /* noise with others: it goes dumb */
	}
}
/* n samples of the voice; the phase of the one that it follows started at `lead' */
static void render(int i, int n)
{
	struct voice *v = V + i, *m = V + (i + 2) % 3; s32 *b = buf; u32 lead = m->start, minc = m->ctl & 8 ? 0 : m->inc, inc = v->ctl & 8 ? 0 : v->inc, last = 0, at = 0;
	int sync = (v->ctl & 2) && minc && inc;
	while (n) {
		int k = n, c; u32 s;
		if (!still(v)) { k = ((u32)left(v) << 8) / (cps >> 8); if (k < 2) k = 2; if (k > n) k = n; }     /* until the envelope moves */
		n -= k; s = k * over;
		if (!sync) wave(v, b, s, inc), b += s;
		else while (s) {        /* it starts again when the other one goes over the half */
			u32 t = (0x80000000u - lead - 1) / minc + 1;
			if (t > s) { wave(v, b, s, inc); b += s; lead += s * minc; break; }
			if (t > 1) { wave(v, b, t - 1, inc); b += t - 1; }
			lead += t * minc; s -= t;
			{ u32 f = (lead - 0x80000000u) >> 8, q = minc >> 8; f = q ? (f << 8) / q : 0; if (f > 255) f = 255; v->phase = f * (inc >> 8) - inc; }
			wave(v, b, 1, inc); b++;
		}
		at += k * cps; c = (at >> 16) - last; last = at >> 16; envelope(v, c);
	}
}

static inline int level(const struct voice *v)
{
	int s = v->phase >> 20, w = v->ctl >> 4, x = 0xfff;
	if (!w || !v->env) return 0;
	if (w & 8) return (w > 8 || !v->lfsr ? -0x800 : 0) * v->env;
	if (w & 1) x &= (s & 0x800 ? ~s << 1 : s << 1) & 0xfff;
	if (w & 2) x &= s;
	if ((w & 4) && v->phase < v->width && !(v->ctl & 8)) x = 0;
	if (w != 1 && w != 2 && w != 4) x &= model ? x : x >> 1;
	return (x - 0x800) * v->env;
}
static u32 clk;
static inline void later(u32 t)
{
	int d = t - clk; struct voice *v;
	if (d <= 0) return;
	for (v = V; v < V + 3; v++) { if (!(v->ctl & 8)) v->phase += (u32)(v->freq * d) << 8; if (!still(v)) envelope(v, d); }
	clk = t;
}
/* The samples of sid_make() are not whole cycles, so its phases go away little by
 * little. These are exact: who talks with the waveforms counts on them */
static struct { u32 phase; u16 freq; u8 test; } X[3]; static u32 xclk;
static void exact(u32 from, u32 to, u32 c1)
{
	int i, d;
	for (; from != to; from++) {
		const struct sidev *e = &sidq[from & (SIDQ - 1)]; int k = e->reg > 20 ? 9 : kind[e->reg];
		if (k > 1 && (k != 4 || (!(e->val & 8) && !X[whose[e->reg]].test))) continue;
		if ((d = e->t - xclk) > 0) { for (i = 0; i < 3; i++) if (!X[i].test) X[i].phase += (X[i].freq << 8) * d; xclk = e->t; }
		i = whose[e->reg]; if (!k) X[i].freq = (X[i].freq & 0xff00) | e->val; else if (k == 1) X[i].freq = (X[i].freq & 255) | e->val << 8; else if ((X[i].test = e->val & 8)) X[i].phase = 0;
	}
	if ((d = c1 - xclk) > 0) { for (i = 0; i < 3; i++) if (!X[i].test) X[i].phase += (X[i].freq << 8) * d; xclk = c1; }
}
/* does a program talk with the waveforms? See sid_follow() */
static int talks(u32 c1)
{
	u32 k; int n[3] = { 0, 0, 0 };
	if (sidq_head - sidq_tail < 60) return 0;
	for (k = sidq_tail; k != sidq_head && (s32)(sidq[k & (SIDQ - 1)].t - c1) < 0; k++) { int r = sidq[k & (SIDQ - 1)].reg; if (r == 4) n[0]++; else if (r == 11) n[1]++; else if (r == 18) n[2]++; }
	return n[0] >= 60 || n[1] >= 60 || n[2] >= 60;
}

/* ---- all of it ----------------------------------------------------------------------- */
void sid_open(u32 r, int m)
{
	model = m; over = r > 40000 ? 2 : 4;
	cps = (u32)(((unsigned long long)985248 << 16) / r); subcyc = cps / over;
	memset(V, 0, sizeof V); V[0].lfsr = V[1].lfsr = V[2].lfsr = 0x7ffff8; dc = 0; rest = 0; vol = 0;
}
void sid_state(const u8 *r, u32 c) { int i; for (i = 0; i < 21; i++) set(i, r[i]); if (vol != (r[24] & 15)) { vol = r[24] & 15; dc = 0; } now = xclk = c; rest = 0; for (i = 0; i < 3; i++) { X[i].phase = V[i].phase; X[i].freq = V[i].freq; X[i].test = V[i].ctl & 8; } }
int sid_make(u32 c1, short *out, int volume, int trim)
{
	u32 step = cps + trim * (s32)(cps >> 8), t = 0; int n, i, k, done = 0, q = 0, fine; u32 len = c1 - now;
	if (len > 32000) { now = c1 - 32000; len = 32000; }
	n = ((len << 16) + rest) / step & ~1; if (n > SID_MOST) n = SID_MOST;
	{ u32 from = sidq_tail, to = from; while (to != sidq_head && (s32)(sidq[to & (SIDQ - 1)].t - c1) < 0) to++;
	if ((fine = talks(c1))) { clk = now; for (i = 0; i < 3; i++) V[i].phase = X[i].phase; }
	exact(from, to, c1); }
	while (done < n) {
		int m = n - done, p;
		if (fine) {             /* each change in its cycle */
			s32 *b = buf; u32 c = t; if (m > 64) m = 64;
			for (k = m; k; k--) {
				u32 w = now + ((c += step) >> 16); s32 x;
				while (sidq_tail != sidq_head && (s32)(sidq[sidq_tail & (SIDQ - 1)].t - w) <= 0) { struct sidev *e = &sidq[sidq_tail & (SIDQ - 1)]; later(e->t); set(e->reg, e->val); sidq_tail++; }
				later(w); x = (level(V) + level(V + 1) + level(V + 2)) << 4; *b++ = x; *b++ = x; if (over == 4) { *b++ = x; *b++ = x; }
			}
			goto volume;
		}
		/* what was written until now, and how long until the next one */
		while (sidq_tail != sidq_head) {
			struct sidev *e = &sidq[sidq_tail & (SIDQ - 1)]; s32 d = e->t - now - (t >> 16);
			if (d >= (s32)(step >> 16)) { d = ((u32)d << 8) / (step >> 8); if (d < 1) d = 1; if (d < m) m = d; break; }
			set(e->reg, e->val); sidq_tail++;
		}
		if (m > 64) m = 64;
		memset(buf, 0, m * over * 4);
		for (i = 0; i < 3; i++) V[i].start = V[i].phase;
		for (i = 0; i < 3; i++) render(i, m);
volume:	for (k = 0; k < m; k = p) {     /* the volume can move much faster */
			p = m;
			while (q < volq_n) {
				s32 d = volq[q].t - now - ((t + k * step) >> 16);
				if (d >= (s32)(step >> 16)) { d = ((u32)d << 8) / (step >> 8); if (d < 1) d = 1; if (k + d < p) p = k + d; break; }
				vol = volq[q++].val & 15;
			}
			(over == 4 ? sid_mix4 : sid_mix2)(buf + k * over, out, p - k, vol * volume, &dc); out += p - k;
		}
		done += m; t += m * step;
	}
	while (sidq_tail != sidq_head && (s32)(sidq[sidq_tail & (SIDQ - 1)].t - c1) < 0) { struct sidev *e = &sidq[sidq_tail & (SIDQ - 1)]; set(e->reg, e->val); sidq_tail++; }
	if (volq_n) vol = volq[volq_n - 1].val & 15;
	rest = (len << 16) + rest - n * step; now = c1; return n;
}

/* ---- voices made with the waveforms ---------------------------------------------------- */
/* Some programs talk without the volume: thousands of times per second they choose
 * the waveform that has now the level that they want. For a card, that needs an
 * interrupt for each one. So here is what the voices would give, in a sample of n
 * bytes; or only where they are, if n is 0. The events are not
 * taken out; it returns the first one after c1 */
u32 sid_follow(u32 c1, u32 from, u32 to, signed char *out, int n, int voices)
{
	static s32 dcw; u32 c0 = clk = now, step = n ? ((c1 - c0) << 8) / (n * 2) : 0, c = 0; int i, j, k;
	for (i = 0; i <= n; i++) {      /* two points for each sample */
		s32 s = 0;
		for (j = 0; j < 2; j++) {
			u32 t; if (i == n) t = c1; else { c += step; t = c0 + (c >> 8); }
			while (from != to && (s32)(sidq[from & (SIDQ - 1)].t - t) <= 0) { const struct sidev *e = &sidq[from++ & (SIDQ - 1)]; later(e->t); set(e->reg, e->val); }
			later(t); if (i == n) { now = c1; return from; }
			for (k = 0; k < 3; k++) if (voices >> k & 1) s += level(V + k);
		}
		s >>= 6; dcw += (s - dcw) >> 7; s = (s - dcw) * 15 >> 11; out[i] = s > 127 ? 127 : s < -128 ? -128 : s;
	}
	return from;
}
