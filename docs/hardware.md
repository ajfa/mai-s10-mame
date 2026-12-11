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

## Floppy

Port 10 has the FD1793 DRQ in bit 7 and its IRQ in bit 0, both active low,
and bit 7 also drops when the command ends. MAI's CP/M FORMAT writes each
track waiting on bit 7 for every byte and leaves when bit 0 shows the IRQ,
and BB/M's read loops only end that way on a sector that is not found.
The FD1793 IRQ also clocks AFC CTC channel 0: the CP/M BIOS uses a force
interrupt on index pulses or ready to not ready as its motor timer. In
MAME, deselecting the drive did not raise that interrupt, so the BIOS
timer later went off in the middle of FORMAT and deselected the drive.
Patch in patches/wd_fdc-deselect-ready.patch. With both, CP/M
FORMAT and the BB/M FORMAT & INITIALIZE utility format blank disks.

## Hard disk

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

## Known gaps

- No 132 column mode (MAME shows it as imperfect graphics).
- The blank keys left and right of the cursor keys have no PC key by default
  (they can be assigned in MAME's menu). The key codes
  are the ones Armin Diehl captured from a real keyboard; those of the older
  keyboard that BB/M 9.2A expects are read from its terminal program.
- Serial ports and printer are not connected.
- The bell pitch is a guess (1 kHz).
- The hard disk has no seek or rotation time, and a track that was not
  formatted while MAME runs reads like a formatted one.
