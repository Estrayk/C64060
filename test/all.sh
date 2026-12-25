#!/bin/bash
# all.sh filter...: runs the tests on both processors; the result in /tmp/c64/res.txt
cd /home/claude/c64/test; python3 list.py "$@" > /tmp/c64/list.txt; wc -l < /tmp/c64/list.txt
for k in 0 1; do awk "NR%2==$k" /tmp/c64/list.txt | qemu-m68k -cpu m68040 ${RUN:-/tmp/c64/run} ../rom > /tmp/c64/res$k.txt & done; wait
cat /tmp/c64/res[01].txt | sed 's#/home/claude/c64/tests/##' | sort -k2 > /tmp/c64/res.txt; cut -d' ' -f1 /tmp/c64/res.txt | sort | uniq -c
