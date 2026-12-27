/* sound.c - a real SID: the one of the Trinity, or a card (cards.c)
 *
 * The emulator does a frame of the C64 in some milliseconds, so what it writes
 * in the SID goes to a queue with its time, and a software interrupt of
 * timer.device gives it to the card at the right moment, a frame later. The
 * card is only used through trinity.library.
 *
 * The SID has no samples: for a voice, a program moves the volume some thousands
 * of times per second. That is too fast for an interrupt, and the card plays it
 * very low, so those frames are made a sample, and Paula plays them. */
#include <string.h>
#include <exec/types.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <devices/timer.h>
#include <devices/audio.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <clib/alib_protos.h>
#include "../src/c64.h"
#include "sound.h"
#include "soft.h"
#include "../src/sid.h"
#include "cards.h"
extern struct Device *TimerBase;

struct tcore { UBYTE info[48]; volatile ULONG *regs; };
static struct Library *TntBase; static struct tcore *core;
static struct MsgPort port; static struct Interrupt softint; static struct timerequest req; static int running, model, devopen, soft, zorro, usb;
static ULONG freq;                              /* of the E clock */
static volatile u32 anchor_c, anchor_e;         /* this cycle of the C64 sounds at this time */
int snd_volume = 15;
static int loud(int v) { return (v & 0xf0) | ((v & 15) * snd_volume + 7) / 15; }       /* register 24 with our volume */
u32 snd_events, snd_ints, snd_late, snd_digi, snd_gaps;
/* the volume, for the interrupt: it is written once per frame, when the frame is done */
static struct sidev vq[256]; static volatile u32 vq_head, vq_tail;

static struct tcore *OpenCore(ULONG id) { register struct Library *a6 __asm("a6") = TntBase; register ULONG d0 __asm("d0") = id; __asm volatile("jsr -42(%%a6)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return (struct tcore *)d0; }
static void CloseCore(struct tcore *c) { register struct Library *a6 __asm("a6") = TntBase; register struct tcore *a0 __asm("a0") = c; __asm volatile("jsr -48(%%a6)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory"); }
/* pairs of register and value, 255 at the end */
static void WriteRegs(struct tcore *c, const UBYTE *p) { register struct Library *a6 __asm("a6") = TntBase; register struct tcore *a0 __asm("a0") = c; register const UBYTE *a1 __asm("a1") = p; __asm volatile("jsr -54(%%a6)" : "+r"(a0), "+r"(a1) : "r"(a6) : "d0", "d1", "cc", "memory"); }
static void WriteBits(struct tcore *c, ULONG b) { register struct Library *a6 __asm("a6") = TntBase; register struct tcore *a0 __asm("a0") = c; register ULONG d0 __asm("d0") = b; __asm volatile("jsr -60(%%a6)" : "+r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory"); }

static void out(const UBYTE *p) { if (zorro) zorro_write(p); else WriteRegs(core, (UBYTE *)p); }
u32 snd_now(void) { struct EClockVal e; ReadEClock(&e); return e.ev_lo; }

/* when a cycle of the C64 has to sound: freq / 985248, in 16.16 */
static u32 ratio, cycles;
static inline u32 when(u32 t) { s32 d = t - anchor_c; return anchor_e + (d < 0 ? -(s32)(((u32)-d * ratio + 32768) >> 16) : ((u32)d * ratio + 32768) >> 16); }

static void __attribute__((noinline)) serve(void)
{
	struct EClockVal e; u32 now, next; int n = 0; UBYTE buf[2 * 32 + 2];
	snd_ints++;
	if (!GetMsg(&port) || !running) { running = 0; return; }
	ReadEClock(&e); now = e.ev_lo; next = now + freq / 200;
	while (sidq_tail != sidq_head) {
		struct sidev *q = &sidq[sidq_tail & (SIDQ - 1)]; u32 w; if (q->pad == 1) { sidq_tail++; continue; } w = when(q->t);
		if ((s32)(w - now) > 25) { if ((s32)(next - w) > 0) next = w; break; }          /* some 35 microseconds before is good */
		if ((s32)(now - w) > (s32)(freq / 100)) snd_late++;
		buf[n++] = q->reg; buf[n++] = q->pad ? 8 : q->val; sidq_tail++; snd_events++;
		if (n == 64) { buf[n] = 255; out(buf); n = 0; }
	}
	while (vq_tail != vq_head) {
		struct sidev *q = &vq[vq_tail & 255]; u32 w = when(q->t);
		if ((s32)(w - now) > 25) { if ((s32)(next - w) > 0) next = w; break; }
		if (n == 64) { buf[n] = 255; out(buf); n = 0; }
		buf[n++] = 24; buf[n++] = q->val; vq_tail++; snd_events++;
	}
	if (n) { buf[n] = 255; out(buf); }
	if ((s32)(next - now) < 40) next = now + 40;
	req.tr_time.tv_secs = e.ev_hi + (next < now); req.tr_time.tv_micro = next;
	req.tr_node.io_Command = TR_ADDREQUEST; BeginIO((struct IORequest *)&req);
}

/* ---- voices, by Paula: two channels, a sample per frame ------------------------ */
#define PER 322                 /* 11 kHz */
#define BUFS 4
#define BUFLEN 512
static struct MsgPort *aport; static struct IOAudio *aio[BUFS][2], *aalloc; static BYTE *asamp; static int busy[BUFS], nextbuf, talking, chans[2]; static u32 sfrac; static s32 dc, lastvol = 8;
static void digi_close(void)
{
	int i, k;
	for (i = 0; i < BUFS; i++) for (k = 0; k < 2; k++) if (aio[i][k]) { if (busy[i]) { AbortIO((struct IORequest *)aio[i][k]); WaitIO((struct IORequest *)aio[i][k]); } FreeVec(aio[i][k]); aio[i][k] = 0; }
	memset(busy, 0, sizeof busy); talking = 0;
	if (aalloc) { if (aalloc->ioa_Request.io_Device) CloseDevice((struct IORequest *)aalloc); FreeVec(aalloc); aalloc = 0; }
	if (aport) { DeleteMsgPort(aport); aport = 0; }
	if (asamp) { FreeVec(asamp); asamp = 0; }
}
static int digi_open(void)
{
	static UBYTE pairs[4] = { 3, 5, 10, 12 }; int i, k, m;
	if (asamp) return 1;
	if (!(aport = CreateMsgPort()) || !(aalloc = AllocVec(sizeof *aalloc, MEMF_PUBLIC | MEMF_CLEAR)) || !(asamp = AllocVec((BUFS + 1) * BUFLEN, MEMF_CHIP | MEMF_CLEAR))) { digi_close(); return 0; }
	aalloc->ioa_Request.io_Message.mn_ReplyPort = aport; aalloc->ioa_Request.io_Message.mn_Length = sizeof *aalloc; aalloc->ioa_Data = pairs; aalloc->ioa_Length = 4;
	if (OpenDevice((STRPTR)"audio.device", 0, (struct IORequest *)aalloc, 0)) { aalloc->ioa_Request.io_Device = 0; digi_close(); return 0; }
	m = (int)aalloc->ioa_Request.io_Unit; for (i = k = 0; i < 4 && k < 2; i++) if (m & (1 << i)) chans[k++] = 1 << i;
	for (i = 0; i < BUFS; i++) for (k = 0; k < 2; k++) { if (!(aio[i][k] = AllocVec(sizeof *aalloc, MEMF_PUBLIC))) { digi_close(); return 0; } *aio[i][k] = *aalloc; aio[i][k]->ioa_Request.io_Unit = (struct Unit *)chans[k]; }
	return 1;
}
static void put(BYTE *d, int len)
{
	int k, b = nextbuf;
	for (k = 0; k < 2; k++) {
		struct IOAudio *a = aio[b][k];
		a->ioa_Request.io_Command = CMD_WRITE; a->ioa_Request.io_Flags = ADIOF_PERVOL; a->ioa_Data = (UBYTE *)d; a->ioa_Length = len; a->ioa_Period = PER; a->ioa_Volume = 64 * snd_volume / 15; a->ioa_Cycles = 1;
		BeginIO((struct IORequest *)a);
	}
	busy[b] = 1; nextbuf = (b + 1) % BUFS;
}
/* the volume between two cycles, or some voices, as a sample */
static u32 qfrom, qto; static int follow, quiet[3];
static void talk(u32 c0, u32 c1, int voices)
{
	int i, k, n, out = 0; u32 step, t = c0; s32 v = lastvol << 8; const struct sidev *q = volq, *e = volq + volq_n; BYTE *d;
	sfrac += (u32)((unsigned long long)(c1 - c0) * (freq * 5 / PER) * 65536 / 985248); n = sfrac >> 17 << 1; sfrac -= (u32)n << 16;
	if (n > BUFLEN) n = BUFLEN; if (!n) return;
	for (i = 0; i < BUFS; i++) if (busy[i]) { if (CheckIO((struct IORequest *)aio[i][0]) && CheckIO((struct IORequest *)aio[i][1])) { for (k = 0; k < 2; k++) WaitIO((struct IORequest *)aio[i][k]); busy[i] = 0; } else out++; }
	if (out >= BUFS - 1) { snd_gaps++; return; }            /* it goes behind */
	if (!out) { if (talking) snd_gaps++; put(asamp + BUFS * BUFLEN, 200); }         /* some silence first, to have time */
	d = asamp + nextbuf * BUFLEN; step = ((c1 - c0) << 8) / n; t = 0;
	if (voices) { qfrom = sid_follow(c1, qfrom, qto, (signed char *)d, n, voices); follow = 0; }
	else for (i = 0; i < n; i++) {
		s32 s; t += step; while (q < e && (s32)(q->t - (c0 + (t >> 8))) < 0) { v = (q->val & 15) << 8; q++; }
		dc += (v - dc) >> 7; s = (v - dc) * 17 >> 8; d[i] = s > 127 ? 127 : s < -128 ? -128 : s;
	}
	put(d, n); snd_digi++;
}
/* a frame of the C64 is done, from the cycle c0 to c1 */
static int volwas = -1;
static void vol(u32 t, int v) { v = loud(v); if (v != volwas && vq_head - vq_tail < 256) { struct sidev *q = &vq[vq_head & 255]; q->t = t; q->val = v; q->reg = 24; vq_head++; volwas = v; } }
void snd_done(u32 c0, u32 c1)
{
	int i, m;
	if (soft) { soft_frame(); return; }
	if (!running) { volq_n = 0; return; }
	if (usb == SND_PICO) {          /* its writes are exact: it can talk by itself */
		for (i = m = 0; i < volq_n; i++) { int v = loud(volq[i].val); if (v != volwas) { volq[m].t = volq[i].t; volq[m].val = volwas = v; volq[m++].reg = 24; } }
		card_frame(volq, m, anchor_c, anchor_e, cycles); snd_events += m; volq_n = 0; return;
	}
	/* a voice made with the waveforms? the card does not get them, but silence */
	if (!usb) {
		int c[3] = { 0, 0, 0 }, voices = 0; u32 k;
		qto = sidq_head; follow = 1;
		for (k = qfrom; k != qto; k++) { int r = sidq[k & (SIDQ - 1)].reg; if (r == 4) c[0]++; else if (r == 11) c[1]++; else if (r == 18) c[2]++; }
		for (i = 0; i < 3; i++) if (c[i] >= 60 || (quiet[i] && c[i] >= 16)) voices |= 1 << i;
		if (voices && digi_open()) {
			for (k = qfrom; k != qto; k++) { struct sidev *q = &sidq[k & (SIDQ - 1)]; i = q->reg == 4 ? 0 : q->reg == 11 ? 1 : q->reg == 18 ? 2 : 3; if (voices >> i & 1) { if (!q->pad) q->pad = quiet[i] ? 1 : 2; quiet[i] = 1; } }
			talk(c0, c1, voices); talking = 10;
		} else if (voices) voices = 0; else if (!(c[0] + c[1] + c[2]) && (quiet[0] | quiet[1] | quiet[2]) && talking) { talk(c0, c1, 7 & (quiet[0] | quiet[1] << 1 | quiet[2] << 2)); if (!--talking) sfrac = 0; }
		for (i = 0; i < 3; i++) if (quiet[i] && !(voices >> i & 1) && (c[i] || !talking)) { quiet[i] = 0; if (!c[i] && sidq_head - sidq_tail < SIDQ) { struct sidev *q = &sidq[sidq_head & (SIDQ - 1)]; q->t = c1; q->reg = i * 7 + 4; q->val = C.sid[i * 7 + 4]; q->pad = 0; sidq_head++; if (qfrom == sidq_head - 1) qfrom++; } }
		if (follow) qfrom = sid_follow(c1, qfrom, qto, 0, 0, 0); else voices = 7;
		if (voices) { for (i = 0; i < volq_n; i++) vol(volq[i].t, volq[i].val); if (volq_n) lastvol = volq[volq_n - 1].val & 15; volq_n = 0; return; }
	}
	if (volq_n >= 16 && digi_open()) {      /* it talks: the music stays at the same volume */
		if (!talking) dc = (volq[0].val & 15) << 8;
		for (i = m = 0; i < volq_n; i++) m += volq[i].val & 15;
		talk(c0, c1, 0); talking = 10; m = (m + volq_n / 2) / volq_n; vol(c0, (volq[0].val & 0xf0) | (m > 15 ? 15 : m));
	} else {
		if (talking) { talk(c0, c1, 0); if (!--talking) sfrac = 0; }
		for (i = 0; i < volq_n; i++) vol(volq[i].t, volq[i].val);
	}
	if (volq_n) lastvol = volq[volq_n - 1].val & 15;
	volq_n = 0;
	if (usb) { card_frame(vq, vq_head, anchor_c, anchor_e, cycles); vq_head = 0; }
}

int snd_trinity(void) { struct Library *l = OpenLibrary((STRPTR)"trinity.library", 1); if (l) CloseLibrary(l); return l != 0; }
int snd_open(ULONG e, int m, int how)
{
	if (how == SND_PAULA || how == SND_AHI) return soft = soft_open(how == SND_AHI, m);
	freq = e; ratio = (u32)((unsigned long long)freq * 65536 / 985248); cycles = (u32)((unsigned long long)985248 * 65536 / freq); model = m;
	if (how == SND_PICO || how == SND_BLASTER) { if (!card_open(how)) return 0; usb = how; snd_silence(); return 1; }
	if (how == SND_ASID) { if (!zorro_open()) return 0; zorro = 1; goto timer; }
	card_why = "NO SOUND: I NEED A TRINITY";
	if (core) return 1;
	if (!TntBase && !(TntBase = OpenLibrary((STRPTR)"trinity.library", 1))) return 0;
	if (!(core = OpenCore(0x53494431))) { snd_close(); return 0; }  /* SID1 */
	if (TntBase->lib_Version >= 2 && TntBase->lib_NegSize >= 60) WriteBits(core, 0x30 | (m ? 0x80 : 0));    /* left and right; 8580 */
timer:
	memset(&port, 0, sizeof port); memset(&softint, 0, sizeof softint);
	softint.is_Code = (void (*)())serve; softint.is_Node.ln_Type = NT_INTERRUPT;
	port.mp_Node.ln_Type = NT_MSGPORT; port.mp_Flags = PA_SOFTINT; port.mp_SigTask = (APTR)&softint; NewList(&port.mp_MsgList);
	req.tr_node.io_Message.mn_ReplyPort = &port; req.tr_node.io_Message.mn_Length = sizeof req;
	if (OpenDevice((STRPTR)"timer.device", UNIT_WAITECLOCK, (struct IORequest *)&req, 0)) { snd_close(); return 0; }
	devopen = 1; snd_silence(); return 1;
}
/* all the registers as they were, or silence */
static void all(int on) { UBYTE b[2 * 25 + 1]; int i; if (!core && !zorro) return; for (i = 0; i < 25; i++) { b[i * 2] = i; b[i * 2 + 1] = !on ? 0 : i == 24 ? loud(C.sid[i]) : C.sid[i]; } b[50] = 255; out(b); }
void snd_silence(void) { if (usb) card_silence(); else all(0); }
void snd_start(void)
{
	struct EClockVal e;
	if (soft) { soft_start(); return; }
	if ((!core && !zorro && !usb) || running) return;
	sidq_tail = sidq_head; vq_tail = vq_head; volq_n = 0; volwas = -1; all(1); sid_open(freq * 5 / PER, model); sid_state(C.sid, C.clk); qfrom = sidq_head; memset(quiet, 0, sizeof quiet); ReadEClock(&e); anchor_c = C.clk; anchor_e = e.ev_lo + freq / 40;
	snd_events = snd_ints = snd_late = snd_digi = snd_gaps = 0; running = 1; C.sidon = 1;
	if (usb) { UBYTE b[25]; vq_head = vq_tail = 0; memcpy(b, C.sid, 25); volwas = b[24] = loud(b[24]); card_start(b); return; }        /* it has no interrupt */
	req.tr_time.tv_secs = e.ev_hi; req.tr_time.tv_micro = e.ev_lo + 100; req.tr_node.io_Command = TR_ADDREQUEST; SendIO((struct IORequest *)&req);
}
void snd_stop(void)
{
	if (soft) { soft_stop(); return; }
	C.sidon = 0;
	if (usb) running = 0;
	if (running) { running = 2; Disable(); running = 0; Enable(); if (!CheckIO((struct IORequest *)&req)) AbortIO((struct IORequest *)&req); { int i; for (i = 0; i < 100 && !CheckIO((struct IORequest *)&req); i++); } }
	digi_close(); snd_silence();
}
/* each frame: the cycle c is now, at the time e */
void snd_frame(u32 c, u32 e) { if (!running) return; Disable(); anchor_c = c; anchor_e = e + freq / 50; Enable(); }
/* OSC3 and ENV3 are in the chip */
int snd_read(int r) { int v; if (!core) return 0; Disable(); core->regs[0] = r; v = core->regs[1] & 255; Enable(); return v; }
void snd_close(void)
{
	if (soft) { soft_close(); soft = 0; return; }
	if (usb) { snd_stop(); card_close(); usb = 0; }
	if (zorro) { snd_stop(); zorro = 0; }
	if (core) { snd_stop(); CloseCore(core); core = 0; }
	if (devopen) { CloseDevice((struct IORequest *)&req); devopen = 0; }
	if (TntBase) { CloseLibrary(TntBase); TntBase = 0; }
}
