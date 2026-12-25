/* offs.c - writes offs.i, the offsets of struct c64 for the assembler (offs.sh) */
#include <stddef.h>
#include "../src/c64.h"
#define O(n, f) asm("->" #n " equ %c0" :: "i"(offsetof(struct c64, f)));
void f(void) {
O(CPU_PC, cpu.pc) O(CPU_P, cpu.p) O(CPU_CYC, cpu.cycles) O(CPU_IRQ, cpu.irq) O(CPU_NMI, cpu.nmi) O(CPU_HALT, cpu.halt) O(CPU_NOINT, cpu.noint) O(CPU_BRTK, cpu.brtk) O(CPU_PCMAP, cpu.pcmap)
O(RAM, ram) O(CORE, core) O(CLK, clk) O(ENDC, end) O(ST, st) O(NST, nst) O(BS, bs) O(BLOK, blok) O(EVOK, evok) O(EV, ev) O(SINGLE, single) O(BL, bl) O(NBL, nbl) O(STMASK, st_mask) O(STLEFT, st_left) O(WMASK, wmask) O(SPRBUS, sprbus)
O(STEPPING, stepping) O(STFROM, st_from) O(EXITCODE, exitcode) O(NMIOLD, nmi_old) O(RESTORE, restore)
O(VR, v.r) O(VT, v.t) O(VRASTER, v.raster) O(VCYC, v.cyc) O(VDEN, v.den) O(VEXACT, v.exact) O(VBORDER, v.vborder) O(VDMA, v.dma) O(VDISP, v.disp) O(VEXPF, v.expf) O(VBAFROM, v.bafrom) O(VYSEL, v.ysel) O(VENDS, v.ends) O(WREADS, wreads)
}
