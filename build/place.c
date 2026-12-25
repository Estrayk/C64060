/* place - looks for the order of the functions with the fewest misses in the
 * instruction cache of the 68060: 8K, 4 ways, 16 byte lines
 * place chunks seconds seed frames trace... > order
 * chunks: lines "name address size"; a trace: the address of each new line */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define MAXC 2048
static char nm[MAXC][64]; static unsigned ad[MAXC], sz[MAXC]; static int nc; static unsigned pos[MAXC], pad[MAXC]; static int ord[MAXC]; static long heat[MAXC];
static struct { unsigned short c, o; } *T; static long n, tb[32], te[32]; static int nt, fr;
/* The blocks of a core ("cpu:...") stay together: a group. A function alone is a
 * group too. ord[]: the groups; in[g]: its members, first[g]..; cold[g]: the
 * size of those that are not used, at the end of it */
static int grp[MAXC], ng, gs[MAXC], gn[MAXC], mem[MAXC]; static unsigned gpad[MAXC], cold[MAXC]; static long gheat[MAXC];
static void lay(void) { unsigned a = 0; int i, j; for (i = 0; i < ng; i++) { int g = ord[i]; a += gpad[g]; for (j = gs[g]; j < gs[g] + gn[g]; j++) { int k = mem[j]; a += pad[k]; pos[k] = a; a += sz[k]; } a += cold[g]; } }
static long one[32];
static long cost(int full, long best)
{
	static unsigned C[128][4]; static unsigned char r[128]; long m = 0, i; int t; (void)full;
	for (t = 0; t < nt; t++) { long m0 = m; memset(C, 255, sizeof C); for (i = tb[t]; i < te[t]; i++) { unsigned l = pos[T[i].c] + T[i].o, s = l & 127, *w = C[s]; if (w[0] == l || w[1] == l || w[2] == l || w[3] == l) continue; w[r[s]] = l; r[s] = (r[s] + 1) & 3; m++; } one[t] = m - m0; if (m > best) return m; }
	return m;
}
int main(int c, char **v)
{
	FILE *f = fopen(v[1], "r"); int i, k, hot; long best, it = 0, acc = 0; time_t t0 = time(0); double temp; int secs = atoi(v[2]); srand(atoi(v[3])); fr = atoi(v[4]);
	while (fscanf(f, "%63s %x %x", nm[nc], &ad[nc], &sz[nc]) == 3) { sz[nc] = (sz[nc] + 15) >> 4; nc++; } fclose(f);
	T = malloc(80000000); 
	for (i = 5; i < c; i++) { unsigned a; long lines = 0; f = fopen(v[i], "rb"); tb[nt] = n; while (fread(&a, 4, 1, f) == 1) { int lo = 0, hi = nc - 1; while (lo < hi) { int q = (lo + hi + 1) / 2; if (ad[q] <= a) lo = q; else hi = q - 1; } if (a < ad[lo] || a >= ad[lo] + (sz[lo] << 4)) continue; T[n].c = lo; T[n].o = (a - ad[lo]) >> 4; heat[lo]++; n++; if (++lines >= 200000L * fr) break; } te[nt++] = n; fclose(f); }
	for (i = 0; i < nc; i++) pos[i] = ad[i] >> 4;
	best = cost(1, 1L << 60); fprintf(stderr, "%d functions, %ld lines; now:", nc, n); for (i = 0; i < nt; i++) fprintf(stderr, " %ld", one[i] / fr); fprintf(stderr, " = %ld\n", best / fr);
	{	static char gname[MAXC][64]; int m = 0;
		for (i = 0; i < nc; i++) { char b[64], *q; strcpy(b, nm[i]); if ((q = strchr(b, ':'))) *q = 0; for (k = 0; k < ng && strcmp(gname[k], b); k++); if (k == ng) strcpy(gname[ng++], b); grp[i] = k; gheat[k] += heat[i]; }
		for (k = 0; k < ng; k++) { int x, y; gs[k] = m; for (i = 0; i < nc; i++) if (grp[i] == k) { if (heat[i]) mem[m++] = i; else cold[k] += sz[i]; } gn[k] = m - gs[k]; for (x = gs[k]; x < m; x++) for (y = x; y > gs[k] && heat[mem[y]] > heat[mem[y - 1]]; y--) { int z = mem[y]; mem[y] = mem[y - 1]; mem[y - 1] = z; } ord[k] = k; }
		for (i = 1; i < ng; i++) for (k = i; k && gheat[ord[k]] > gheat[ord[k - 1]]; k--) { int x = ord[k]; ord[k] = ord[k - 1]; ord[k - 1] = x; }
		for (hot = 0; hot < ng && gheat[ord[hot]] > 0; hot++);
		lay(); best = cost(1, 1L << 60); fprintf(stderr, "%d groups, %d used; by use: %ld\n", ng, hot, best / fr);
		if (secs) {
			struct st { int ord[MAXC], mem[MAXC]; unsigned pad[MAXC], gpad[MAXC]; }; static struct st bs, so; long cur = best, bb = best;
#define SAVE(q) (memcpy(q.ord, ord, sizeof ord), memcpy(q.mem, mem, sizeof mem), memcpy(q.pad, pad, sizeof pad), memcpy(q.gpad, gpad, sizeof gpad))
#define LOAD(q) (memcpy(ord, q.ord, sizeof ord), memcpy(mem, q.mem, sizeof mem), memcpy(pad, q.pad, sizeof pad), memcpy(gpad, q.gpad, sizeof gpad))
			SAVE(bs);
			while (time(0) - t0 < secs) {
				long q; double x = (double)(time(0) - t0) / secs; int w = rand() % 10; temp = cur * 0.0025 * (1 - x) * (1 - x) + 1; SAVE(so);
				if (rand() & 1) { int a = rand() % hot, b = rand() % hot, z = ord[a]; if (w < 2) { ord[a] = ord[b]; ord[b] = z; } else if (w < 6) { if (a < b) memmove(ord + a, ord + a + 1, (b - a) * sizeof *ord); else memmove(ord + b + 1, ord + b, (a - b) * sizeof *ord); ord[b] = z; } else gpad[z] = w < 8 ? rand() % 128 : 0; }
				else { int g; do g = ord[rand() % hot]; while (gn[g] < 2); { int *M = mem + gs[g], a = rand() % gn[g], b = rand() % gn[g], z = M[a]; if (w < 3) { M[a] = M[b]; M[b] = z; } else if (w < 8) { if (a < b) memmove(M + a, M + a + 1, (b - a) * sizeof *M); else memmove(M + b + 1, M + b, (a - b) * sizeof *M); M[b] = z; } else pad[z] = w == 8 ? rand() % 32 : 0; } }
				lay(); q = cost(0, cur + (long)(temp * 7)); it++;
				if (q <= cur || (cur + temp * 7 > q && rand() < RAND_MAX * __builtin_exp(-(q - cur) / temp))) { cur = q; acc++; if (q < bb) { bb = q; SAVE(bs); } } else LOAD(so);
			}
			LOAD(bs); lay(); best = cost(1, 1L << 60); fprintf(stderr, "%ld tries, %ld taken:", it, acc); for (i = 0; i < nt; i++) fprintf(stderr, " %ld", one[i] / fr); fprintf(stderr, " = %ld\n", best / fr);
			for (i = 0; i < hot; i++) { int g = ord[i], j; if (gpad[g]) printf("+%d\n", gpad[g] * 16); for (j = gs[g]; j < gs[g] + gn[g]; j++) { if (pad[mem[j]]) printf("+%d\n", pad[mem[j]] * 16); puts(nm[mem[j]]); } }
		}
	}
	return 0;
}
