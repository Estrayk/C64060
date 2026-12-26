#!/bin/bash
# demo.sh from to disk [second disk]... - the fast way against one cycle after another
cd "$(dirname "$0")"; F=$1 T=$2; shift 2; R=${RUN:-/tmp/c64/run}; D=$1; shift
(FILM=/tmp/fa FROM=$F BATCH=1 qemu-m68k -cpu m68040 $R ../rom demo "$D" $T /tmp/dm/a "$@" > /tmp/fa.log & ALWAYS=1 FILM=/tmp/fb FROM=$F BATCH=1 qemu-m68k -cpu m68040 $R ../rom demo "$D" $T /tmp/dm/b "$@" > /tmp/fb.log; wait)
python3 film.py /tmp/fa /tmp/fb | sed -n '1,6p;$p'; diff <(awk '{print $1,$10,$13}' /tmp/fa.log) <(awk '{print $1,$10,$13}' /tmp/fb.log) > /dev/null && echo "the program does the same"; rm -f /tmp/fa /tmp/fb
