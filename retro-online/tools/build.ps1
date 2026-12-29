# Builds retro-online.nro and stages it in ..\sd\switch\retro-online\.
#
#   powershell -ExecutionPolicy Bypass -File tools\build.ps1
#   powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Clean
#
# Requires MSYS2 + devkitPro + ounce-devkit at C:\msys64 (see the root README.md).
param([switch]$Clean)

$ErrorActionPreference = 'Stop'

$project = Split-Path -Parent $PSScriptRoot      # ...\homebrew folder\retro-online
$share   = Split-Path -Parent $project           # ...\homebrew folder
$msys    = 'C:\msys64\usr\bin\bash.exe'

if (-not (Test-Path $msys)) {
    throw "MSYS2 no encontrado en $msys. Instala MSYS2 y el devkit (ver README.md)."
}

function ConvertTo-MsysPath([string]$p) {
    $p = $p -replace '\\', '/'
    if ($p -match '^([A-Za-z]):(.*)$') {
        return '/' + $Matches[1].ToLower() + $Matches[2]
    }
    return $p
}

# The devkit makefiles do not cope with spaces in the project path, and the
# project lives in "...\homebrew folder". A directory junction without spaces
# solves it without moving anything.
$junction = Join-Path $env:USERPROFILE 'homebrew'
if (-not (Test-Path $junction)) {
    Write-Output "Creando junction $junction -> $share"
    cmd /c "mklink /J `"$junction`" `"$share`"" | Out-Null
}

$bashProject = ConvertTo-MsysPath (Join-Path $junction 'retro-online')
$cmd = "cd '$bashProject' && "
if ($Clean) { $cmd += 'make clean >/dev/null 2>&1; ' }
$cmd += 'sh tools/build.sh'

Write-Output "Compilando en $bashProject ..."
# make writes progress and warnings to stderr; Windows PowerShell 5.1 would
# turn those into NativeCommandError records if $ErrorActionPreference is Stop.
$oldEap = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$out = & $msys -lc $cmd 2>&1
$rc = $LASTEXITCODE
$ErrorActionPreference = $oldEap
$out | ForEach-Object { Write-Output ($_.ToString()) }
if ($rc -ne 0) {
    throw "La compilacion ha fallado (codigo $rc)"
}

$nro = Join-Path $project 'retro-online.nro'
if (-not (Test-Path $nro)) { throw "No se genero $nro" }

$sd = Join-Path $share 'sd'
foreach ($d in 'switch\retro-online', 'switch\retro-online\covers', 'roms\gb', 'roms\gbc') {
    New-Item -ItemType Directory -Force -Path (Join-Path $sd $d) | Out-Null
}
Copy-Item $nro (Join-Path $sd 'switch\retro-online\retro-online.nro') -Force

Write-Output ""
Write-Output "OK: $nro"
Write-Output "Listo para copiar a la SD: $sd\switch\retro-online\retro-online.nro"
