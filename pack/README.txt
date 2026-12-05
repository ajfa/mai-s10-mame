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
  Esc                  Esc
  Tab, Backspace       Tab, Backspace
  arrows               cursor keys
  F1 to F8             PF1 to PF8, Shift+F1 to F8 = PF9 to PF16
  F9 / F10             clear screen / clear foreground
  numeric keypad       auxiliary keypad, keypad Enter = its Return
  Caps Lock            CAPS (lights CAPS on the status line)

The keys go by position, as on a US keyboard. On a German keyboard that
means the double quote is Shift+Ä, * is Shift+8, @ is Shift+2 and Y/Z are
swapped. Adding -natural to a launcher makes MAME map by character instead;
that path was only tried with typed-in test input, not with a real keyboard.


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
      ...
      !ERROR=12
      1000 START 42,"MENU"
      READY

  THE ERROR 12 IS EXPECTED. The start program wants a program called MENU
  on the hard disk, and this hard disk was initialized empty, so MENU is
  not there. The system is fine and waiting at READY.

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
  table; the codes were found by feeding bytes into the .TRM keyboard
  queue and watching what it did with them.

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
  controller that behaves like a Xebec S1410 (6 byte command block, 256
  byte sectors, two completion bytes, 4 sense bytes). How the PIO is used
  comes from the 9.3D driver code: port 80 is the data bus, port 81 has
  BUSY (bit 0), REQ (1), C/D (5) and I/O (6) as inputs and SEL (bit 4) as
  output. Bit 3 as MSG and bit 2 as RST are guesses. BB/M moves the blocks
  with OTIR/INIR and never checks REQ in between, so the board must hold
  the Z80 in WAIT; in the driver the controller simply answers at once. It
  is a high level controller written into the driver, so the Xebec ROM is
  not needed. The board is only there when a hard disk image is mounted
  (-hard), so the floppy systems see the same machine as before.

  BB/M sends 321 cylinders, 4 heads, 32 sectors. Sector 1 of the 9.3D boot
  disk holds the disc table: disc 0 starts at sector 300h and disc 1 at
  51C0h, 4EC0h sectors each, discs 2 and 3 are the floppies. The table ends
  at A0E0h, 96 sectors past 321 x 4 x 32, so the image is A0E0h sectors
  (10,543,104 bytes, raw).

  On a blank image 9.3D stops with !ERROR=6 (no directory on disc 0). The
  directories were made with BB/M itself: DISABLE 0 and 1, LOAD "*_DDD" (the
  DISK DIRECTORY DEFINER on MAI4BBM1), its ENTER line replaced by the
  values (disc number, HARD0 or HARD1, "NEW", 200 entries) and its CALL
  "*_CFS" by the size that routine works out (28 sectors), then RUN. The
  names HARD0 and HARD1 are mine. There is also HDDFMT.IMG ("BB/M Harddisk
  formatter") in the CP/M set; it was not tried.

Known gaps

  - No 132 column mode (MAME shows it as imperfect graphics).
  - No key for Line/Local, and the function mode keys (brightness, cursor
    style, smooth scroll) are not mapped.
  - Serial ports and printer are not connected.
  - The bell pitch is a guess (1 kHz).
  - The hard disk has no timing and no "unformatted" state.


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
  disks/          the IMD sets, and harddisk/ with the 9.3D hard disk and NVR
  ini/            ui.ini
  work/           created by the launchers
  source/         driver and patches
