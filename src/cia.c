/* cia.c - MOS 6526, one cycle after another (reference) */
#include <string.h>
#include "c64.h"
void cia_reset(struct cia *c) { u32 n = c->now; u8 o = c->old; memset(c, 0, sizeof *c); c->now = n; c->old = o; c->t[0].latch = c->t[1].latch = 0xffff; c->t[0].cnt = c->t[1].cnt = 0xffff; c->tod[3] = 1; c->line_t = NEVER; c->todnext = n - n % C.mains + C.mains; }

static void setline(struct cia *c, u32 t) { if (!c->line) { C.evok = 0; c->nxtok = 0; c->line = 1; c->line_t = t + 1; if (c == &C.c2 && !C.restore) { C.nmi = 1; C.nmi_t = t + 1; } } }

/* As in Wolfgang Lorenz's model of the chip: the count enable and the load go
 * through a chain of delays. feed: bits 0-3 count, load: bits 0-1. run: it ended
 * in the last cycle */
static inline int timer_tick(struct citimer *m, int count, u8 *cr)
{
	int under = 0;
	if (m->feed & 8) m->cnt--;
	if (!m->cnt && (m->feed & 4)) {
		under = 1; m->load |= 2;
		if ((*cr | m->delay) & 8) { *cr &= ~1; m->feed &= ~7; count = 0; }
	}
	if (m->load & 2) { m->cnt = m->latch; m->feed &= ~4; }
	m->feed = (m->feed << 1 & 14) | count;
	m->load = m->load << 1 & 2;
	m->run = under;
	m->delay = *cr;
	return under;
}

static void tod_tick(struct cia *c)
{
	u8 *t = c->tod;
	if (c->todstop) return;
	if (++c->todtick < (c->cra & 0x80 ? 5 : 6)) return;
	c->todtick = 0;
	t[0] = (t[0] + 1) & 15;
	if (t[0] == 10) { t[0] = 0;
		t[1] = (t[1] & 15) == 9 ? (t[1] & 0x70) + 16 : (t[1] & 0x70) | ((t[1] + 1) & 15);
		if (t[1] == 0x60) { t[1] = 0;
			t[2] = (t[2] & 15) == 9 ? (t[2] & 0x70) + 16 : (t[2] & 0x70) | ((t[2] + 1) & 15);
			if (t[2] == 0x60) { u8 pm = t[3] & 0x80, h = t[3] & 0x1f; t[2] = 0;
				if (h == 0x11) pm ^= 0x80; h = h == 0x12 ? 1 : h == 9 ? 0x10 : (h & 0x10) | ((h + 1) & 15); t[3] = pm | h; } } }
	if (!memcmp(t, c->alarm, 4)) c->icr |= 4;
}

/* A timer with a short period and nobody looking: if it is as it was one period
 * ago, a lot of periods at once */
static void periods(struct cia *c, u32 t, int i, struct citimer *was, u32 p)
{
	struct citimer *m = &c->t[i], *o = &c->t[1 - i]; u32 k = (t - c->now) / p, n = (c->todnext - c->now - 1) / p; int cas = (c->crb & 0x61) == 0x41;
	if (m->cnt != was->cnt || m->feed != was->feed || m->load != was->load || m->delay != was->delay || m->run != was->run || m->latch != was->latch) return;
	if (c->icr1 || !(c->line || !(c->icr & c->mask & 31)) || c->sdrbits || o->load || o->run || o->delay != (i ? c->cra : c->crb)) return;
	if (n < k) k = n;
	if (!i && cas) {        /* the other one counts them */
		if (o->feed || o->cnt < 4) return;
		if (k > (u32)o->cnt - 3) k = o->cnt - 3;
		o->cnt -= k;
	} else if (((i ? c->cra & 0x21 : c->crb & 0x61)) == 1) {
		if (o->feed != 15 || o->cnt < 2 * p) return;
		if (k > o->cnt / p - 1) k = o->cnt / p - 1;
		o->cnt -= k * p;
	} else if (o->feed) return;
	c->now += k * p; if (k & 1) m->pb ^= 1;
}

/* Nothing but counting from the last time to t: programs ask all the time, and
 * most of the times the answer needs no work */
static inline int quiet(const struct cia *c, u32 d)
{
	const struct citimer *a = &c->t[0], *b = &c->t[1];
	if (c->icr1 || a->load || b->load || d + 1 >= c->todnext - c->now) return 0;
	if ((c->cra & 0x21) == 1) { if (a->feed != 15 || d + 1 >= a->cnt) return 0; } else if (a->feed) return 0;
	if ((c->crb & 0x61) == 1) { if (b->feed != 15 || d + 1 >= b->cnt) return 0; } else if (b->feed) return 0;
	return 1;
}
static void sync(struct cia *c, u32 t);
void cia_sync(struct cia *c, u32 t)
{
	int i; u32 d = t - c->now;
	if ((s32)d <= 0) return;
	if ((c->line || !(c->icr & c->mask & 31)) && quiet(c, d)) {
		if (c->t[0].feed) c->t[0].cnt -= d; if (c->t[1].feed) c->t[1].cnt -= d;
		c->t[0].run = c->t[1].run = 0; c->t[0].delay = c->cra; c->t[1].delay = c->crb; c->now = t; return;
	}
	{       /* timer A gets to zero once, all alone: the interrupt of the samples, thousands of times per second. As wrap() and then quiet() */
		struct citimer *m = &c->t[0], *o = &c->t[1]; u32 k = m->cnt;
		if ((c->cra & 0x29) == 1 && d > k && d - k < m->latch && k && m->feed == 15 && !(m->load | o->load | o->feed | (c->crb & 1) | (m->delay & 8)) && !c->icr1 && !c->sdrbits
			&& (c->line || !(c->icr & c->mask & 31)) && d + 1 < c->todnext - c->now) {
			m->cnt = m->latch - (d - k - 1); m->run = o->run = 0; m->delay = c->cra; o->delay = c->crb; m->pb ^= 1; c->icr |= 1;
			if ((c->mask & 1) && !c->line) setline(c, c->now + k);
			c->now = t; return;
		}
	}
	for (i = 0; i < 2; i++) {
		u32 p = c->t[i].latch + 1;
		if ((i ? c->crb & 0x69 : c->cra & 0x29) == 1 && p < 40 && (s32)(t - c->now) > (s32)(6 * p + 40)) {
			struct citimer was;
			sync(c, c->now + p + 12); was = c->t[i]; sync(c, c->now + p);
			while ((s32)(t - c->now) > (s32)(4 * p + 8)) { u32 b = c->now; periods(c, t, i, &was, p); if (c->now == b || (s32)(t - c->now) <= (s32)(4 * p + 40)) break; sync(c, c->now + p + 12); was = c->t[i]; sync(c, c->now + p); }
		}
	}
	sync(c, t);
}
/* A timer that counts without a stop gets to zero, and starts again: it is always
 * the same two cycles of timer_tick(). With nothing else near, all at once */
static inline int wrap(struct cia *c, u32 t, int i)
{
	struct citimer *m = &c->t[i], *o = &c->t[1 - i]; u32 k = m->cnt, d = t - c->now; u8 cr = i ? c->crb : c->cra, ocr = i ? c->cra : c->crb;
	if ((cr & (i ? 0x69 : 0x29)) != 1 || d < k + 1 || !k || m->feed != 15 || m->load || m->delay & 8 || m->latch < 2) return 0;
	if (c->icr1 || !(c->line || !(c->icr & c->mask & 31)) || o->load || c->todnext - c->now <= k + 2 || (!i && ((c->crb & 0x41) == 0x41 || c->sdrbits))) return 0;
	if ((ocr & (i ? 0x21 : 0x61)) == 1) { if (o->feed != 15 || o->cnt <= k + 2) return 0; o->cnt -= k + 1; } else if (o->feed) return 0;
	o->run = 0; o->delay = ocr; m->run = 0; m->delay = cr; m->cnt = m->latch; m->pb ^= 1;
	c->icr |= 1 << i; c->now += k + 1;
	if ((c->icr & c->mask & 31) && !c->line) setline(c, c->now - 1);
	/* and whole periods more, if nobody looks: all is as it was already */
	k = m->latch + 1; d = t - c->now;
	if (d > 2 * k) {
		u32 q = c->todnext - c->now - 2, n;
		if (d < q) q = d;
		if (o->feed && o->cnt < q + 2) q = o->cnt > 2 ? o->cnt - 2 : 0;
		n = q / k;
		if (n) { c->now += n * k; m->pb ^= n & 1; if (o->feed) o->cnt -= n * k; }
	}
	return 1;
}
static void sync(struct cia *c, u32 t)
{
	while ((s32)(t - c->now) > 0) {
		if (((c->cra & 1) && wrap(c, t, 0)) || ((c->crb & 1) && wrap(c, t, 1))) continue;
		{
		int ua, ub, irq = c->icr1;
		/* nothing but counting until just before the next underflow: all at once */
		{ struct citimer *a = &c->t[0], *b = &c->t[1]; int ra = (c->cra & 0x21) == 1, rb = (c->crb & 0x61) == 1; u32 n = t - c->now;
		  if (!a->load && !b->load && a->feed == (ra ? 15 : 0) && b->feed == (rb ? 15 : 0) && !c->icr1 && (c->line || !(c->icr & c->mask & 31))) {
			u32 m = c->todnext - c->now - 1;
			if (n > m) n = m;
			if (ra && n >= a->cnt) n = a->cnt ? a->cnt - 1 : 0;
			if (rb && n >= b->cnt) n = b->cnt ? b->cnt - 1 : 0;
			if (n > 0) { if (ra) a->cnt -= n; if (rb) b->cnt -= n; c->now += n; a->run = b->run = 0; a->delay = c->cra; b->delay = c->crb; continue; }
		  } }
		c->icr1 = 0;
		ua = timer_tick(&c->t[0], (c->cra & 0x21) == 1, &c->cra);
		if (ua) {
			c->t[0].pb ^= 1; c->icr |= 1;
			if ((c->crb & 0x41) == 0x41) c->t[1].feed |= 2;
			if ((c->cra & 0x40) && c->sdrbits && !--c->sdrbits) c->icr |= 8;
		}
		ub = timer_tick(&c->t[1], (c->crb & 0x61) == 1, &c->crb);
		if (ub) { c->t[1].pb ^= 1; c->icr |= 2; }
		if (irq) setline(c, c->now);
		if ((c->icr & c->mask & 31) && !c->line) c->icr1 = 1;
		c->now++;
		if (c->now == c->todnext) { c->todnext += C.mains; tod_tick(c); }
		}
	}
}

/* A bound for the next time when the line may change by itself */
u32 cia_next(struct cia *c)
{
	u32 n = NEVER; int i;
	if (c->line) return c->now + NEVER;
	if (c->icr & c->mask) return c->now + 1;
	for (i = 0; i < 2; i++) if ((c->mask & (1 << i)) && ((i ? c->crb : c->cra) & 1)) {
		int cas = i && (c->crb & 0x40); u32 d = cas ? (c->t[1].cnt > 1 ? 60 : c->t[0].cnt) : c->t[i].cnt;
		if (c->t[i].load && c->t[i].latch < d) d = c->t[i].latch;
		if (!cas && c->t[i].feed == 15 && !c->t[i].load) d++;       /* the line moves one cycle after the zero */
		if (d < n) n = d;
	}
	if (c->mask & 12) { if (n > 60) n = 60; }
	return c->now + (n ? n : 1);
}

int cia_read(struct cia *c, int r, u32 t)
{
	int v;
	r &= 15;
	if (r >= 14) { v = r & 1 ? c->crb : c->cra; if (!(v & 8) || !(v & 1)) return v & ~0x10; }      /* it only stops by itself in one shot mode */
	else if (r == 13) { if (!(c->icr | c->line) && quiet(c, t - c->now)) return 0; }
	else if (r >= 4 && r < 8 && quiet(c, t - c->now)) { const struct citimer *m = &c->t[r >> 1 & 1]; v = m->cnt - (m->feed ? t - c->now : 0); return r & 1 ? v >> 8 & 255 : v & 255; }
	cia_sync(c, t);
	switch (r & 15) {
	case 4: return c->t[0].cnt & 255; case 5: return c->t[0].cnt >> 8;
	case 6: return c->t[1].cnt & 255; case 7: return c->t[1].cnt >> 8;
	case 8: v = (c->todlatch ? c->todl : c->tod)[0]; c->todlatch = 0; return v;
	case 9: return (c->todlatch ? c->todl : c->tod)[1]; case 10: return (c->todlatch ? c->todl : c->tod)[2];
	case 11: if (!c->todlatch) { memcpy(c->todl, c->tod, 4); c->todlatch = 1; } return c->todl[3];
	case 12: return c->sdr;
	case 13: v = c->icr | (c->line ? 0x80 : 0); if (!(v | c->icr1)) return 0; c->icr = 0; c->line = 0; c->line_t = NEVER; c->icr1 = 0; c->nxtok = 0; c64_irqsched(); return v;
	case 14: return c->cra & ~0x10; case 15: return c->crb & ~0x10;
	}
	return 0xff;
}

void cia_write(struct cia *c, int r, int v, u32 t)
{
	r &= 15;
	switch (r & 15) { case 0: c->pra = v; return; case 1: c->prb = v; return; case 2: c->ddra = v; return; case 3: c->ddrb = v; return; }      /* the ports have nothing to do with the timers */
	cia_sync(c, t);
	switch (r & 15) {
	case 4: case 6: c->t[(r >> 1) & 1].latch = (c->t[(r >> 1) & 1].latch & 0xff00) | v; if (c->t[(r >> 1) & 1].load & 2) c->t[(r >> 1) & 1].cnt = c->t[(r >> 1) & 1].latch; break;
	case 5: case 7: { struct citimer *m = &c->t[(r >> 1) & 1]; m->latch = (m->latch & 255) | v << 8; if (!((r == 7 ? c->crb : c->cra) & 1)) m->load |= 1; else if (m->load & 2) m->cnt = m->latch; break; }
	case 8: case 9: case 10: case 11: { u8 *p = c->crb & 0x80 ? c->alarm : c->tod; static const u8 mk[4] = { 15, 127, 127, 0x9f };
		v &= mk[r & 3]; if ((r & 3) == 3 && !(c->crb & 0x80) && (v & 31) == 0x12) v ^= 0x80;
		p[r & 3] = v; if (!(c->crb & 0x80)) { if ((r & 3) == 3) c->todstop = 1; if (!(r & 3)) { c->todstop = 0; c->todtick = 0; } }
		if (!memcmp(c->tod, c->alarm, 4)) c->icr |= 4; break; }
	case 12: c->sdr = v; if (c->cra & 0x40) c->sdrbits = c->sdrbits > 0 ? c->sdrbits + 16 : 16; break;
	case 13: if (v & 0x80) c->mask |= v & 31; else c->mask &= ~v; break;
	case 14: case 15: { struct citimer *m = &c->t[r & 1]; u8 *cr = r & 1 ? &c->crb : &c->cra;
		if ((v & 1) && !(*cr & 1)) m->pb = 1;
		*cr = v; if (v & 0x10) m->load |= 1;
		if ((v & (r & 1 ? 0x61 : 0x21)) == 1) m->feed |= 3; else m->feed &= ~3;
		break; }
	}
	r &= 15; if (r >= 4 && (c->mask || (r & 15) == 13)) { c->nxtok = 0; c64_irqsched(); }       /* the ports change nothing */
}
void cia_state(struct cia *c)
{
	ST(c->pra); ST(c->prb); ST(c->ddra); ST(c->ddrb); ST(c->icr); ST(c->mask); ST(c->cra); ST(c->crb); ST(c->sdr); ST(c->line); ST(c->old); ST(c->t); ST(c->now); ST(c->line_t); ST(c->icr1);
	ST(c->tod); ST(c->alarm); ST(c->todl); ST(c->todlatch); ST(c->todstop); ST(c->todtick); ST(c->sdrsh); ST(c->sdrbits); ST(c->cnt1); ST(c->todnext);
}
