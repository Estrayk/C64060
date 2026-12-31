# C64060

A Commodore 64 emulator for the Amiga, written for the 68060.

* The 6510, the frequent parts of the VIC-II, the drawing, the waveforms of the
  SID and the conversions for the screen are 68060 assembler; the rest is C.
* No MMU, no FPU. Everything goes through the system: Intuition, P96,
  audio.device, timer.device, lowlevel.library.
* Graphics cards (P96) and AGA. Only what changed is sent to the screen.
* Or a window on the Workbench, of any depth; resizable if the card scales it (P96
  PIP). It is slower: with a 68060 at 100 MHz, use the full screen, AGA or RTG.
* PAL and NTSC C64, 50 or 60 frames per second on any machine. The VIC-II works a line at a time
  and goes to single cycles only when a program needs it: badlines, sprites,
  opened borders, FLI and raster effects.
* `.prg`, `.d64`, `.d81` and `.crt` files.
* Disks load at once through the KERNAL. When a game brings its own loader, a
  complete 1541 takes over: its 6502, both VIAs, the head and the GCR, cycle by
  cycle. `Full 1541` uses it from the beginning.
* Cartridges: normal (8K, 16K, Ultimax), Ocean, Magic Desk, Dinamic, C64 Game
  System, Zaxxon, RGCD, EasyFlash, GMod2 and GMod3. The last three can also be written.
* Sound: the SID core of the Trinity cards, 6581 or 8580; or a SID made by the
  68060, through Paula (14 bits) or AHI (16 bits). The one by software has no
  filters and no ring modulation. Digitised voices are played too.
* Saved states (`src/state.c`), and the BASIC without any game.
* Memory expansion (REU) of 16 MB, also with `.reu` files.
* Experimental: AmigaSID, USBSID-Pico and SIDBlaster-USB cards. Nobody has heard them
  yet: they were only tried with `test/cards.sh`, a simulation of the cards.

## Needs

68060 at 100 MHz, AmigaOS 3.1 or better, AGA or a P96 graphics card, and the ROMs of the C64
next to the program:

    basic.901226-01.bin
    kernal.901227-03.bin
    characters.901225-01.bin
    1541-c000.325302-01.bin     only for the complete 1541
    1541-e000.901229-05.bin     the same

Neither the ROMs nor any game is included.

## Use

Start it and choose a drawer: the window lists the games in it and in the drawers
inside. Double click one, or choose it and press Return or Play. The cursor keys
move through the list (Shift: a page, Ctrl: to the end). Save keeps the options,
the drawer and the game in `C64060.prefs`. From the Shell:

    C64060 [FILE] [AGA|RTG|WINDOW|OVERLAY] [SCALE 1-4] [JOY1|TWOJOYS] [TRUEDRIVE] [NOSOUND|PAULA|AHI|AMIGASID|USBSID|SIDBLASTER] [REU] [SIDLOG file]
           [SID8580] [VOLUME 0-15] [PALETTE name] [PAL|NTSC] [BUTTONUP] [BASIC] [STATE file] [FRAMES n] [FAST]

The joystick or pad goes in port 2 of the Amiga; the keypad does the same (8, 2, 4,
6, and 0 or Enter to fire). While playing:

    F9                      joystick in port 1 or 2 of the C64
    F10                     back to the window
    Esc                     RUN/STOP
    Help                    RESTORE
    Ctrl or Tab             CTRL
    Alt                     the Commodore key
    Del                     CLR/HOME
    left Amiga              the next disk of the game
    left Amiga + S, L       saves, loads the state (`States`, next to the program)
    keypad *                another disk, to choose
    keypad (                CPU load, frames per second and light of the drive
    keypad )                without the limit of speed

The disks and cartridges of the user are only read: what a game writes goes to a
copy in the drawer `Saves`, next to the program, and that copy is used from then
on.

## Not there yet

* Some disks need more than a 68060 at 93 MHz while they load with a picture that
  moves: some games run slower during their introduction.
* The filters and the ring modulation of the SID by software.
* `.g64` disks, tapes.

## Building

`amiga/build.sh` needs m68k-amigaos-gcc (its drawer in `TOOLCHAIN`), vasmm68k_mot
and python3. `build/` puts the functions in the order that suits the cache of the
68060. `test/` runs the emulator under qemu-m68k; it needs the ROMs in `rom/` and,
for `test/all.sh`, the test programs of VICE in `tests/`.

## License and credits

Copyright (c) 2026 Estrayk. Developed with the help of Claude (Anthropic).

C64060 is free software: you can redistribute it and change it under the terms of the
GNU General Public License, version 3 or any later one. It comes without any
warranty. See `LICENSE`.

C64060 is not related to Commodore. Commodore 64 is a trademark of its owner.
