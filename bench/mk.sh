#!/bin/sh
# needs ca65 and ld65 (CC65: where they are)
cd "$(dirname "$0")"; B=${CC65:-/home/claude/lynx/cc65/bin}; $B/ca65 bench.s -o /tmp/bench.o && $B/ld65 -C bench.cfg /tmp/bench.o -o c64bench.prg && ls -l c64bench.prg
