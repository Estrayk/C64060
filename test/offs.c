/* offs.c - writes offs.i, the offsets of struct c64 for the assembler (offs.sh) */
#include <stddef.h>
#include "../src/c64.h"
#define O(n, f) asm("->" #n " equ %c0" :: "i"(offsetof(struct c64, f)));
void f(void) {
O(CPU_PC, cpu.pc) O(CPU_P, cpu.p) O(CPU_CYC, cpu.cycles) O(CPU_IRQ, cpu.irq) O(CPU_NMI, cpu.nmi) O(CPU_HALT, cpu.halt) O(CPU_NOINT, cpu.noint) O(CPU_BRTK, cpu.brtk) O(CPU_PCMAP, cpu.pcmap)
O(RAM, ram) O(CORE, core) O(CLK, clk) O(ENDC, end) O(ST, st) O(NST, nst) O(BS, bs) O(BLOK, blok) O(EVOK, evok) O(EV, ev) O(SINGLE, single) O(BL, bl) O(NBL, nbl) O(STMASK, st_mask) O(STLEFT, st_left) O(WMASK, wmask) O(SPRBUS, sprbus)
O(STEPPING, stepping) O(STFROM, st_from) O(EXITCODE, exitcode) O(NMIOLD, nmi_old) O(RESTORE, restore)
O(VR, v.r) O(VT, v.t) O(VRASTER, v.raster) O(VCYC, v.cyc) O(VDEN, v.den) O(VEXACT, v.exact) O(VBORDER, v.vborder) O(VDMA, v.dma) O(VDISP, v.disp) O(VEXPF, v.expf) O(VBAFROM, v.bafrom) O(VYSEL, v.ysel) O(VENDS, v.ends) O(WREADS, wreads)
O(VNLOG, v.nlog) O(VDONE, v.done) O(VALWAYS, v.always) O(VMBORDER, v.mborder) O(VKIND, v.kind) O(VVCBASE, v.vcbase) O(VVC, v.vc) O(VRC, v.rc) O(VBAD, v.bad) O(VDISPLAY, v.display) O(VLATCH, v.latch) O(VIDLE, v.idle) O(VMOK, v.mok) O(VCBUF, v.cbuf) O(VKBUF, v.kbuf) O(VMC, v.mc) O(VMCBASE, v.mcbase) O(VSDAT, v.sdat) O(VLR, v.lr) O(VLBANK, v.lbank) O(VSHOW, v.show) O(VDIRTY, v.dirty) O(VFONTBASE, v.fontbase) O(VBMPBASE, v.bmpbase) O(VSPRBASE, v.sprbase) O(VLBUF, v.lbuf) O(VFG, v.fg) O(VSPM, v.spm) O(VVLP, v.vl) O(VBORD, v.bord) O(VXS, v.xs) O(VWIDE, v.wide) O(VDESC, v.desc) O(VSPROK, v.sprok) O(VSPRSET, v.sprset) O(VSPRLO, v.sprlo) O(VSPRHI, v.sprhi) O(VSPRVIS, v.sprvis) O(VSPRVIS2, v.sprvis2) O(VSPRWIDE, v.sprwide) O(VSPRMC, v.sprmc) O(VXMC, v.xmc) O(VXHI, v.xhi) O(VSHADOW, v.shadow) O(VCHANGED, v.changed) O(VTOP, v.top) O(VHEIGHT, v.height) O(VSOLID, v.solid) O(VYLIN, v.ylin) O(VT0, v.t0) O(VLOG20, v.log20) O(VKEYBAD, v.keybad) O(VSEEN, v.seen) O(VROWSIG, v.rowsig) O(VREGKEY, v.regkey) O(VLINESIG, v.linesig) O(VLUTMODE, v.lutmode) O(VFLATCH, v.flatch) O(VFMODE, v.fmode) O(VLV, v.lv) O(VHOT, v.hot) O(VHARD, v.hard) O(VWL, v.wl) O(VLOG, v.log) O(VVCMAX, v.vcmax) O(VIDLEPTR, v.idleptr) O(VIDLEVAL, v.idleval) O(VIDLE8, v.idle8) O(VIDLE320, v.idle320) O(VZERO, v.zero) O(VRASTERHIT, v.rasterhit)
O(BE, be) O(VN16, vn16) O(VSIDE, vside) O(VMB, vmb) O(VLATE, vlate) O(VPRE, vpre) O(VN17, vn17) O(VM17, vm17) O(VV17, vv17) O(SUMBAD, sumbad) O(VOP, vop) O(COLLW, collw) O(NTSC, ntsc) O(LCYC, lcyc) O(LINES, lines)
O(COLRAM, colram) O(CHR, chr)
}
