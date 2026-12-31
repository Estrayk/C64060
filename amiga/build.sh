#!/bin/bash
# build.sh - needs m68k-amigaos-gcc (TOOLCHAIN) and vasmm68k_mot
cd "$(dirname "$0")"; export TOOLCHAIN=${TOOLCHAIN:-/home/claude/amiga/bin}; T=$TOOLCHAIN; O=${O:-/tmp/c64ami}; L=$O/l; mkdir -p $L
CC="$T/m68k-amigaos-gcc -m68060 -msoft-float -mcrt=nix20 -O2 -fno-strict-aliasing -fomit-frame-pointer -Wall -Wno-pointer-sign -Wno-misleading-indentation ${PROF:+-DPROF=$PROF} $DEFS"
python3 ../build/layout.py amiga $L || exit 1
vasmm68k_mot -m68060 -Fhunk -quiet -o $L/sidwave.o ../src/sidwave.asm && $T/m68k-amigaos-objcopy --rename-section code=.text --rename-section CODE=.text $L/sidwave.o || exit 1
# twice: the table of addresses is made from the program itself
$T/m68k-amigaos-gcc -m68060 -c -x assembler -o $L/table.o - <<< $'\t.data\n\t.globl _hot_table\n_hot_table:\t.skip 16384'
for i in 1 2; do
$CC -o $O/C64060.sym main.c sound.c cards.c window.c ui.c games.c soft.c ahi.c ../src/sid.c ../src/reu.c ../src/state.c align.c ${PROF:+prof.c} $L/sidwave.o $(cat $L/objs) $L/table.o -Wl,-Map,$O/map || exit 1
$T/m68k-amigaos-nm $O/C64060.sym > $O/nm
[ $i = 1 ] && { python3 ../build/align.py $O/C64060.sym $O/nm $L/table.s $(awk '$1==".data"&&$2~/^0x/{print $2;exit}' $O/map) || exit 1; echo -e "\t.balign 4\n\t.org _hot_table+16384" >> $L/table.s; $T/m68k-amigaos-as -m68060 -o $L/table.o $L/table.s || exit 1; }
done
$CC -s -o $O/C64060 main.c sound.c cards.c window.c ui.c games.c soft.c ahi.c ../src/sid.c ../src/reu.c ../src/state.c align.c ${PROF:+prof.c} $L/sidwave.o $(cat $L/objs) $L/table.o || exit 1
ls -l $O/C64060
