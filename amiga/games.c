/* games.c - the games in a drawer and the drawers inside it */
#include <stdlib.h>
#include <string.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "games.h"

enum { DEPTH = 5, MOST = 4000 };
struct List games; int ngames;
static struct game **all; static char path[512];

static int low(int c) { c &= 255; return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7) ? c + 32 : c; }
static int compare(const char *a, const char *b)
{
	while (*a && low(*a) == low(*b)) a++, b++;
	return low(*a) - low(*b);
}
static int by_name(const void *a, const void *b)
{
	const struct game *x = *(struct game **)a, *y = *(struct game **)b; int c = compare(x->node.ln_Name, y->node.ln_Name);
	return c ? c : compare(x->path, y->path);
}

/* a disk is also known by its size: a long name may have lost its end */
static int good(const char *name, LONG size)
{
	static const char *ext[] = { ".prg", ".crt", ".d64", ".d81" }; int n = strlen(name) - 4, i;
	for (i = 0; n > 0 && i < 4; i++) if (!compare(name + n, ext[i])) return 1;
	return size == 174848 || size == 175531 || size == 196608 || size == 197376 || size == 819200 || size == 822400;
}
static void add(const char *name, LONG size)
{
	int n = strlen(name), p = strlen(path); struct game *g;
	if (ngames >= MOST || !good(name, size)) return;
	if (!(g = AllocVec(sizeof *g + p + 1 + n + 1, MEMF_CLEAR))) return;
	g->path = (char *)(g + 1); memcpy(g->path, path, p + 1);
	g->node.ln_Name = g->path + p + 1; memcpy(g->node.ln_Name, name, n);
	all[ngames++] = g;
}

static void scan(int depth)
{
	struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); BPTR l = Lock((STRPTR)path, ACCESS_READ); int n = strlen(path);
	if (f && l && Examine(l, f) && f->fib_DirEntryType > 0) while (ExNext(l, f)) {
		if (!AddPart((STRPTR)path, f->fib_FileName, sizeof path)) continue;
		if (f->fib_DirEntryType < 0) add((char *)f->fib_FileName, f->fib_Size);
		else if (depth < DEPTH && f->fib_DirEntryType == ST_USERDIR && compare((char *)f->fib_FileName, "Saves")) scan(depth + 1);   /* links could go round */
		path[n] = 0;
	}
	if (l) UnLock(l);
	if (f) FreeDosObject(DOS_FIB, f);
}

void games_scan(const char *drawer)
{
	struct Process *me = (struct Process *)FindTask(NULL); APTR w = me->pr_WindowPtr; int i;
	games_free();
	if (!drawer[0] || !(all = AllocVec(MOST * sizeof *all, MEMF_ANY))) return;
	strncpy(path, drawer, sizeof path - 1);
	me->pr_WindowPtr = (APTR)-1;            /* no "insert volume" requesters */
	scan(0);
	me->pr_WindowPtr = w;
	qsort(all, ngames, sizeof *all, by_name);
	for (i = 0; i < ngames; i++) AddTail(&games, &all[i]->node);
}

void games_free(void)
{
	int i;
	for (i = 0; i < ngames; i++) FreeVec(all[i]);
	if (all) { FreeVec(all); all = 0; }
	ngames = 0;
	games.lh_Head = (struct Node *)&games.lh_Tail; games.lh_Tail = 0; games.lh_TailPred = (struct Node *)&games.lh_Head;
}

int games_find(const char *p)
{
	int i;
	for (i = 0; i < ngames; i++) if (!compare(all[i]->path, p)) return i;
	return -1;
}

struct game *games_at(int n) { return n >= 0 && n < ngames ? all[n] : 0; }

/* ---- the disks of a game ------------------------------------------------------- */
/* The name without what counts the disks: a digit alone (or 01, 02...) or a letter
 * from a to h alone. A number at the beginning is the place in some list, not a disk.
 * Two disks of a game have the same shape */
static int digit(int c) { return c >= '0' && c <= '9'; }
static int letter(int c) { c = low(c); return (c >= 'a' && c <= 'z') || c >= 0xc0; }
static void shape(const char *s, char *o)
{
	int i, n;
	for (i = 0; s[i]; i += n) {
		n = 1; o[i] = low(s[i]);
		if (digit(s[i])) {
			while (digit(s[i + n])) n++;
			memcpy(o + i, s + i, n);
			if ((n == 1 || (n == 2 && s[i] == '0')) && (i || s[n] == '.')) memset(o + i, '#', n);
		} else if (i && low(s[i]) >= 'a' && low(s[i]) <= 'h' && !letter(s[i - 1]) && !letter(s[i + 1]) && !digit(s[i + 1])) o[i] = '@';
	}
	o[i] = 0;
}
int games_next(const char *p, char *next, int size, int *n)
{
	char mine[110], its[110], first[110], after[110]; const char *name = (char *)FilePart((STRPTR)p); int d = (char *)PathPart((STRPTR)p) - p, of = 0;
	struct FileInfoBlock *f; BPTR l;
	*n = 1;
	if (d >= size || strlen(name) >= sizeof mine) return 0;
	memcpy(next, p, d); next[d] = 0; shape(name, mine); first[0] = after[0] = 0;
	f = AllocDosObject(DOS_FIB, NULL); l = Lock((STRPTR)next, ACCESS_READ);
	if (f && l && Examine(l, f)) while (ExNext(l, f)) {
		const char *q = (char *)f->fib_FileName; int c;
		if (f->fib_DirEntryType >= 0 || strlen(q) >= sizeof its) continue;
		shape(q, its); if (strcmp(its, mine)) continue;
		of++; c = compare(q, name);
		if (c < 0) ++*n;
		if (!first[0] || compare(q, first) < 0) strcpy(first, q);
		if (c > 0 && (!after[0] || compare(q, after) < 0)) strcpy(after, q);
	}
	if (l) UnLock(l);
	if (f) FreeDosObject(DOS_FIB, f);
	if (of < 2) return 0;
	if (after[0]) ++*n; else *n = 1;
	return AddPart((STRPTR)next, (STRPTR)(after[0] ? after : first), size) ? of : 0;
}
