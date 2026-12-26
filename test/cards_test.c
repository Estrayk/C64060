/* cards_test.c - amiga/sound.c and cards.c without the cards. A poseidon.library that writes
 * down everything, and behind it a USBSID-Pico and a SIDBlaster made from what
 * their own firmware does: when each write gets to the SID, against when the C64
 * did it. test/cards.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <exec/types.h>
#include <exec/ports.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <exec/io.h>
#define timeval amiga_timeval
#include <devices/timer.h>
#include <utility/hooks.h>
#include <utility/tagitem.h>
#include <libraries/configvars.h>
#include "../src/c64.h"
#include "../amiga/sound.h"
#include "../amiga/cards.h"
static double T, latency = 1000; static const double E = 0.709379, PHI = 0.985248;       /* microseconds, and ticks in one */
struct sidev volq[VOLQ], sidq[SIDQ]; volatile u32 sidq_head, sidq_tail; int volq_n;
struct c64 C; struct Device *TimerBase; int soft_open(int a, int b) { return 0; } void soft_close(void) {} void soft_start(void) {} void soft_stop(void) {} void soft_frame(void) {}
static int fails; static void check(int ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); fails++; } }

/* ---- exec ---- */
struct ExecBase *SysBase; static struct ExecBase eb; static int mem, libs, ports, nolib, pipes, bound, locks; static struct ConfigDev board; static int boards;
APTR AllocVec(ULONG n, ULONG f) { mem++; return memset(malloc(n), 0xa5, n); } void FreeVec(APTR p) { mem--; free(p); }
static struct { u8 jumps[600]; struct Library l; } psd;
struct Library *OpenLibrary(STRPTR n, ULONG v) { if (!strcmp((char *)n, "expansion.library")) { libs++; return &psd.l; } if (strcmp((char *)n, "poseidon.library") || nolib) return 0; libs++; return &psd.l; }
void CloseLibrary(struct Library *l) { libs--; } static struct MsgPort mp; struct MsgPort *CreateMsgPort(void) { ports++; return &mp; } void DeleteMsgPort(struct MsgPort *p) { ports--; }
void Forbid(void) {} void Permit(void) {} struct Node *FindName(struct List *l, STRPTR n) { return 0; }
ULONG ReadEClock(struct EClockVal *e) { unsigned long long t = T * E; e->ev_hi = t >> 32; e->ev_lo = t; return 709379; }
/* audio.device, that plays at once */
static int devs; BYTE OpenDevice(STRPTR n, ULONG u, struct IORequest *r, ULONG f) { devs++; r->io_Device = (void *)1; r->io_Unit = (void *)3; return 0; } void CloseDevice(struct IORequest *r) { devs--; }
void BeginIO(struct IORequest *r) {} BYTE SendIO(struct IORequest *r) { return 0; } BYTE WaitIO(struct IORequest *r) { return 0; } void AbortIO(struct IORequest *r) {} struct IORequest *CheckIO(struct IORequest *r) { return r; }
struct Message *GetMsg(struct MsgPort *p) { return 0; } void Disable(void) {} void Enable(void) {} void NewList(struct List *l) {}
struct ConfigDev *FindConfigDev(struct ConfigDev *c, LONG a, LONG b) { return !c && boards ? &board : 0; }

/* ---- the card ---- */
static int pico, claimed, present = 1, inuse, dead, stuck; static u8 chip[32]; enum { MOST = 3000000 }; static double wtime[MOST]; static u8 wreg[MOST], wval[MOST]; static int nw;
static struct { double free[8]; int i; double play; } P;                        /* 8 packets */
static struct { double t; int have; u8 reg; } B;                                /* its serial line */
static double accepted, slower;
static void sidw(double t, int r, int v) { chip[r & 31] = v; if (nw < MOST) { wtime[nw] = t; wreg[nw] = r; wval[nw++] = v; } }
/* a transfer that begins at t; returns when the card has taken it all */
static double card(double t, const u8 *p, int n)
{
	int i;
	if (accepted > t) t = accepted;
	if (pico) {
		check(n % 64 == 0, "the Pico wants whole packets");
		for (; n > 0; n -= 64, p += 64) {
			double a = t + 50; int c = p[0] >> 6, b = p[0] & 63;
			if (P.free[P.i] > a) a = P.free[P.i];
			if (P.play < a) P.play = a;
			if (c == 2) { check(b && b % 4 == 0 && b <= 60, "bad number of bytes"); for (i = 1; i + 3 <= b; i += 4) { check(p[i] < 25, "bad register"); P.play += ((p[i + 2] << 8 | p[i + 3]) + 1 + slower) / PHI; sidw(P.play, p[i], p[i + 1]); } }
			else check(c == 3 && ((p[0] & 31) == 14 ? p[1] == 1 : (p[0] & 31) == 18 && p[1] == 0x50 && p[2] == 1), "bad command");
			P.free[P.i] = P.play; P.i = (P.i + 1) % 8; t = a;
		}
	} else for (i = 0; i < n; i++) {        /* 128 bytes of buffer, 20 microseconds for each */
		if (i % 64 == 0) t += 50;
		if (B.t < t) B.t = t;
		B.t += 20 + slower / 10; if (B.t - 128 * 20 > t) t = B.t - 128 * 20;
		if (B.have) { sidw(B.t, B.reg & 31, p[i]); B.have = 0; }
		else if (p[i] & 0x80) { check((p[i] & 0xe0) == 0xe0, "not a write"); B.reg = p[i]; B.have = 1; }
		else check(p[i] & 0x20, "this resets the SID");
	}
	return accepted = t;
}

/* ---- poseidon.library ---- */
static struct pipe { int used, pending, ep; double done; const u8 *data; int len; u32 sum; } pi[8]; static int ctls; static u8 setup[8]; static struct Hook *hk;
static u32 sum(const u8 *p, int n) { u32 s = 0; while (n--) s = s * 31 + *p++; return s; }
static ULONG tag(ULONG *t, ULONG w, ULONG d) { for (; t && t[0]; t += 2) if (t[0] == w) return t[1]; return d; }
enum { D0, D1, D2, D3, A0, A1, A2 };
ULONG psdcall(int n, ULONG *r)
{
	struct pipe *q = (struct pipe *)r[A1]; ULONG *t = (ULONG *)r[A1]; int i; const int U = 0x80000000;
	switch (n) {
	case 48: case 102: locks++; return 0;
	case 54: case 114: locks--; return 0;
	case 132: t = (ULONG *)t[1]; switch (((ULONG *)r[A1])[0] - U) { case 42 + 0x1b: *t = (ULONG)(pico ? "LouD" : "Devsound"); break; case 42 + 0x1c: *t = (ULONG)(pico ? "USBSID-Pico" : "SIDBlaster/USB"); break; case 42 + 0x1f: *t = inuse; break; case 4711 + 0x17: *t = claimed; break; default: check(0, "tag?"); } return 1;
	case 138: check(tag(t, U + 1234 + 8, 0) == 1 && tag(t, U + 1234 + 9, 0) == 1000 && tag(t, U + 1234 + 7, 0) == 1, "pipe attributes"); return 1;
	case 144: check(r[A0] == 0x1000 && r[A1] == (ULONG)&mp, "alloc pipe"); check(bound, "a pipe without binding"); for (i = 0; pi[i].used; i++); memset(&pi[i], 0, sizeof pi[i]); pi[i].used = 1; pi[i].ep = r[A2]; pipes++; return (ULONG)&pi[i];
	case 150: check(q->used && !q->pending, "free a pipe that works"); q->used = 0; pipes--; return 0;
	case 156: check(q->ep == 0, "setup"); setup[0] = r[D0]; setup[1] = r[D1]; setup[2] = r[D2]; setup[3] = r[D2] >> 8; return 0;
	case 162: check(q->used && !q->pending, "do"); if (dead) { T += 50000; return 6; } if (q->ep == 0) { static const u8 ok[2][5][2] = { { { 0, 0 }, { 0, 1 }, { 0, 2 }, { 3, 6 }, { 4, 8 } }, { { 0x22, 3 }, { 0x20, 0 } } }; check(ctls < (pico ? 2 : 5) && setup[1] == ok[pico][ctls][0] && setup[2] == ok[pico][ctls][1] && setup[0] == (pico ? 0x21 : 0x40), "control"); ctls++; T += 1000; return 0; }
		if (stuck) { T += 1e6; return 10; }
		check(q->ep == 0x3000, "endpoint"); T = card(T + latency, (u8 *)r[A0], r[D0]); return 0;
	case 168: check(q->used && !q->pending && q->ep == 0x3000, "send"); check(r[D0] && r[D0] <= 8192, "length"); q->pending = 1; q->data = (u8 *)r[A0]; q->len = r[D0]; q->sum = sum(q->data, q->len); q->done = stuck ? T + 1e6 : dead ? T : card(T + latency + (rand() % 300), q->data, q->len); return 0;
	case 174: if (q->pending && q->done > T) q->done = T; return 0;
	case 180: check(q->pending, "wait for nothing"); if (q->done > T) T = q->done; check(sum(q->data, q->len) == q->sum, "the buffer changed while it was sent"); q->pending = 0; return stuck ? 10 : dead ? 6 : 0;
	case 264: if (!present || r[A0]) return 0; check(tag(t, U + 42 + 0x19, 0) == (pico ? 0xcafe : 0x403) && tag(t, U + 42 + 0x1a, 0) == (pico ? 0x4011 : 0x6001) && (pico || !strcmp((char *)tag(t, U + 42 + 0x1b, 0), "Devsound")), "ids"); return 0x1000;
	case 270: check(!claimed, "its class still has it"); hk = (struct Hook *)tag(t, U + 667, 0); check(tag(t, U + 668, 0) == 0x1000 && hk, "claim"); bound = 1; return 0x5000;
	case 276: check(r[A0] == 0x5000 && bound, "release"); bound = 0; hk->h_Entry(); return 0;
	case 306: claimed = 0; return 0;
	case 396: check(r[A0] == 0x1000, "device"); if (r[A2]) return 0; if (t[0] == (ULONG)U + 4711 + 0x12) check(t[1] == 10 && pico, "class"); return 0x2000;
	case 402: check(r[A0] == 0x2000 && !r[A2] && tag(t, U + 1139, 9) == 0 && tag(t, U + 1138 + 0x11, 9) == 2, "endpoint tags"); return 0x3000;
	case 426: return !q->pending || q->done <= T ? (ULONG)q : 0;
	}
	printf("FAIL: function -%d\n", n); fails++; return 0;
}
/* each jump of the library: the registers go to psdcall, and d1, a0 and a1 come back changed */
asm(".text\nstubs: .rept 100\n move.w #6*(100-(.-stubs)/8),-(%sp)\n bra.w common\n .endr\n"
    "common: movem.l %d0-%d3/%a0-%a2,-(%sp)\n move.l %sp,%a0\n moveq #0,%d0\n move.w 28(%sp),%d0\n move.l %a0,-(%sp)\n move.l %d0,-(%sp)\n jsr psdcall\n addq.l #8,%sp\n"
    " lea 16(%sp),%sp\n lea 12(%sp),%sp\n addq.l #2,%sp\n move.l #0xdeadbeef,%d1\n move.l %d1,%a0\n move.l %d1,%a1\n rts\n");
extern u8 stubs[];
static void library(void) { int i; mprotect((void *)((u32)&psd & ~4095), 8192, PROT_READ | PROT_WRITE | PROT_EXEC); for (i = 1; i <= 100; i++) { u8 *j = (u8 *)&psd.l - 6 * i; j[0] = 0x4e; j[1] = 0xf9; *(u32 *)(j + 2) = (u32)(stubs + 8 * (100 - i)); } }

/* ---- a frame after the other, as main.c and sound.c do ---- */
static struct ev { double t; u8 r, v; } want[400000]; static int nwant;
static int cmp(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return x < y ? -1 : x > y; }
static void play(const char *name, FILE *f, int busylo, int busyhi, int unplug, double fastcard)
{
	u32 h[4]; double due; static struct sidev s[SIDQ], v[VOLQ]; int n = 0, i, last = -1, talk;
	nw = nwant = 0; memset(&P, 0, sizeof P); memset(&B, 0, sizeof B); accepted = 0; T += 1e6; due = T; sidq_tail = sidq_head; memset(C.sid, 0, 32); slower = fastcard; snd_start(); last = 0;
	while (fread(h, 4, 4, f) == 4) {
		double render = busylo + rand() % (busyhi - busylo + 1), a = due + 20000;
		if (fread(s, 8, h[2], f) != h[2] || fread(v, 8, h[3], f) != h[3]) break;
		talk = !pico && h[3] >= 16;      /* those are for Paula */
		if (T < due) T = due;
		{ u32 x = 0, y = 0; while (x < h[2] || y < h[3]) { struct sidev *q = y == h[3] || (x < h[2] && (s32)(s[x].t - v[y].t) <= 0) ? &s[x++] : &v[y++]; if (talk && q >= v && q < v + VOLQ) continue; if (q >= v && q < v + VOLQ) { q->reg = 24; if (q->val == last) continue; last = q->val; } want[nwant].t = a + (q->t - h[0]) / PHI; want[nwant].r = q->reg; want[nwant++].v = q->val; } }
		snd_frame(h[0], (u32)(unsigned long long)(due * E)); memcpy(volq, v, 8 * h[3]); volq_n = h[3];
		for (i = 0; i < (int)h[2]; i++) sidq[sidq_head++ & (SIDQ - 1)] = s[i];
		T += render; if (n == unplug) { hk->h_Entry(); dead = 1; bound = 0; }
		snd_done(h[0], h[1]); check(sidq_head == sidq_tail, "the queue is empty");
		if (T - due > 8 * 19950.0) due = T; else due += 19656 / PHI;
		n++;
	}
	if (unplug >= 0) { snd_close(); printf("%-34s unplugged: %s\n", name, !pipes && !bound ? "closed well" : "FAIL"); fails += pipes || bound; dead = 0; bound = 0; return; }
	{       /* each write that we wanted against the next one with the same register and value */
		static double err[400000]; int j = 25, miss = 0, e = 0; double mid;
		for (i = 0; i < nwant; i++) {
			int g; while (j < nw && wtime[j] < want[i].t - 20000) j++;
			for (g = j; g < nw && wtime[g] < want[i].t + 60000 && (wreg[g] != want[i].r || wval[g] != want[i].v); g++);
			if (g == nw || wtime[g] >= want[i].t + 60000) { miss++; continue; }
			j = g + 1; err[e++] = wtime[g] - want[i].t;
		}
		qsort(err, e, sizeof *err, cmp); mid = e ? err[e / 2] : 0;
		printf("%-34s %4d frames %6d writes, %d lost, delay %.0f us, around it: 1%% %.0f, 5%% %.0f, 95%% %.0f, 99%% %.0f, most %.0f us; %u KB/s, %u gaps %u late\n", name, n, nwant, miss, mid, e ? err[e / 100] - mid : 0, e ? err[e / 20] - mid : 0, e ? err[e - 1 - e / 20] - mid : 0, e ? err[e - 1 - e / 100] - mid : 0, e ? err[e - 1] - mid : 0, n ? card_bytes / (n / 50 + 1) / 1024 : 0, card_gaps, card_late);
		if (busyhi < 19000) check(miss * 100 <= nwant + 100, "writes are lost");
		check(mid < latency + (fastcard ? 25000 : 2500), "it goes behind");
	}
	{ u8 end[32]; memset(end, 0, 32); for (i = 0; i < nwant; i++) end[want[i].r] = want[i].v; for (i = 0; i < 25; i++) if (chip[i] != end[i] && (pico || i != 24)) { printf("FAIL: register %d is %02x, not %02x\n", i, chip[i], end[i]); fails++; break; } }
}
int main(int c, char **a)
{
	int i, how; FILE *f; SysBase = &eb; library(); card_report();
	for (how = SND_PICO; how <= SND_BLASTER; how++) {
		pico = how == SND_PICO;
		/* what may fail */
		nolib = 1; check(!card_open(how), "without poseidon"); nolib = 0;
		present = 0; check(!card_open(how) && !libs && !bound, "without the card"); present = 1;
		inuse = 1; check(!card_open(how) && !libs, "card in use"); inuse = 0;
		dead = 1; ctls = 0; check(!card_open(how) && !libs && !bound && !pipes, "dead card"); dead = 0;
		stuck = 1; ctls = 0; if (card_open(how)) { check(!pico, "stuck card"); card_close(); } check(!libs && !bound && !pipes, "stuck card closed"); stuck = 0;
		for (i = 1; i < c; i++) {
			const char *n = strrchr(a[i], '/') ? strrchr(a[i], '/') + 1 : a[i]; char t[80]; int k;
			for (k = 0; k < 5; k++) {
				static const int lo[] = { 5000, 14000, 5000, 5000, 5000 }, hi[] = { 9000, 24000, 9000, 9000, 9000 }; static const char *w[] = { "", " (heavy)", " (slow USB)", " (slow card)", "" };
				claimed = 1; ctls = 0; check(snd_open(709379, 0, how), "open"); check(!claimed && !locks, "taken"); check(ctls == (pico ? 2 : 5), "controls");
				latency = k == 2 ? 4000 : 1000; snprintf(t, sizeof t, "%s %s%s", pico ? "Pico" : "Blaster", n, w[k]); f = fopen(a[i], "rb"); play(t, f, lo[k], hi[k], k == 4 ? 100 : -1, k == 3 ? 3 : 0); fclose(f);
				if (k < 4) { int r; snd_stop(); for (r = 0; r < 25; r++) if (chip[r]) { check(0, "silence"); break; } snd_close(); }
				check(!libs && !ports && !pipes && !bound && !devs && mem == 1, "all closed");
			}
		}
	}
	{       /* the AmigaSID is only written, at the odd addresses */
		u8 *z = mmap((void *)0xee0000, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); memset(z, 0xee, 4096); for (i = 0; i < 32; i++) C.sid[i] = i + 100;
		check(snd_open(709379, 0, SND_ASID), "AmigaSID opens"); for (i = 0; i < 25; i++) check(z[i * 2 + 1] == 0, "AmigaSID silence"); snd_start(); for (i = 0; i < 25; i++) check(z[i * 2 + 1] == i + 100, "AmigaSID registers"); snd_close();
		for (i = 0; i < 4096; i++) check(z[i] == (i < 50 && i & 1 ? 0 : 0xee), "AmigaSID: only its registers"); check(!libs && !devs, "AmigaSID closed");
	}
	check(zorro_open(), "AmigaSID"); boards = 1; board.cd_BoardAddr = (APTR)0xee0000; board.cd_BoardSize = 65536; check(!zorro_open(), "another card at $EE0000"); board.cd_BoardAddr = (APTR)0xea0000; check(zorro_open(), "another card, far"); check(!libs, "libraries");
	if (getenv("LOG")) { f = fopen(getenv("LOG"), "w"); fwrite(card_log, 1, card_logn, f); fclose(f); }
	printf(fails ? "%d failures\n" : "all well\n", fails); return fails != 0;
}
