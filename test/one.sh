# one.sh test...: what they print
for t in "$@"; do echo "== $t"; qemu-m68k -cpu m68040 /tmp/c64/run ../rom ${N:-8000000} /tmp/c64/x.ppm ../tests/$t.prg 2>&1 | tail -${L:-9} | grep -v "^READY\|^RUN\|BASIC"; done
