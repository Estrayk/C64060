/* soft.c - the SID made by the 68060, by Paula or by AHI
 *
 * Paula: 14 bits, with two channels for each side, the high byte at volume 64
 * and the rest at volume 1, all through audio.device.
 * AHI: 16 bits, at the rate that the user chose for unit 0, see ahi.c.
 * The emulator has its own clock, so nothing waits here: the sound is made a
 * bit longer or shorter to keep the same quantity in the queue. */
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <devices/audio.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include <clib/alib_protos.h>
#include "../src/c64.h"
#include "../src/sid.h"
#include "sound.h"
#include "soft.h"
#include "ahi.h"

#define PER 128                 /* 27.7 kHz */
#define BUFS 6
#define BUFLEN (SID_MOST + 8)
ULONG soft_gaps, soft_drops, soft_blocks, soft_time, soft_queue[12];
static struct MsgPort *port; static struct IOAudio *io[BUFS][4], *all; static UBYTE *chip; static int busy[BUFS], next, kind;       /* 1 Paula, 2 AHI */
static short pcm[SID_MOST];

/* ---- Paula ------------------------------------------------------------------------ */
static void command(int c) { all->ioa_Request.io_Command = c; all->ioa_Request.io_Flags = IOF_QUICK; BeginIO((struct IORequest *)all); WaitIO((struct IORequest *)all); }
static int waiting(void)
{
	int b, i, n = 0;
	for (b = 0; b < BUFS; b++) if (busy[b]) {
		for (i = 0; i < 4 && CheckIO((struct IORequest *)io[b][i]); i++);
		if (i < 4) n++; else { for (i = 0; i < 4; i++) WaitIO((struct IORequest *)io[b][i]); busy[b] = 0; }
	}
	return n;
}
static void paula_close(void)
{
	int b, i;
	for (b = 0; b < BUFS; b++) for (i = 0; i < 4; i++) if (io[b][i]) { FreeVec(io[b][i]); io[b][i] = 0; }
	if (all) { if (all->ioa_Request.io_Device) CloseDevice((struct IORequest *)all); FreeVec(all); all = 0; }
	if (port) { DeleteMsgPort(port); port = 0; }
	if (chip) { FreeVec(chip); chip = 0; }
}
static int paula_open(void)
{
	static UBYTE mask[1] = { 15 }; int b, i;
	if (!(port = CreateMsgPort()) || !(all = AllocVec(sizeof *all, MEMF_PUBLIC | MEMF_CLEAR)) || !(chip = AllocVec(BUFS * 2 * BUFLEN, MEMF_CHIP | MEMF_CLEAR))) goto bad;
	all->ioa_Request.io_Message.mn_ReplyPort = port; all->ioa_Request.io_Message.mn_Length = sizeof *all; all->ioa_Request.io_Message.mn_Node.ln_Pri = 50; all->ioa_Data = mask; all->ioa_Length = 1;
	if (OpenDevice((STRPTR)"audio.device", 0, (struct IORequest *)all, 0)) { all->ioa_Request.io_Device = 0; goto bad; }
	for (b = 0; b < BUFS; b++) for (i = 0; i < 4; i++) {
		if (!(io[b][i] = AllocVec(sizeof *all, MEMF_PUBLIC))) goto bad;
		*io[b][i] = *all; io[b][i]->ioa_Request.io_Unit = (struct Unit *)(1 << i);
	}
	return 1;
bad:
	paula_close(); return 0;
}
/* n samples, or silence. Channels 0 and 1 have the high byte, 3 and 2 the low one */
static void paula_put(const short *s, int n)
{
	UBYTE *h = chip + next * 2 * BUFLEN, *l = h + BUFLEN; int i;
	if (!s) memset(h, 0, 2 * BUFLEN);
	else {  /* four at a time: the memory of Paula is slow */
		ULONG *a = (ULONG *)h, *b = (ULONG *)l;
		for (i = 0; i < n; i += 4, s += 4) {
			ULONG x = *(ULONG *)s, y = *(ULONG *)(s + 2);
			*a++ = (x & 0xff000000) | (x & 0xff00) << 8 | (y >> 16 & 0xff00) | (y >> 8 & 0xff);
			*b++ = ((x & 0x00fc0000) << 6 | (x & 0xfc) << 14 | (y >> 10 & 0x3f00) | (y >> 2 & 0x3f));
		}
	}
	for (i = 0; i < 4; i++) {
		struct IOAudio *a = io[next][i]; int low = i > 1;
		a->ioa_Request.io_Command = CMD_WRITE; a->ioa_Request.io_Flags = ADIOF_PERVOL; a->ioa_Data = low ? l : h; a->ioa_Length = n; a->ioa_Period = PER; a->ioa_Volume = low ? 1 : 64; a->ioa_Cycles = 1;
		BeginIO((struct IORequest *)a);
	}
	busy[next] = 1; next = (next + 1) % BUFS;
}

/* ---- AHI: blocks of the same length ------------------------------------------------- */
static int fill; static ULONG silent;
static void ahi_put(const short *s, int n)
{
	static short *to; int k;
	while (n) {
		if (!fill && !(to = ahi_block())) { soft_drops++; return; }
		k = ahi_len - fill; if (k > n) k = n;
		if (s) { memcpy(to + fill, s, k * 2); s += k; } else memset(to + fill, 0, k * 2);
		n -= k; fill += k; if (fill == ahi_len) { ahi_send(); fill = 0; }
	}
}

/* ---- both ------------------------------------------------------------------------------ */
int soft_open(int ahi, int m)
{
	ULONG rate;
	if (kind) return 1;
	soft_gaps = soft_drops = soft_blocks = soft_time = 0; memset(soft_queue, 0, sizeof soft_queue);
	if (ahi) { if (!(rate = ahi_open())) return 0; kind = 2; silent = 0; }
	else { if (!paula_open()) return 0; kind = 1; next = 0; memset(busy, 0, sizeof busy); rate = ((GfxBase->DisplayFlags & REALLY_PAL) ? 3546895 : 3579545) / PER; }
	sid_open(rate, m); return 1;
}
static int going, first;
void soft_start(void) { if (!kind || going) return; sidq_tail = sidq_head; volq_n = 0; sid_state(C.sid, C.clk); going = first = 1; C.sidon = 1; }
void soft_stop(void)
{
	int i;
	C.sidon = 0; if (!going) return;
	going = 0; volq_n = 0;
	if (kind == 1) {        /* let it end, it is very short; to abort is the last resort */
		for (i = 0; i < 12 && waiting(); i++) Delay(1);
		if (waiting()) { command(CMD_FLUSH); for (i = 0; i < 12 && waiting(); i++) Delay(1); }
	}
}
void soft_frame(void)
{
	struct EClockVal e; ULONG t; int n, q, trim;
	if (!going) { volq_n = 0; return; }
	ReadEClock(&e); t = e.ev_lo;
	q = kind == 1 ? waiting() : ahi_waiting();
	soft_queue[q > 11 ? 11 : q]++;
	/* one to two frames of sound have to be waiting now */
	trim = q > (kind == 1 ? 2 : 4) ? 1 : kind == 2 && q < 3 ? -1 : 0;
	n = sid_make(C.clk, pcm, snd_volume, trim); volq_n = 0;
	if (kind == 1) {
		if (q >= BUFS - 2) soft_drops++;
		else {
			if (!q) { if (!first) soft_gaps++; command(CMD_STOP); paula_put(0, 600); paula_put(pcm, n); command(CMD_START); }       /* the four at the same time */
			else paula_put(pcm, n);
		}
	} else {
		if (first || ahi_silent != silent) { if (!first) soft_gaps++; ahi_put(0, ahi_len * (first ? 2 : 1)); silent = ahi_silent; }
		ahi_put(pcm, n);
	}
	first = 0; soft_blocks++; ReadEClock(&e); soft_time += e.ev_lo - t;
}
void soft_close(void) { if (!kind) return; soft_stop(); if (kind == 1) paula_close(); else ahi_close(); kind = 0; }
