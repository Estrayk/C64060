/* reads the video registers of the Radeon: BoardInfo of P96 starts with RegisterBase, MemoryBase, MemoryIOBase, MemorySize, BoardName */
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
static int ram(ULONG a) { return a > 0x1000 && !(a & 1) && TypeOfMem((APTR)a); }
static ULONG *bi;
static int isboard(ULONG a)
{
	ULONG *p = (ULONG *)a; char *n; int i;
	if (!ram(a) || !ram(a + 64)) return 0;
	if (p[3] < 0x100000 || p[3] > 0x20000000) return 0;
	if (!p[1] || !p[2] || ram(p[1])) return 0;
	n = (char *)p[4]; if (!ram(p[4] & ~1)) return 0;
	for (i = 0; i < 20 && n[i]; i++) if (n[i] < 32 || n[i] > 126) return 0;
	return i > 2;
}
static ULONG rd(ULONG r) { ULONG v = *(volatile ULONG *)((UBYTE *)bi[2] + r); return v; }
int main(int c, char **v)
{
	static const struct { UWORD r; const char *n; } t[] = { {0x50,"CRTC_GEN_CNTL"},{0x54,"CRTC_EXT_CNTL"},{0x58,"DAC_CNTL"},{0x5c,"CRTC_STATUS"},{0x7c,"DAC_CNTL2"},{0xe0,"CONFIG_CNTL"},{0xe4,"CONFIG_XSTRAP"},{0xf8,"CONFIG_MEMSIZE"},
		{0x140,"MEM_CNTL"},{0x200,"H_TOTAL_DISP"},{0x204,"H_SYNC"},{0x208,"V_TOTAL_DISP"},{0x20c,"V_SYNC"},{0x210,"VLINE_CRNT"},{0x224,"CRTC_OFFSET"},{0x228,"OFFSET_CNTL"},{0x22c,"CRTC_PITCH"},{0x23c,"DISP_BASE"},{0x260,"CUR_OFFSET"},{0x264,"CUR_POSN"},{0x268,"CUR_OFF"},
		{0x284,"FP_GEN_CNTL"},{0x288,"FP2_GEN_CNTL"},{0x2d0,"LVDS_GEN"},{0x2a4,"TMDS_CNTL"},{0x2a8,"TMDS_PLL"},{0x2ac,"TMDS_TRANS"},{0x300,"CRTC2_H"},{0x308,"CRTC2_V"},{0x33c,"DISP2_BASE"},{0x3f8,"CRTC2_GEN"},{0x3fc,"CRTC2_STATUS"},
		{0xd00,"DISP_MISC"},{0xd04,"DAC_MACRO"},{0xd08,"DISP_PWR_MAN"},{0xd0c,"DISP_TEST"},{0xd10,"DISP_MERGE"},{0xd64,"DISP_OUTPUT"},{0xe40,"RBBM_STATUS"} };
	struct Library *l; int i; FILE *f = stdout;
	for (l = (struct Library *)SysBase->LibList.lh_Head; l->lib_Node.ln_Succ && !bi; l = (struct Library *)l->lib_Node.ln_Succ) {
		if (!strstr(l->lib_Node.ln_Name, "rtg.library") && !strstr(l->lib_Node.ln_Name, "adeon")) continue;
		for (i = 34; i < l->lib_PosSize && !bi; i += 2) { ULONG a = *(ULONG *)((UBYTE *)l + i); if (isboard(a)) bi = (ULONG *)a; else if (ram(a) && ram(*(ULONG *)a) && isboard(*(ULONG *)a)) bi = *(ULONG **)a; }
		printf("%s %08lx pos %d\n", l->lib_Node.ln_Name, (ULONG)l, l->lib_PosSize);
	}
	if (!bi) { puts("no board"); return 5; }
	printf("board %08lx regs %08lx mem %08lx io %08lx size %08lx %s\n", (ULONG)bi, bi[0], bi[1], bi[2], bi[3], (char *)bi[4]);
	if (c < 2) return 0;
	for (i = 0; i < sizeof t / sizeof t[0]; i++) printf("%-14s %04x %08lx\n", t[i].n, t[i].r, rd(t[i].r));
	return 0;
}
