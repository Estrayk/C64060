/* prof.c - only for tests (PROF=1 build.sh): where the processor really is
 *
 * A software interrupt of timer.device looks for the place that it interrupted,
 * in the frame that the processor left on the stack of the system. */
#ifdef PROF
#include <string.h>
#include <exec/types.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <clib/alib_protos.h>
extern char hot_start[], hot_end[]; extern struct Device *TimerBase; int hot_align(void);
static struct MsgPort port; static struct Interrupt si; static struct timerequest req; static volatile int on; static ULONG *hits, none, all; int prof_from = 0;
static void __attribute__((noinline)) look(ULONG *sp)
{
	UWORD *p = (UWORD *)sp; int i; ULONG a = (ULONG)hot_start - 0x4000, b = (ULONG)hot_end + 0x8000; struct EClockVal e;
	if (!GetMsg(&port) || !on) { on = 0; return; }
	all++;
	for (i = 0; i < 400; i++) { ULONG pc = *(ULONG *)(p + i + 1); if (!(p[i] & 0x2700) && !(p[i] & 0x58e0) && (p[i + 3] & 0xf000) == 0 && pc >= a && pc < b) { hits[(pc - a) >> 4]++; break; } }
	if (i == 400) none++;
	ReadEClock(&e); e.ev_lo += 650 + (e.ev_lo & 63);
	req.tr_time.tv_secs = e.ev_hi; req.tr_time.tv_micro = e.ev_lo; req.tr_node.io_Command = TR_ADDREQUEST; BeginIO((struct IORequest *)&req);
}
static void code(void) { register ULONG *sp __asm("sp"); look(sp); }
void prof_start(void)
{
	struct EClockVal e; if (!hits) hits = AllocVec(65536 * 4, MEMF_ANY | MEMF_CLEAR);
	si.is_Code = (void (*)())code; si.is_Node.ln_Type = NT_INTERRUPT; port.mp_Node.ln_Type = NT_MSGPORT; port.mp_Flags = PA_SOFTINT; port.mp_SigTask = (APTR)&si; NewList(&port.mp_MsgList);
	req.tr_node.io_Message.mn_ReplyPort = &port; req.tr_node.io_Message.mn_Length = sizeof req; OpenDevice((STRPTR)"timer.device", UNIT_WAITECLOCK, (struct IORequest *)&req, 0);
	on = 1; ReadEClock(&e); req.tr_time.tv_secs = e.ev_hi; req.tr_time.tv_micro = e.ev_lo + 700; req.tr_node.io_Command = TR_ADDREQUEST; SendIO((struct IORequest *)&req);
}
void prof_stop(void)
{
	BPTR f; ULONG h[4]; int i; if (!on) return; on = 0; Delay(5); CloseDevice((struct IORequest *)&req);
	h[0] = (ULONG)hot_start; h[1] = (ULONG)hot_end; h[2] = all; h[3] = none; if ((f = Open((STRPTR)"RAM:prof", MODE_NEWFILE))) { Write(f, h, 16); Write(f, hits, 65536 * 4); Close(f); } (void)i;
}
#endif
