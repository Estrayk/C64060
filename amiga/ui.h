/* ui.h - the settings and the window to choose a game */
#ifndef UI_H
#define UI_H
#define NAME "C64060"
#define VERSION "1.5"
enum { D_AUTO, D_AGA, D_RTG, D_WINDOW, D_OVERLAY };
extern struct config { int display, port, sound, sid8580, volume, drive, meter, reu, size, palette, video, button2; char game[400], drawer[256]; } cfg;
enum { V_AUTO, V_PAL, V_NTSC };
#define PALETTES 3
extern const char *palette_name[];
void ui_load(void);             /* PROGDIR:C64060.prefs */
int  ui_choose(void);           /* 1: play cfg.game, 2: play ui_file, 3: the BASIC, 0: leave */
extern char ui_file[];
void ui_close(void);
#endif
