MAI Basic Four System S/10 in MAME
==================================

A new MAME driver for the S/10 (Office Display Terminal plus the Advanced
Floppy Controller), built on MAME 0.289. It boots CP/M 2.2, BB/M 9.2A and
BB/M 9.3D, the last one with the optional 10 MB hard disk.

Everything needed is in this folder: the emulator for Windows and Linux,
the two ROMs, all the disk images, and the driver source.


1. Running it
-------------

Unpack the zip anywhere. Then:

  Windows                      Linux                        System
  run-cpm.bat                  ./run-cpm.sh                 CP/M 2.2
  run-bbm-9.2a.bat             ./run-bbm-9.2a.sh            BB/M 9.2A
  run-bbm-9.3d-harddisk.bat    ./run-bbm-9.3d-harddisk.sh   BB/M 9.3D + hard disk
  reset-work.bat               ./reset-work.sh              throw away the work copies

The launchers never touch the files in disks/. The first run of each system
copies its floppies (and for 9.3D the hard disk and the NVR) into
work/<system>/, and from then on MAME uses those copies, so whatever you
write on them is kept between runs. reset-work throws all of that away.

Any extra MAME option given to a launcher is passed on, for example
./run-cpm.sh -video soft  or  run-cpm.bat -sound none.

The Linux binary was built on Ubuntu 22.04 and needs glibc 2.34 or newer.
It brings SDL2, SDL2_ttf and three small X11/Wayland helper libraries in
linux/lib; everything else (libstdc++, X11 or Wayland, OpenGL, ALSA/Pulse,
fontconfig) comes from the system. If it does not start on your distro,
the source is in source/ (see section 6).

Keyboard: MAME starts with the keyboard going to the S/10 (Scroll Lock
switches it to the MAME UI and back). To quit, close the window. See
section 4 before closing.

  PC key               S/10 key
  letters, digits      the same
  Esc, Tab, Backspace  Esc, Tab, Backspace
  arrows               cursor keys
  F1 to F12            PF1 to PF12
  Insert Home PgUp     PF13 PF14 PF15
  Delete End PgDn      PF16 PF17 PF18
  numeric keypad       auxiliary keypad: + is its Tab, Enter its Return
  keypad / and *       the two blank keys above the cursor keys; with
                       FUNCTION they make the screen brighter or darker
  < > (European        the < > key
  keyboards)
  Caps Lock            CAPS (lights CAPS on the status line)
  Alt + F1 to F4       I, II, III, IV (CTL 1 to 4 in BB/M)
  Alt (left)           FUNCTION, held like a shift key. With the top row
                       it gives the functions printed on the key fronts
                       (FUNCTION+5 shows the status line), with the keypad
                       it edits (insert or delete character or line, erase
                       to end), with the arrows it scrolls or pages, and
                       FUNCTION+CTRL+S saves the setup to the NVR ("Wait"
                       for about 8 s; do not close MAME meanwhile)

On Linux the desktop may keep some of these for itself (Alt+F4 often closes
the window). Turn that shortcut off there, or give I, II, III and IV other
keys in MAME's menu (Scroll Lock, then Tab, Input Settings). The blank keys
left and right of the cursor keys have no PC key by default.

BB/M 9.2A is set to a different keyboard: its terminal program, from 1982,
is for an older one that sends other codes for I to IV and the cursor keys.
run-bbm-9.2a selects it; to boot 9.2A some other way, change "Keyboard" in
MAME's menu (Machine Configuration).

The keys go by position, as on a US keyboard. On a German keyboard that
means the double quote is Shift+Ä, * is Shift+8, @ is Shift+2 and Y/Z are
swapped. Adding -natural to a launcher makes MAME map by character instead.
Under -natural the keypad types plain characters, once each, with Num Lock
on. FUNCTION works there with the left Alt only; the right one is AltGr.


2. What you should see
----------------------

CP/M 2.2 (run-cpm)

  After about 12 s: "S10 CP/M 2.2 v.01/83" and "A>". DIR lists MAI4CPM.

BB/M 9.2A (run-bbm-9.2a)

  After about 14 s: the licence text, "LEVEL 9.2A REV A", "S10-PHII", "READY".
  S10UT92A is in drive 2. RUN "***" opens the utility set: it asks the date
  (MMDDYY), the time and then shows the main menu.

BB/M 9.3D with hard disk (run-bbm-9.3d-harddisk)

  After about 15 s: the licence text, "LEVEL 9.3 REV 12", "S10-70007", then

      BB/M is currently configured for 2 floppy disks and a hard disk.
      If this configuration does not match your hardware,
      consult the BB/M UTILITIES user's guide, CHAPTER 5, before proceeding.

      READY

  The boot disk in drive 1 is a copy of MAI4BBM2, in
  disks/harddisk/MAI4BBM2-READY.IMD. On the original the start program
  OSMONR ends with 1000 START 42,"MENU", a line the site that used the disk
  added for its own menu; as Armin Diehl explained, a fresh boot disk stops
  at READY. In the copy that line was deleted with BB/M itself (LOAD
  "OSMONR", DELETE 1000, SAVE "OSMONR"); 7 bytes differ from the original,
  which is untouched in disks/S10-BBM/. tools/make-ready-bootdisk.sh makes
  the copy the same way.

  MAI4BBM1 (the 9.3D utilities) is in drive 2. Type

      START 42,"***"

  and the utility set comes up (date, time, main menu). Use START 42 and
  not RUN: here RUN "***" stops with !ERROR=33 at its first CALL "*_DROP",
  and a CALL typed at the prompt gives the same error.

  Disc numbers in this configuration: 0 and 1 are the two halves of the hard
  disk (named HARD0 and HARD1), 2 and 3 are the floppy drives.


3. The other disks
------------------

disks/ holds the whole S10-BBM and S10-CPM sets from S10_BBMCPM.zip, with
their README.TXT. Only the disks named above were tried. To use another one,
copy it over work/<system>/flop1.imd or flop2.imd, or give MAME the file
directly, for example  ./run-cpm.sh -flop2 disks/S10-CPM/MBAS501.IMD .
MAME rewrites a floppy image when it exits, so give it a copy, not the file
in disks/.


4. Closing it
-------------

There is no shutdown command in CP/M or BB/M on this machine. Wait until
the drives are idle (nothing written for a couple of seconds, no program
running) and close the window. Closing in the middle of a write can leave a
damaged image in work/; reset-work gets the originals back.


5. How it was made
------------------

Sources

  - Service manual BFISD 8072 (System S/10 / Office Display Terminal),
    including section VII on the 5.25" fixed disk.
  - Armin Diehl's ROM dumps: 012560 (AVP, the terminal board) and 012640
    (AFC, the floppy controller), his notes s10.odt and S10-addrs.ods, and
    his commented disassembly of the CP/M BIOS.
  - The ImageDisk sets in disks/.
  - Xebec S1410A manual 104478B (February 1984), on bitsavers.

Machine

  Two Z80s at 18.432 MHz / 4. The AVP runs the display, keyboard and the
  NVR; the AFC runs the FD1793, the drive latch and the operating system.
  They talk through the "32 bit port" (two LS670 per direction): reading or
  writing the last of the four bytes pulses a CTC channel on the other
  board. The AVP ROM only waits for the AFC to send "boot" and then loads
  the terminal personality (.TRM) from disk, 128 bytes at a time.

  Two things in MAME had to change for the port to work:

  - z80ctc: a channel in timer mode with "start on trigger" started right
    away instead of waiting for the edge, and a channel reset did not drop
    a pending interrupt. Both made the S/10 see two interrupts per message
    and lose sync. Patch in source/mame/patches/z80ctc-trigger-start.patch.
  - The interrupt lines of the two CTCs and the DART are wired straight to
    the Z80. Through MAME's input_merger the line update is deferred, the
    Z80 sometimes took an interrupt that was already gone, got no vector
    from the daisy chain and jumped into empty RAM. That showed up as a
    garbled DIR depending on when you typed.

Floppy

  Port 10 has the FD1793 DRQ in bit 7 and its IRQ in bit 0, both active low,
  and bit 7 also drops when the command ends. MAI's CP/M FORMAT writes each
  track waiting on bit 7 for every byte and leaves when bit 0 shows the IRQ,
  and BB/M's read loops only end that way on a sector that is not found.
  The FD1793 IRQ also clocks AFC CTC channel 0: the CP/M BIOS uses a force
  interrupt on index pulses or ready to not ready as its motor timer. In
  MAME, deselecting the drive did not raise that interrupt, so the BIOS
  timer later went off in the middle of FORMAT and deselected the drive.
  Patch in source/mame/patches/wd_fdc-deselect-ready.patch. With both, CP/M
  FORMAT and the BB/M FORMAT & INITIALIZE utility format blank disks.

Display

  Drawn from the video display table the AVP writes to ports F0/F1, the
  way the DMA walks it: per row a line address, a raster control (number
  of scans = 16 minus the low nibble) and a chargen control (first glyph
  row, bit 5 double height, bit 6 font load entry). Line header: cursor
  byte (below 80h the cursor is on character 7Dh minus it), font byte (bit 2
  upper half, bit 0 graphics: no half dot shift, the line extends into the
  3 spacing dots), attribute byte (Fx = double width). In the data, Dx
  switches font and Ex sets the attributes: bit 0 reverse, 1 underline,
  2 blink, 3 bold. The font is the one the .TRM loads, 12 rows per glyph,
  bits 7-1 dots and bit 0 the half dot shift; the screen is drawn at twice
  the horizontal resolution so the half dots show. Port EC: intensity,
  underline cursor, bell, reverse screen. Port F8: cursor and blink phases.

Keyboard

  The real keyboard is a matrix scanner sending to the 8251 at 9.4 kHz / 16
  (about 590 baud), 8 bits odd parity. The driver does the same from a key
  table with the codes Armin Diehl captured on the line of a real keyboard
  (German, P/N 081972): one code per key alone, with Shift, with CTRL and
  with FUNCTION, and codes of their own when Shift (8E/8D), CTRL (8C/8B)
  and FUNCTION (85/84) are pressed and released. The terminal program
  keeps its flags from those and looks keys up in its FUNCTION table while
  that flag is set; FUNCTION with the top row sends D0 to DE. I to IV are
  EA to ED. The terminal program drops them while FUNCTION is down, so for
  Alt+F1 to F4 the driver releases FUNCTION, sends the key and presses it
  again; with Shift also down it sends FUNCTION+PF1 to PF4 instead.

  The terminal program of BB/M 9.2A ((c) 1982 Direct Inc.) has other key
  tables: I to IV are A8, AA, AC and AE, left, right, up and down are EA,
  E8, EC and EE, and nothing is expected from Shift and CTRL alone. I have
  no such keyboard to compare with; this is read from the tables.

NVR

  64 bytes, the sum of all of them is 0. The driver has a built-in default
  (what the CP/M personality writes to a blank NVR) with byte 32h bit 6 set
  (Line instead of Local), because I did not find the key that switches
  Line/Local. Byte 2Ch bit 0 selects the terminal emulation: 0 ANSI, 1 7270.
  CP/M and BB/M 9.2A use ANSI. BB/M 9.3D loads DISPLY.AFI and sends 7270
  codes (ESC : to clear, ESC = row col to position), so its launcher starts
  with an NVR that has the bit set (disks/harddisk/nvram-7270).

Hard disk

  Section VII of the manual: an interface board that plugs into the Z80
  socket of the AFC, with a Z80 PIO at ports 80-83 in front of a SASI
  controller. Port 80 is the data bus. Port 81 has BUSY (bit 0), REQ (1),
  MSG (3), C/D (5) and I/O (6) as inputs and RST (2) and SEL (4) as
  outputs; the names are the ones MAI's own hard disk program gives them
  (it calls REQ OREADY and I/O IREADY). BB/M moves the blocks with
  OTIR/INIR and never checks REQ in between, so the board must hold the Z80
  in WAIT; in the driver the data port always answers at once.

  The controller is a Xebec S1410A. The service manual describes the plain
  S1410, but MAI's formatter also uses WRITE and READ SECTOR BUFFER (0F,
  10) and FORMAT ALTERNATE TRACK (0E), which are only in the S1410A manual
  (Xebec 104478B, February 1984, on bitsavers). The driver follows that
  manual: drive parameters (153 x 4 at power up and after RST; the drive is
  only as big as the parameters the host sends), format data (6C, or the
  sector buffer when bit 5 of the control byte is set), bad and alternate
  tracks, CHECK TRACK FORMAT with the interleave, READ VERIFY, READ LONG and
  WRITE LONG with ECC correction of bursts up to the length the host sets,
  and the error codes. It is written into the driver, so the Xebec ROM is
  not needed, and it is only there when a hard disk image is mounted
  (-hard), so the floppy systems see the same machine as before.

  Where the documents say nothing, these are my choices:

  - The ECC polynomial, x^32+x^28+x^26+x^19+x^17+x^10+x^6+x^2+1. Programs
    only see the 4 bytes through READ LONG and WRITE LONG.
  - 1 ms between the last command byte and the status phase.
  - Bit 3 (MSG) is set in the status and message phases, bit 1 is set
    while SEL is held and no controller answers, and port 80 reads 0 with
    the bus free. MAI's diagnostic needs exactly that; I have no schematic
    of the board.
  - Bad and alternate track marks and ECC errors live in the ID fields of a
    real disk. A raw image only holds the data, so here they last until
    MAME exits.

  The image was made the way a site would have done it. HDDFMT.IMG in the
  CP/M set is "84005 HARD DISK DIAGNOSTIC PROGRAM REVISION B01", a FORTH
  program with a format utility and a diagnostic. Its PRIMARY FULL SURFACE
  CERTIFICATION (10 MB, 5 patterns) ran clean on a blank image: it sends
  321 cylinders and 4 heads, writes its fault map on track 0 and leaves
  E5E5 in every sector. Its diagnostic passes all 10 disk tests and all 7
  service tests with no errors. Then the BB/M discs were defined with BB/M
  itself: DISABLE 0 and 1, LOAD "*_DDD" (the DISK DIRECTORY DEFINER on
  MAI4BBM1), its ENTER line replaced by the values (disc number, HARD0 or
  HARD1, "NEW", 200 entries) and its CALL "*_CFS" by the size that routine
  works out (28 sectors), then RUN. The names HARD0 and HARD1 are mine.

  The image is 321 x 4 x 32 sectors of 256 bytes (10,518,528 bytes, raw).
  The disc table in sector 1 of the 9.3D boot disk puts disc 0 at sector
  300h (cylinder 6, after the formatter's area) and disc 1 at 51C0h, 4EC0h
  sectors each, with discs 2 and 3 the floppies. It ends at A0E0h, 96
  sectors past the end of the drive; BB/M would only reach them with HARD1
  full.

Known gaps

  - No 132 column mode (MAME shows it as imperfect graphics).
  - The blank keys left and right of the cursor keys have no PC key by
    default (they can be assigned in MAME's menu).
  - Serial ports and printer are not connected.
  - The bell pitch is a guess (1 kHz).
  - The hard disk has no seek or rotation time, and a track that was not
    formatted while MAME runs reads like a formatted one.


6. Building it yourself
-----------------------

  git clone --depth 1 -b mame0289 https://github.com/mamedev/mame
  cd mame
  mkdir -p src/mame/mai
  cp <this folder>/source/mame/mai/s10.cpp src/mame/mai/
  printf '\n@source:mai/s10.cpp\ns10\n' >> src/mame/mame.lst
  git apply <this folder>/source/mame/patches/*.patch
  make SUBTARGET=s10 SOURCES=src/mame/mai/s10.cpp USE_QTDEBUG=0 -j4

ui-skip-warnings.patch only makes MAME honour skip_warnings in ui.ini (the
launchers use ini/ui.ini) so the warning screen does not wait for a key.

The headless runner, the Lua probes and the disk tools used along the way
are in the repository: github.com/ajfa/mai-s10-mame


7. Folders
----------

  windows/        s10.exe (needs only the DLLs Windows already has)
  linux/          s10 and linux/lib
  roms/s10/       012560_a0.bin (AVP), 012640_a0.bin (AFC)
  disks/          the IMD sets, and harddisk/ with the 9.3D hard disk, its
                  NVR and the boot disk copy
  ini/            ui.ini
  work/           created by the launchers
  source/         driver and patches
