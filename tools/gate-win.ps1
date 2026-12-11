# Gate for the Windows side of a pack zip: unzips it in a fresh folder and runs each .bat
# as shipped, headless (-video none is passed through %*), with stdin from nul.
# Usage: pwsh tools/gate-win.ps1 -Zip PACK.zip
param([Parameter(Mandatory)][string]$Zip)
$T = ($PSScriptRoot -replace '\\', '/')
$G = Join-Path $env:TEMP ("s10gate-" + [guid]::NewGuid().ToString("N").Substring(0, 6))
Expand-Archive -Path $Zip -DestinationPath $G
$P = Join-Path $G "mai-s10-mame"
$env:S10_TOOLS = "$T/"
function Run-Bat($name, $secs, $at, $keys, $press = '') {
    $env:S10_PRESS = $press; $env:S10_PRESS_AT = '52'
    $env:S10_SCREEN = "$G\$name.txt"; $env:S10_EXTRA = "keys.lua,padpress.lua"; $env:S10_KEYS_AT = "$at"; $env:S10_KEYS = $keys
    cmd /c "`"$P\$name.bat`" -video none -sound none -seconds_to_run $secs -autoboot_script $T/main.lua < nul > `"$G\$name.out`" 2>&1"
    "== $name exit=$LASTEXITCODE"
    Get-Content "$G\$name.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -ne '||' } | Select-Object -Last 8
}
Run-Bat "run-cpm" 45 30 'DIR|'
Run-Bat "run-bbm-9.2a" 60 40 'RUN "***"|120586|1200|Y|'
Run-Bat "run-bbm-9.3d-harddisk" 40 30 'PRINT 2+2|'
Run-Bat "run-bbm-9.3d-harddisk" 110 45 'START 42,"***"|120586|1200|Y|1|'
# Alt+F1 to F4 are I to IV: the loop has to print 1 2 3 4
$alt = 'ROW7:0040+ROW4:0001,ROW7:0040+ROW4:0002,ROW7:0040+ROW4:0004,ROW7:0040+ROW4:0008'
Run-Bat "run-bbm-9.2a" 62 36 '10 INPUT A$|20 PRINT CTL|30 GOTO 10|RUN|' $alt
Run-Bat "run-bbm-9.3d-harddisk" 62 36 '10 INPUT A$|20 PRINT CTL|30 GOTO 10|RUN|' $alt
"gate dir: $G"
