/* window.c - the picture of the C64 in a window of the Workbench
 *
 * Works on a public screen of any depth: 8, 15, 16, 24 or 32 bits on a graphics
 * card, or bitplanes. Three ways:
 * - overlay: the card itself scales a picture of 320 x 240 (P96 PIP).
 * - card: each line that changed is written once, in the format of the screen, to
 *   a bitmap in the memory of the card. The card repeats it downwards and copies
 *   the result to the window. The bus is slow and the blitter of the card is fast,
 *   so nothing is sent twice.
 * - planes: WriteChunkyPixels(). */
#include <string.h>
#include <stdio.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <libraries/Picasso96.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/Picasso96.h>
#include "window.h"

extern struct Library *P96Base;
enum { M_OVERLAY, M_CARD, M_PLANES };
#define MAXUNIT 16                      /* 4 times as big, 4 bytes each */
static struct Window *win; static struct Screen *scr; static struct BitMap *bm;
static int mode, scale, unit;           /* unit: bytes of a pixel of the C64 in a row */
static ULONG format; static UBYTE *mem; static int pitch; static LONG lock; static UBYTE *chunky;
static u32 pat[16][MAXUNIT / 4];        /* each colour, `unit' bytes of it */
static u32 two[256][2];                 /* two pixels, if they fit in 8 bytes */
static UWORD dirty[WH]; static WORD pens[16]; static char info[80];

/* one pixel in the format of the bitmap; returns how many bytes */
static int encode(const UBYTE *c, int pen, UBYTE *d)
{
	int r = c[0], g = c[1], b = c[2], v;
	switch (format) {
	case RGBFB_CLUT: d[0] = pen; return 1;
	case RGBFB_R8G8B8: d[0] = r; d[1] = g; d[2] = b; return 3;
	case RGBFB_B8G8R8: d[0] = b; d[1] = g; d[2] = r; return 3;
	case RGBFB_A8R8G8B8: d[0] = 0; d[1] = r; d[2] = g; d[3] = b; return 4;
	case RGBFB_A8B8G8R8: d[0] = 0; d[1] = b; d[2] = g; d[3] = r; return 4;
	case RGBFB_R8G8B8A8: d[0] = r; d[1] = g; d[2] = b; d[3] = 0; return 4;
	case RGBFB_B8G8R8A8: d[0] = b; d[1] = g; d[2] = r; d[3] = 0; return 4;
	case RGBFB_R5G6B5: case RGBFB_R5G6B5PC: v = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; break;
	case RGBFB_R5G5B5: case RGBFB_R5G5B5PC: v = (r >> 3) << 10 | (g >> 3) << 5 | b >> 3; break;
	case RGBFB_B5G6R5PC: v = (b >> 3) << 11 | (g >> 2) << 5 | r >> 3; break;
	case RGBFB_B5G5R5PC: v = (b >> 3) << 10 | (g >> 3) << 5 | r >> 3; break;
	default: return 0;
	}
	if (format == RGBFB_R5G6B5 || format == RGBFB_R5G5B5) { d[0] = v >> 8; d[1] = v; }
	else { d[0] = v; d[1] = v >> 8; }
	return 2;
}
/* the 16 colours never change. On a screen with a palette the pens are shared, so
 * ask the system for the nearest ones */
static void colours(const UBYTE (*pal)[3])
{
	static const struct TagItem t[] = { { OBP_Precision, PRECISION_EXACT }, { OBP_FailIfBad, FALSE }, { TAG_DONE, 0 } }; int i, k, n;
	for (i = 0; i < 16; i++) {
		UBYTE *d = (UBYTE *)pat[i];
		if (format == RGBFB_CLUT) pens[i] = ObtainBestPenA(scr->ViewPort.ColorMap, pal[i][0] * 0x01010101u, pal[i][1] * 0x01010101u, pal[i][2] * 0x01010101u, (struct TagItem *)t);
		n = encode(pal[i], pens[i] < 0 ? 0 : pens[i], d);
		for (k = n; k < unit; k++) d[k] = d[k - n];
	}
	if (unit <= 4) for (i = 0; i < 256; i++) { UBYTE *d = (UBYTE *)two[i]; memcpy(d, pat[i >> 4], unit); memcpy(d + unit, pat[i & 15], unit); }
}

#define GADGETS WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_Activate, TRUE, WA_SimpleRefresh, TRUE
static int lastw, lasth;                /* inside of the overlay window */
static int open_overlay(ULONG idcmp, const char *title)
{
	static const UBYTE fmt[] = { RGBFB_R5G6B5PC, RGBFB_R5G5B5PC, RGBFB_R5G6B5, RGBFB_R5G5B5, RGBFB_B5G6R5PC, RGBFB_B5G5R5PC }; unsigned i; LONG err;
	for (i = 0; i < sizeof fmt; i++) {
		win = p96PIP_OpenTags(P96PIP_SourceFormat, fmt[i], P96PIP_SourceWidth, WW, P96PIP_SourceHeight, WH, P96PIP_ErrorCode, (ULONG)&err,
			P96PIP_AllowCropping, TRUE, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)title, WA_InnerWidth, WW * scale, WA_InnerHeight, WH * scale,
			WA_Left, (scr->Width - WW * scale) / 2, WA_Top, (scr->Height - WH * scale) / 2, WA_MinWidth, 160, WA_MinHeight, 120, WA_MaxWidth, ~0, WA_MaxHeight, ~0,
			GADGETS, WA_SizeGadget, TRUE, WA_SizeBBottom, TRUE, WA_IDCMP, idcmp, TAG_DONE);
		if (!win) continue;
		lastw = WW * scale; lasth = WH * scale; bm = 0;
		p96PIP_GetTags(win, P96PIP_SourceBitMap, (ULONG)&bm, TAG_DONE);
		if (bm) {
			/* it may open as big as the picture, whatever we ask for */
			int bx = win->BorderLeft + win->BorderRight, by = win->BorderTop + win->BorderBottom;
			while (scale > 1 && (lastw + bx > scr->Width || lasth + by > scr->Height)) { scale--; lastw -= WW; lasth -= WH; }
			if (win->Width != lastw + bx || win->Height != lasth + by) ChangeWindowBox(win, (scr->Width - lastw - bx) / 2, (scr->Height - lasth - by) / 2, lastw + bx, lasth + by);
			format = fmt[i]; mode = M_OVERLAY; unit = 2; return 1;
		}
		p96PIP_Close(win); win = 0;
	}
	return 0;
}

struct Window *ww_open(int size, int overlay, const UBYTE (*pal)[3], ULONG idcmp, const char *title)
{
	int bx, by, i; UBYTE d[4];
	win = 0; bm = 0; chunky = 0; lock = 0; memset(pens, 0xff, sizeof pens); memset(dirty, 0, sizeof dirty); scale = size;
	if (!(scr = LockPubScreen(NULL))) return 0;
	bx = scr->WBorLeft + scr->WBorRight; by = scr->WBorTop + scr->Font->ta_YSize + 1 + scr->WBorBottom;
	while (scale > 1 && (WW * scale + bx > scr->Width || WH * scale + by > scr->Height)) scale--;
	mode = M_PLANES; format = RGBFB_CLUT;
	if (P96Base && p96GetBitMapAttr(scr->RastPort.BitMap, P96BMA_ISP96)) {
		if (overlay && open_overlay(idcmp, title)) goto ok;
		format = p96GetBitMapAttr(scr->RastPort.BitMap, P96BMA_RGBFORMAT);
		i = encode(pal[0], 0, d); unit = i * scale;
		if (unit && (bm = p96AllocBitMap(WW * scale, WH * scale, 8 * i, BMF_USERPRIVATE | BMF_CLEAR, scr->RastPort.BitMap, format))) mode = M_CARD;
		else format = RGBFB_CLUT;
	}
	if (mode == M_PLANES) {
		if (GfxBase->LibNode.lib_Version < 40) goto bad;
		unit = scale; pitch = WW * scale;
		if (!(chunky = AllocVec(pitch * WH * scale, MEMF_ANY | MEMF_CLEAR))) goto bad;
	}
	win = OpenWindowTags(NULL, WA_PubScreen, (ULONG)scr, WA_Title, (ULONG)title, WA_InnerWidth, WW * scale, WA_InnerHeight, WH * scale,
		WA_Left, (scr->Width - WW * scale - bx) / 2, WA_Top, (scr->Height - WH * scale - by) / 2, WA_AutoAdjust, TRUE, GADGETS, WA_IDCMP, idcmp | IDCMP_REFRESHWINDOW, TAG_DONE);
	if (!win) goto bad;
ok:
	colours(pal);
	sprintf(info, "window %dx, %s, format %lu", scale, mode == M_OVERLAY ? "overlay" : mode == M_CARD ? p96GetBitMapAttr(bm, P96BMA_ISONBOARD) ? "card" : "card (bitmap in RAM)" : "planes", format);
	return win;
bad:
	ww_close();
	return 0;
}
void ww_close(void)
{
	int i;
	if (win) { if (mode == M_OVERLAY) { p96PIP_Close(win); bm = 0; } else CloseWindow(win); win = 0; }
	if (bm) { WaitBlit(); p96FreeBitMap(bm); bm = 0; }
	if (chunky) { FreeVec(chunky); chunky = 0; }
	if (scr) { for (i = 0; i < 16; i++) if (pens[i] >= 0) { ReleasePen(scr->ViewPort.ColorMap, pens[i]); pens[i] = -1; } UnlockPubScreen(NULL, scr); scr = 0; }
}
const char *ww_info(void) { return info; }

/* ---- a frame ------------------------------------------------------------------- */
int ww_begin(void)
{
	struct RenderInfo ri;
	if (mode == M_PLANES) { mem = chunky; return 1; }
	WaitBlit();
	if (!(lock = p96LockBitMap(bm, (UBYTE *)&ri, sizeof ri))) return 0;
	mem = ri.Memory; pitch = ri.BytesPerRow; return 1;
}
/* the first block that changed, and how many until the last one */
static int span(u32 d, int *n) { int a = 0, b = 9; while (!(d >> (9 - a) & 1)) a++; while (!(d >> (9 - b) & 1)) b--; *n = b - a + 1; return a; }
void ww_line(int y, const u32 *src, u32 d)
{
	int n, a = span(d &= 0x3ff, &n), k; const u8 *s = (const u8 *)(src + 4 * a); ULONG *o = (ULONG *)(mem + y * (mode == M_OVERLAY ? 1 : scale) * pitch + a * 32 * unit);
	dirty[y] = d; n *= 16;          /* pairs of pixels */
	switch (unit) {
	case 1: { UWORD *w = (UWORD *)o; do *w++ = *(UWORD *)two[*s++]; while (--n); return; }
	case 2: do *o++ = two[*s++][0]; while (--n); return;
	case 4: do { const u32 *t = two[*s++]; *o++ = t[0]; *o++ = t[1]; } while (--n); return;
	case 8: do { int v = *s++; u32 p = pat[v >> 4][0], q = pat[v & 15][0]; o[0] = p; o[1] = p; o[2] = q; o[3] = q; o += 4; } while (--n); return;
	}
	if (!(unit & 3)) {
		const int m = unit >> 2; const u32 *p;
		do { int v = *s++; p = pat[v >> 4]; k = m; do *o++ = *p++; while (--k); p = pat[v & 15]; k = m; do *o++ = *p++; while (--k); } while (--n);
	} else {        /* odd sizes: made in memory first */
		static ULONG line[WW * MAXUNIT / 4]; UWORD *w = (UWORD *)line; UBYTE *b = (UBYTE *)line; int bytes = 2 * n * unit; ULONG *t = line;
		if (unit & 1) do { int v = *s++; const UBYTE *p = (UBYTE *)pat[v >> 4]; k = unit; do *b++ = *p++; while (--k); p = (UBYTE *)pat[v & 15]; k = unit; do *b++ = *p++; while (--k); } while (--n);
		else do { int v = *s++; const UWORD *p = (UWORD *)pat[v >> 4]; k = unit >> 1; do *w++ = *p++; while (--k); p = (UWORD *)pat[v & 15]; k = unit >> 1; do *w++ = *p++; while (--k); } while (--n);
		for (k = bytes >> 2; k > 0; k--) *o++ = *t++;           /* 32 pixels are always whole longs */
	}
}
static void put(int y0, int y1, int x0, int x1)
{
	x0 *= scale; x1 *= scale; y0 *= scale; y1 *= scale;
	if (mode == M_CARD) BltBitMapRastPort(bm, x0, y0, win->RPort, win->BorderLeft + x0, win->BorderTop + y0, x1 - x0, y1 - y0, 0xc0);
	else WriteChunkyPixels(win->RPort, win->BorderLeft + x0, win->BorderTop + y0, win->BorderLeft + x1 - 1, win->BorderTop + y1 - 1, chunky + y0 * pitch + x0, pitch);
}
void ww_end(void)
{
	int y, k, n, top = -1, x0 = WW, x1 = 0, last = 0;
	if (lock) { p96UnlockBitMap(bm, lock); lock = 0; }
	if (mode == M_OVERLAY) return;
	for (y = 0; y < WH; y++) if (dirty[y]) {
		int a = span(dirty[y], &n) * 32, b = a + n * 32, r = y * scale; dirty[y] = 0;
		if (mode == M_PLANES) for (k = 1; k < scale; k++) CopyMem(chunky + r * pitch + a * scale, chunky + (r + k) * pitch + a * scale, (b - a) * scale);
		else for (k = 1; k < scale; k *= 2) BltBitMap(bm, a * scale, r, bm, a * scale, r + k, (b - a) * scale, k * 2 > scale ? scale - k : k, 0xc0, 0xff, NULL);
		if (top >= 0 && y - last > 8) { put(top, last + 1, x0, x1); top = -1; x0 = WW; x1 = 0; }
		if (top < 0) top = y;
		if (a < x0) x0 = a; if (b > x1) x1 = b;
		last = y;
	}
	if (top >= 0) put(top, last + 1, x0, x1);
}
/* The size of the overlay window was changed: keep the shape of the picture. The
 * side that moved more decides. Intuition takes its time to do these things, so
 * wait until the window has been still for some frames */
void ww_idle(void)
{
	static int seenw, seenh, still; int bx, by, iw, ih, dw, dh, x, y;
	if (mode != M_OVERLAY || !win) return;
	if (win->Width != seenw || win->Height != seenh) { seenw = win->Width; seenh = win->Height; still = 0; return; }
	if (still > 8 || ++still != 8) return;
	bx = win->BorderLeft + win->BorderRight; by = win->BorderTop + win->BorderBottom;
	iw = win->Width - bx; ih = win->Height - by; dw = iw - lastw; dh = ih - lasth;
	if (dw < 0) dw = -dw; if (dh < 0) dh = -dh;
	if (!dw && !dh) return;
	if (dw * WH >= dh * WW) ih = (iw * WH + WW / 2) / WW; else iw = (ih * WW + WH / 2) / WH;
	if (iw > scr->Width - bx) { iw = scr->Width - bx; ih = iw * WH / WW; }
	if (ih > scr->Height - by) { ih = scr->Height - by; iw = ih * WW / WH; }
	if (iw < WW / 2 || ih < WH / 2) { iw = WW / 2; ih = WH / 2; }
	lastw = iw; lasth = ih; iw += bx; ih += by;
	if (iw == win->Width && ih == win->Height) return;
	x = win->LeftEdge; y = win->TopEdge;
	if (x + iw > scr->Width) x = scr->Width - iw;
	if (y + ih > scr->Height) y = scr->Height - ih;
	ChangeWindowBox(win, x, y, iw, ih);
}
void ww_refresh(void) { BeginRefresh(win); if (mode != M_OVERLAY) put(0, WH, 0, WW); EndRefresh(win, TRUE); }
