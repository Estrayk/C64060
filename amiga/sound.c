/* sound.c - the SID of the Trinity
 *
 * The emulator does a frame of the C64 in some milliseconds, so what it writes
 * in the SID goes to a queue with its time, and a software interrupt of
 * timer.device gives it to the card at the right moment, a frame later. The
 * card is only used through trinity.library. */
#include <string.h>
#include <exec/types.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <clib/alib_protos.h>
#include "../src/c64.h"
#include "sound.h"
extern struct Device *TimerBase;

struct tcore { UBYTE info[48]; volatile ULONG *regs; };
static struct Library *TntBase; static struct tcore *core;
static struct MsgPort port; static struct Interrupt softint; static struct timerequest req; static int running, model, devopen;
static ULONG freq;                              /* of the E clock */
static volatile u32 anchor_c, anchor_e;         /* this cycle of the C64 sounds at this time */
u32 snd_events, snd_ints, snd_late;

static struct tcore *OpenCore(ULONG id) { register struct Library *a6 __asm("a6") = TntBase; register ULONG d0 __asm("d0") = id; __asm volatile("jsr -42(%%a6)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return (struct tcore *)d0; }
static void CloseCore(struct tcore *c) { register struct Library *a6 __asm("a6") = TntBase; register struct tcore *a0 __asm("a0") = c; __asm volatile("jsr -48(%%a6)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory"); }
/* pairs of register and value, 255 at the end */
static void WriteRegs(struct tcore *c, const UBYTE *p) { register struct Library *a6 __asm("a6") = TntBase; register struct tcore *a0 __asm("a0") = c; register const UBYTE *a1 __asm("a1") = p; __asm volatile("jsr -54(%%a6)" : "+r"(a0), "+r"(a1) : "r"(a6) : "d0", "d1", "cc", "memory"); }
static void WriteBits(struct tcore *c, ULONG b) { register struct Library *a6 __asm("a6") = TntBase; register struct tcore *a0 __asm("a0") = c; register ULONG d0 __asm("d0") = b; __asm volatile("jsr -60(%%a6)" : "+r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory"); }

/* when a cycle of the C64 has to sound: freq / 985248, in 16.16 */
static u32 ratio;
static inline u32 when(u32 t) { s32 d = t - anchor_c; return anchor_e + (d < 0 ? -(s32)(((u32)-d * ratio + 32768) >> 16) : ((u32)d * ratio + 32768) >> 16); }

static void __attribute__((noinline)) serve(void)
{
	struct EClockVal e; u32 now, next; int n = 0; UBYTE buf[2 * 32 + 2];
	snd_ints++;
	if (!GetMsg(&port) || !running) { running = 0; return; }
	ReadEClock(&e); now = e.ev_lo; next = now + freq / 200;
	while (sidq_tail != sidq_head) {
		struct sidev *q = &sidq[sidq_tail & (SIDQ - 1)]; u32 w = when(q->t);
		if ((s32)(w - now) > 25) { if ((s32)(next - w) > 0) next = w; break; }          /* some 35 microseconds before is good */
		if ((s32)(now - w) > (s32)(freq / 100)) snd_late++;
		buf[n++] = q->reg; buf[n++] = q->val; sidq_tail++; snd_events++;
		if (n == 64) { buf[n] = 255; WriteRegs(core, buf); n = 0; }
	}
	if (n) { buf[n] = 255; WriteRegs(core, buf); }
	if ((s32)(next - now) < 40) next = now + 40;
	req.tr_time.tv_secs = e.ev_hi + (next < now); req.tr_time.tv_micro = next;
	req.tr_node.io_Command = TR_ADDREQUEST; BeginIO((struct IORequest *)&req);
}

int snd_open(ULONG e, int m)
{
	freq = e; ratio = (u32)((unsigned long long)freq * 65536 / 985248); model = m;
	if (core) return 1;
	if (!TntBase && !(TntBase = OpenLibrary((STRPTR)"trinity.library", 1))) return 0;
	if (!(core = OpenCore(0x53494431))) { snd_close(); return 0; }  /* SID1 */
	if (TntBase->lib_Version >= 2 && TntBase->lib_NegSize >= 60) WriteBits(core, 0x30 | (m ? 0x80 : 0));    /* left and right; 8580 */
	memset(&port, 0, sizeof port); memset(&softint, 0, sizeof softint);
	softint.is_Code = (void (*)())serve; softint.is_Node.ln_Type = NT_INTERRUPT;
	port.mp_Node.ln_Type = NT_MSGPORT; port.mp_Flags = PA_SOFTINT; port.mp_SigTask = (APTR)&softint; NewList(&port.mp_MsgList);
	req.tr_node.io_Message.mn_ReplyPort = &port; req.tr_node.io_Message.mn_Length = sizeof req;
	if (OpenDevice((STRPTR)"timer.device", UNIT_WAITECLOCK, (struct IORequest *)&req, 0)) { snd_close(); return 0; }
	devopen = 1; snd_silence(); return 1;
}
/* all the registers as they were, or silence */
static void all(int on) { UBYTE b[2 * 25 + 1]; int i; if (!core) return; for (i = 0; i < 25; i++) { b[i * 2] = i; b[i * 2 + 1] = on ? C.sid[i] : 0; } b[50] = 255; WriteRegs(core, b); }
void snd_silence(void) { all(0); }
void snd_start(void)
{
	struct EClockVal e;
	if (!core || running) return;
	sidq_tail = sidq_head; all(1); ReadEClock(&e); anchor_c = C.clk; anchor_e = e.ev_lo + freq / 40;
	snd_events = snd_ints = snd_late = 0; running = 1; C.sidon = 1;
	req.tr_time.tv_secs = e.ev_hi; req.tr_time.tv_micro = e.ev_lo + 100; req.tr_node.io_Command = TR_ADDREQUEST; SendIO((struct IORequest *)&req);
}
void snd_stop(void)
{
	C.sidon = 0;
	if (running) { running = 2; Disable(); running = 0; Enable(); if (!CheckIO((struct IORequest *)&req)) AbortIO((struct IORequest *)&req); { int i; for (i = 0; i < 100 && !CheckIO((struct IORequest *)&req); i++); } }
	snd_silence();
}
/* each frame: the cycle c is now, at the time e */
void snd_frame(u32 c, u32 e) { if (!running) return; Disable(); anchor_c = c; anchor_e = e + freq / 50; Enable(); }
/* OSC3 and ENV3 are in the chip */
int snd_read(int r) { int v; if (!core) return 0; Disable(); core->regs[0] = r; v = core->regs[1] & 255; Enable(); return v; }
void snd_close(void)
{
	if (core) { snd_stop(); CloseCore(core); core = 0; }
	if (devopen) { CloseDevice((struct IORequest *)&req); devopen = 0; }
	if (TntBase) { CloseLibrary(TntBase); TntBase = 0; }
}
