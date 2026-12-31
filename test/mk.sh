#!/bin/sh
# builds test/run for qemu-m68k
cd "$(dirname "$0")"; O=${O:-/tmp/c64}; mkdir -p $O; CC="m68k-linux-gnu-gcc -m68060 -O2 -Wall -Wno-misleading-indentation -fno-strict-aliasing -fleading-underscore"
vasmm68k_mot -I../src -m68060 -Felf -quiet -DCPU_CMOS=0 -DMEM_MODE=3 -DIDLE_SKIP=1 -DUNSTABLE='$ee' -o $O/cpu.o ../src/cpu6502_060.asm || exit 1
for k in 1 2; do n=$(echo xcf | cut -c$((k+1))); sed "s/_cpu6502_/_cpu${n}_/g" ../src/cpu6502_060.asm > $O/cpu$n.asm; vasmm68k_mot -m68060 -Felf -quiet -DCART=$k -DCPU_CMOS=0 -DMEM_MODE=3 -DIDLE_SKIP=1 -DUNSTABLE='$ee' -o $O/cpu$n.o $O/cpu$n.asm || exit 1; done
sed 's/_cpu6502_/_cpud_/g' ../src/cpu6502_060.asm > $O/cpud.asm; vasmm68k_mot -m68060 -Felf -quiet -DCPU_CMOS=0 -DMEM_MODE=4 -DIDLE_SKIP=1 -DUNSTABLE='$ee' -o $O/cpud.o $O/cpud.asm || exit 1
for f in vicline vicspr sched video vicfast vlut sidwave; do vasmm68k_mot -I../src -m68060 -Felf -quiet -o $O/$f.o ../src/$f.asm || exit 1; done
for f in ../src/*.c run.c; do $CC -c $f -o $O/$(basename $f .c).o || exit 1; done
m68k-linux-gnu-ld -r -o $O/all.o $O/cpu.o $O/cpuc.o $O/cpuf.o $O/c64.o $O/cart.o $O/disk.o $O/drive.o $O/cpud.o $O/cia.o $O/vic.o $O/vicline.o $O/vicspr.o $O/sched.o $O/video.o $O/vicfast.o $O/vlut.o $O/sid.o $O/reu.o $O/state.o $O/sidwave.o $O/run.o 2>/dev/null || exit 1
m68k-linux-gnu-nm $O/all.o | awk '$1=="U"&&$2~/^_/{print $2" "substr($2,2)}' >$O/ren; echo "_main main" >>$O/ren
m68k-linux-gnu-objcopy --redefine-syms=$O/ren $O/all.o; m68k-linux-gnu-gcc -m68060 -static -Wl,-z,execstack $O/all.o -o $O/run 2>&1 | grep -v "warning\|NOTE"
