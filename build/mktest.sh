#!/bin/sh
# mktest.sh out [order] - test/run made as the program for the Amiga
O=$1; H=$(dirname "$0"); python3 "$H/layout.py" elf $O $2 || exit 1
m68k-linux-gnu-gcc -m68060 -O2 -w -fno-strict-aliasing -fleading-underscore -c "$H/../test/run.c" -o $O/run.o || exit 1
m68k-linux-gnu-ld -r -o $O/all.o $(cat $O/objs) $O/run.o 2>/dev/null || exit 1
m68k-linux-gnu-nm $O/all.o | awk '$1=="U"&&$2~/^_/{print $2" "substr($2,2)}' >$O/ren; echo "_main main" >>$O/ren
m68k-linux-gnu-objcopy --redefine-syms=$O/ren $O/all.o; m68k-linux-gnu-gcc -m68060 -static -Wl,-z,execstack $O/all.o -o $O/run 2>&1 | grep -v "warning\|NOTE"; ls -l $O/run
