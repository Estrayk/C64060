/* disks.c - which disks go together, by their names: a list from stdin, one path in
 * each line. It includes the same code as the emulator (made by disks.sh) */
#include <stdio.h>
#include <string.h>
#include "shape.inc"
int main(void)
{
	static char n[4000][300], s[4000][300]; int c = 0, i, j; static char done[4000];
	while (c < 4000 && fgets(n[c], 300, stdin)) { char *f; int d; n[c][strcspn(n[c], "\r\n")] = 0; f = strrchr(n[c], '/'); d = f ? f + 1 - n[c] : 0; memcpy(s[c], n[c], d); shape(n[c] + d, s[c] + d); c++; }
	for (i = 0; i < c; i++) if (!done[i]) {
		int k = 0; for (j = i; j < c; j++) if (!strcmp(s[i], s[j])) k++;
		if (k < 2) continue;
		for (j = i; j < c; j++) if (!strcmp(s[i], s[j])) { char *f = strrchr(n[j], '/'); done[j] = 1; printf("%s | ", f ? f + 1 : n[j]); }
		printf("\n");
	}
	return 0;
}
