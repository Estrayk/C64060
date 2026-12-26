/* cards.c - a real SID out of the Trinity: USBSID-Pico, SIDBlaster-USB, AmigaSID
 *
 * The two of USB go through poseidon.library. What the C64 writes in a frame is
 * sent when the frame is done, and has to sound a frame later. It is the card who
 * waits between two writes:
 * - USBSID-Pico: each write has the cycles to wait before it. A packet is 64
 *   bytes: a header with the number of bytes, and up to 15 writes of 4 bytes.
 * - SIDBlaster: it can't wait, but its serial line needs 40 microseconds for each
 *   write. To wait, a register is written again with what it already has.
 * So we only need to know until when the card is busy, to say how much to wait.
 * Nothing here waits for the card: if it goes behind, what doesn't fit is left
 * out, and the next time it gets all the registers.
 *
 * AmigaSID: a Zorro II card without autoconfig, at $EE0000. It doesn't look if it
 * is read or written, so a read would write rubbish: it is never read. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <exec/execbase.h>
#include <exec/libraries.h>
#include <utility/hooks.h>
#include <utility/tagitem.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include "../src/c64.h"
#include "sound.h"
#include "cards.h"

const char *card_why = ""; u32 card_sent, card_bytes, card_errors, card_gaps, card_late, card_ahead; volatile int card_gone;

/* ---- the report, for those who have the card ------------------------------------ */
char *card_log; int card_logn;
#define LOGSIZE 65536
static void say(const char *f, ...) { va_list a; if (!card_log || card_logn > LOGSIZE - 512) return; va_start(a, f); card_logn += vsprintf(card_log + card_logn, f, a); va_end(a); }
int card_report(void) { return card_log || (card_log = AllocVec(LOGSIZE, MEMF_ANY | MEMF_CLEAR)) != 0; }
static void dump(const u8 *p, int n) { int i; for (i = 0; i < n; i++) say("%02x%s", p[i], (i & 31) == 31 || i == n - 1 ? "\n" : " "); }

/* ---- poseidon.library ----------------------------------------------------------- */
/* never inline: the compiler could want a6 for the caller */
#define NOINLINE __attribute__((noinline))
static struct Library *PsdBase;
#define A6 register struct Library *a6 __asm("a6") = PsdBase
static NOINLINE void psdLockReadPBase(void) { A6; __asm volatile("jsr -48(%%a6)" : : "r"(a6) : "d0", "d1", "a0", "a1", "cc", "memory"); }
static NOINLINE void psdUnlockPBase(void) { A6; __asm volatile("jsr -54(%%a6)" : : "r"(a6) : "d0", "d1", "a0", "a1", "cc", "memory"); }
static NOINLINE void a0call(int which, APTR p)
{
	A6; register APTR a0 __asm("a0") = p;
	if (which == 0) __asm volatile("jsr -102(%%a6)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory");
	else if (which == 1) __asm volatile("jsr -114(%%a6)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory");
	else if (which == 2) __asm volatile("jsr -276(%%a6)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory");
	else __asm volatile("jsr -306(%%a6)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory");
}
#define psdLockReadDevice(p) a0call(0, p)
#define psdUnlockDevice(p) a0call(1, p)
#define psdReleaseAppBinding(p) a0call(2, p)
#define psdReleaseIfBinding(p) a0call(3, p)
static NOINLINE void psdGetAttrsA(ULONG type, APTR p, struct TagItem *t) { A6; register ULONG d0 __asm("d0") = type; register APTR a0 __asm("a0") = p; register struct TagItem *a1 __asm("a1") = t; __asm volatile("jsr -132(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory"); }
static NOINLINE void psdSetAttrsA(ULONG type, APTR p, struct TagItem *t) { A6; register ULONG d0 __asm("d0") = type; register APTR a0 __asm("a0") = p; register struct TagItem *a1 __asm("a1") = t; __asm volatile("jsr -138(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory"); }
static NOINLINE APTR psdAllocPipe(APTR pd, struct MsgPort *mp, APTR ep) { A6; register APTR a0 __asm("a0") = pd; register struct MsgPort *a1 __asm("a1") = mp; register APTR a2 __asm("a2") = ep; register APTR d0 __asm("d0"); __asm volatile("jsr -144(%%a6)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory"); return d0; }
static NOINLINE void psdFreePipe(APTR pp) { A6; register APTR a1 __asm("a1") = pp; __asm volatile("jsr -150(%%a6)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
static NOINLINE void psdPipeSetup(APTR pp, ULONG rt, ULONG rq, ULONG val, ULONG idx) { A6; register APTR a1 __asm("a1") = pp; register ULONG d0 __asm("d0") = rt; register ULONG d1 __asm("d1") = rq; register ULONG d2 __asm("d2") = val; register ULONG d3 __asm("d3") = idx; __asm volatile("jsr -156(%%a6)" : "+r"(a1), "+r"(d0), "+r"(d1) : "r"(d2), "r"(d3), "r"(a6) : "a0", "cc", "memory"); }
static NOINLINE LONG psdDoPipe(APTR pp, APTR p, ULONG n) { A6; register APTR a1 __asm("a1") = pp; register APTR a0 __asm("a0") = p; register ULONG d0 __asm("d0") = n; __asm volatile("jsr -162(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory"); return d0; }
static NOINLINE void psdSendPipe(APTR pp, APTR p, ULONG n) { A6; register APTR a1 __asm("a1") = pp; register APTR a0 __asm("a0") = p; register ULONG d0 __asm("d0") = n; __asm volatile("jsr -168(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory"); }
static NOINLINE void psdAbortPipe(APTR pp) { A6; register APTR a1 __asm("a1") = pp; __asm volatile("jsr -174(%%a6)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
static NOINLINE LONG psdWaitPipe(APTR pp) { A6; register APTR a1 __asm("a1") = pp; register LONG d0 __asm("d0"); __asm volatile("jsr -180(%%a6)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0; }
static NOINLINE APTR psdFindDeviceA(APTR pd, struct TagItem *t) { A6; register APTR a0 __asm("a0") = pd; register struct TagItem *a1 __asm("a1") = t; register APTR d0 __asm("d0"); __asm volatile("jsr -264(%%a6)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory"); return d0; }
static NOINLINE APTR psdClaimAppBindingA(struct TagItem *t) { A6; register struct TagItem *a1 __asm("a1") = t; register APTR d0 __asm("d0"); __asm volatile("jsr -270(%%a6)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0; }
static NOINLINE APTR psdFindInterfaceA(APTR pd, APTR pif, struct TagItem *t) { A6; register APTR a0 __asm("a0") = pd; register APTR a2 __asm("a2") = pif; register struct TagItem *a1 __asm("a1") = t; register APTR d0 __asm("d0"); __asm volatile("jsr -396(%%a6)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory"); return d0; }
static NOINLINE APTR psdFindEndpointA(APTR pif, APTR pep, struct TagItem *t) { A6; register APTR a0 __asm("a0") = pif; register APTR a2 __asm("a2") = pep; register struct TagItem *a1 __asm("a1") = t; register APTR d0 __asm("d0"); __asm volatile("jsr -402(%%a6)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory"); return d0; }
static NOINLINE APTR psdCheckPipe(APTR pp) { A6; register APTR a1 __asm("a1") = pp; register APTR d0 __asm("d0"); __asm volatile("jsr -426(%%a6)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0; }
enum { PGA_DEVICE = 4, PGA_INTERFACE = 6, PGA_PIPE = 9 };
#define DA_VENDOR   (TAG_USER + 42 + 0x19)
#define DA_PRODUCT  (TAG_USER + 42 + 0x1a)
#define DA_MAKER    (TAG_USER + 42 + 0x1b)
#define DA_NAME     (TAG_USER + 42 + 0x1c)
#define DA_BINDING  (TAG_USER + 42 + 0x1f)
#define IFA_CLASS   (TAG_USER + 4711 + 0x12)
#define IFA_BINDING (TAG_USER + 4711 + 0x17)
#define EA_ISIN     (TAG_USER + 1138 + 0x01)
#define EA_TYPE     (TAG_USER + 1138 + 0x11)
#define PPA_NOZERO  (TAG_USER + 1234 + 0x07)
#define PPA_NAK     (TAG_USER + 1234 + 0x08)
#define PPA_NAKTIME (TAG_USER + 1234 + 0x09)
#define ABA_HOOK    (TAG_USER + 666 + 0x01)
#define ABA_DEVICE  (TAG_USER + 666 + 0x02)
#define BULK 2
#define VENDOR_OUT 0x40
#define CLASS_IF   0x21

/* ---- the card -------------------------------------------------------------------- */
#define PIPES 4                 /* transfers at the same time */
#define BUFSIZE 8192
static struct MsgPort *port; static APTR dev, bind, pipe[PIPES]; static u8 *buf[PIPES], busy[PIPES], sid[25]; static int kind, next, resync, bad;
static u32 busy_e;              /* the card is busy until then */
static struct Hook hook;

/* poseidon.library says that it was unplugged. It is in another task */
static ULONG gone(void) { card_gone = 1; return 0; }

static APTR attr(ULONG type, APTR p, ULONG tag) { APTR v = 0; struct TagItem t[2]; t[0].ti_Tag = tag; t[0].ti_Data = (ULONG)&v; t[1].ti_Tag = TAG_DONE; psdGetAttrsA(type, p, t); return v; }
static int find(int vendor, int product, const char *maker)
{
	struct TagItem t[4], h[3]; APTR d = 0, i = 0; int seen = 0;
	t[0].ti_Tag = DA_VENDOR; t[0].ti_Data = vendor; t[1].ti_Tag = DA_PRODUCT; t[1].ti_Data = product; t[2].ti_Tag = maker ? DA_MAKER : TAG_DONE; t[2].ti_Data = (ULONG)maker; t[3].ti_Tag = TAG_DONE;
	h[0].ti_Tag = ABA_DEVICE; h[1].ti_Tag = ABA_HOOK; h[1].ti_Data = (ULONG)&hook; h[2].ti_Tag = TAG_DONE;
	hook.h_Entry = (ULONG (*)())gone;
	psdLockReadPBase();
	while (!bind && (d = psdFindDeviceA(d, t))) {
		const char *m, *n; seen = 1;
		psdLockReadDevice(d);
		m = attr(PGA_DEVICE, d, DA_MAKER); n = attr(PGA_DEVICE, d, DA_NAME);
		say("found: %s, %s\n", m ? m : "?", n ? n : "?");
		if (attr(PGA_DEVICE, d, DA_BINDING)) say("it is in use by another program\n");
		else {
			/* a class (a serial port, MIDI) may have taken it */
			for (i = 0; (i = psdFindInterfaceA(d, i, &t[3])); ) if (attr(PGA_INTERFACE, i, IFA_BINDING)) { say("taking it from its class\n"); psdReleaseIfBinding(i); }
			h[0].ti_Data = (ULONG)d; card_gone = 0; bind = psdClaimAppBindingA(h); say("binding: %s\n", bind ? "yes" : "no");
			if (bind) dev = d;
		}
		psdUnlockDevice(d);
	}
	psdUnlockPBase();
	if (!seen) say("it is not there\n");
	return bind ? 1 : seen ? -1 : 0;
}
static int ctl(APTR p, int type, int rq, int val, void *data, int n) { LONG e; psdPipeSetup(p, type, rq, val, 0); e = psdDoPipe(p, data, n); say("control %02x %02x %04x: %ld\n", type, rq, val, (long)e); return e == 0; }
static int command(int c, int a, int b) { u8 p[64]; LONG e; memset(p, 0, 64); p[0] = 0xc0 | c; p[1] = a; p[2] = b; e = psdDoPipe(pipe[0], p, 64); say("command %d %02x %02x: %ld\n", c, a, b, (long)e); return e == 0; }

/* It doesn't wait: a transfer that is done leaves its buffer free */
static void reap(int wait)
{
	int i;
	for (i = 0; i < PIPES; i++) if (busy[i]) {
		LONG e;
		if (wait) psdAbortPipe(pipe[i]); else if (!psdCheckPipe(pipe[i])) continue;
		e = psdWaitPipe(pipe[i]); busy[i] = 0;
		if (!wait && e) { card_errors++; resync = 1; if (bad < 50) { if (!bad) say("transfer: error %ld\n", (long)e); if (++bad == 50) say("too many errors, stopped\n"); } }
		else if (!wait) bad = 0;
	}
}
void card_silence(void)
{
	int i, k; u8 *p = buf[0];
	if (!dev || card_gone) return;
	reap(1); next = 0; memset(sid, 0, sizeof sid);
	if (kind == SND_PICO) { for (k = 0; k < 2; k++) { u8 *q = p + 64 * k; int c = k ? 10 : 15; memset(q, 0, 64); q[0] = 0x80 | (c * 4); for (i = 0; i < c; i++) { q[1 + i * 4] = k * 15 + i; q[4 + i * 4] = 8; } } psdDoPipe(pipe[0], p, 128); }
	/* twice: an aborted transfer may have left half a write */
	else { for (i = 0; i < 50; i++) { p[2 * i] = 0xe0 + i % 25; p[2 * i + 1] = 0; } psdDoPipe(pipe[0], p, 100); }
	busy_e = snd_now();
}
void card_start(const u8 *regs) { if (!dev) return; reap(1); next = 0; resync = 1; bad = 0; memcpy(sid, regs, 25); busy_e = snd_now(); }

/* A frame. v: the volumes. The clock is in cycles of the C64: anchor_c sounds at anchor_e, and k is 65536 * 985248 / the E clock */
#define SERIAL 10089            /* 40 microseconds in cycles, * 256 */
#define WRITES 1200             /* and 48 milliseconds at most */
void card_frame(const struct sidev *v, int nv, u32 anchor_c, u32 anchor_e, u32 k)
{
	static struct sidev all[25]; static u32 frac;
	const struct sidev *ve = v + nv, *q; u32 now, cur; s32 d; int i, j = 0, m = 0, n = 0, count = 0, out = 0, drop, full = kind == SND_PICO ? BUFSIZE / 64 * 15 : WRITES; u8 *p = buf[next], *h = p;
	if (dev && !card_gone) reap(0);
	drop = !dev || card_gone || bad >= 50;
	if (!drop && busy[next]) { drop = 1; card_gaps++; resync = 1; }         /* it goes too far behind */
	now = snd_now(); if ((s32)(busy_e - now) < 0) busy_e = now;             /* it starts now, or when it ends what it has */
	if (busy_e - now > card_ahead) card_ahead = busy_e - now;
	d = busy_e - anchor_e; cur = anchor_c + (d < 0 ? -(u32)(((unsigned long long)-d * k) >> 16) : (u32)(((unsigned long long)d * k) >> 16));
	if (!drop) {
		if (resync) { for (; m < 25; m++) { all[m].t = cur; all[m].reg = m; all[m].val = sid[m]; } resync = 0; }
		for (i = 0; i < PIPES; i++) out += busy[i];
		if (out >= 2) card_late++;      /* it is slower than we think: a bit less of waiting */
	}
	for (;;) {
		const struct sidev *s = sidq_tail != sidq_head ? &sidq[sidq_tail & (SIDQ - 1)] : 0;
		if (j < m) q = &all[j++];
		else if (s && (v == ve || (s32)(s->t - v->t) <= 0)) { q = s; sidq_tail++; }
		else if (v < ve) q = v++;
		else break;
		if (drop || count >= full) { sid[q->reg] = q->val; resync = 1; continue; }
		d = q->t - cur; if (d > 60000) d = 0;
		if (kind == SND_PICO) {
			u8 *w = h + 1 + count % 15 * 4; int e;
			if (count % 15 == 0) { h = p + n; n += 64; memset(h, 0, 64); h[0] = 0x80; w = h + 1; }
			if (d < 4) d = 4;
			e = out >= 2 ? d - (d >> 4) - 1 : d - 1;
			h[0] += 4; w[0] = q->reg; w[1] = q->val; w[2] = e >> 8; w[3] = e; cur += d; count++;
		} else {
			/* the register 21, the low bits of the filter, is the one to repeat */
			s32 r = ((d << 8) - (s32)frac - SERIAL + SERIAL / 2) / SERIAL;
			if (r > full - count - 1) r = full - count - 1;
			if (r > 0 && out >= 2) { frac += (r >> 3) * SERIAL; r -= r >> 3; }
			for (; r > 0; r--) { p[n++] = 0xe0 + 21; p[n++] = sid[21]; count++; frac += SERIAL; }
			p[n++] = 0xe0 + q->reg; p[n++] = q->val; count++; frac += SERIAL; cur += frac >> 8; frac &= 255;
		}
		sid[q->reg] = q->val;
	}
	if (!n) return;
	d = cur - anchor_c; busy_e = anchor_e + (d < 0 ? -(u32)(((unsigned long long)-d << 16) / k) : (u32)(((unsigned long long)d << 16) / k));
	psdSendPipe(pipe[next], p, n); busy[next] = 1; next = (next + 1) % PIPES; card_sent++; card_bytes += n;
	if (card_sent <= 24) { say("transfer %u, %d bytes%s\n", card_sent, n, n > 256 ? ", the first 256:" : ":"); dump(p, n > 256 ? 256 : n); }
}

void card_close(void)
{
	int i, unplugged = card_gone;
	if (PsdBase) {
		if (dev && pipe[0]) { card_silence(); reap(1); }
		for (i = 0; i < PIPES; i++) if (pipe[i]) { psdFreePipe(pipe[i]); pipe[i] = 0; }
		/* if it was unplugged, there is no binding any more */
		if (bind && !card_gone) psdReleaseAppBinding(bind);
		say("closed. %u transfers, %u bytes, %u errors, %u gaps, %u late, unplugged: %s\n", card_sent, card_bytes, card_errors, card_gaps, card_late, unplugged ? "yes" : "no");
		bind = dev = 0; CloseLibrary(PsdBase); PsdBase = 0;
	}
	if (port) { DeleteMsgPort(port); port = 0; }
	if (buf[0]) { FreeVec(buf[0]); buf[0] = 0; }
}
int card_open(int how)
{
	struct TagItem t[4]; APTR c, i, e; int k, r;
	card_sent = card_bytes = card_errors = card_gaps = card_late = card_ahead = 0; card_gone = bad = 0; kind = how; memset(busy, 0, sizeof busy);
	say("%s\n", how == SND_PICO ? "USBSID-Pico" : "SIDBlaster-USB");
	card_why = "NO SOUND: POSEIDON NOT FOUND";
	if (!(PsdBase = OpenLibrary((STRPTR)"poseidon.library", 1))) { say("no poseidon.library\n"); return 0; }
	say("poseidon.library %d.%d\n", PsdBase->lib_Version, PsdBase->lib_Revision);
	r = how == SND_PICO ? find(0xcafe, 0x4011, 0) : find(0x0403, 0x6001, "Devsound");
	card_why = r ? "NO SOUND: CARD IN USE" : "NO SOUND: CARD NOT FOUND"; if (r <= 0) goto fail;
	card_why = "NO SOUND: CARD NOT WORKING";
	if (!(port = CreateMsgPort()) || !(buf[0] = AllocVec(PIPES * BUFSIZE, MEMF_PUBLIC))) goto fail;
	for (k = 1; k < PIPES; k++) buf[k] = buf[k - 1] + BUFSIZE;
	if (!(c = psdAllocPipe(dev, port, 0))) { say("no control pipe\n"); goto fail; }
	if (how == SND_PICO) {
		/* a serial port that is open; the speed doesn't matter */
		static const u8 coding[7] = { 0x00, 0x10, 0x0e, 0x00, 0, 0, 8 };        /* 921600 8N1 */
		memcpy(buf[0], coding, 7); ctl(c, CLASS_IF, 0x22, 3, 0, 0); ctl(c, CLASS_IF, 0x20, 0, buf[0], 7);
	} else {
		/* FTDI: reset, empty, 500000 bauds (3 MHz / 6), 8 bits */
		k = ctl(c, VENDOR_OUT, 0, 0, 0, 0); ctl(c, VENDOR_OUT, 0, 1, 0, 0); ctl(c, VENDOR_OUT, 0, 2, 0, 0);
		k &= ctl(c, VENDOR_OUT, 3, 6, 0, 0); k &= ctl(c, VENDOR_OUT, 4, 8, 0, 0);
		if (!k) { psdFreePipe(c); goto fail; }
	}
	psdFreePipe(c);
	/* where to write: the bulk endpoint that goes out */
	t[0].ti_Tag = how == SND_PICO ? IFA_CLASS : TAG_DONE; t[0].ti_Data = 0x0a; t[1].ti_Tag = TAG_DONE;
	if (!(i = psdFindInterfaceA(dev, 0, t))) { say("no interface\n"); goto fail; }
	t[0].ti_Tag = EA_ISIN; t[0].ti_Data = FALSE; t[1].ti_Tag = EA_TYPE; t[1].ti_Data = BULK; t[2].ti_Tag = TAG_DONE;
	if (!(e = psdFindEndpointA(i, 0, t))) { say("no endpoint\n"); goto fail; }
	t[0].ti_Tag = PPA_NOZERO; t[0].ti_Data = TRUE; t[3].ti_Tag = TAG_DONE;
	/* and if it takes nothing for a second, it is not waited for */
	t[1].ti_Tag = PPA_NAK; t[1].ti_Data = TRUE; t[2].ti_Tag = PPA_NAKTIME; t[2].ti_Data = 1000;
	for (k = 0; k < PIPES; k++) { if (!(pipe[k] = psdAllocPipe(dev, port, e))) { say("no pipe\n"); goto fail; } psdSetAttrsA(PGA_PIPE, pipe[k], t); }
	/* the registers at 0, and the clock of a PAL C64 (it isn't saved in the card) */
	if (how == SND_PICO && (!command(14, 1, 0) || !command(18, 0x50, 1))) goto fail;
	return 1;
fail:
	say("%s\n", card_why); card_close(); return 0;
}

/* ---- AmigaSID ------------------------------------------------------------------- */
#define ASID 0xee0000
static NOINLINE ULONG mmu_properties(struct Library *l, ULONG where) { register struct Library *a6 __asm("a6") = l; register ULONG d0 __asm("d0"); register APTR a0 __asm("a0") = 0; register ULONG a1 __asm("a1") = where; register APTR a2 __asm("a2") = 0; __asm volatile("jsr -90(%%a6)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory"); return d0; }
int zorro_open(void)
{
	struct Library *ExpansionBase = OpenLibrary((STRPTR)"expansion.library", 0), *l; struct ConfigDev *c = 0; int ok = 1;
	say("AmigaSID at $%06x\n", ASID);
	/* another card may be there */
	if (ExpansionBase) {
		while ((c = FindConfigDev(c, -1, -1))) if ((ULONG)c->cd_BoardAddr <= ASID && (ULONG)c->cd_BoardAddr + c->cd_BoardSize > ASID) { say("%d/%d is there\n", c->cd_Rom.er_Manufacturer, c->cd_Rom.er_Product); ok = 0; }
		CloseLibrary(ExpansionBase);
	}
	/* if mmu.library is working, it knows if that address can be used */
	Forbid(); l = (struct Library *)FindName(&SysBase->LibList, (STRPTR)"mmu.library"); if (l) l = OpenLibrary((STRPTR)"mmu.library", 0); Permit();
	if (l) { ULONG p = mmu_properties(l, ASID); say("mmu.library: %08lx\n", (unsigned long)p); if (p & 1 << 14) ok = 0; CloseLibrary(l); }        /* invalid */
	card_why = "NO SOUND: $EE0000 IS IN USE"; return ok;
}
/* pairs of register and value, 255 at the end */
void zorro_write(const u8 *p) { volatile u8 *r = (volatile u8 *)(ASID + 1); for (; *p != 255; p += 2) { r[p[0] * 2] = p[1]; __asm volatile("nop"); } }
