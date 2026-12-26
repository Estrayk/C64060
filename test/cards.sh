#!/bin/bash
# cards.sh files... - the SID cards, without them. The files: SIDDUMP=file run sid ...
cd "$(dirname "$0")"; O=${O:-/tmp/c64}; N=${NDK:-/home/claude/amiga/m68k-amigaos/ndk-include}
rm -f $O/cards; m68k-linux-gnu-gcc -m68060 -static -O2 -fomit-frame-pointer -Wall -Wno-pointer-sign -Wno-misleading-indentation -Wno-attributes -fno-strict-aliasing -Ishim -idirafter $N -o $O/cards cards_test.c ../amiga/cards.c ../amiga/sound.c -Wl,-z,execstack 2>&1 | grep -v "warning: \|NOTE" ; [ -x $O/cards ] && qemu-m68k -cpu m68040 $O/cards "$@"
