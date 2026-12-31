/* ui.c - the settings and the window to choose a game */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
#include "ui.h"
#include "games.h"
#include "sound.h"

extern struct Library *AslBase; struct Library *GadToolsBase;
struct config cfg = { D_AUTO, 2, SND_PAULA, 0, 15, 0, 1, 0, 1, 0, V_AUTO, 0, "", "" };
const char *palette_name[] = { "Default", "Colodore", "C64HQ", 0 };

/* ---- the file with the settings ------------------------------------------------ */
#define PREFS "PROGDIR:" NAME ".prefs"
static const struct { const char *name; int *v, lo, hi; } item[] = { { "SCREEN", &cfg.display, 0, D_OVERLAY }, { "PORT", &cfg.port, 1, 3 }, { "SOUND", &cfg.sound, 0, SND_COUNT - 1 },
	{ "SID8580", &cfg.sid8580, 0, 1 }, { "VOLUME", &cfg.volume, 0, 15 }, { "TRUEDRIVE", &cfg.drive, 0, 1 }, { "METER", &cfg.meter, 0, 1 }, { "REU", &cfg.reu, 0, 1 }, { "SIZE", &cfg.size, 0, 3 }, { "PALETTE", &cfg.palette, 0, PALETTES - 1 }, { "VIDEO", &cfg.video, 0, V_NTSC }, { "BUTTON2", &cfg.button2, 0, 1 } };
#define ITEMS (int)(sizeof item / sizeof item[0])
void ui_load(void)
{
	BPTR f = Open((STRPTR)PREFS, MODE_OLDFILE); static char l[420]; int n, i;
	if (!f) goto none;
	while (FGets(f, (STRPTR)l, sizeof l - 1)) {
		char *v = strchr(l, '='); if (!v) continue;
		*v++ = 0; v[strcspn(v, "\n")] = 0; n = atoi(v);
		for (i = 0; i < ITEMS; i++) if (!strcmp(l, item[i].name) && n >= item[i].lo && n <= item[i].hi) *item[i].v = n;
		if (!strcmp(l, "GAME")) strncpy(cfg.game, v, sizeof cfg.game - 1);
		if (!strcmp(l, "DRAWER")) strncpy(cfg.drawer, v, sizeof cfg.drawer - 1);
	}
	Close(f);
none:
	return;
}
static int save(void)
{
	BPTR f = Open((STRPTR)PREFS, MODE_NEWFILE); int i; LONG a[2];
	if (!f) return 0;
	for (i = 0; i < ITEMS; i++) { a[0] = (LONG)item[i].name; a[1] = *item[i].v; VFPrintf(f, (STRPTR)"%s=%ld\n", a); }
	a[0] = (LONG)cfg.game; a[1] = (LONG)cfg.drawer; VFPrintf(f, (STRPTR)"GAME=%s\nDRAWER=%s\n", a);
	return Close(f) != 0;
}

/* ---- the window ----------------------------------------------------------------- */
static int ask_drawer(struct Window *w)
{
	struct FileRequester *r; int ok = 0;
	if (!AslBase && !(AslBase = OpenLibrary((STRPTR)"asl.library", 37))) return 0;
	if ((r = AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (ULONG)"Where are your C64 games?", ASLFR_InitialDrawer, (ULONG)cfg.drawer,
			ASLFR_DrawersOnly, TRUE, ASLFR_Window, (ULONG)w, ASLFR_SleepWindow, TRUE, TAG_DONE))) {
		if (AslRequest(r, NULL) && r->fr_Drawer[0]) { strncpy(cfg.drawer, (char *)r->fr_Drawer, sizeof cfg.drawer - 1); ok = 1; }
		FreeAslRequest(r);
	}
	return ok;
}
/* a game from anywhere, without its drawer in the list. It begins where the last one was */
char ui_file[512];
static int ask_file(struct Window *w)
{
	static char where[256]; struct FileRequester *r; int ok = 0;
	if (!AslBase && !(AslBase = OpenLibrary((STRPTR)"asl.library", 37))) return 0;
	if ((r = AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (ULONG)"Load and run", ASLFR_PositiveText, (ULONG)"Run", ASLFR_InitialDrawer, (ULONG)(where[0] ? where : cfg.drawer),
			ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern, (ULONG)"#?.(prg|d64|d81|crt)", ASLFR_RejectIcons, TRUE, ASLFR_Window, (ULONG)w, ASLFR_SleepWindow, TRUE, TAG_DONE))) {
		if (AslRequest(r, NULL) && r->fr_File[0] && strlen((char *)r->fr_Drawer) < sizeof where) {
			strcpy(where, (char *)r->fr_Drawer); strcpy(ui_file, where); ok = AddPart((STRPTR)ui_file, r->fr_File, sizeof ui_file) != 0;
		}
		FreeAslRequest(r);
	}
	return ok;
}
/* the first time: Games, next to the program, or its own drawer */
static void default_drawer(void)
{
	BPTR l;
	if (cfg.drawer[0] || !((l = Lock((STRPTR)"PROGDIR:Games", ACCESS_READ)) || (l = Lock((STRPTR)"PROGDIR:", ACCESS_READ)))) return;
	if (!NameFromLock(l, (STRPTR)cfg.drawer, sizeof cfg.drawer)) cfg.drawer[0] = 0;
	UnLock(l);
}

enum { G_DRAWER = 1, G_ASK, G_LOAD, G_LIST, G_COUNT, G_DISPLAY, G_PORT, G_SOUND, G_SID, G_VOLUME, G_DRIVE, G_METER, G_REU, G_PALETTE, G_VIDEO, G_BUTTON2, G_BASIC, G_SIZE, G_PLAY, G_SAVE, G_QUIT };

/* the other cards have the SID that somebody put in them */
#define NOSID(s) (!(s) || (s) >= SND_ASID)

/* The games of a drawer on the left, how to play them on the right */
int ui_choose(void)
{
	static const char *disp[] = { "Automatic", "AGA", "RTG (P96)", "Window", "Window (card scaled)", 0 }, *size[] = { "1x", "2x", "3x", "4x", 0 }, *ports[] = { "Port 2", "Port 1", "Two joysticks", 0 }, *snd[] = { "Off", "Trinity SID core", "Paula", "AHI", "AmigaSID", "USBSID-Pico", "SIDBlaster-USB", 0 },
		*sid[] = { "6581 (old)", "8580 (new)", 0 }, *drv[] = { "When needed", "Always", 0 }, *met[] = { "Hidden", "Shown", 0 }, *reu[] = { "No", "16 MB", 0 }, *video[] = { "Automatic", "PAL", "NTSC", 0 }, *button2[] = { "Space", "Up", 0 };
	static struct TextAttr topaz = { (STRPTR)"topaz.font", 8, 0, 0 };
	static char scanned[256], count[40]; static int started;
	struct Screen *s = LockPubScreen(NULL); struct Window *w = 0; struct Gadget *list = 0, *g, *str, *glist, *gcount = 0, *gsid, *gvol, *gsize; APTR vi = 0;
	struct NewGadget ng = { 0 }; int small = s && s->Height < 400, gap = small ? 1 : 4, fw, fh, th, lw, bw, rh, x, y, top, bottom, left, res = -1, i, ww, lines, page, sel; ULONG secs = 0, mics = 0;
	if (!s) return 0;
	if (!started) { started = 1; games_free(); }
	if (!GadToolsBase && !(GadToolsBase = OpenLibrary((STRPTR)"gadtools.library", 39))) goto out;
	if (!(vi = GetVisualInfo(s, TAG_DONE)) || !(g = CreateContext(&list))) goto out;
	default_drawer();
	if (strcmp(scanned, cfg.drawer)) { games_scan(cfg.drawer); strcpy(scanned, cfg.drawer); }
	if ((sel = games_find(cfg.game)) < 0 && ngames) sel = 0;
#define COUNT() sprintf(count, ngames == 1 ? "%d game" : "%d games", ngames)
	COUNT();
	fw = s->RastPort.Font->tf_XSize; th = fh = s->RastPort.Font->tf_YSize;
	/* a low screen with a big font: the one of the ROM leaves more room */
	if (small && fh > 9) { fw = fh = 8; ng.ng_TextAttr = &topaz; } else ng.ng_TextAttr = s->Font;
	rh = fh + 6;
	/* a low screen: as much as it needs to have room for the 15 rows; an NTSC one has 200 lines */
	while (small && 15 * (rh + gap) + s->WBorTop + th + 1 + 11 + s->WBorBottom > s->Height - s->BarHeight - 1 && rh > fh + 1) { if (gap) gap--; else rh--; }
	lw = 12 * fw; bw = 22 * fw; left = 38 * fw; ww = 8 + left + 8 + lw + bw + 8;
	if (ww + s->WBorLeft + s->WBorRight > s->Width) { left -= ww + s->WBorLeft + s->WBorRight - s->Width; ww = 8 + left + 8 + lw + bw + 8; }
	ng.ng_VisualInfo = vi; ng.ng_Height = rh; ng.ng_Flags = PLACETEXT_LEFT;
#define ADD(kind, id, label, xx, wd, ...) (ng.ng_GadgetID = id, ng.ng_GadgetText = (STRPTR)(label), ng.ng_LeftEdge = (xx), ng.ng_TopEdge = y, ng.ng_Width = (wd), g = CreateGadget(kind, g, &ng, __VA_ARGS__, TAG_DONE))
#define CYCLE(id, label, names, v, off) (ADD(CYCLE_KIND, id, label, x, bw, GTCY_Labels, (ULONG)names, GTCY_Active, v, GA_Disabled, off), y += rh + gap)
	y = s->WBorTop + th + 1 + (small ? 4 : 6); x = s->WBorLeft + 8;
	str = ADD(STRING_KIND, G_DRAWER, "Drawer", x + 7 * fw + 4, ww - 16 - 7 * fw - 4 - 18 * fw, GTST_String, (ULONG)cfg.drawer, GTST_MaxChars, 250);
	ng.ng_Flags = PLACETEXT_IN; ADD(BUTTON_KIND, G_ASK, "...", x + ww - 16 - 17 * fw, 4 * fw, GT_Underscore, '_'); ADD(BUTTON_KIND, G_LOAD, "_Load + Run", x + ww - 16 - 12 * fw, 12 * fw, GT_Underscore, '_'); ng.ng_Flags = PLACETEXT_LEFT;
	y += rh + 3 + gap; top = y;
	x += left + 8 + lw;
	CYCLE(G_DISPLAY, "Screen", disp, cfg.display, 0);
	CYCLE(G_SIZE, "Window size", size, cfg.size, cfg.display < D_WINDOW); gsize = g;
	CYCLE(G_PORT, "Joystick", ports, cfg.port > 2 ? 2 : 2 - cfg.port, 0);
	CYCLE(G_SOUND, "Sound", snd, cfg.sound, 0);
	CYCLE(G_SID, "SID", sid, cfg.sid8580, NOSID(cfg.sound)); gsid = g;
	gvol = ADD(SLIDER_KIND, G_VOLUME, "Volume", x, bw - 4 * fw, GTSL_Min, 0, GTSL_Max, 15, GTSL_Level, cfg.volume, GTSL_LevelFormat, (ULONG)"%2ld", GTSL_MaxLevelLen, 2, GTSL_LevelPlace, PLACETEXT_RIGHT, GA_RelVerify, TRUE, GA_Disabled, !cfg.sound); y += rh + gap;
	CYCLE(G_DRIVE, "Full 1541", drv, cfg.drive, 0);
	CYCLE(G_METER, "CPU and FPS", met, cfg.meter, 0);
	CYCLE(G_REU, "REU", reu, cfg.reu, 0);
	CYCLE(G_PALETTE, "Palette", palette_name, cfg.palette, 0);
	CYCLE(G_VIDEO, "Video", video, cfg.video, 0);
	CYCLE(G_BUTTON2, "Button 2", button2, cfg.button2, 0);
	ng.ng_Flags = PLACETEXT_IN; ADD(BUTTON_KIND, G_BASIC, "Commodore _BASIC", x, bw, GT_Underscore, '_'); ng.ng_Flags = PLACETEXT_LEFT; y += rh + 2 * gap;
	/* the list goes down to the buttons; longer if the screen is high */
	bottom = y + rh; if (!small) bottom += rh + 4;
	if (!small && bottom < top + 22 * (fh + 1) + 4) bottom = top + 22 * (fh + 1) + 4;
	y = bottom - 2 * rh - (small ? 2 : 8);
	if (y > ng.ng_TopEdge + rh) gcount = ADD(TEXT_KIND, G_COUNT, "Found", x, bw, GTTX_Text, (ULONG)count);
	y = bottom - rh; ng.ng_Flags = PLACETEXT_IN; i = (lw + bw - 16) / 3; x -= lw;
	ADD(BUTTON_KIND, G_PLAY, "_Play", x, i, GT_Underscore, '_');
	ADD(BUTTON_KIND, G_SAVE, "_Save", x + i + 8, i, GT_Underscore, '_');
	ADD(BUTTON_KIND, G_QUIT, "_Quit", x + 2 * i + 16, i, GT_Underscore, '_');
	y = top; ng.ng_Height = bottom - top; lines = (bottom - top - 4) / (fh + 1); page = lines > 2 ? lines - 1 : 1;
	glist = ADD(LISTVIEW_KIND, G_LIST, NULL, s->WBorLeft + 8, left, GTLV_Labels, (ULONG)&games, GTLV_ShowSelected, NULL,
		GTLV_Selected, sel < 0 ? ~0 : sel, GTLV_MakeVisible, sel < 0 ? 0 : sel, GTLV_ScrollWidth, 18);
	if (!g) goto out;
	bottom += (small ? 4 : 8) - (s->WBorTop + th + 1);
	w = OpenWindowTags(NULL, WA_PubScreen, (ULONG)s, WA_Title, (ULONG)NAME " (" VERSION ") by Estrayk", WA_InnerWidth, ww, WA_InnerHeight, bottom,
		WA_Left, (s->Width - ww) / 2, WA_Top, small ? s->BarHeight + 1 : (s->Height - bottom) / 3, WA_Gadgets, (ULONG)list, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE,
		WA_Activate, TRUE, WA_SmartRefresh, TRUE, WA_AutoAdjust, TRUE,
		WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_REFRESHWINDOW | STRINGIDCMP | BUTTONIDCMP | CYCLEIDCMP | SLIDERIDCMP | LISTVIEWIDCMP, TAG_DONE);
	if (!w) goto out;
	GT_RefreshWindow(w, NULL);
#ifdef STRESS
	{ void STRESSLOG(const char *, ...); static int k; static ULONG r = 1; Delay(15); r = r * 1103515245 + 12345; sel = (r >> 16) % ngames; k++; res = k <= 60 && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C); STRESSLOG("%d. free %ld\n", k, AvailMem(MEMF_ANY)); strncpy(cfg.game, games_at(sel)->path, sizeof cfg.game - 1); }
#endif
	while (res < 0) {
		struct IntuiMessage *m;
		if (Wait((1L << w->UserPort->mp_SigBit) | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) res = 0;
		while (res < 0 && (m = GT_GetIMsg(w->UserPort))) {
			ULONG cl = m->Class, ms = m->Seconds, mm = m->Micros; int c = m->Code, q = m->Qualifier, id = 0, scan = 0, to = -1;
			if (cl == IDCMP_GADGETUP) id = ((struct Gadget *)m->IAddress)->GadgetID;
			GT_ReplyIMsg(m);
			if (cl == IDCMP_CLOSEWINDOW) id = G_QUIT;
			if (cl == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(w); GT_EndRefresh(w, TRUE); }
			if (cl == IDCMP_VANILLAKEY) {
				if (c == 'p' || c == 'P' || c == 13) id = G_PLAY; else if (c == 's' || c == 'S') id = G_SAVE; else if (c == 'l' || c == 'L') id = G_LOAD; else if (c == 'b' || c == 'B') id = G_BASIC; else if (c == 'q' || c == 'Q' || c == 27) id = G_QUIT;
			}
			if (cl == IDCMP_RAWKEY && (c == 0x4c || c == 0x4d) && ngames) {         /* up, down; with shift a page, with ctrl to the end */
				int d = q & IEQUALIFIER_CONTROL ? ngames : q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT) ? page : 1;
				to = sel + (c == 0x4c ? -d : d);
				if (to < 0) to = 0;
				if (to >= ngames) to = ngames - 1;
				if (to != sel) GT_SetGadgetAttrs(glist, w, NULL, GTLV_Selected, sel = to, GTLV_MakeVisible, to, TAG_DONE);
			}
			switch (id) {
			case G_LIST:
				if (c == sel && DoubleClick(secs, mics, ms, mm)) id = G_PLAY;
				sel = c; secs = ms; mics = mm; break;
			case G_DRAWER: strncpy(cfg.drawer, (char *)((struct StringInfo *)str->SpecialInfo)->Buffer, sizeof cfg.drawer - 1); scan = 1; break;
			case G_ASK: scan = ask_drawer(w); break;
			case G_LOAD: if (ask_file(w)) res = 2; break;
			case G_DISPLAY: cfg.display = c; GT_SetGadgetAttrs(gsize, w, NULL, GA_Disabled, c < D_WINDOW, TAG_DONE); break;
			case G_SIZE: cfg.size = c; break;
			case G_PORT: cfg.port = c > 1 ? 3 : 2 - c; break;
			case G_SOUND: cfg.sound = c;
				GT_SetGadgetAttrs(gsid, w, NULL, GA_Disabled, NOSID(c), TAG_DONE);
				GT_SetGadgetAttrs(gvol, w, NULL, GA_Disabled, !c, TAG_DONE); break;
			case G_SID: cfg.sid8580 = c; break;
			case G_VOLUME: cfg.volume = c & 15; break;
			case G_DRIVE: cfg.drive = c; break;
			case G_METER: cfg.meter = c; break;
			case G_REU: cfg.reu = c; break;
			case G_PALETTE: cfg.palette = c; break;
			case G_VIDEO: cfg.video = c; break;
			case G_BUTTON2: cfg.button2 = c; break;
			case G_BASIC: res = 3; break;
			case G_QUIT: res = 0; break;
			}
			if (scan) {
				SetWindowPointer(w, WA_BusyPointer, TRUE, TAG_DONE);
				GT_SetGadgetAttrs(str, w, NULL, GTST_String, (ULONG)cfg.drawer, TAG_DONE);
				GT_SetGadgetAttrs(glist, w, NULL, GTLV_Labels, ~0, TAG_DONE);
				games_scan(cfg.drawer); strcpy(scanned, cfg.drawer); COUNT();
				sel = ngames ? 0 : -1;
				GT_SetGadgetAttrs(glist, w, NULL, GTLV_Labels, (ULONG)&games, GTLV_Selected, sel < 0 ? ~0 : 0, GTLV_Top, 0, TAG_DONE);
				if (gcount) GT_SetGadgetAttrs(gcount, w, NULL, GTTX_Text, (ULONG)count, TAG_DONE);
				SetWindowPointer(w, TAG_DONE);
			}
			if (games_at(sel)) strncpy(cfg.game, games_at(sel)->path, sizeof cfg.game - 1);
			if (id == G_SAVE && !save()) DisplayBeep(NULL);
			if (id == G_PLAY) { if (games_at(sel)) res = 1; else DisplayBeep(NULL); }
		}
	}
out:
	if (w) CloseWindow(w);
	if (list) FreeGadgets(list);
	if (vi) FreeVisualInfo(vi);
	UnlockPubScreen(NULL, s);
	return res > 0 ? res : 0;
}
void ui_close(void)
{
	if (GadToolsBase) { games_free(); CloseLibrary(GadToolsBase); GadToolsBase = 0; }
}
