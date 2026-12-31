/* run.c - run a .prg after the boot of the BASIC: run rom-drawer cycles screen.ppm [prg] ; or a list of tests on stdin (prg cycles) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/wait.h>
#include "../src/c64.h"
#include "../src/sid.h"
static const u8 pal[16][3] = { {0,0,0},{255,255,255},{136,57,50},{103,182,189},{139,63,150},{85,160,73},{64,49,141},{191,206,114},{139,84,41},{87,66,0},{184,105,98},{80,80,80},{120,120,120},{148,224,137},{120,105,196},{159,159,159} };
static u8 pic[312 * 504];
static void show(int y, const u32 *c) { int i, j; for (i = 0; i < 48; i++) for (j = 0; j < 8; j++) pic[y * 504 + 68 + i * 8 + j] = c[i] >> (28 - 4 * j) & 15; }
static u8 *load(const char *n, int *z) { FILE *f = fopen(n, "rb"); u8 *p = malloc(17500000); if (!f) return 0; *z = fread(p, 1, 17500000, f); fclose(f); return p; }
static u8 *rom(const char *d, const char *n) { char b[300]; int z; sprintf(b, "%s/%s", d, n); return load(b, &z); }
/* REU=file or REU=-: 16 MB */
static void expand(void) { static u8 *m; const char *n = getenv("REU"); int z; if (!n) return; if (!m) m = malloc(1 << 24); memset(m, 0, 1 << 24); if (*n != '-') { FILE *f = fopen(n, "rb"); if (f) { z = fread(m, 1, 1 << 24, f); fclose(f); } } C.reu.mem = m; }
static int start(const char *n)
{
	int z, a; u8 *p = load(n, &z); if (!p) return 0; expand();
	if (!memcmp(p, "C64 CART", 8)) { int e = cart_load(p, z); if (e) { printf("cartridge: error %d\n", e); return 0; } c64_reset(); return 1; }
	if (z == 174848 || z == 819200 || z == 196608 || z == 175531) { cart_free(); if (disk_mount(p, z)) return 0; if (getenv("TRUE")) { D15.always = 1; ctime_set(C.clk); drive_on(); } disk_start(); return 1; }
	a = p[0] | p[1] << 8; z -= 2; if (a + z > 65536) z = 65536 - a; memcpy(C.ram + a, p + 2, z);
	a += z; C.ram[0x2d] = C.ram[0x2f] = C.ram[0x31] = C.ram[0xae] = a; C.ram[0x2e] = C.ram[0x30] = C.ram[0x32] = C.ram[0xaf] = a >> 8;
	memcpy(C.ram + 631, "RUN\r", 4); C.ram[198] = 4; return 1;
}
static void text(void) { int y, x; for (y = 0; y < 25; y++) { char b[41]; for (x = 0; x < 40; x++) { int c = C.ram[1024 + y * 40 + x] & 127; b[x] = c < 32 ? c + 64 : c < 96 ? c : ' '; } b[40] = 0; for (x = 39; x >= 0 && b[x] == ' '; x--) b[x] = 0; if (b[0]) puts(b); } }
static void boot(void) { while (C.clk < 2600000) c64_line(); }
/* for the profiler: one frame, drawn as on the Amiga */
static u32 shadow[312][40], screen[312][40]; static u16 changed[312];
static void direct(void) { C.v.shadow = shadow[0]; C.v.changed = changed; C.v.top = 0; C.v.height = 312; }
/* only the blocks that it says are different go to the screen */
static void send(void) { int y, b; for (y = 0; y < 312; y++) if (changed[y]) { for (b = 0; b < 10; b++) if (changed[y] >> (9 - b) & 1) memcpy(screen[y] + b * 4, shadow[y] + b * 4, 16); changed[y] = 0; } }
int v_diff(const u32 *, u32 *);
static void diff(int y, const u32 *c) { v_diff(c + 4, shadow[y]); }
static void scenes(void) { static int sc = -1, i; if (getenv("SCENE") && C.ram[0x2f0] != sc) printf("frame %d scene %d\n", i, sc = C.ram[0x2f0]); i++; }
void __attribute__((noinline)) bench_frame(void) { u32 f = C.v.frames; while (C.v.frames == f) c64_line(); }
static void dumps(void) { if (getenv("DDUMP") && D15.mem) { FILE *f = fopen(getenv("DDUMP"), "wb"); int i; fwrite(D15.mem, 1, 65536, f); fclose(f); printf("drive a %02x x %02x y %02x pc %04x motor %d so %d sync %d half %d fv %d atn %d clk %d/%d data %d/%d orb1 %02x v2 orb %02x\n", D15.cpu.a, D15.cpu.x, D15.cpu.y, D15.cpu.pc, D15.motor, D15.so, D15.sync, D15.half, D15.cpu.fv, D15.atn, D15.clk, C15.clk, D15.data, C15.data, D15.v1.orb, D15.v2.orb); for (i = 0; i < 16; i++) printf("%02x ", D15.mem[i]); puts(""); }
	if (getenv("CDUMP")) { FILE *f = fopen(getenv("CDUMP"), "wb"); fwrite(C.ram, 1, 65536, f); fclose(f); } }
static FILE *out_; static int put_(const void *p, u32 n) { return fwrite(p, 1, n, out_) == n; }
int main(int c, char **v)
{
	int k;
	if (!c64_init(rom(v[1], "basic"), rom(v[1], "kernal"), rom(v[1], "char"))) return 1;
	if (!getenv("NO1541")) D15.rom = rom(v[1], "d1541"); D15.always = getenv("TRUEDRIVE") != 0;
	if (getenv("NTSC")) { c64_standard(1); c64_power(); }
	C.v.show = c > 2 && strcmp(v[3], "-") ? show : 0;
	C.testing = !getenv("NOTEST"); C.single = !getenv("BATCH");
	boot();
	if (c > 4 && !strcmp(v[2], "bench")) { int i, n = atoi(v[4]); C.testing = 0; if (!start(v[3])) return 1; C.v.show = diff; direct(); { memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); }
		for (i = 0; i < n; i++) { C.joy2 = C.joy1 = 255; memset(C.keys, 0, 8); if (i > 200 && i % 100 < 8) C.joy2 = 0xef; if (i > 200 && i % 100 > 50 && i % 100 < 58) C.joy1 = 0xef; if (i % 100 > 30 && i % 100 < 36) C.keys[7] = 16; scenes(); bench_frame(); memset(changed, 0, sizeof changed); }
		printf("%u slow of %u\n", C.v.slow, C.v.frames * 312); return 0; }
	if (c > 5 && !strcmp(v[2], "demo")) {   /* demo disk seconds out [second disk]...: KEYS=second:key,... HOLD=second:joystick, JUMP=what to press now and then. Each second, how long it takes here and why; pictures out_n.pgm */
		FILE *film = getenv("FILM") ? fopen(getenv("FILM"), "wb") : 0; int s, i, k, n = atoi(v[4]), every = getenv("EVERY") ? atoi(getenv("EVERY")) : 5; u32 slow = 0; C.testing = 0; if (!start(v[3])) return 1;
		C.v.show = diff; direct(); memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); memset(screen, 0, sizeof screen);
		for (s = 0; s < n; s++) {
			struct timespec t0, t1; int aw = 0;
			for (k = 6; k + 1 < c; k += 2) if (s == atoi(v[k])) { int q; u8 *w = load(v[k + 1], &q); disk_mount(w, q); printf("-- disk %s\n", v[k + 1]); }
			clock_gettime(CLOCK_MONOTONIC, &t0);
			C.v.always = getenv("ALWAYS") != 0;
			for (i = 0; i < 50; i++) { C.joy1 = C.joy2 = 255; memset(C.keys, 0, 8); if (getenv("KEYS")) { const char *q = getenv("KEYS"); int a, b; while (sscanf(q, "%d:%d", &a, &b) == 2) { if (s == a && i < 10) { if (b < 64) C.keys[b >> 3] |= 1 << (b & 7); else C.joy2 = ~(b - 64); } if (!(q = strchr(q, ','))) break; q++; } } if (getenv("HOLD")) { int a, b; if (sscanf(getenv("HOLD"), "%d:%d", &a, &b) == 2 && s >= a) C.joy2 &= ~b; if (getenv("JUMP") && s >= a && i % 40 < 6) C.joy2 &= ~atoi(getenv("JUMP")); } if (getenv("SKIPF")) C.v.show = i & 1 ? diff : 0; if (getenv("SYNCL")) { u32 f = C.v.frames; while (C.v.frames == f) { c64_line(); if (D15.awake) drive_sync(C.clk); } } else bench_frame(); aw += D15.awake; send(); if (film && s >= atoi(getenv("FROM"))) fwrite(screen, 1, sizeof screen, film); }
			if (getenv("DUMP") && s == atoi(getenv("DUMP"))) {      /* the memory of both and where the processors are */
				FILE *f = fopen("/tmp/dump.ram", "wb"); fwrite(C.ram, 1, 65536, f); fclose(f); f = fopen("/tmp/dump.d", "wb"); if (D15.cpu.mem) fwrite(D15.cpu.mem, 1, 2048, f); fclose(f);
				printf("port %02x cia2 pra %02x ddra %02x vic", C.port, C.c2.pra, C.c2.ddra); for (i = 0; i < 47; i++) printf(" %02x", C.v.r[i]); puts("");
				for (i = 0; i < (getenv("DUMPN") ? atoi(getenv("DUMPN")) : 4000); i++) { c64_line(); if (D15.awake) drive_sync(C.clk); printf("pc %04x s %02x a %02x x %02x y %02x d %04x a %02x x %02x y %02x line %u clk %u\n", C.cpu.pc, C.cpu.s & 255, C.cpu.a, C.cpu.x, C.cpu.y, D15.cpu.pc, D15.cpu.a, D15.cpu.x, D15.cpu.y, C.v.raster, C.clk); }
			}
			clock_gettime(CLOCK_MONOTONIC, &t1);
			printf("%3d: %5d ms, %5u slow lines, 1541 %2d, pc %04x, drive pc %04x track %d\n", s, (int)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000), C.v.slow - slow, aw, C.cpu.pc, D15.cpu.pc, D15.half / 2 + 1); slow = C.v.slow; fflush(stdout);
			if (s % every == every - 1) { char b[300]; FILE *f; int x, y; sprintf(b, "%s_%03d.pgm", v[5], s + 1); f = fopen(b, "wb"); fprintf(f, "P5 320 312 15\n"); for (y = 0; y < 312; y++) for (x = 0; x < 320; x++) fputc(screen[y][x >> 3] >> (28 - 4 * (x & 7)) & 15, f); fclose(f); }
		}
		return 0; }
	if (c > 5 && !strcmp(v[2], "chain")) {  /* chain seed most disk...: as run() of amiga/main.c does, each one cut anywhere; the sums of its pictures and of its memory. test/chain.sh */
		int i, k, f, m = atoi(v[4]); u8 *p = 0; C.testing = 0;
		for (k = 5; k < c; k++) {
			int z, n; u32 h = 0, x, seed = atoi(v[3]); const char *q; u8 *d = load(v[k], &z);
			for (q = strrchr(v[k], '/') + 1; *q; q++) seed = seed * 31 + *q;
			n = 200 + (seed * 1103515245 + 12345 >> 8) % m;
			if (p) { disk_eject_files(); disk_eject(); memset(p, 0xa5, 174848); free(p); } p = 0;
			drive_off(); D15.always = 0; cart_free(); c64_power();
			if (disk_mount(d, z)) { printf("? %s\n", v[k]); free(d); continue; } p = d;
			c64_reset(); for (i = 0; i < 130; i++) bench_frame(); disk_start(); C.v.show = diff; direct(); memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); C.v.slow = 0;
			printf("%-30.30s", strrchr(v[k], '/') + 1);
			for (f = 0; f < n; f++) {
				C.v.show = (seed >> (f & 15)) % 3 ? diff : 0; if (f % 50 == 49) C.v.show = diff;
				C.joy1 = C.joy2 = 255; memset(C.keys, 0, 8); if (f % 400 > 300 && f % 400 < 310) C.keys[7] = 16; bench_frame(); send();
				if (f % 50 == 49) { for (h = x = 0; x < 312 * 40; x++) h = h * 31 + screen[0][x]; printf(" %06x", h & 0xffffff); }
			}
			for (h = x = 0; x < 65536; x++) h = h * 31 + C.ram[x];
			printf(" n %d ram %08x pc %04x clk %u drive %04x\n", n, h, C.cpu.pc, C.clk, D15.cpu.pc); fflush(stdout);
		}
		return 0; }
	if (c > 4 && !strcmp(v[2], "seq")) {    /* seq frames disk disk...: one after another, as the window does; the sum of the screen, for each one */
		int i, k, n = atoi(v[3]);
		for (k = 4; k < c; k++) {
			u32 h = 0, x; static u8 pic[504 * 312];
			C.disk.img = 0; drive_off(); D15.always = 0; cart_free();
#ifndef NOPOWER
			c64_power();
#endif
			c64_reset(); for (i = 0; i < 130; i++) bench_frame();
			if (!start(v[k])) { printf("? %s\n", v[k]); continue; }
			for (i = 0; i < n; i++) { C.joy1 = C.joy2 = 255; memset(C.keys, 0, 8); if (i > 200 && i % 100 < 8) C.joy2 = 0xef; if (i % 100 > 30 && i % 100 < 36) C.keys[7] = 16; bench_frame(); }
			for (x = 0; x < 65536; x++) h = h * 31 + C.ram[x];
			printf("%-28.28s pc %04x ram %08x lines used %d\n", strrchr(v[k], '/') + 1, C.cpu.pc, h, C.v.den); (void)pic; fflush(stdout); }
		return 0; }
	if (c > 6 && !strcmp(v[2], "sound")) {  /* sound prg frames out rate: 16 bits, one channel */
		int i, n = atoi(v[4]), r = atoi(v[6]); FILE *f = fopen(v[5], "wb"); static short o[SID_MOST]; C.testing = 0; if (!start(v[3])) return 1; C.sidon = 1; sidq_tail = sidq_head; volq_n = 0;
		sid_open(r, getenv("NEW") != 0); sid_state(C.sid, C.clk);
		for (i = 0; i < n; i++) { int k; C.joy2 = C.joy1 = 255; memset(C.keys, 0, 8); if (i > 200 && i % 100 < 8) C.joy2 = 0xef; if (i % 100 > 30 && i % 100 < 36) C.keys[7] = 16; if (getenv("NOKEYS")) { C.joy2 = 255; memset(C.keys, 0, 8); }
			bench_frame();
			if (getenv("SIDDUMP")) {        /* what it writes in the SID, for cards.c */
				static FILE *g; static u32 was; u32 h[4], j; if (!g) { g = fopen(getenv("SIDDUMP"), "wb"); was = C.clk - 19656; }
				h[0] = was; h[1] = C.clk; h[2] = sidq_head - sidq_tail; h[3] = volq_n; was = C.clk; fwrite(h, 4, 4, g);
				for (j = sidq_tail; j != sidq_head; j++) fwrite(&sidq[j & (SIDQ - 1)], 8, 1, g);
				fwrite(volq, 8, volq_n, g); fflush(g);
			}
			k = sid_make(C.clk, o, 15, 0); volq_n = 0; fwrite(o, 2, k, f); }
		fclose(f); return 0; }
	if (c > 6 && !strcmp(v[2], "state")) {  /* state game frames more file: plays, saves, goes on, loads and goes on again: it has to be the same. FRESH: the state comes from the file, made by another run */
		static u8 *b; static int z; int i, k, n = atoi(v[4]), m = atoi(v[5]), r; u32 sum[2] = { 0, 0 }, h; const char *w, *d; FILE *f; C.testing = 0; if (!start(v[3])) return 1;
		C.v.show = diff; direct();
		for (i = 0; i < n; i++) { C.joy2 = C.joy1 = 255; memset(C.keys, 0, 8); if (i > 200 && i % 100 < 8) C.joy2 = 0xef; if (i % 100 > 30 && i % 100 < 36) C.keys[7] = 16; bench_frame(); }
		if (!getenv("FRESH")) { out_ = fopen(v[6], "wb"); while ((r = state_save("", put_)) == 1) { bench_frame(); printf("wait "); } fclose(out_); if (r) { printf("save %d\n", r); return 1; } }
		for (k = getenv("FRESH") != 0; k < 2; k++) {
			if (k) { f = fopen(v[6], "rb"); b = malloc(20000000); z = fread(b, 1, 20000000, f); fclose(f); if ((w = state_check(b, z, &d)) || (w = state_load(b, z))) { printf("%s\n", w); return 1; } }
			memset(shadow, 0, sizeof shadow); memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig);
			for (i = 0; i < m; i++) { u32 x; C.joy2 = C.joy1 = 255; memset(C.keys, 0, 8); if (i % 70 < 8) C.joy2 = 0xef; if (i % 100 > 30 && i % 100 < 36) C.keys[7] = 16; bench_frame(); if (!i) continue; for (h = x = 0; x < 312 * 40; x++) h = h * 31 + shadow[x / 40][x % 40]; for (x = 0; x < 16384; x++) h = h * 31 + ((u32 *)C.ram)[x]; h += C.clk; if (getenv("SHOW")) printf("%d %d %08x pc %04x clk %u ram %08x\n", k, i, h, C.cpu.pc, C.clk, ((u32 *)C.ram)[0]); sum[k] = sum[k] * 31 + h; }
		}
		printf("%s %08x %08x\n", sum[0] == sum[1] ? "same" : "DIFF", sum[0], sum[1]); return 0; }
	if (c > 7 && !strcmp(v[2], "film")) {   /* film prg from to out always: the shadow of each frame, as on the Amiga */
		int i, a = atoi(v[4]), n = atoi(v[5]); FILE *f = fopen(v[6], "wb"); C.testing = 0; if (!start(v[3])) return 1; C.v.show = diff; direct(); { memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); } C.v.always = atoi(v[7]); C.single = getenv("BATCH") == 0;
		for (i = 0; i < n; i++) { C.joy2 = C.joy1 = 255; memset(C.keys, 0, 8); if (i > 200 && i % 100 < 8) C.joy2 = 0xef; if (i > 200 && i % 100 > 50 && i % 100 < 58) C.joy1 = 0xef; if (i % 100 > 30 && i % 100 < 36) C.keys[7] = 16; if (getenv("NOKEYS")) { C.joy1 = C.joy2 = 255; C.keys[7] = 0; } else if (i > 1500 && i / 40 % 5 < 4) C.joy2 &= ~(1 << i / 40 % 5); if (getenv("TRACE") && i >= a) { int q, z; u32 h; for (q = 0; q < 312; q++) { c64_line(); for (z = h = 0; z < 16384; z++) h = h * 31 + ((u32 *)C.ram)[z]; printf("%d.%d clk %u pc %04x a %02x x %02x y %02x cia %d irq %02x ss %02x sb %02x ram %08x\n", i, C.v.raster, C.clk, C.cpu.pc, C.cpu.a, C.cpu.x, C.cpu.y, C.c1.t[0].cnt, C.v.irq, C.v.coll_ss, C.v.coll_sb, h); } } else { clock_t t0 = clock(); u32 k0 = C.clk; bench_frame(); if (getenv("SLOWF") && clock() - t0 > 60000) printf("frame %d: %d ms, %u cycles, pc %04x\n", i, (int)((clock() - t0) / 1000), C.clk - k0, C.cpu.pc); } send(); if (i >= a) fwrite(screen, 1, sizeof screen, f); }
		fclose(f); return 0; }
	if (c > 2 && !strcmp(v[2], "games")) {  /* names on stdin; pictures in v[3] every 8 seconds, with some keys now and then */
		char n[400]; int st, id = 0; C.testing = 0;
		while (fgets(n, 400, stdin)) { n[strcspn(n, "\n")] = 0; id++; fflush(stdout);
			if (!fork()) { int s, j; char b[400]; u32 b0 = C.clk;
				C.v.show = 0; if (!start(n)) _exit(3);
				for (s = 1; s <= (getenv("FIFTHS") ? atoi(getenv("FIFTHS")) : 200); s++) {    /* fifths of a second */
					if (getenv("SWAP") && s == atoi(getenv("SWAPAT"))) { int q; u8 *w = load(getenv("SWAP"), &q); disk_mount(w, q); }
					C.joy1 = C.joy2 = 255; memset(C.keys, 0, 8);
					if (s > 15 && s % 10 == 0) switch (s / 10 % 6) { case 0: C.keys[7] = 16; break; case 1: C.joy2 = 0xef; break; case 2: C.joy1 = 0xef; break; case 3: C.keys[0] = 16; break; case 4: C.keys[4] = 128; break; case 5: C.keys[0] = 2; break; }
					if (s % 40 == 0) { C.v.show = show; memset(pic, 0, sizeof pic); { memset(C.v.solid, 255, sizeof C.v.solid); memset(C.v.linesig, 0, sizeof C.v.linesig); } }
					while ((s32)(b0 + s * 197000 - C.clk) > 0) c64_line();
					if (getenv("SPRDBG") && s == 80) { int q; for (q = 0; q < 47; q++) fprintf(stderr, "%02x ", C.v.r[q]); fprintf(stderr, "disp %02x dma %02x\n", C.v.disp, C.v.dma); { int m = (~(C.c2.pra | ~C.c2.ddra) & 3) << 14, sc = m | (C.v.r[0x18] & 0xf0) << 6; for (q = 0; q < 8; q++) { int a = m | C.ram[sc + 0x3f8 + q] << 6, w; fprintf(stderr, "%d ptr %04x:", q, a); for (w = 0; w < 63; w++) fprintf(stderr, "%02x", C.ram[a + w]); fprintf(stderr, "\n"); } } }
					if (s % 40 == 0) { FILE *f; sprintf(b, "%s/%02d_%d.pgm", v[3], id, s / 40); f = fopen(b, "wb"); fprintf(f, "P5 504 312 255\n"); fwrite(pic, 1, 504 * 312, f); fclose(f); C.v.show = 0; }
				}
				dumps(); j = C.cpu.halt; if (C.disk.img) printf("[needs %d drive %d%d pc %04x tr %d] ", C.disk.needs, D15.on, D15.awake, D15.cpu.pc, D15.half); printf("%02d %s halt %d pc %04x clk %u slow %u of %u\n", id, strrchr(n, '/') + 1, j, C.cpu.pc, C.clk, C.v.slow, C.v.frames * 312); fflush(stdout); _exit(0); }
			wait(&st); if (!WIFEXITED(st) || WEXITSTATUS(st)) printf("%02d CRASH %s\n", id, n);
		}
		return 0;
	}
	if (c > 4 && !strcmp(v[2], "type")) {    /* type disk text: keys for the BASIC, / is RETURN */
		int z; u8 *p = load(v[3], &z); const char *t = v[4]; u32 e; if (disk_mount(p, z)) return 1; C.testing = 0; if (getenv("TRUE")) { D15.always = 1; ctime_set(C.clk); drive_on(); }
		while (*t) { while (C.ram[198]) c64_line(); for (z = 0; z < 10 && *t; z++, t++) C.ram[631 + z] = *t == '/' ? 13 : *t; C.ram[198] = z; }
		e = C.clk + (getenv("LONG") ? atoi(getenv("LONG")) : 12000000); while ((s32)(e - C.clk) > 0) c64_line(); text(); printf("dirty %d needs %d drive on %d awake %d pc %04x t %u half %d\n", C.disk.dirty, C.disk.needs, D15.on, D15.awake, D15.cpu.pc, D15.t, D15.half);
		if (c > 5) { FILE *f = fopen(v[5], "wb"); fwrite(p, 1, z = C.disk.size, f); fclose(f); } return 0; }
	if (c > 2) {
		u32 e; if (c > 4 && !start(v[4])) return 1; e = C.clk + atoi(v[2]); while ((s32)(e - C.clk) > 0 && C.exitcode < 0) c64_line();
		text(); printf("exit %d, pc %04x, clk %u, raster %d\n", C.exitcode, C.cpu.pc, C.clk, C.v.raster);
		if (getenv("REGS")) { for (k = 0; k < 47; k++) printf("%02x%s", C.v.r[k], k % 16 == 15 ? "\n" : " "); printf("\nport %02x ddr %02x a %02x x %02x y %02x s %02x p %02x c1 cra %02x mask %02x icr %02x ta %04x/%04x irq %d\n", C.port, C.ddr, C.cpu.a, C.cpu.x, C.cpu.y, C.cpu.s & 255, C.cpu.p, C.c1.cra, C.c1.mask, C.c1.icr, C.c1.t[0].cnt, C.c1.t[0].latch, C.cpu.irq); for (k = -24; k < 24; k++) printf(k ? "%02x " : "|%02x ", C.ram[(C.cpu.pc + k) & 65535]); puts(""); }
		dumps(); if (getenv("DUMP")) { FILE *f = fopen(getenv("DUMP"), "wb"); fwrite(C.ram, 1, 65536, f); fclose(f); }
		if (C.v.show) { FILE *f = fopen(v[3], "wb"); fprintf(f, "P6 504 312 255\n"); for (k = 0; k < 312 * 504; k++) fwrite(pal[pic[k]], 1, 3, f); fclose(f); }
	} else {
		char n[400]; int cy, st;
		while (scanf("%399s %d", n, &cy) == 2) {
			fflush(stdout);
			if (!fork()) { u32 e; int q; if (!start(n)) _exit(3); e = C.clk + cy; while ((s32)(e - C.clk) > 0 && C.exitcode < 0) c64_line(); q = C.exitcode < 0 ? 2 : C.exitcode == 0 ? 0 : 1; _exit(q); }
			wait(&st); printf("%s %s\n", WIFEXITED(st) ? (WEXITSTATUS(st) == 0 ? "ok" : WEXITSTATUS(st) == 1 ? "FAIL" : WEXITSTATUS(st) == 2 ? "TIME" : "LOAD") : "CRASH", n);
		}
	}
	return 0;
}
