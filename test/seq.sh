#!/bin/bash
# seq.sh frames files... - each game has to do the same after others as alone
cd "$(dirname "$0")"; R=${RUN:-/tmp/c64/run}; n=$1; shift
qemu-m68k -cpu m68040 $R ../rom seq $n "$@" > /tmp/seq.all
printf '%s\0' "$@" | xargs -0 -P2 -I{} sh -c 'qemu-m68k -cpu m68040 '$R' ../rom seq '$n' "$1" > "/tmp/seq.$(basename "$1" | tr -c "A-Za-z0-9" _)"' _ {}
k=0; bad=0; for f in "$@"; do k=$((k+1)); a=$(sed -n ${k}p /tmp/seq.all); b=$(cat "/tmp/seq.$(basename "$f" | tr -c "A-Za-z0-9" _)"); [ "$a" = "$b" ] || { echo "after others: $a"; echo "alone:        $b"; bad=$((bad+1)); }; done; echo "$k games, $bad different"
