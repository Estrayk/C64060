# trace.sh game frame: what it writes to the VIC in that frame (raster.cycle register=new (old))
rm -rf /tmp/cnt; mkdir -p /tmp/cnt; cp -r /home/claude/c64/src /home/claude/c64/test /tmp/cnt; cd /tmp/cnt; python3 - <<'P'
p='src/vic.c'; s=open(p).read()
s=s.replace("static void logwrite(int r, int v, u32 t)\n{","#include <stdio.h>\nint TR;\nstatic void logwrite(int r, int v, u32 t)\n{",1)
i=s.index("void vic_write(int r, int v, u32 t)\n{"); j=s.index("r &= 63;",i)+8
s=s[:j]+" if (TR) { vic_sync(t + 1); printf(\"%d.%d r%02x=%02x (%02x) dma %02x\\n\", V.raster + (V.cyc == 1), (int)(t - V.t0) + 1, r, v, V.r[r], V.dma); }"+s[j:]
open(p,'w').write(s)
p='test/run.c'; r=open(p).read()
r=r.replace(" else bench_frame(); if (i >= a) fwrite("," else { extern int TR; TR = i == n - 1; bench_frame(); } if (i >= a) fwrite(",1)
open(p,'w').write(r)
P
O=/tmp/cnto sh test/mk.sh 2>&1 | grep " error"; qemu-m68k -cpu m68040 /tmp/cnto/run /tmp/r64 film "$1" $2 $(($2+1)) /dev/null ${3:-0}
