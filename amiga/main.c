/* main.c - Commodore 64 for the Amiga with 68060: the screen, the controls and the files
 *
 * Screen: AGA planar, or any graphics card through P96. Joystick by
 * lowlevel.library. The SID of the Trinity, see sound.c. No MMU, no FPU, no
 * hardware taken from the system. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <intuition/screens.h>
#include <libraries/asl.h>
#include <libraries/lowlevel.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/asl.h>
#include <proto/lowlevel.h>
#include <proto/timer.h>
#include <proto/Picasso96.h>
#include <clib/alib_protos.h>
#include "../src/c64.h"
#include "sound.h"
#include "cards.h"
#include "window.h"
#include "soft.h"

#include "ui.h"
#include "games.h"
static const char version[] __attribute__((used)) = "$VER: " NAME " " VERSION " (31.12.2026)"; unsigned long __stack = 65536;
void v_c2pm(const u32 *, u32 *, u32 *, u32 *, u32 *, u32, u32 *);
int v_diff(const u32 *, u32 *);
void v_chunkym(const u8 *, u8 *, const u16 *, u32);

struct Library *P96Base, *LowLevelBase, *AslBase; struct Device *TimerBase;
enum { A_FILE, A_AGA, A_RTG, A_FRAMES, A_FAST, A_JOY1, A_TRUE, A_NOSOUND, A_8580, A_VOLUME, A_PAULA, A_AHI, A_ASID, A_PICO, A_BLASTER, A_LOG, A_REU, A_WINDOW, A_OVERLAY, A_SCALE, A_TWO, A_PALETTE, A_PAL, A_NTSC, A_BUTTONUP, A_BASIC, A_STATE, A_COUNT };
#define TEMPLATE "FILE,AGA/S,RTG/S,FRAMES/K/N,FAST/S,JOY1/S,TRUEDRIVE/S,NOSOUND/S,SID8580/S,VOLUME/K/N,PAULA/S,AHI/S,AMIGASID/S,USBSID/S,SIDBLASTER/S,SIDLOG/K,REU/S,WINDOW/S,OVERLAY/S,SCALE/K/N,TWOJOYS/S,PALETTE/K,PAL/S,NTSC/S,BUTTONUP/S,BASIC/S,STATE/K"
static LONG arg[A_COUNT];
static struct timerequest treq; static ULONG efreq;
static struct MsgPort *tport;
static ULONG tick(void) { struct EClockVal e; efreq = ReadEClock(&e); return e.ev_lo; }
static void fail(const char *s) { struct EasyStruct e = { sizeof e, 0, (STRPTR)NAME, (STRPTR)"%s", (STRPTR)"OK" }; APTR a = (APTR)s; EasyRequestArgs(NULL, &e, NULL, &a); }

/* ---- screen: 320 pixels, the window and the border above and below ---------- */
static struct Screen *scr; static struct Window *win; static UBYTE *blank, *planes[4]; static int rtg, windowed, rowbytes, top, height;
static u32 shadow[256][40]; static u16 dirty[256];     /* the blocks of 32 pixels to send: bit 9 is the first */
static u32 chip[256][10][4];   /* AGA: what there is on the screen, to write only the planes that change */
static u16 pairs[256]; static ULONG drawn, lines_;
/* ours, and two of those that come with VICE: Colodore (colodore.com) and C64HQ */
static const UBYTE palettes[PALETTES][16][3] = {
	{ {0,0,0},{255,255,255},{136,57,50},{103,182,189},{139,63,150},{85,160,73},{64,49,141},{191,206,114},{139,84,41},{87,66,0},{184,105,98},{80,80,80},{120,120,120},{148,224,137},{120,105,196},{159,159,159} },
	{ {0,0,0},{255,255,255},{150,40,46},{91,214,206},{159,45,173},{65,185,54},{39,36,196},{239,243,71},{159,72,21},{94,53,0},{218,95,102},{71,71,71},{120,120,120},{145,255,132},{104,100,255},{174,174,174} },
	{ {10,10,10},{255,248,255},{133,31,2},{101,205,168},{167,59,159},{77,171,25},{26,12,146},{235,227,83},{169,75,2},{68,30,0},{210,128,116},{70,70,70},{139,139,139},{142,246,142},{77,145,209},{186,186,186} } };
#define pal palettes[cfg.palette]

/* ---- graphics card, full screen -------------------------------------------------
 * 320 x 240 if there is such a mode. Many modern cards have none: then a bigger one,
 * with the picture 2, 3 or 4 times as big in the middle. On a wide monitor, a wide mode */
/* the size of the Workbench if it is a wide one (16:9, 16:10): then so is the monitor,
 * and it would stretch a mode of 4:3 */
static int wide_monitor(int *w, int *h)
{
	struct Screen *s = LockPubScreen((STRPTR)"Workbench"); ULONG id;
	if (!s) return 0;
	*w = s->Width; *h = s->Height;          /* it can be bigger than what is seen */
	if (p96GetBitMapAttr(s->RastPort.BitMap, P96BMA_ISP96) && (id = GetVPModeID(&s->ViewPort)) != INVALID_ID) {
		int x = p96GetModeIDAttr(id, P96IDA_WIDTH), y = p96GetModeIDAttr(id, P96IDA_HEIGHT);
		if (x >= 320 && y >= 200) *w = x, *h = y;
	}
	UnlockPubScreen(NULL, s);
	return *w * 10 >= *h * 15;
}
/* the sizes to try, in order; *wides: how many of them, from `first', have to be wide.
 * Of the Workbench no more than 1200 lines: the picture has a limit */
static int card_sizes(UWORD size[][2], int small, int *first, int *wides)
{
	static const UWORD normal[][2] = { {640,480}, {800,600}, {1024,768}, {1280,1024}, {1920,1080} }; int n = 0, i, w, h;
	if (small) size[n][0] = 320, size[n++][1] = 240;
	*first = n;
	if (wide_monitor(&w, &h)) {
		if (h <= 1200) size[n][0] = w, size[n++][1] = h;
		size[n][0] = 1280; size[n++][1] = 720; size[n][0] = 1920; size[n++][1] = 1080;
	}
	*wides = n - *first;
	for (i = 0; i < 5; i++) size[n][0] = normal[i][0], size[n++][1] = normal[i][1];
	return n;
}
static int zoom, offset_x, offset_y; static u32 wide[256];
static struct Screen *card_screen(void)
{
	static UWORD size[10][2]; int count, first, wides, small = !(arg[A_SCALE] && *(LONG *)arg[A_SCALE] > 1);
	ULONG id, best = INVALID_ID; int i, w = 320, h = 240, mw, mh, z; struct Screen *s;
	zoom = 1; count = card_sizes(size, small, &first, &wides);
	for (i = 0; i < count; i++) {
		id = p96BestModeIDTags(P96BIDTAG_NominalWidth, size[i][0], P96BIDTAG_NominalHeight, size[i][1], P96BIDTAG_Depth, 8, P96BIDTAG_FormatsAllowed, RGBFF_CLUT, TAG_DONE);
		if (id == INVALID_ID) continue;
		mw = p96GetModeIDAttr(id, P96IDA_WIDTH); mh = p96GetModeIDAttr(id, P96IDA_HEIGHT);
		if (i < first && (mw < 320 || mh < 240)) mw = 320, mh = 240;      /* it doesn't say: as asked */
		if (mw < 320 || mh < 240) continue;
		if (i >= first && i < first + wides && mw * 10 < mh * 15) continue;
		z = mw / 320 < mh / 240 ? mw / 320 : mh / 240; if (z > 4) z = 4;
		if (i < first) { if (mw <= 400 && mh <= 300) { best = id; w = mw; h = mh; break; } continue; }
		if (best == INVALID_ID) best = id, w = mw, h = mh;        /* if there is nothing better */
		if (z > 1) { best = id; w = mw; h = mh; zoom = z; break; }
	}
	if (best == INVALID_ID) return 0;
	s = OpenScreenTags(NULL, SA_DisplayID, best, SA_Width, w, SA_Height, h, SA_Depth, 8, SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Type, CUSTOMSCREEN, SA_Title, (ULONG)NAME, TAG_DONE);
	if (s && !p96GetBitMapAttr(s->RastPort.BitMap, P96BMA_ISP96)) { CloseScreen(s); s = 0; }
	offset_x = (w - 320 * zoom) / 2 & ~3; offset_y = (h - 240 * zoom) / 2;
	for (i = 0; i < 256; i++) wide[i] = (i >> 4) * 0x01010000u | (i & 15) * 0x0101u;
	return s;
}
/* the blocks of 32 pixels that changed, `zoom' times as big. The memory of the card
 * is only written */
static void zoom_line(const UBYTE *src, UBYTE *dst, int pitch, u32 d)
{
	int x, n, k; ULONG line[32];
	for (x = 0; x < 10; x++, src += 16, dst += 32 * zoom) if (d >> (9 - x) & 1) {
		if (zoom == 2) { ULONG *a = (ULONG *)dst, *b = (ULONG *)(dst + pitch); for (n = 0; n < 16; n++) { u32 v = wide[src[n]]; *a++ = v; *b++ = v; } }
		else {
			UBYTE *o = (UBYTE *)line;
			for (n = 0; n < 16; n++) { for (k = 0; k < zoom; k++) *o++ = src[n] >> 4; for (k = 0; k < zoom; k++) *o++ = src[n] & 15; }
			for (k = 0; k < zoom; k++) { ULONG *a = (ULONG *)(dst + k * pitch); for (n = 0; n < 8 * zoom; n++) *a++ = line[n]; }
		}
	}
}

/* everything again, after something else was on the screen */
static void redraw(void)
{
	int y, x, p;
	if (!rtg) { WaitBlit(); for (y = 0; y < height; y++) for (x = 0; x < 10; x++) for (p = 0; p < 4; p++) chip[y][x][p] = ((u32 *)(planes[p] + y * rowbytes))[x]; }
	memset(dirty, 255, sizeof dirty);
}
static const char *playing; static char title[2][100];
static int open_display(int want)
{
	static struct TagItem border[] = { { VTAG_BORDERBLANK_SET, TRUE }, { TAG_DONE, 0 } };
	ULONG t[16 * 3 + 2]; int i, k;
	rtg = windowed = 0;
	if (want >= D_WINDOW) {
		P96Base = OpenLibrary((STRPTR)"Picasso96API.library", 2);
		height = WH; top = C.ntsc ? 23 : 31; sprintf(title[0], NAME " - %.60s", (char *)FilePart((STRPTR)playing));
		if (!(win = ww_open(cfg.size + 1, want == D_OVERLAY, pal, IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW | IDCMP_ACTIVEWINDOW | IDCMP_CLOSEWINDOW, title[0]))) return 0;
		windowed = rtg = 1; memset(shadow, 0, sizeof shadow); redraw(); return 1;
	}
	if (want != 1 && (P96Base = OpenLibrary((STRPTR)"Picasso96API.library", 2))) rtg = (scr = card_screen()) != 0;
	if (!rtg) {
		ULONG id = PAL_MONITOR_ID | LORES_KEY; struct Rectangle clip = { 0, 0, 319, 255 }, most; int h = 256;
		if (want == 2) return 0;
		/* an NTSC C64 has 60 pictures per second, and so has an NTSC screen: 240 lines, nearly all that it can show.
		 * Without that monitor, the same lines in the middle of a PAL one */
		if (C.ntsc) {
			h = 240;
			if (!ModeNotAvailable(NTSC_MONITOR_ID | LORES_KEY) && QueryOverscan(id = NTSC_MONITOR_ID | LORES_KEY, &most, OSCAN_MAX)) { clip.MinY = most.MinY + (most.MaxY - most.MinY + 1 > h ? (most.MaxY - most.MinY + 1 - h) / 2 : 0); clip.MaxY = clip.MinY + h - 1; }
			else id = PAL_MONITOR_ID | LORES_KEY, clip.MinY = 8, clip.MaxY = 247;
		}
		if (ModeNotAvailable(id)) id = LORES_KEY;
		scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_DClip, (ULONG)&clip, SA_Width, 320, SA_Height, h, SA_Depth, 4, SA_VideoControl, (ULONG)border, SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Type, CUSTOMSCREEN, SA_Title, (ULONG)NAME, TAG_DONE);
		if (!scr) return 0;
		for (i = 0; i < 4; i++) planes[i] = scr->RastPort.BitMap->Planes[i];
		rowbytes = scr->RastPort.BitMap->BytesPerRow;
	}
	height = rtg || C.ntsc ? 240 : 256; top = rtg && !C.ntsc ? 31 : 23;      /* the last line of NTSC is 262 */
	for (i = 0; i < 256; i++) pairs[i] = (i >> 4) << 8 | (i & 15);
	win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, 0, WA_Width, scr->Width, WA_Height, scr->Height, WA_Backdrop, TRUE, WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE,
		WA_SimpleRefresh, TRUE, WA_NoCareRefresh, TRUE, WA_IDCMP, IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW | IDCMP_ACTIVEWINDOW, TAG_DONE);
	if (!win) return 0;
	t[0] = 16 << 16; for (i = 0; i < 16; i++) for (k = 0; k < 3; k++) t[1 + i * 3 + k] = pal[i][k] * 0x01010101u; t[49] = 0;
	LoadRGB32(&scr->ViewPort, t);
	if ((blank = AllocVec(16, MEMF_CHIP | MEMF_CLEAR))) SetPointer(win, (UWORD *)blank, 1, 16, 0, 0);
	memset(shadow, 0, sizeof shadow); redraw();
	return 1;
}
static void close_display(void)
{
	if (windowed) { ww_close(); win = 0; windowed = 0; }
	if (win) { ClearPointer(win); CloseWindow(win); win = 0; }
	if (scr) { CloseScreen(scr); scr = 0; }
	if (blank) { FreeVec(blank); blank = 0; }
	if (P96Base) { CloseLibrary(P96Base); P96Base = 0; }
}

/* a line comes from the VIC: keep it if it is different */
static void show_line(int y, const u32 *c)
{
	y -= top; if ((unsigned)y >= (unsigned)height) return;
	dirty[y] |= v_diff(c + 4, shadow[y]);
}

/* the lines that changed go to the screen */
static void show_frame(void)
{
	int y; LONG lock = 0; struct RenderInfo ri;
	if (windowed) ww_idle();
	for (y = 0; y < height && !dirty[y]; y++);
	drawn++;
	if (y == height) return;
	if (windowed) {
		if (!ww_begin()) return;
		for (; y < height; y++) if (dirty[y]) { ww_line(y, shadow[y], dirty[y]); dirty[y] = 0; lines_++; }
		ww_end(); return;
	}
	if (rtg && !(lock = p96LockBitMap(scr->RastPort.BitMap, (UBYTE *)&ri, sizeof ri))) return;
	for (; y < height; y++) if (dirty[y]) {
		u32 d = dirty[y]; dirty[y] = 0; lines_++;
		if (rtg) {
			UBYTE *o = (UBYTE *)ri.Memory + (y * zoom + offset_y) * ri.BytesPerRow + offset_x;
			if (zoom == 1) v_chunkym((u8 *)shadow[y], o, pairs, d); else zoom_line((UBYTE *)shadow[y], o, ri.BytesPerRow, d);
		}
		else { int o = y * rowbytes; v_c2pm(shadow[y], (u32 *)(planes[0] + o), (u32 *)(planes[1] + o), (u32 *)(planes[2] + o), (u32 *)(planes[3] + o), d, chip[y][0]); }
	}
	if (lock) p96UnlockBitMap(scr->RastPort.BitMap, lock);
}

/* how much of the 68060 it takes and the pictures per second, in the border at
 * the top right; new every second. It goes on the picture of the VIC, that may
 * have painted there again */
#define MW 12           /* the light of the drive, a space and 10 characters */
static int showcpu; static u32 digits[8][MW]; static int metered;
/* in the title of the window, if there is one */
static void titled(ULONG p, ULONG f)
{
	static int k; char *t = title[k ^= 1];
	sprintf(t, NAME " - %.60s", (char *)FilePart((STRPTR)playing)); if (showcpu) sprintf(t + strlen(t), "  %lu%%  %lu FPS%s", p, f, D15.awake ? "  1541" : "");
	SetWindowTitles(win, (STRPTR)t, (STRPTR)~0);
}
static void meter(ULONG p, ULONG f)
{
	int i, r, k; char b[32]; sprintf(b, "%3lu%% %2luFPS", p > 999 ? 999 : p, f > 99 ? 99 : f); metered = 1;
	for (r = 0; r < 8; r++) for (i = 0; i < 10; i++) { u32 l = 0; int c = b[i] >= 'A' ? b[i] - 64 : b[i], g = C.chr[c * 8 + r]; for (k = 0; k < 8; k++) l = l << 4 | (g >> (7 - k) & 1); digits[r][i + 2] = l; }
}
/* the light of the drive: grey, or it blinks in green when it reads or writes */
static int ledtime;
static void light(void)
{
	static const u32 off[8] = { 0x00bbbb00, 0x0bbbbbb0, 0xbbbbbbbb, 0xbbbbbbbb, 0xbbbbbbbb, 0xbbbbbbbb, 0x0bbbbbb0, 0x00bbbb00 },
		on[8] = { 0x00555500, 0x05dddd50, 0x5d11ddd5, 0x5d1dddd5, 0x5dddddd5, 0x5dddddd5, 0x05dddd50, 0x00555500 };
	static u32 was; int r; const u32 *p;
	if (disk_busy != was) { was = disk_busy; if (!ledtime) ledtime = 47; else if (ledtime < 16) ledtime += 32; }
	p = ledtime & 8 ? on : off; if (ledtime) ledtime--;
	for (r = 0; r < 8; r++) digits[r][0] = C.disk.img ? p[r] : 0;
}
static void overlay(void)
{
	int r, i; u32 *s = shadow[2] + 40 - MW, *d = digits[0];
	for (r = 0; r < 8; r++, s += 40, d += MW) for (i = 0; i < MW; i++) if (s[i] != d[i]) { s[i] = d[i]; dirty[2 + r] |= 512 >> ((40 - MW + i) >> 2); }
}
/* a message on the picture, for some seconds, with the letters of the C64 */
static u32 letters[8][40]; static int msglen, msgtime;
#define REDRAW { memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); }
static void message(const char *t)
{
	int i, r, k; for (msglen = 0; t[msglen] && msglen < 28; msglen++);
	for (i = 0; i < msglen; i++) for (r = 0; r < 8; r++) { int c = (unsigned char)t[i], g; u32 l = 0; c = c >= 'a' && c <= 'z' ? c - 96 : c >= 'A' && c <= 'Z' ? c - 64 : c & 63; g = C.chr[c * 8 + r]; for (k = 0; k < 8; k++) l = l << 4 | (g >> (7 - k) & 1); letters[r][i] = l; }
	msgtime = 250;
}
static void show_message(void)
{
	int r, i;
	for (r = 0; r < 8; r++) for (i = 0; i < msglen; i++) if (shadow[2 + r][i] != letters[r][i]) { shadow[2 + r][i] = letters[r][i]; dirty[2 + r] |= 512 >> (i >> 2); }
	if (!--msgtime) REDRAW
}

/* ---- keyboard and joystick ----------------------------------------------------- */
static int state, newdisk, quit, paused, fast, port, two;       /* newdisk: 1 the user chooses it, 2 the next one; state: 1 save, 2 load */
 static UBYTE down[128], held[128];
/* Amiga key, C64 key: column * 8 + row; 64 + n: with shift */
static const UBYTE keymap[][2] = {
	{0x01,56},{0x02,59},{0x03,8},{0x04,11},{0x05,16},{0x06,19},{0x07,24},{0x08,27},{0x09,32},{0x0a,35},{0x0b,43},{0x0c,53},{0x00,57},{0x0d,48},
	{0x10,62},{0x11,9},{0x12,14},{0x13,17},{0x14,22},{0x15,25},{0x16,30},{0x17,33},{0x18,38},{0x19,41},{0x1a,46},{0x1b,49},
	{0x20,10},{0x21,13},{0x22,18},{0x23,21},{0x24,26},{0x25,29},{0x26,34},{0x27,37},{0x28,42},{0x29,45},{0x2a,50},{0x2b,54},
	{0x31,12},{0x32,23},{0x33,20},{0x34,31},{0x35,28},{0x36,39},{0x37,36},{0x38,47},{0x39,44},{0x3a,55},
	{0x40,60},{0x41,0},{0x42,58},{0x44,1},{0x45,63},{0x46,51},{0x4c,64+7},{0x4d,7},{0x4e,2},{0x4f,64+2},{0x5e,40},{0x4a,43},
	{0x50,4},{0x51,64+4},{0x52,5},{0x53,64+5},{0x54,6},{0x55,64+6},{0x56,3},{0x57,64+3},{0x60,15},{0x61,52},{0x63,58},{0x64,61},{0x65,61} };

/* The left Amiga key puts the next disk when it is let go, and only if it was
 * pressed alone: with others it belongs to the system (Amiga + M, Amiga + N) */
static int alone;
static int ontop(void) { return IntuitionBase->FirstScreen == win->WScreen; }

/* a joystick or a pad: 0 if there is none */
static int stick(int unit, u8 *j)
{
	ULONG p = ReadJoyPort(unit), t = p & JP_TYPE_MASK;
	if (t != JP_TYPE_JOYSTK && t != JP_TYPE_GAMECTLR) return 0;
	if (p & JPF_JOY_UP) *j |= 1; if (p & JPF_JOY_DOWN) *j |= 2; if (p & JPF_JOY_LEFT) *j |= 4; if (p & JPF_JOY_RIGHT) *j |= 8; if (p & JPF_BUTTON_RED) *j |= 16;
	if (p & JPF_BUTTON_BLUE) { if (cfg.button2) *j |= 1; else C.keys[7] |= 16; }        /* up, for the games that jump with it; or the space */
	return 1;
}
static void input(void)
{
	struct IntuiMessage *m; unsigned i; u8 j = 0, k2 = 0;
	while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) {
		ULONG cl = m->Class; int c = m->Code; ReplyMsg((struct Message *)m);
		if (cl == IDCMP_RAWKEY) {
			int k = c & 127, d = !(c & 128);
			down[k] = d; if (d) held[k] = 3;        /* some keyboard adapters press and release at once */
			if (d && k == 0x59) quit = 1;
			if (d && k == 0x58) port = 3 - port;
			if (d && k == 0x5b) fast = !fast;
			if (d && k == 0x5d) newdisk = 1;
			if (d) alone = k == 0x66 && ontop();
			else if (k == 0x66) { if (alone && ontop()) newdisk = 2; alone = 0; }
			if (d && (k == 0x21 || k == 0x28) && down[0x66] && ontop()) { state = k == 0x21 ? 1 : 2; down[k] = held[k] = 0; }      /* left Amiga + S, L */
			if (d && k == 0x5a) { showcpu = !showcpu; metered = 0; REDRAW }
		} else if (cl == IDCMP_INACTIVEWINDOW) { paused = !windowed; memset(down, 0, 128); alone = 0; }     /* a window goes on */
		else if (cl == IDCMP_CLOSEWINDOW) quit = 1;
		else if (cl == IDCMP_REFRESHWINDOW) ww_refresh();
		else if (cl == IDCMP_ACTIVEWINDOW) { paused = 0; if (!windowed) redraw(); }
	}
	memset(C.keys, 0, 8);
#define ON(k) (down[k] || held[k])
	for (i = 0; i < sizeof keymap / 2; i++) if (ON(keymap[i][0])) { int k = keymap[i][1]; if (k & 64) C.keys[6] |= 16; k &= 63; C.keys[k >> 3] |= 1 << (k & 7); }
	C.restore = ON(0x5f);
	if (ON(0x3e)) j |= 1; if (ON(0x1e)) j |= 2; if (ON(0x2d)) j |= 4; if (ON(0x2f)) j |= 8; if (ON(0x0f) || ON(0x43)) j |= 16;       /* the numeric keys */
	for (i = 0; i < 128; i++) if (held[i]) held[i]--;
	/* two players: the second one has the port of the mouse, or the numeric keys. After
	 * a mouse was seen there, wait before believing that it is a joystick */
	if (two) { k2 = j; j = 0; }
	if (LowLevelBase) {
		stick(1, &j);
		if (two) { static int wait; u8 s = 0; if (!stick(0, &s)) wait = 25; else if (wait) wait--; else k2 |= s; }
	}
	C.joy1 = ~(port == 1 ? j : k2); C.joy2 = ~(port == 2 ? j : k2);
}

/* Another window may get the keyboard while ours opens, or later. If our screen is
 * the one in front, that is not what the user wants: without this, it would wait
 * for ever with a black screen, and F10 would go to the other window */
static int infront(void) { return !windowed && IntuitionBase->FirstScreen == scr; }
/* in a window the other programs work meanwhile */
static void rest(LONG e) { if (e <= 0 || !tport) return; treq.tr_node.io_Command = TR_ADDREQUEST; treq.tr_time.tv_secs = 0; treq.tr_time.tv_micro = e; DoIO((struct IORequest *)&treq); }
static void focus(void) { if (infront() && IntuitionBase->ActiveWindow != win) ActivateWindow(win); }

/* what is played when there is no game */
static const char basic[] = "BASIC";

/* ---- a program ----------------------------------------------------------------- */
static UBYTE *load(const char *n, LONG *z)
{
	BPTR f = Open((STRPTR)n, MODE_OLDFILE); UBYTE *p = 0; LONG s;
	if (!f) return 0;
	Seek(f, 0, OFFSET_END); s = Seek(f, 0, OFFSET_BEGINNING);
	if (s > 0 && (p = AllocVec(s, MEMF_ANY)) && Read(f, p, s) != s) { FreeVec(p); p = 0; }
	Close(f); *z = s; return p;
}
/* What a game writes in the flash of an EasyFlash, or in the memory of a GMod2 or GMod3, goes to Saves/<cartridge>.sav:
 * only the parts that are not as they were. chip, bank, 8K */
static void savename(char *b, const char *path) { char *p; strcpy(b, "PROGDIR:Saves/"); strncat(b, (char *)FilePart((STRPTR)path), 80); if ((p = strrchr(b, '.'))) *p = 0; strcat(b, ".sav"); }
static void flash_load(const char *path)
{
	char b[120]; UBYTE *d, *p, *q, *k; LONG z; savename(b, path);
	if (!cart_piece(0, 0, &k) || !(d = load(b, &z))) return;
	if (z > 8 && !memcmp(d, "C64FLASH", 8)) for (p = d + 8; p + 8194 <= d + z; p += 8194) if ((q = cart_piece(p[0], p[1], &k))) {
		memcpy(q, p + 2, 8192); if (C.cart.type == 32 && p[0]) memcpy(q + 0x4000, p + 2, 8192); *k = 2; }
	FreeVec(d);
}
static void flash_save(const char *path)
{
	char b[120]; int i, n = 0; BPTR f; UBYTE *q, *k; savename(b, path);
	for (i = 0; i < 2048; i++) if (cart_piece(i >> 7, i & 127, &k) && *k == 1) n = 1;
	if (!n) return;
	if ((f = Lock((STRPTR)"PROGDIR:Saves", SHARED_LOCK)) || (f = CreateDir((STRPTR)"PROGDIR:Saves"))) UnLock(f);
	if (!(f = Open((STRPTR)b, MODE_NEWFILE))) { fail("Can't write in the Saves drawer."); return; }
	Write(f, (APTR)"C64FLASH", 8);
	for (i = 0; i < 2048; i++) if ((q = cart_piece(i >> 7, i & 127, &k)) && *k) { UBYTE h[2]; h[0] = i >> 7; h[1] = i & 127; Write(f, h, 2); Write(f, q, 8192); }
	Close(f);
}
/* The disks of the user are only read: if a game writes, the whole disk goes to
 * Saves with the same name, and from then on it is the one that is used */
static UBYTE *disk; static char diskname[120], diskpath[512];
static void disk_out(void)
{
	BPTR f; LONG z = C.disk.size, bad = 1; int w;
	if (!disk) return;
	disk_eject_files(); w = C.disk.dirty; disk_eject();
	if (w) {
		if ((f = Lock((STRPTR)"PROGDIR:Saves", SHARED_LOCK)) || (f = CreateDir((STRPTR)"PROGDIR:Saves"))) UnLock(f);
		if ((f = Open((STRPTR)diskname, MODE_NEWFILE))) { bad = Write(f, disk, z) != z; Close(f); if (bad) DeleteFile((STRPTR)diskname); }
		if (bad) fail("Can't write in the Saves drawer.");
	}
	FreeVec(disk); disk = 0;
}
/* The memory expansion, empty, or with the .reu file in the drawer of the program:
 * the one with its name, or the only one. The file is only read */
#define REU (1L << 24)
static UBYTE *reu;
static void reu_free(void) { C.reu.mem = 0; if (reu) FreeVec(reu); reu = 0; }
static void reu_open(const char *path)
{
	static char b[512], one[512]; int d = (char *)PathPart((STRPTR)path) - path, stem, k = 0, i; BPTR l; struct FileInfoBlock *f; const char *n = (char *)FilePart((STRPTR)path);
	if (!(reu = AllocVec(REU, MEMF_ANY | MEMF_CLEAR))) { fail("There is no memory for the REU:\nit needs 16 MB in one piece."); return; }
	if (path == basic) return;
	stem = strrchr(n, '.') ? strrchr(n, '.') - n : (int)strlen(n);
	if (d > 400) return;
	memcpy(b, path, d); b[d] = 0; one[0] = 0;
	if ((f = AllocDosObject(DOS_FIB, NULL))) {
		if ((l = Lock((STRPTR)b, SHARED_LOCK))) {
			if (Examine(l, f)) while (ExNext(l, f)) {
				const char *q = (char *)f->fib_FileName; int z = strlen(q);
				if (f->fib_DirEntryType >= 0 || z < 5 || strcasecmp(q + z - 4, ".reu")) continue;
				if (z - 4 == stem && !strncasecmp(q, n, stem)) { strcpy(one, q); k = 1; break; }
				if (!k++) strcpy(one, q);
			}
			UnLock(l);
		}
		FreeDosObject(DOS_FIB, f);
	}
	if (k == 1 && AddPart((STRPTR)b, (STRPTR)one, sizeof b)) {
		BPTR h = Open((STRPTR)b, MODE_OLDFILE);
		if (h) { for (i = 0; i < REU; i += k) if ((k = Read(h, reu + i, REU - i)) <= 0) break; Close(h); }
	}
}
static int isdisk(LONG z) { return z >= 174848; }      /* no program is so big; the name may have lost its end */
static int disk_in(const char *path, UBYTE *d, LONG z)
{
	LONG z2; UBYTE *e;
	disk_out(); strcpy(diskname, "PROGDIR:Saves/"); strncat(diskname, (char *)FilePart((STRPTR)path), 100);
	if ((e = load(diskname, &z2))) { if (z2 == z) { FreeVec(d); d = e; } else FreeVec(e); }
	if (disk_mount(d, z)) { FreeVec(d); return 0; }
	disk = d; if (path != diskpath) strncpy(diskpath, path, sizeof diskpath - 1); return 1;
}
static int ask(char *, int);
static void change_disk(void)
{
	static char p[512]; UBYTE *d; LONG z; int n, of;
	if (newdisk == 2 && disk && (of = games_next(diskpath, p, sizeof p, &n)) && (d = load(p, &z))) {
		char b[120]; const char *q = (char *)FilePart((STRPTR)p); int l = strrchr(q, '.') ? strrchr(q, '.') - q : (int)strlen(q);
		newdisk = 0; if (l > 18) q += l - 18, l = 18;
		sprintf(b, "DISK %d/%d %.*s", n, of, l, q); message(disk_in(p, d, z) ? b : "NOT A DISK IMAGE"); return;
	}
	newdisk = 0; ClearPointer(win);
	if (ask(p, sizeof p)) { if (!(d = load(p, &z))) message("CAN'T READ THAT FILE"); else message(disk_in(p, d, z) ? "DISK INSERTED" : "NOT A DISK IMAGE"); }
	if (blank) SetPointer(win, (UWORD *)blank, 1, 16, 0, 0);
	ActivateWindow(win); memset(down, 0, 128); memset(held, 0, 128); redraw();
}
/* ---- saved states: States/<game>.state, or the file of STATE ------------------- */
static BPTR statefile; static int put(const void *p, u32 n) { return Write(statefile, (APTR)p, n) == (LONG)n; }
static void statename(char *b)
{
	char *p;
	if (arg[A_STATE]) { strncpy(b, (char *)arg[A_STATE], 500); b[500] = 0; return; }
	strcpy(b, "PROGDIR:States/"); strncat(b, (char *)FilePart((STRPTR)playing), 80); if ((p = strrchr(b, '.'))) *p = 0; strcat(b, ".state");
}
static void save_state(void)
{
	static char b[512], n[512]; BPTR l; int r; statename(b); strcpy(n, b); strcat(n, ".new");
	if (!arg[A_STATE] && ((l = Lock((STRPTR)"PROGDIR:States", SHARED_LOCK)) || (l = CreateDir((STRPTR)"PROGDIR:States")))) UnLock(l);
	if (!(statefile = Open((STRPTR)n, MODE_NEWFILE))) { state = 0; message("CAN'T WRITE THE STATE"); return; }
	r = state_save(disk ? diskpath : "", put); if (!Close(statefile) && !r) r = 3;
	if (!r) { DeleteFile((STRPTR)b); if (!Rename((STRPTR)n, (STRPTR)b)) r = 3; }        /* the old one is there until the new one is good */
	if (r) DeleteFile((STRPTR)n);
	if (r == 1) return;     /* the 1541 is writing: in the next frame */
	state = 0; message(!r ? "STATE SAVED" : r == 2 ? "NO MEMORY FOR THE STATE" : "CAN'T WRITE THE STATE");
}
static void load_state(void)
{
	static char b[512]; UBYTE *s, *d; LONG z, z2; const char *why, *want; state = 0; statename(b);
	if (!(s = load(b, &z))) { message("THERE IS NO SAVED STATE"); return; }
	if (!(why = state_check(s, z, &want))) {
		if (want[0] && !(disk && !strcasecmp(want, diskpath))) {        /* another disk was in the drive. If it is not where it was, it may be with the game */
			int n = (char *)PathPart((STRPTR)playing) - playing; strncpy(b, want, sizeof b - 1);
			if (!(d = load(b, &z2)) && n < 400) { memcpy(b, playing, n); b[n] = 0; if (AddPart((STRPTR)b, FilePart((STRPTR)want), sizeof b)) d = load(b, &z2); }
			why = !d ? "CAN'T FIND ITS DISK" : disk_in(b, d, z2) ? 0 : "NOT A DISK IMAGE";
		}
		if (!why) why = state_load(s, z);
	}
	FreeVec(s); message(why ? why : "STATE LOADED");
}
/* Automatic: the name of the game tells it, as in "Game (NTSC).prg". One that is for both, or fixed, is for PAL */
static int ntsc(const char *path)
{
	const char *p = (char *)FilePart((STRPTR)path); int n = 0;
	if (cfg.video != V_AUTO) return cfg.video == V_NTSC;
	for (; *p; p++) { if (!strncasecmp(p, "ntsc", 4)) n = 1; if (!strncasecmp(p, "pal", 3) || !strncasecmp(p, "fix", 3)) return 0; }
	return n;
}
static void frame(void) { u32 f = C.v.frames; while (C.v.frames == f) c64_line(); }

#ifdef PROF
void prof_start(void); void prof_stop(void);
#endif
#ifdef STRESS
/* a program that plays by itself, one after another, and writes down each step */
#include <stdarg.h>
void STRESSLOG(const char *f, ...) { char b[300]; va_list a; BPTR h = Open((STRPTR)"RAM:stress.log", MODE_READWRITE); if (!h) return; Seek(h, 0, OFFSET_END); va_start(a, f); vsprintf(b, f, a); va_end(a); Write(h, b, strlen(b)); Close(h); }
#else
#define STRESSLOG(...)
#endif
static int run(const char *path, int want, ULONG limit)
{
	static UBYTE *rom[3]; static const char *names[] = { "PROGDIR:basic.901226-01.bin", "PROGDIR:kernal.901227-03.bin", "PROGDIR:characters.901225-01.bin" };
	UBYTE *prg; LONG z, a, lag = 0; int i, skip = 0, behind = 0, forgot = 0; int warned = 0, gone = 0, nsec = 0; static UWORD sec[128]; ULONG sent = 0, ss[16], n = 0, t0, t, due, step, busy = 0, worst = 0, late = 0, wx = 0, half = 0, over = 0, mb = 0, mn = 0, md = 0, mt = 0, sb[16], sn[16];
	for (i = 0; i < 3; i++) if (!rom[i] && !(rom[i] = load(names[i], &z))) { char b[200]; sprintf(b, "I need this file next to the program:\n%s", names[i] + 8); fail(b); return 20; }
	if (!D15.rom) {         /* the ROM of the drive is in two chips; without it, only the disks that use the KERNAL */
		static UBYTE dos[16384]; UBYTE *a1 = load("PROGDIR:1541-c000.325302-01.bin", &z), *a2 = 0;
		if (a1 && z == 8192 && (a2 = load("PROGDIR:1541-e000.901229-05.bin", &z)) && z == 8192) { memcpy(dos, a1, 8192); memcpy(dos + 8192, a2, 8192); D15.rom = dos; }
		if (a1) FreeVec(a1); if (a2) FreeVec(a2);
	}
	if (!path) path = basic, prg = 0, z = 0;
	else if (!(prg = load(path, &z)) || z < 3) { fail("Can't read that file."); return 20; }
	if (!C.ram && !c64_init(rom[0], rom[1], rom[2])) { fail("No memory."); return 20; }
	playing = path; C.v.show = 0; quit = paused = fast = 0; two = cfg.port == 3; port = two ? 2 : cfg.port; showcpu = cfg.meter; memset(down, 0, 128); memset(held, 0, 128); drawn = lines_ = 0;
	reu_free(); disk_out(); drive_off(); D15.always = 0; cart_free(); c64_standard(ntsc(path)); c64_power(); if (cfg.reu) { reu_open(path); C.reu.mem = reu; } msgtime = state = newdisk = metered = ledtime = 0; memset(digits, 0, sizeof digits);
	if (!prg) { c64_reset(); for (i = 0; i < 130; i++) frame(); }
	else if (isdisk(z) && memcmp(prg, "C64 CART", 8)) {
		if (!disk_in(path, prg, z)) { fail("This is not a disk image that I know."); return 20; }
		c64_reset(); for (i = 0; i < 130; i++) frame();
		if (cfg.drive) { D15.always = 1; ctime_set(C.clk); drive_on(); }
		disk_start();
	} else if (z > 80 && !memcmp(prg, "C64 CART", 8)) {
		i = cart_load(prg, z); FreeVec(prg);
		if (i) { cart_free(); fail(i == 2 ? "This kind of cartridge is not supported yet." : i == 3 ? "No memory for this cartridge." : "This cartridge file is damaged."); return 20; }
		flash_load(path); c64_reset();
	} else {
		c64_reset(); for (i = 0; i < 130; i++) frame();         /* until the BASIC is ready */
		a = prg[0] | prg[1] << 8; z -= 2; if (a + z > 65536) z = 65536 - a;
		memcpy(C.ram + a, prg + 2, z); FreeVec(prg); a += z;
		C.ram[0x2d] = C.ram[0x2f] = C.ram[0x31] = C.ram[0xae] = a; C.ram[0x2e] = C.ram[0x30] = C.ram[0x32] = C.ram[0xaf] = a >> 8;
		memcpy(C.ram + 631, "RUN\r", 4); C.ram[198] = 4;
	}
	STRESSLOG("%s: display\n", FilePart((STRPTR)path));
	if (!open_display(want)) { close_display(); disk_out(); fail(want >= D_WINDOW ? "Can't open the window." : "Can't open the screen."); return 20; }
	memset(sb, 0, sizeof sb); memset(sn, 0, sizeof sn); memset(ss, 0, sizeof ss); C.v.shadow = shadow[0]; C.v.changed = dirty; C.v.top = top; C.v.height = height;
	tick(); step = (ULONG)((unsigned long long)efreq * (C.lcyc * C.lines) / C.hz); if (arg[A_STATE]) state = 2;
	C.v.slow = 0; { memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); } t0 = due = mt = tick();
#ifdef STRESS
	ULONG mt0 = t0 >> 4;
#endif
	STRESSLOG("sound\n");
	if (cfg.sound) { snd_volume = cfg.volume; if (snd_open(efreq, cfg.sid8580, cfg.sound)) snd_start(); else if (!limit) message(cfg.sound != SND_AHI && cfg.sound != SND_PAULA ? card_why : cfg.sound == SND_AHI ? "NO SOUND: CAN'T OPEN AHI" : "NO SOUND: PAULA IS IN USE"); }
	while (!quit) {
		ULONG x;
#ifdef PROF
		if (n == PROF) prof_start();
#endif
		input();
		if (newdisk) { snd_stop(); change_disk(); snd_start(); due = mt = tick(); mb = mn = md = 0; }
		if (state) { snd_stop(); if (state == 1) save_state(); else load_state(); snd_start(); due = mt = tick(); mb = mn = md = 0; }
		if (card_gone && !gone) { gone = 1; message("THE SID CARD WAS UNPLUGGED"); }
		if (C.disk.needs && !warned) { warned = 1; message("THIS GAME NEEDS THE 1541 ROM"); }
		if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) break;
#ifndef OLDPAUSE
		if (!limit && n % 25 == 0) focus();
		if (paused && !limit) {
			snd_stop();
			while (paused && !quit && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C)) { Delay(5); input(); focus(); }
			snd_start(); due = mt = tick(); mb = mn = md = 0; continue;
		}
#else
		if (paused && !limit) { STRESSLOG("PAUSED at frame %ld, in front %ld, active %08lx, ours %08lx\n", n, infront(), IntuitionBase->ActiveWindow, win); snd_stop(); WaitPort(win->UserPort); snd_start(); due = mt = tick(); mb = mn = md = 0; continue; }
#endif
#ifdef STRESS
		if (n == STRESS + (mt0 & 255)) { STRESSLOG("frame %ld, active %s\n", n, IntuitionBase->ActiveWindow == win ? "ours" : "ANOTHER"); quit = 1; }
#endif
		if (limit) { int q = n % 100; if (n > 200 && q < 8) C.joy2 &= ~16; if (n > 200 && q > 50 && q < 58) C.joy1 &= ~16; if (q > 30 && q < 36) C.keys[7] |= 16; }     /* a test: press things */
		x = tick();
		snd_frame(C.clk, due); C.v.show = skip ? 0 : show_line;
		{ u32 c0 = C.clk; frame(); snd_done(c0, C.clk); }
		if (!skip) { md++; if (showcpu && !windowed) { light(); overlay(); } if (msgtime) show_message(); { ULONG w = limit ? tick() : 0; show_frame(); if (limit) { w = tick() - w; sent += w; ss[C.ram[0x2f0] & 15] += w; } } }
		x = tick() - x; busy += x; mb += x;
		mn++;
		if (tick() - mt >= efreq) { ULONG e = tick() - mt; if (limit && nsec < 128) sec[nsec++] = (mb / (mn * step / 100)) | (D15.awake ? 0x8000 : 0); { ULONG p = mb / (mn * step / 100), f = (md * efreq + e / 2) / e; if (windowed) titled(p, f); else if (showcpu) meter(p, f); } mb = mn = md = 0; mt = tick(); }
		if (limit && C.ram[0x2f1] == 'B' && C.ram[0x2f2] == 'E' && C.ram[0x2f3] == 'N') { sb[C.ram[0x2f0] & 15] += x; sn[C.ram[0x2f0] & 15]++; }
		 if (n >= limit / 2) half += x; if (x > step) over++; if (x > worst) { worst = x; wx = n; }
		due += step;
		if (arg[A_FAST] || fast) { due = tick(); skip = 0; }
		else {
			LONG d = tick() - due;
			if (d > (LONG)step) { late++; if (skip < 3) skip++; else skip = 0; } else skip = 0;
			/* It keeps the time that it lost once, and if it needs nearly all the 68060 it would be
			 * behind for ever: few pictures, and the sound late. Half a second like that: forget it */
			if (d > (LONG)(step / 4)) {
				if (!behind++) lag = d;
				if (d > (LONG)(8 * step) || (behind >= 25 && (d <= (LONG)step || d > lag - (LONG)step))) { due = tick(); behind = skip = 0; forgot++; } else if (behind >= 25) behind = 0;
			} else behind = 0;
			if (d > 0) ;
			else if (windowed) rest(-d);
			else { while ((LONG)(tick() - due) < -(LONG)(efreq / 60)) WaitTOF(); while ((LONG)(tick() - due) < 0); }
		}
		n++;
		if (limit && n >= limit) break;
	}
#ifdef PROF
	prof_stop();
#endif
	STRESSLOG("stop\n"); t = tick() - t0; snd_stop(); snd_close(); STRESSLOG("close\n");
	i = windowed; close_display(); windowed = 0; flash_save(path); disk_out(); reu_free(); STRESSLOG("done, %ld frames\n", n);
	if (limit) printf("%-28.28s %5lu ms (C64 %5lu) busy %3lu%% (screen %2lu%%) 2nd half %3lu%% worst %3lu%% at %4lu, %3lu over, %4lu drawn, %6lu lines, %3lu late (%d), %5lu slow, %s\n", FilePart((STRPTR)path), t / (efreq / 1000), n * 1995 / 100, busy / (n * step / 100), sent / (n * step / 100), half / ((n - limit / 2) * step / 100), worst / (step / 100), wx, over, drawn, lines_, late, forgot, (ULONG)C.v.slow, i ? ww_info() : !rtg ? "AGA" : zoom == 1 ? "RTG" : zoom == 2 ? "RTG 2x" : zoom == 3 ? "RTG 3x" : "RTG 4x");
	if (limit) for (i = 0; i < 16; i++) if (sn[i]) { static const char *nm[] = { "text", "smooth scroll", "bitmap", "8 sprites", "48 sprites", "colour bars", "processor", "timers", "FLI", "everything", "", "", "", "", "", "" }; printf("  %-14s %3lu.%lu%%  screen %2lu.%lu%%\n", nm[i], sb[i] / (sn[i] * step / 100), sb[i] / (sn[i] * step / 1000) % 10, ss[i] / (sn[i] * step / 100), ss[i] / (sn[i] * step / 1000) % 10); }
	if (limit && (cfg.sound == SND_PAULA || cfg.sound == SND_AHI)) { printf("  SID by software: %lu.%02lu%%, %lu blocks, %lu gaps, %lu drops\n", soft_time / (n * step / 100), soft_time / (n * step / 10000) % 100, soft_blocks, soft_gaps, soft_drops); printf("  queue:"); for (i = 0; i < 12; i++) printf(" %lu", soft_queue[i]); printf("\n"); }
	else if (limit) printf("  sound: %u writes, %u interrupts, %u late, %u frames of voices, %u gaps\n", snd_events, snd_ints, snd_late, snd_digi, snd_gaps);
	if (limit && cfg.sound >= SND_PICO) printf("  card: %u transfers, %u bytes, %u errors, %u gaps, %u late, ahead %lu ms\n", card_sent, card_bytes, card_errors, card_gaps, card_late, card_ahead / (efreq / 1000));
	if (limit) { printf("  each second (* 1541):"); for (i = 0; i < nsec; i++) printf(" %d%s", sec[i] & 0x7fff, sec[i] & 0x8000 ? "*" : ""); printf("\n"); }
	return 0;
}

/* another disk, from the drawer of the game */
static int ask(char *path, int size)
{
	static struct FileRequester *fr; static char d[256]; int n = (char *)PathPart((STRPTR)playing) - playing;
	if (!path) { if (fr) FreeAslRequest(fr); fr = 0; return 0; }
	if (!AslBase && !(AslBase = OpenLibrary((STRPTR)"asl.library", 37))) return 0;
	if (n > 255) n = 255;
	memcpy(d, playing, n); d[n] = 0; if (playing == basic) strcpy(d, cfg.drawer);
	if (!fr) fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (ULONG)"Insert a disk", ASLFR_InitialDrawer, (ULONG)d, ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern, (ULONG)"#?.(d64|d81)", ASLFR_InitialHeight, 220, TAG_DONE);
	if (!fr || !AslRequestTags(fr, ASLFR_Window, (ULONG)win, TAG_DONE) || !fr->fr_File[0]) return 0;
	strncpy(path, (char *)fr->fr_Drawer, size - 1); return AddPart((STRPTR)path, fr->fr_File, size);
}

int hot_align(void);
int main(int argc, char **argv)
{
	static char path[512]; struct RDArgs *rd = 0; int rc = 0, direct = 0;
	hot_align();
	if (argc && !(rd = ReadArgs((STRPTR)TEMPLATE, arg, NULL))) { PrintFault(IoErr(), (STRPTR)NAME); return 20; }
	if (OpenDevice((STRPTR)"timer.device", UNIT_ECLOCK, (struct IORequest *)&treq, 0)) return 20;
	treq.tr_node.io_Message.mn_ReplyPort = tport = CreateMsgPort(); treq.tr_node.io_Message.mn_Length = sizeof treq;
	TimerBase = treq.tr_node.io_Device; LowLevelBase = OpenLibrary((STRPTR)"lowlevel.library", 40);
	ui_load();
	if (arg[A_AGA]) cfg.display = D_AGA;
	if (arg[A_RTG]) cfg.display = D_RTG;
	if (arg[A_WINDOW]) cfg.display = D_WINDOW;
	if (arg[A_OVERLAY]) cfg.display = D_OVERLAY;
	if (arg[A_SCALE]) { LONG n = *(LONG *)arg[A_SCALE]; cfg.size = n < 1 ? 0 : n > 4 ? 3 : n - 1; }
	if (arg[A_JOY1]) cfg.port = 1;
	if (arg[A_TWO]) cfg.port = 3;
	if (arg[A_TRUE]) cfg.drive = 1;
	if (arg[A_NOSOUND]) cfg.sound = SND_OFF;
	if (arg[A_PAULA]) cfg.sound = SND_PAULA;
	if (arg[A_AHI]) cfg.sound = SND_AHI;
	if (arg[A_ASID]) cfg.sound = SND_ASID;
	if (arg[A_PICO]) cfg.sound = SND_PICO;
	if (arg[A_BLASTER]) cfg.sound = SND_BLASTER;
	if (arg[A_LOG]) card_report();
	if (arg[A_REU]) cfg.reu = 1;
	if (arg[A_PALETTE]) { int k; for (k = 0; k < PALETTES; k++) if (!strcasecmp((char *)arg[A_PALETTE], palette_name[k])) cfg.palette = k; }
	if (arg[A_8580]) cfg.sid8580 = 1;
	if (arg[A_PAL]) cfg.video = V_PAL;
	if (arg[A_NTSC]) cfg.video = V_NTSC;
	if (arg[A_BUTTONUP]) cfg.button2 = 1;
	if (arg[A_VOLUME]) { LONG v = *(LONG *)arg[A_VOLUME]; cfg.volume = v < 0 ? 0 : v > 15 ? 15 : v; }
	if (arg[A_FILE]) { strncpy(path, (char *)arg[A_FILE], sizeof path - 1); direct = 1; }
	else if (!argc) {       /* from the Workbench, with the icon of a game */
		struct WBStartup *w = (struct WBStartup *)argv;
		if (w->sm_NumArgs > 1 && NameFromLock(w->sm_ArgList[1].wa_Lock, (STRPTR)path, sizeof path)) direct = AddPart((STRPTR)path, (STRPTR)w->sm_ArgList[1].wa_Name, sizeof path);
	}
	if (arg[A_BASIC]) rc = run(0, cfg.display, 0);
	else if (direct) rc = run(path, cfg.display, arg[A_FRAMES] ? *(LONG *)arg[A_FRAMES] : 0);
	else { int k; arg[A_STATE] = 0; while ((k = ui_choose())) run(k == 3 ? 0 : k == 2 ? ui_file : cfg.game, cfg.display, 0); }
	reu_free(); ui_close(); ask(0, 0);
	if (card_log) { BPTR f = Open((STRPTR)arg[A_LOG], MODE_NEWFILE); if (f) { Write(f, card_log, card_logn); Close(f); } FreeVec(card_log); }
	if (AslBase) CloseLibrary(AslBase);
	if (LowLevelBase) CloseLibrary(LowLevelBase);
	if (rd) FreeArgs(rd);
	CloseDevice((struct IORequest *)&treq); if (tport) DeleteMsgPort(tport); return rc;
}
