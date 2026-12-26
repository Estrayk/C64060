#!/bin/bash
# chain.sh seed most disks... - many disks one after another, each one cut anywhere, against each one alone
cd "$(dirname "$0")"; R=${RUN:-/tmp/c64/run}; O=${O:-/tmp/chain}; mkdir -p $O/one; s=$1; m=$2; shift 2
export R O s m; one() { f="$O/one/$s.$m.$(basename "$1")"; [ -s "$f" ] || qemu-m68k -cpu m68040 $R ../rom chain $s $m "$1" > "$f"; }; export -f one
printf '%s\0' "$@" | xargs -0 -P2 -I{} bash -c 'one "$1"' _ {}
qemu-m68k -cpu m68040 $R ../rom chain $s $m "$@" > $O/all.$s
k=0; bad=0; for f in "$@"; do k=$((k+1)); a=$(sed -n ${k}p $O/all.$s); b=$(cat "$O/one/$s.$m.$(basename "$f")"); [ "$a" = "$b" ] || { echo "after: $a" | cut -c1-400; echo "alone: $b" | cut -c1-400; bad=$((bad+1)); }; done; echo "$k disks, $bad different"
