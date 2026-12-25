# offs.sh - makes offs.i when struct c64 changes
cd "$(dirname "$0")"; ${CC:-m68k-linux-gnu-gcc -m68060 -O1} -S -o - offs.c | sed -n 's/^[ \t]*->\([A-Z0-9_]*\) equ \([0-9]*\)/\1	equ	\2/p' > ../src/offs.i
