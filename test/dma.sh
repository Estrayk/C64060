# dma.sh n...: runs the records of irqdma and compares them with the ones of a real C64
for n in "$@"; do k=irq; f=record$n; case $n in n*) k=nmi; n=${n#n}; f=nmirecord$n;; esac
 (DUMP=/tmp/c64/d$k$n qemu-m68k -cpu m68040 ${RUN:-/tmp/c64/run} ../rom 700000000 - ../tests/interrupts/irqdma/$f.prg > /dev/null; python3 dma.py $k$n) & [ $(jobs -r | wc -l) -ge 2 ] && wait -n; done; wait
