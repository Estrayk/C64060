#!/bin/bash
# disks.sh <list - the disks that the emulator takes as one game
cd "$(dirname "$0")"; O=/tmp/c64disks; mkdir -p $O
python3 -I - ../amiga/games.c >$O/shape.inc <<'EOF'
import sys
s=open(sys.argv[1],encoding='latin-1').read()
print(s[s.index("static int low(int c)"):s.index("static int by_name")]); print(s[s.index("static int digit(int c)"):s.index("int games_next(")])
EOF
gcc -w -I$O -o $O/disks disks.c && $O/disks
