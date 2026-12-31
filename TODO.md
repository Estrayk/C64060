# To do

## Still to be confirmed

- [x] Two joysticks, and the left Amiga key puts the next disk by its name (`test/disks.sh`
      tries the names): they work on the real Amiga.
- [x] A wide monitor with a card without 320 x 240 (AmigaOne X5000, Workbench in 1920 x 1080).
- [ ] Two joysticks with a second one in the port of the mouse, not the keypad.
- [x] Another disk with the left Amiga key, on the real Amiga.
- [ ] Listen to the SID by software, through Paula and AHI (also the voice of
      Impossible Mission).
- [ ] Save a game in a real EasyFlash cartridge, leave and load it again. (GMod2 is
      right: Sam's Journey saves, on the real Amiga.)
- [ ] A real cartridge of RGCD, GMod3 and Zaxxon: only the small ones of `test/carts.py`
      have been tried.
- [ ] AmigaSID, USBSID-Pico and SIDBlaster-USB: nobody has heard them yet. See
      `test/cards.sh`, and the reports made with `SIDLOG`.
- [x] Full screen in 640 x 480 with the picture scaled, for cards without 320 x 240: it
      works on an AmigaOne X5000 with AmigaOS 4.

- [ ] 1.5: NTSC on an AGA screen (NTSC_MONITOR_ID, 240 lines from the overscan of the
      system): on the real Amiga.
- [ ] 1.5: the second button as up, with a joystick and with a CD32 pad.
- [x] 1.5: saved states. 103 games go on in the same way after loading one, also from
      another run (`run rom state game frames more file`); disks were also saved while
      they load, with the 1541 awake.
- [x] 1.5: NTSC. The tests of VICE that work in PAL work in NTSC too (steals of the
      sprites, CIA, TOD); Umi Bombs in both versions.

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
- [x] Try it on a Vampire (V4): a friend of Estrayk did, and all works.

## Demos

This emulator is for games: the demos come second. Written here, but not to be done now.

- [ ] Star Wars by Censor: the stormtroopers with the bobs take about 160 % of a 68060 at
      93 MHz, and the breath at the start about 100 % with sound (80 % without it).
- [ ] Wonderland XI side 1: a letter that changes while it is being drawn can leave a few
      pixels of the old one in two lines.

## Radeon

- [ ] The black monitor: `tools/radregs.c` prints its video registers. Not seen again on
      27-12-2026, from the icon or the Shell, with the old and the new version.
