#!/bin/sh
# pf.sh game [skip] [n] - profile with a 68060 cache model
B=${RUN:-/tmp/c64/run}; m68k-linux-gnu-nm -n $B | grep -v ' [a-zA-Z0-9]*[@\\]' | sed 's/ _bench_frame$/ _lynx_frame/' | grep ' [tTwW] ' | grep -v '[tT] op_' > /tmp/sym64.txt
BATCH=1 SYM=/tmp/sym64.txt SKIP=${2:-900} LIM=${3:-60} /home/claude/lynx/ext/qemusrc/build/qemu-m68k -cpu m68040 -plugin /home/claude/lynx/prof.so $B /tmp/r64 bench "$1" $((${2:-900}+${3:-60}))
