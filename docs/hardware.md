# MAI Basic Four System S/10: hardware notes

What the driver is based on: the service manual BFISD 8072, Armin Diehl's ROM dumps and notes, and
measurements on the running software.

## Machine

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
  and lose sync. Patch in patches/z80ctc-trigger-start.patch.
- The interrupt lines of the two CTCs and the DART are wired straight to
  the Z80. Through MAME's input_merger the line update is deferred, the
  Z80 sometimes took an interrupt that was already gone, got no vector
  from the daisy chain and jumped into empty RAM. That showed up as a
  garbled DIR depending on when you typed.

## Display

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

## Keyboard

The real keyboard is a matrix scanner sending to the 8251 at 9.4 kHz / 16
(about 590 baud), 8 bits odd parity. The driver does the same from a key
table; the codes were found by feeding bytes into the .TRM keyboard
queue and watching what it did with them.

## NVR

64 bytes, the sum of all of them is 0. The driver has a built-in default
(what the CP/M personality writes to a blank NVR) with byte 32h bit 6 set
(Line instead of Local), because I did not find the key that switches
Line/Local. Byte 2Ch bit 0 selects the terminal emulation: 0 ANSI, 1 7270.
CP/M and BB/M 9.2A use ANSI. BB/M 9.3D loads DISPLY.AFI and sends 7270
codes (ESC : to clear, ESC = row col to position), so its launcher starts
with an NVR that has the bit set (pack/harddisk/nvram-7270).

## Hard disk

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

## Known gaps

- No 132 column mode (MAME shows it as imperfect graphics).
- No key for Line/Local, and the function mode keys (brightness, cursor
  style, smooth scroll) are not mapped.
- Serial ports and printer are not connected.
- The bell pitch is a guess (1 kHz).
- The hard disk has no timing and no "unformatted" state.
