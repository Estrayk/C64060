# games.sh dir: runs all the .prg of a drawer; pictures in /tmp/c64/g
G=${G:-/tmp/c64/g}; rm -rf $G; mkdir -p $G/0 $G/1; ls -d "$1"/*.${EXT:-[pP][rR][gG]} | sort > /tmp/c64/games.txt
for k in 0 1; do awk "NR%2==$k" /tmp/c64/games.txt > /tmp/c64/games$k.txt; qemu-m68k -cpu m68040 ${RUN:-/tmp/c64/run} ../rom games $G/$k < /tmp/c64/games$k.txt > $G/$k.log 2>&1 & done; wait; cat $G/?.log
