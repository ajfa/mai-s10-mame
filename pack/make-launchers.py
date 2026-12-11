# Generates the launchers of the pack (Linux .sh and Windows .bat), one per system.
BS = "\\"
systems = [
    ("cpm", "run-cpm", "CP/M 2.2 (MAI4CPM)", ["S10-BBM/MAI4CPM.IMD"], False),
    ("bbm92", "run-bbm-9.2a", "BB/M 9.2A (S10BD92A + S10UT92A)", ["S10-BBM/S10BD92A.IMD", "S10-BBM/S10UT92A.IMD"], False),
    ("bbm93", "run-bbm-9.3d-harddisk", "BB/M 9.3D with hard disk (MAI4BBM2 without the MENU start + MAI4BBM1)",
     ["harddisk/MAI4BBM2-READY.IMD", "S10-BBM/MAI4BBM1.IMD"], True),
]
OPTS = ("s10 -rompath roms -inipath ini -cfg_directory {W}/cfg -nvram_directory {W}/nvram"
        " -snapshot_directory {W}/snap -window -nomaximize -resolution 960x720 -skip_gameinfo")


def win(p):
    return p.replace("/", BS)


for key, name, title, disks, hd in systems:
    sh = ["#!/bin/sh", "# MAI Basic Four S/10 in MAME: " + title,
          'cd "$(dirname "$0")" || exit 1', "W=work/" + key, 'mkdir -p "$W"']
    bat = ["@echo off", "rem MAI Basic Four S/10 in MAME: " + title,
           'cd /d "%~dp0."', "set W=work" + BS + key, 'if not exist "%W%" mkdir "%W%"']
    opts = OPTS
    for n, d in enumerate(disks, 1):
        f = "flop%d.imd" % n
        sh.append('[ -f "$W/%s" ] || cp "disks/%s" "$W/%s"' % (f, d, f))
        bat.append('if not exist "%%W%%\\%s" copy /y "disks\\%s" "%%W%%\\%s" >nul' % (f, win(d), f))
        opts += " -flop%d {W}/%s" % (n, f)
    if hd:
        sh.append('[ -f "$W/harddisk.hd" ] || cp disks/harddisk/bbm93-harddisk.hd "$W/harddisk.hd"')
        sh.append('if [ ! -f "$W/nvram/s10/nvram" ]; then mkdir -p "$W/nvram/s10"; '
                  'cp disks/harddisk/nvram-7270 "$W/nvram/s10/nvram"; fi')
        bat.append('if not exist "%W%\\harddisk.hd" copy /y "disks\\harddisk\\bbm93-harddisk.hd" "%W%\\harddisk.hd" >nul')
        bat.append('if not exist "%W%\\nvram\\s10\\nvram" (mkdir "%W%\\nvram\\s10" & '
                   'copy /y "disks\\harddisk\\nvram-7270" "%W%\\nvram\\s10\\nvram" >nul)')
        opts += " -hard {W}/harddisk.hd"
    if key == "bbm92":  # its terminal program is for the older keyboard
        sh.append('grep -q KBTYPE "$W/cfg/s10.cfg" 2>/dev/null || { mkdir -p "$W/cfg"; '
                  'cp ini/bbm92-keyboard.cfg "$W/cfg/s10.cfg"; }')
        bat.append('if not exist "%W%\\cfg" mkdir "%W%\\cfg"')
        bat.append('findstr /c:"KBTYPE" "%W%\\cfg\\s10.cfg" >nul 2>nul || '
                   'copy /y "ini\\bbm92-keyboard.cfg" "%W%\\cfg\\s10.cfg" >nul')
    sh.append('export LD_LIBRARY_PATH="$PWD/linux/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"')
    sh.append("./linux/s10 " + opts.format(W='"$W"') + ' "$@"')
    sh.append('rc=$?; [ $rc -eq 0 ] || echo "MAME exited with code $rc"')
    sh.append("exit $rc")
    bat.append('"%~dp0windows\\s10.exe" ' + win(opts.format(W="%W%")) + " %*")
    bat.append("if errorlevel 1 pause")
    open(name + ".sh", "w", newline="\n").write("\n".join(sh) + "\n")
    open(name + ".bat", "w", newline="\r\n").write("\n".join(bat) + "\n")

open("reset-work.sh", "w", newline="\n").write(
    "#!/bin/sh\n# Throws away the working copies (floppies, hard disk, NVR); the next run starts from the originals.\n"
    'cd "$(dirname "$0")" || exit 1\nrm -rf work\necho "work/ removed"\n')
open("reset-work.bat", "w", newline="\r\n").write(
    "@echo off\nrem Throws away the working copies (floppies, hard disk, NVR); the next run starts from the originals.\n"
    'cd /d "%~dp0."\nif exist work rmdir /s /q work\necho work removed\npause\n')
