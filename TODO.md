# To do

## Before 1.0

- [ ] Try on the real Amiga: another disk with `*` on the keypad.
- [ ] Listen to the SID by software, through Paula and AHI (also the voice of
      Impossible Mission).
- [ ] Save a game in a real EasyFlash cartridge, leave and load it again.
- [ ] AmigaSID, USBSID-Pico and SIDBlaster-USB: nobody has heard them yet. See
      `test/cards.sh`, and the reports made with `SIDLOG`.
- [ ] Version 1.0 and the final archive for Aminet.

## Later

- [ ] REU: the demos in NUFLI (BluREU, BluREU 3D, Haunebu II) need between 1.4 and 3
      frames for each one.
- [ ] RTG on a Radeon 9250 (Radeon.card 44.80): after four or five games the monitor
      may stay black until a reset, the Workbench too, although the Amiga works and
      the pictures are right in the memory of the card. Never on AGA. A program that
      only opens and closes a 320x240 screen did it 20 times without failing, so look
      at what else we do there: the pointer, the colours, the locks of the bitmap.
- [ ] JiffyDOS as an option, "KERNAL: Original / JiffyDOS", with the ROM of the
      user (`JIFFYDOS.ROM`, 32 KB: BASIC, KERNAL and the two halves of the 1541).
      The KERNAL traps of `disk.c` are only for the original one, so with JiffyDOS
      the complete 1541 has to work from the beginning. It does not make games
      faster: it is for its commands and keys in BASIC.
- [ ] Maniac Mansion on disk: slower than it should during its introduction, while
      its own loader works.
- [ ] Demos: the heaviest parts still need more than a frame, with the picture
      skipping (Edge of Disgrace around 3500 frames, Deus Ex Machina around 3300,
      Musik Run/Stop from 4300 on). See `test/demo.sh`.
- [ ] The colour or the position of a sprite written while its line is drawn: all
      the line gets the same one.
- [ ] The pause of about half a second when the 1541 wakes up.
- [ ] Trinity: the real time buffer of the SID, when its core uses it.
- [ ] Try it on a Vampire.

## In progress (branch `breath`)

- [ ] Star Wars by Censor: the breath at the start. It chooses the waveform of two voices
      7800 times per second, counting on the exact phase. Now it is a sample, `sid_follow()`,
      and Paula plays it; in Paula and AHI `sid_make()` puts each change in its cycle. It
      still takes about 100 % of a 68060 at 93 MHz; without sound it was 97 % and is 80 %.
- [ ] Biba 3 side A gives other pictures than before since the changes of this branch
      (idle lines with a signature, `$D011` in the middle of a line, timer A in one go,
      RTI at `$DD0C`): find which one before it goes to main.
- [ ] The black monitor with the Radeon: `tools/radregs.c` prints its video registers. Not
      seen again on 27-12-2026, from the icon or the Shell, with the old and the new version.
- [ ] Then all the demos and games again, before and after.
