# Gate for the Windows side of a pack zip: unzips it in a fresh folder and runs each .bat
# as shipped, headless (-video none is passed through %*), with stdin from nul.
# Usage: pwsh tools/gate-win.ps1 -Zip PACK.zip
param([Parameter(Mandatory)][string]$Zip)
$T = ($PSScriptRoot -replace '\\', '/')
$G = Join-Path $env:TEMP ("s10gate-" + [guid]::NewGuid().ToString("N").Substring(0, 6))
Expand-Archive -Path $Zip -DestinationPath $G
$P = Join-Path $G "mai-s10-mame"
$env:S10_TOOLS = "$T/"
function Run-Bat($name, $secs, $at, $keys) {
    $env:S10_SCREEN = "$G\$name.txt"; $env:S10_EXTRA = "keys.lua"; $env:S10_KEYS_AT = "$at"; $env:S10_KEYS = $keys
    cmd /c "`"$P\$name.bat`" -video none -sound none -seconds_to_run $secs -autoboot_script $T/main.lua < nul > `"$G\$name.out`" 2>&1"
    "== $name exit=$LASTEXITCODE"
    Get-Content "$G\$name.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -ne '||' } | Select-Object -Last 8
}
Run-Bat "run-cpm" 45 30 'DIR|'
Run-Bat "run-bbm-9.2a" 60 40 'RUN "***"|120586|1200|Y|'
Run-Bat "run-bbm-9.3d-harddisk" 40 30 'PRINT 2+2|'
Run-Bat "run-bbm-9.3d-harddisk" 110 45 'START 42,"***"|120586|1200|Y|1|'
"gate dir: $G"
