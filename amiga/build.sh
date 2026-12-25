#!/bin/bash
# build.sh - needs m68k-amigaos-gcc (TOOLCHAIN) and vasmm68k_mot
cd "$(dirname "$0")"; T=${TOOLCHAIN:-/home/claude/amiga/bin}; O=${O:-/tmp/c64ami}; mkdir -p $O
CC="$T/m68k-amigaos-gcc -m68060 -msoft-float -mcrt=nix20 -O2 -fno-strict-aliasing -fomit-frame-pointer -Wall -Wno-pointer-sign -Wno-misleading-indentation"
V="vasmm68k_mot -I../src -m68060 -Fhunk -quiet"
(cd ../src && python3 vicline.py)
$V -DCPU_CMOS=0 -DMEM_MODE=3 -DIDLE_SKIP=1 '-DUNSTABLE=$ee' -o $O/cpu.o ../src/cpu6502_060.asm || exit 1
for k in 1 2; do n=$(echo xcf | cut -c$((k+1))); sed "s/_cpu6502_/_cpu${n}_/g" ../src/cpu6502_060.asm > $O/cpu$n.asm
$V -DCART=$k -DCPU_CMOS=0 -DMEM_MODE=3 -DIDLE_SKIP=1 '-DUNSTABLE=$ee' -o $O/cpu$n.o $O/cpu$n.asm || exit 1; done
sed 's/_cpu6502_/_cpud_/g' ../src/cpu6502_060.asm > $O/cpud.asm
$V -DCPU_CMOS=0 -DMEM_MODE=4 -DIDLE_SKIP=1 '-DUNSTABLE=$ee' -o $O/cpud.o $O/cpud.asm || exit 1
for f in vicline vicspr video sched vicfast vlut; do $V -o $O/$f.o ../src/$f.asm || exit 1; done
$CC -s -o $O/C64060 main.c sound.c ../src/c64.c ../src/cia.c ../src/vic.c ../src/cart.c ../src/disk.c ../src/drive.c $O/cpu.o $O/cpuc.o $O/cpuf.o $O/cpud.o $O/vicline.o $O/vicspr.o $O/video.o $O/sched.o $O/vicfast.o $O/vlut.o || exit 1
ls -l $O/C64060
