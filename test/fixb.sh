# fixb.sh file.asm: short branches that do not reach become long ones
f=$1; shift; while :; do o=$(vasmm68k_mot -maxerrors=0 -m68060 -I../src -Felf -quiet "$@" -o /tmp/fixb.o $f 2>&1 | grep "2029 in line" | sed 's/.*line \([0-9]*\) of.*/\1/'); [ -z "$o" ] && break; for l in $o; do sed -i "${l}s/\.[bs]\t/.w\t/" $f; done; done
