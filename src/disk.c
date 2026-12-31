/* disk.c - a disk drive that is not there: .d64, .d71 and .d81 through the KERNAL
 *
 * The routines of the KERNAL for the serial bus (TALK, LISTEN, ACPTR...) are
 * traps in the copy of the ROM that the processor runs, and the answers come
 * from here: the whole DOS in C, and no 1541 at all. LOAD takes no time. The
 * programs with a loader of their own need the real drive: `needs' tells it. */
#include <stdlib.h>
#include <string.h>
#include "c64.h"
#define D C.disk
u32 disk_busy;
enum { T_TALK = 0xed09, T_LISTEN = 0xed0c, T_SECOND = 0xedb9, T_TKSA = 0xedc7, T_CIOUT = 0xeddd, T_UNTLK = 0xedef, T_UNLSN = 0xedfe, T_ACPTR = 0xee13 };
static const u16 traps[] = { T_TALK, T_LISTEN, T_SECOND, T_TKSA, T_CIOUT, T_UNTLK, T_UNLSN, T_ACPTR };

static struct chan { u8 *buf; u32 len, pos, size; u8 mode, own, type; char name[17]; u8 path[41], npath, bt, bs; u32 total; } ch[16], old;   /* mode: 0 closed, 1 read, 2 write, 3 a block */
static u8 cmd[256], answer[64]; static int ncmd, stpos, stlen, sa, role, opening;       /* role: 1 it listens, 2 it talks */

/*---------------------------------------------------------------- the image */
static int spt(int t) { if (D.kind == 81) return 40; if (t > 35 && D.kind == 71) t -= 35; return t < 18 ? 21 : t < 25 ? 19 : t < 31 ? 18 : 17; }
static u8 *sector(int t, int s)
{
	u32 o = 0; int i;
	if (t < 1 || t > D.tracks || s < 0 || s >= spt(t)) return 0;
	if (D.kind == 81) o = (t - 1) * 40; else for (i = 1; i < t; i++) o += spt(i);
	return D.img + (o + s) * 256;
}
static void status(int n, int t, int s)
{
	static const struct { u8 n; const char *s; } m[] = { {0," OK"},{1,"FILES SCRATCHED"},{26,"WRITE PROTECT ON"},{30,"SYNTAX ERROR"},{31,"SYNTAX ERROR"},{33,"SYNTAX ERROR"},{34,"SYNTAX ERROR"},{61,"FILE NOT OPEN"},{62,"FILE NOT FOUND"},{63,"FILE EXISTS"},{66,"ILLEGAL TRACK OR SECTOR"},{70,"NO CHANNEL"},{72,"DISK FULL"},{73,"CBM DOS V2.6 1541"},{74,"DRIVE NOT READY"} };
	unsigned i, k = 0; u8 *p = answer; const char *q;
	for (i = 0; i < sizeof m / sizeof *m; i++) if (m[i].n == n) k = i;
	*p++ = '0' + n / 10; *p++ = '0' + n % 10; *p++ = ','; for (q = m[k].s; *q; ) *p++ = *q++;
	*p++ = ','; *p++ = '0' + t / 10 % 10; *p++ = '0' + t % 10; *p++ = ','; *p++ = '0' + s / 10 % 10; *p++ = '0' + s % 10; *p++ = 13; stlen = p - answer; stpos = 0;
}
/* free sectors */
static u8 *bam(int t, u8 **count)
{
	u8 *b;
	if (D.kind == 81) { b = sector(40, t > 40 ? 2 : 1) + 16 + ((t - 1) % 40) * 6; *count = b; return b + 1; }
	if (t > 35) return 0;
	b = sector(18, 0) + t * 4; *count = b; return b + 1;
}
static int alloc(int t, int s, int take)
{
	u8 *n, *b = bam(t, &n); int was;
	if (!b) return 0;
	was = b[s >> 3] >> (s & 7) & 1;
	if (take && was) { b[s >> 3] &= ~(1 << (s & 7)); --*n; } else if (!take && !was) { b[s >> 3] |= 1 << (s & 7); ++*n; }
	D.dirty = 1; return was;
}
static int blocksfree(void) { int t, k = 0; u8 *n; for (t = 1; t <= D.tracks; t++) if (t != (D.kind == 81 ? 40 : 18) && bam(t, &n)) k += *n; return k; }
static int newsector(int *t, int *s)
{
	int d, i, k, dir = D.kind == 81 ? 40 : 18;
	for (d = 1; d < D.tracks; d++) for (i = 0; i < 2; i++) { int q = i ? dir + d : dir - d; u8 *n; if (q < 1 || q > D.tracks || !bam(q, &n) || !*n) continue; for (k = 0; k < spt(q); k++) if (alloc(q, k, 1)) { *t = q; *s = k; return 1; } }
	return 0;
}

/*---------------------------------------------------------------- the directory */
static int match(const u8 *e, const char *n, int len)
{
	int i;
	for (i = 0; i < 16; i++) { if (i >= len) return e[i] == 0xa0; if (n[i] == '*') return 1; if (n[i] == '?') { if (e[i] == 0xa0) return 0; } else if ((u8)n[i] != e[i]) return 0; }
	return 1;
}
/* the n-th entry, or 0 at the end; also with the empty ones */
static u8 *entry(int n)
{
	int t = D.kind == 81 ? 40 : 18, s = D.kind == 81 ? 3 : 1, k; u8 *p = sector(t, s);
	for (k = 0; k < n / 8 && p; k++) { if (!p[0]) return 0; p = sector(p[0], p[1]); }
	return p && n < 2400 ? p + (n % 8) * 32 : 0;
}
static u8 *find(const char *n, int len, int type)
{
	u8 *e; int i;
	for (i = 0; (e = entry(i)); i++) if (e[2] & 15 && (e[2] & 7) < 6 && (!type || (e[2] & 15) == type) && match(e + 5, n, len)) return e;
	return 0;
}
static void put(struct chan *c, int v) { if (c->len == c->size) { u32 z = c->size ? c->size * 2 : 4096; u8 *p = realloc(c->buf, z); if (!p) return; c->buf = p; c->size = z; } c->buf[c->len++] = v; }
static void readfile(struct chan *c, const u8 *e)
{
	int t = e[3], s = e[4], n = 0; const u8 *p;
	while ((p = sector(t, s)) && n++ < 3200) { int i, end = p[0] ? 255 : p[1]; for (i = 2; i <= end; i++) put(c, p[i]); if (!p[0]) break; t = p[0]; s = p[1]; }
}
static void line(struct chan *c, int n, const char *s, int len) { int i; put(c, 1); put(c, 1); put(c, n & 255); put(c, n >> 8); for (i = 0; i < len; i++) put(c, s[i]); put(c, 0); }
static void directory(struct chan *c, const char *pat, int len)
{
	static const char *ty[] = { "DEL", "SEQ", "PRG", "USR", "REL", "CBM", "???", "???" }; u8 *h = D.kind == 81 ? sector(40, 0) + 4 : sector(18, 0) + 0x90, *e; char b[40]; int i, k;
	put(c, 1); put(c, 4);
	b[0] = 0x12; b[1] = '"'; for (i = 0; i < 16; i++) b[2 + i] = h[i] == 0xa0 ? ' ' : h[i]; b[18] = '"'; b[19] = ' '; for (i = 0; i < 5; i++) b[20 + i] = h[(D.kind == 81 ? 18 : 18) + i] == 0xa0 ? ' ' : h[18 + i];
	line(c, 0, b, 25);
	for (k = 0; (e = entry(k)); k++) if (e[2]) {
		int n = e[30] | e[31] << 8, p = 0, q = 0;
		if (len && !match(e + 5, pat, len)) continue;
		for (i = n < 10 ? 3 : n < 100 ? 2 : n < 1000 ? 1 : 0; i; i--) b[p++] = ' ';
		b[p++] = '"'; for (i = 0; i < 16; i++) { u8 v = e[5 + i]; if (v == 0xa0 && !q) { b[p++] = '"'; q = 1; } else b[p++] = v == 0xa0 ? ' ' : v; }
		b[p++] = q ? ' ' : '"'; b[p++] = e[2] & 0x80 ? ' ' : '*'; memcpy(b + p, ty[e[2] & 7], 3); p += 3; b[p++] = e[2] & 0x40 ? '<' : ' ';
		line(c, n, b, p);
	}
	line(c, blocksfree(), "BLOCKS FREE.             ", 25); put(c, 0); put(c, 0);
}
static int scratch(const char *n, int len)
{
	int i, k = 0; u8 *e;
	for (i = 0; (e = entry(i)); i++) if (e[2] & 15 && !(e[2] & 0x40) && match(e + 5, n, len)) {
		int t = e[3], s = e[4], g = 0; u8 *p; while ((p = sector(t, s)) && g++ < 3200) { alloc(t, s, 0); if (!p[0]) break; t = p[0]; s = p[1]; }
		e[2] = 0; k++; D.dirty = 1;
	}
	return k;
}
static void writefile(struct chan *c)
{
	int i, t, s, pt, ps, n = 0, dt = D.kind == 81 ? 40 : 18; u32 o = 0; u8 *e = 0, *p;
	for (i = 0; (e = entry(i)); i++) if (!e[2]) break;
	if (!e) {       /* one more sector for the directory */
		for (s = 0; s < spt(dt) && !alloc(dt, s, 1); s++);
		if (s == spt(dt)) { status(72, 0, 0); return; }
		e = entry(i - 1); p = D.img + ((e - D.img) & ~255); p[0] = dt; p[1] = s; p = sector(dt, s); memset(p, 0, 256); p[1] = 255; e = p;
	}
	if (!newsector(&t, &s)) { status(72, 0, 0); return; }
	memset(e + 2, 0, 30); memset(e + 5, 0xa0, 16); for (i = 0; c->name[i] && i < 16; i++) e[5 + i] = c->name[i]; e[2] = 0x80 | c->type; e[3] = t; e[4] = s;
	do {
		u32 k = c->len - o; p = sector(t, s); memset(p, 0, 256); if (k > 254) k = 254; memcpy(p + 2, c->buf + o, k); o += k; n++; pt = t; ps = s;
		if (o < c->len) { if (!newsector(&t, &s)) { p[0] = 0; p[1] = 255; status(72, 0, 0); break; } p[0] = t; p[1] = s; } else { p[0] = 0; p[1] = k + 1; }
	} while (o < c->len);
	(void)pt; (void)ps; e[30] = n; e[31] = n >> 8; D.dirty = 1;
}

/*---------------------------------------------------------------- the DOS */
/* What the program did with the files since the real drive was in use: the last
 * one that is closed is in `old', the others are in their channels. The drive
 * does the same now, as some loaders look at what the DOS leaves in its memory.
 * For a long file, the first block has a link to one of the last ones meanwhile. */
static int fresh = 1;   /* the drive does not know it */
static char lastname[17]; static int lastlen;
static void replay(int n, struct chan *c, int closed)
{
	u8 b[2], *first = 0, *p; int t = c->bt, s = c->bs, k, i; u32 bytes = c->pos;
	if (!c->npath) return;
	k = bytes ? (bytes - 1) / 254 : 0;
	if (k > 3 && t && (p = first = sector(t, s))) {
		int skip = (k - 2) & ~1;        /* even: the DOS changes between two buffers */
		for (i = 0; i < skip + 1 && p; i++) { t = p[0]; s = p[1]; p = sector(t, s); }
		if (p) { b[0] = first[0]; b[1] = first[1]; first[0] = t; first[1] = s; bytes -= skip * 254; drive_newtrack(); } else first = 0;
	}
	drive_replay(n, c->path, c->npath, bytes, closed);
	if (first) { first[0] = b[0]; first[1] = b[1]; drive_newtrack(); }
}
static void tell(void)
{
	int i;
	if (!fresh) return;
	fresh = 0; if (old.npath) replay(old.type, &old, 1);
	for (i = 0; i < 15; i++) if (ch[i].mode == 1 || ch[i].mode == 3) { replay(i, &ch[i], 0); if (ch[i].mode == 3 && ch[i].bt) { char q[24]; int l = 0, v[4], j; v[0] = i; v[1] = 0; v[2] = ch[i].bt; v[3] = ch[i].bs; q[l++] = 'U'; q[l++] = '1'; for (j = 0; j < 4; j++) { q[l++] = ' '; if (v[j] > 9) q[l++] = '0' + v[j] / 10; q[l++] = '0' + v[j] % 10; } drive_command(0x6f, (u8 *)q, l); drive_wait(1000000); } }
	drive_wait(2000000);
}
/* A program wants the real drive: switch it on, and let its DOS look at the disk */
int disk_real(void)
{
	if (D15.on) return 1;
	if (!drive_on()) { D.needs++; return 0; }
	drive_command(0x6f, (const u8 *)"I0", 2); drive_wait(3000000);
	fresh = 1;
	return 1;
}
static void closech(int n) { struct chan *c = &ch[n]; if (c->npath && c->mode == 1) { old = *c; old.type = n; old.buf = 0; fresh = 1; } if (c->mode == 2) { disk_busy++; status(0, 0, 0); writefile(c); } if (c->own || c->buf) free(c->buf); memset(c, 0, sizeof *c); }
static void closeall(void) { int i; for (i = 0; i < 15; i++) closech(i); }
static void number(const u8 **p, const u8 *e, int *v) { while (*p < e && (**p < '0' || **p > '9')) ++*p; *v = 0; while (*p < e && **p >= '0' && **p <= '9') *v = *v * 10 + *(*p)++ - '0'; }
/* what only a real drive can do; 0 = the disk is not for it */
static int real(void)
{
	int a = cmd[3] | cmd[4] << 8, n = ncmd > 5 ? cmd[5] : 1, i;
	if (cmd[0] == 'M' && cmd[1] == '-' && cmd[2] == 'R') {
		if (!D15.rom) return 0;
		if (!n) n = 1; if (n > 63) n = 63;
		if (D15.on && a < 0x800) memcpy(answer, D15.mem + a, n); else for (i = 0; i < n; i++) answer[i] = a + i >= 0xc000 ? D15.rom[(a + i) & 16383] : 0;
		stlen = n; stpos = 0; return 1;
	}
	if (!disk_real()) return 0;
	tell();
	if (cmd[0] == 'M' && cmd[1] == '-' && cmd[2] == 'W') { memcpy(D15.mem + 0x200, cmd, ncmd > 42 ? 42 : ncmd); for (i = 0; i < n && i + 6 < ncmd; i++) drive_poke(a + i, cmd[6 + i]); return 1; }
	drive_flush(); drive_command(0x6f, cmd, ncmd); return 1;
}
static void command(void)
{
	const u8 *p, *e; int a, b, t, s; char *q; static u8 last[4];
	if ((cmd[0] == 'M' && cmd[1] == '-') || cmd[0] == '&' || (cmd[0] == 'B' && cmd[1] == '-' && cmd[2] == 'E') || (cmd[0] == 'U' && cmd[1] >= '3' && cmd[1] <= '8') || (cmd[0] == 'U' && cmd[1] >= 'C' && cmd[1] <= 'H')) { status(0, 0, 0); if (real()) return; }
	while (ncmd && cmd[ncmd - 1] == 13) ncmd--;
	if (!ncmd) return;
	cmd[ncmd] = 0; p = cmd; e = cmd + ncmd; status(0, 0, 0);
	if (cmd[0] == 'M' && cmd[1] == '-') { if (cmd[2] == 'E' || cmd[2] == 'W') { D.needs++; memcpy(last, cmd + 2, 3); } if (cmd[2] == 'R') { int n = ncmd > 5 ? cmd[5] : 1; if (n > 60) n = 60; memset(answer, 0, n); stlen = n; stpos = 0; } return; }
	disk_busy++;
	if (cmd[0] == 'U' && (cmd[1] == '1' || cmd[1] == '2' || cmd[1] == 'A' || cmd[1] == 'B')) {
		u8 *x; p += 2; number(&p, e, &a); number(&p, e, &b); number(&p, e, &t); number(&p, e, &s); a &= 15;
		if (!(x = sector(t, s))) { status(66, t, s); return; }
		if (ch[a].mode != 3) { status(70, 0, 0); return; }
		if (cmd[1] == '1' || cmd[1] == 'A') { memcpy(ch[a].buf, x, 256); ch[a].pos = 0; ch[a].len = 256; ch[a].bt = t; ch[a].bs = s; fresh = 1; } else { memcpy(x, ch[a].buf, 256); D.dirty = 1; }
		return;
	}
	if (cmd[0] == 'U') { if (cmd[1] == 'J' || cmd[1] == 'I' || cmd[1] == ':' || cmd[1] == '9') { if (cmd[2] != '-' && cmd[2] != '+') { closeall(); old.npath = 0; if (D15.on) { drive_command(0x6f, cmd, ncmd); drive_wait(3000000); } status(73, 0, 0); } } else D.needs++; return; }
	if (cmd[0] == 'B') {
		while (p < e && *p != '-') p++; if (++p >= e) return;
		if (*p == 'P') { number(&p, e, &a); number(&p, e, &b); if (ch[a & 15].mode == 3) ch[a & 15].pos = b & 255; }
		else if (*p == 'R' || *p == 'W') { u8 *x; int w = *p == 'W'; number(&p, e, &a); number(&p, e, &b); number(&p, e, &t); number(&p, e, &s); a &= 15; if (!(x = sector(t, s))) { status(66, t, s); return; } if (ch[a].mode != 3) { status(70, 0, 0); return; }
			if (w) { ch[a].buf[0] = ch[a].pos - 1; memcpy(x, ch[a].buf, 256); D.dirty = 1; } else { memcpy(ch[a].buf, x, 256); ch[a].len = ch[a].buf[0] + 1; ch[a].pos = 1; } }
		else if (*p == 'A' || *p == 'F') { int k = *p == 'A'; number(&p, e, &b); number(&p, e, &t); number(&p, e, &s); if (sector(t, s)) alloc(t, s, k); }
		return;
	}
	q = strchr((char *)cmd, ':');
	if (cmd[0] == 'S' && q) { int k = 0; char *n = q + 1, *m; while (n) { m = strchr(n, ','); k += scratch(n, m ? m - n : (int)strlen(n)); n = m ? m + 1 : 0; if (n && strchr(n, ':')) n = strchr(n, ':') + 1; } status(1, k, 0); return; }
	if (cmd[0] == 'R' && q) { char *m = strchr(q, '='); u8 *f; int n; if (!m) { status(30, 0, 0); return; } n = m - q - 1; if (strchr(m, ':')) m = strchr(m, ':'); if (!(f = find(m + 1, strlen(m + 1), 0))) { status(62, 0, 0); return; } memset(f + 5, 0xa0, 16); memcpy(f + 5, q + 1, n > 16 ? 16 : n); D.dirty = 1; return; }
	if (cmd[0] == 'I') { closeall(); return; }
	if (cmd[0] == 'V') return;
	if (cmd[0] == 'N') { status(26, 0, 0); return; }
	status(31, 0, 0);
}
static void open_(int n)
{
	struct chan *c = &ch[n]; char *p = (char *)cmd, *q, *x; int len, type = 0, w = n == 1, over = 0; u8 *e;
	cmd[ncmd] = 0;
	if (n == 15) { command(); return; }
	closech(n); status(0, 0, 0); if (!ncmd) return;
	c->npath = ncmd > 40 ? 40 : ncmd; memcpy(c->path, cmd, c->npath); fresh = 1;
	if (*p == '#') { c->buf = calloc(1, 256); c->size = c->len = 256; c->mode = 3; return; }
	if (*p == '$' && !n) { q = strchr(p, ':'); directory(c, q ? q + 1 : p + 1, q ? strlen(q + 1) : p[1] && p[1] != '0' ? strlen(p + 1) : 0); c->mode = 1; return; }
	if (*p == '$') { int t = D.kind == 81 ? 40 : 18, s = 0, k = 0, i; u8 *y; while ((y = sector(t, s)) && k++ < 60) { for (i = k == 1 ? 0 : 2; i < 256; i++) put(c, y[i]); if (k == 1) { s = D.kind == 81 ? 3 : 1; continue; } if (!y[0]) break; t = y[0]; s = y[1]; } c->mode = 1; return; }
	if (*p == '@') { over = 1; p++; }
	if ((q = strchr(p, ':'))) p = q + 1;
	x = strchr(p, ','); len = x ? x - p : (int)strlen(p);
	while (x) { x++; if (*x == 'P') type = 2; else if (*x == 'S') type = 1; else if (*x == 'U') type = 3; else if (*x == 'L') type = 4; else if (*x == 'W' || *x == 'A') w = *x; x = strchr(x, ','); }
	if (w) {
		if (len > 16) len = 16;
		e = find(p, len, 0);
		if (w == 'A' && e) readfile(c, e); else if (e && !over) { status(63, 0, 0); return; }
		if (e) scratch(p, len);
		memcpy(c->name, p, len); c->name[len] = 0; c->type = type ? type : n == 1 ? 2 : 1; c->mode = 2; return;
	}
	if (len == 1 && *p == '*' && lastlen && D.used) { p = lastname; len = lastlen; }
	if (!(e = find(p, len, type ? type : n ? 0 : 2)) && !(e = n ? 0 : find(p, len, 0))) {      /* the pictures in the directory are of no type */ status(62, 0, 0); return; }
	for (lastlen = 0; lastlen < 16 && e[5 + lastlen] != 0xa0; lastlen++) lastname[lastlen] = e[5 + lastlen]; D.used = 1;
	disk_busy++; readfile(c, e); c->mode = 1; c->bt = e[3]; c->bs = e[4];
}

/*---------------------------------------------------------------- the traps */
#define ZP C.ram
static void st90(int v) { ZP[0x90] |= v; }
/* the byte that it sends now: -1 there is none */
static int talkbyte(void)
{
	if (sa != 15) disk_busy++;
	struct chan *c = &ch[sa & 15]; int v;
	if ((sa & 15) == 15) { if (stpos >= stlen) status(0, 0, 0); v = answer[stpos++]; if (stpos >= stlen) { st90(0x40); status(0, 0, 0); } return v; }
	if (c->mode == 3) { v = c->buf[c->pos & 255]; if (c->pos + 1 >= c->len) { st90(0x40); c->pos = 0; } else c->pos++; return v; }
	if (c->mode != 1 || c->pos >= c->len) return -1;
	v = c->buf[c->pos++]; if (c->pos >= c->len) st90(0x40);
	return v;
}
/* LOAD: all of it but the last byte, at once */
static void quick(void)
{
	struct chan *c = &ch[sa & 15]; u32 a = ZP[0xae] | ZP[0xaf] << 8, n;
	if (ZP[0x93] || c->mode != 1 || c->pos + 2 > c->len || a < 0x400) return;
	n = c->len - c->pos - 1;
	/* over $DD00 it would break the bus: such a file is for a fast loader, that has only RAM there */
	if (a < 0xd000) { if (a + n <= 0xdd00 && n > 0xd000 - a) n = 0xd000 - a; } else if (a < 0xe000 && C.cpu.io) return;
	if (a + n > 65535) n = 65535 - a;
	memcpy(C.ram + a, c->buf + c->pos, n); c->pos += n; a += n; ZP[0xae] = a; ZP[0xaf] = a >> 8;
}
/* a program that runs in the registers of the I/O: one opcode, read from them */
static int iocode(void)
{
	struct cpu6502 *u = &C.cpu; u8 *p = C.ram + 131072; int pc = u->pc, op, n, i;
	if (pc == 0xdd0c && C.c2.sdr == 0x40) {         /* RTI in the CIA, the end of the NMI of many samples: it reads $DD0D too */
		int s = u->s & 255; u8 *z = C.ram + 0x100; C.end = C.clk + 2; u->cycles = 0; cia_read(&C.c2, 13, C.clk + 1);
		u->p = (z[(s + 1) & 255] & ~0x10) | 0x20; u->pc = z[(s + 2) & 255] | z[(s + 3) & 255] << 8; u->s = 0x100 | ((s + 3) & 255); cpu6502_setp(u);
		u->halt = u->noint = u->brtk = u->intf = 0; C.clk += 6; return 1; }
	C.end = C.clk + 1; u->cycles = 0; op = c64_rd(pc);      /* a cycle for each byte: they may be timers */
	if (op == 0x60) {       /* Impossible Mission calls to a RTS there, all the time */
		int s = u->s & 255; u->pc = (C.ram[0x100 + ((s + 1) & 255)] | C.ram[0x100 + ((s + 2) & 255)] << 8) + 1; u->s = 0x100 | ((s + 2) & 255); u->halt = 0; C.clk += 6; return 1; }
	n = (op & 15) >= 12 ? 3 : (op & 15) == 8 || (op & 15) == 10 ? 1 : (op & 31) == 25 || (op & 31) == 27 || op == 0x20 ? 3 : !(op & 0x9f) ? 1 : 2;
	if ((op & 0x1f) == 0x12 || op == 2 || op == 0x22 || op == 0x42 || op == 0x62) return 0;
	p[pc] = op; for (i = 1; i < n; i++) { C.end++; u->cycles = 0; p[pc + i] = c64_rd(pc + i); }
	if (n == 1) { C.end++; u->cycles = 0; c64_rd(pc + 1); } /* it reads the next one too: RTI at $DD0C is the end of an NMI, $DD0D */
	u->halt = 0; u->cycles = 1; C.end = C.clk + 1; C.core(u); C.clk = C.end - u->cycles;
	for (i = 0; i < n; i++) p[pc + i] = 2;
	return 1;
}
int c64_trap(void)
{
	struct cpu6502 *u = &C.cpu; int pc = u->pc, a = u->a, v, i, sp = u->s & 255;
	if (C.reu.on) { reu_dma(); return 1; }
	if (pc >= 0x8000 && pc < 0xa000 && u->pcmap[pc >> 12 & 1] == 131072 && cart_half(pc)) { u->halt = 0; return 1; }     /* Zaxxon */
	if (pc >= 0xd000 && pc < 0xe000 && u->io && u->pcmap[5] == 131072) return iocode();
	if (!D.img || u->pcmap[6] != 131072) return 0;
	for (i = 0; i < 8 && traps[i] != pc; i++);
	if (i == 8) return 0;
	ctime_set(C.clk); cpu6502_getp(u); u->halt = 0;
	C.c2.pra &= ~0x38; if (D15.on) drive_bus(0, 0, 0);      /* as the KERNAL leaves them */
	switch (pc) {
	case T_TALK: case T_LISTEN: role = a == 8 ? pc == T_TALK ? 2 : 1 : 0; sa = 0; opening = 0; if (!role) st90(0x80); break;
	case T_SECOND: ZP[0x95] = a; if (role != 1) break;
		sa = a & 15; if ((a & 0xf0) == 0xf0) { opening = 1; ncmd = 0; } else if ((a & 0xf0) == 0xe0) { if (D.autorun && !sa && ch[0].mode == 1) { D.autorun = 0; memcpy(C.ram + 631, "RUN\r", 4); C.ram[198] = 4; } closech(sa); role = 0; } else if (sa == 15) ncmd = 0;
		break;
	case T_TKSA: ZP[0x95] = a; if (role == 2) sa = a & 15; break;
	case T_CIOUT: if (role != 1) { st90(0x80); break; }
		if (opening || sa == 15) { if (ncmd < 255) cmd[ncmd++] = a; } else if (ch[sa].mode == 2) put(&ch[sa], a); else if (ch[sa].mode == 3) { ch[sa].buf[ch[sa].pos & 255] = a; ch[sa].pos = (ch[sa].pos + 1) & 255; } else st90(0x80);
		break;
	case T_UNLSN: if (role == 1) { if (opening) open_(sa); else if (sa == 15) command(); } opening = role = 0; break;
	case T_UNTLK: role = 0; break;
	case T_ACPTR:
		i = C.ram[0x100 + ((sp + 1) & 255)] | C.ram[0x100 + ((sp + 2) & 255)] << 8;
		if (role == 2 && i == 0xf503) quick();
		v = role == 2 ? talkbyte() : -1; if (v < 0) { st90(0x42); v = 13; } u->a = v; ZP[0xa4] = v; break;
	}
	u->pc = (C.ram[0x100 + ((sp + 1) & 255)] | C.ram[0x100 + ((sp + 2) & 255)] << 8) + 1; u->s = 0x100 | ((sp + 2) & 255);
	u->p &= ~5; if (pc == T_SECOND) u->a = 0x47 | (role == 1 ? 0 : 0x80);        /* $DD00: a drive that listens holds DATA (Oxy Rock counts them so) */
	if (pc == T_ACPTR || pc == T_SECOND) { u->p &= ~0x82; if (!u->a) u->p |= 2; u->p |= u->a & 0x80; }
	cpu6502_setp(u); C.clk += 30; return 1;
}

/* 0: it is there. The image is not copied, and it is of the caller */
int disk_mount(u8 *img, u32 z)
{
	int i; disk_eject();
	if (z == 819200 || z == 822400) { D.kind = 81; D.tracks = 80; } else if (z == 349696 || z == 351062) { D.kind = 71; D.tracks = 70; }
	else if (z == 174848 || z == 175531) { D.kind = 64; D.tracks = 35; } else if (z == 196608 || z == 197376) { D.kind = 64; D.tracks = 40; } else return 1;
	D.img = img; D.size = z; status(73, 0, 0);
	memcpy(C.ram + 131072 + 0xe000, C.ker, 8192); for (i = 0; i < 8; i++) C.ram[131072 + traps[i]] = 0x02;
	drive_newdisk(); bank(); return 0;
}
/* as if it was typed: LOAD"*",8,1 and RUN */
void disk_autorun(void)
{       /* each frame, when the KERNAL works alone: RUN after the LOAD */
	if (C.ram[198]) return;
	if (D.autorun == 1 && C.ram[0xcc]) D.autorun = 2; else if (D.autorun == 2 && !C.ram[0xcc]) { D.autorun = 0; memcpy(C.ram + 631, "RUN\r", 4); C.ram[198] = 4; }
}
void disk_start(void) { drive_boot(); memcpy(C.ram + 631, "L\xcf\"*\",8,1\r", 10); C.ram[198] = 10; D.autorun = 1; }
/* what was being written goes to the image */
void disk_eject_files(void) { closeall(); }
void disk_eject(void) { drive_flush(); closeall(); role = opening = ncmd = sa = stpos = stlen = 0; memset(&old, 0, sizeof old); fresh = 1; memset(&D, 0, sizeof D); bank(); }
/* the files that are open, with all that is in them */
void disk_state(void)
{
	int i;
	for (i = 0; i <= 16; i++) {
		struct chan *c = i < 16 ? &ch[i] : &old; u8 *was = c->buf;
		ST(c->len); ST(c->pos); ST(c->size); ST(c->mode); ST(c->type); ST(c->name); ST(c->path); ST(c->npath); ST(c->bt); ST(c->bs); ST(c->total);
		if (i == 16) break;
		if (st_load) {
			free(was); c->own = 0; c->buf = c->size ? malloc(c->size) : 0;
			if (c->size && !c->buf) { st(0, c->len); c->mode = c->npath = 0; c->len = c->pos = c->size = 0; continue; }      /* no memory: it is closed */
		}
		st(c->buf, c->len);
	}
	ST(cmd); ST(answer); ST(ncmd); ST(stpos); ST(stlen); ST(sa); ST(role); ST(opening); ST(fresh); ST(lastname); ST(lastlen); ST(D.needs); ST(D.used); ST(D.autorun);
}
