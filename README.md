# MAI Basic Four System S/10 in MAME

A MAME driver for the MAI Basic Four System S/10 (1983): the Office Display Terminal with the Advanced
Floppy Controller board and, as an option, the 10 MB hard disk. Two Z80s at 4.608 MHz, one running the
terminal (AVP board) and one running the floppy controller and the operating system (AFC board).

It boots the original ImageDisk images of CP/M 2.2 (`S10 CP/M 2.2 v.01/83`), BB/M 9.2A and BB/M 9.3D;
9.3D runs with the hard disk. Built and tested on MAME 0.289, for Linux and Windows.

## Thanks

To Armin Diehl, who dumped the ROMs, wrote down how the machine works and answered questions along the
way; the disk image sets carry his and Dave Dunfield's names. This driver would not exist without his
work. His S/10 page: [ardiehl.de/basicfour](http://www.ardiehl.de/basicfour/mais10/index.html); the
disk images: [S10_BBMCPM.zip](http://www.basicfour.de/download/mais10/S10_BBMCPM.zip).

## What works

- The AVP boot ROM loading the terminal personality (.TRM) from the AFC through the 32 bit port.
- Display from the video display table: the font the .TRM loads, half dot shift, reverse, underline,
  blink, bold, double width and height, line drawing, intensity, block or underline cursor, status line.
- Keyboard with the codes captured from a real S/10 keyboard: PF1 to PF18, I to IV (Alt+F1 to F4),
  FUNCTION (Alt) and its top row functions, cursor and brightness keys, auxiliary keypad; also the
  older keyboard that BB/M 9.2A expects (Machine Configuration); bell.
- NVR, with a built-in default set to Line.
- FD1793 and two 5.25" 96 tpi drives.
- The hard disk: the PIO interface board and a Xebec S1410A SASI controller, written at high level into
  the driver (no controller ROM needed): drive parameters, format with the host's data pattern, bad and
  alternate tracks, read and write long with ECC correction, and the S1410A error codes. MAI's own hard
  disk program (84005, on HDDFMT.IMG) formats the disk and passes all its disk and service tests. The
  board is only there when `-hard` mounts an image.

Missing: the 132 column mode, a default PC key for two blank keys, the serial
ports and the printer. The bell pitch is a guess. The hard disk has no seek or rotation time, and its ECC polynomial and
a few bits of the PIO board are deduced, not documented; `docs/hardware.md` says which.

## Layout

    src/mame/mai/s10.cpp   the driver
    patches/               three small changes to MAME 0.289 (z80ctc, wd_fdc, ui skip_warnings)
    build/                 Linux build, and the Windows build (MSYS2 gcc driven from WSL)
    pack/                  launchers, README, ui.ini, the BB/M 9.3D hard disk (MAI formatted) and its NVR
    tools/                 headless runner, Lua probes, Z80 disassembler, IMD and CP/M disk tools,
                           pack builder and the gates that test a pack zip
    docs/hardware.md       what was measured about the machine

## Building

    MAME_DIR=/path/to/mame bash build/build-linux.sh

The tree must be a MAME 0.289 checkout. The script copies the driver, adds it to `mame.lst`, applies the
patches and builds the `s10` subtarget without the Qt debugger. For Windows:

    MAME_DIR=/path/to/mame WIN_TREE=/mnt/c/build/mame bash build/copy-tree.sh
    bash build/win-gen.sh /c/build/mame          # in an MSYS2 MINGW64 shell
    bash build/win-make.sh /mnt/c/build/mame 2   # in WSL

`s10.exe` needs only the DLLs Windows already has.

## Running

ROMs `012560_a0.bin` (AVP) and `012640_a0.bin` (AFC) go in `roms/s10/`. Then for example

    ./s10 s10 -rompath roms -window -flop1 MAI4CPM.IMD
    ./s10 s10 -rompath roms -window -flop1 MAI4BBM2-READY.IMD -flop2 MAI4BBM1.IMD -hard bbm93-harddisk.hd

BB/M 9.3D talks to the terminal in 7270 mode, so it needs `pack/harddisk/nvram-7270` copied to
`nvram/s10/nvram`; CP/M and BB/M 9.2A use the default (ANSI). The hard disk image in
`pack/harddisk/bbm93-harddisk.7z` was formatted with MAI's program and has the two BB/M discs (HARD0
and HARD1) defined and empty. The boot disk MAI4BBM2 ends its start program with `START 42,"MENU"`, a
line the site that used it added for its own menu; `tools/make-ready-bootdisk.sh` makes a copy without
that line (with BB/M itself), which boots to READY like a fresh boot disk. `START 42,"***"` with MAI4BBM1
in drive 2 opens the utilities. `pack/README.txt` has the details.

Headless, with the screen decoded to text:

    MAME=/path/to/s10 S10_ROMS=roms S10_DISKS=disks bash tools/run.sh 40 MAI4CPM.IMD

`tools/make-pack.sh` builds the Windows and Linux pack zip, and `tools/gate-linux.sh` and
`tools/gate-win.ps1` unzip it in a fresh folder and run each launcher as shipped.

## Where to look

- [Service manual BFISD 8072](https://bitsavers.org/pdf/mai/BFISD8072PA_MAI_Basic_Four_System_S-10_Office_Display_Terminal_4398_Service_Manual_Apr1983.pdf)
  on bitsavers: block diagrams, the AFC and AVP boards, and section VII on the hard disk and its SASI
  controller.
- [Xebec S1410A manual 104478B](https://bitsavers.org/pdf/xebec/Xebec_S1410/104478B_S1410A_Feb84.pdf),
  the controller's commands, error codes, alternate tracks and ECC.
- [Model 7270 service manual](https://bitsavers.org/pdf/mai/BFISD8046_Model_7270_Video_Display_Terminal_ServiceManual_1980.pdf),
  the terminal that BB/M 9.3D expects.
- [Armin Diehl's S/10 page](http://www.ardiehl.de/basicfour/mais10/index.html): pictures, the
  disassembly of the floppy load ROM and of the BB/M and CP/M loaders. The ROM dumps used here come
  from him; the ImageDisk sets carry his and Dave Dunfield's names.

## License

BSD-3-Clause, the license of MAME drivers; see `LICENSE`. No ROMs or MAI software are included; see
`NOTICE.md`.

## AI assistance

Written with Claude Opus 5.5 (model claude-opus-5-5, Anthropic) through Claude Code.
