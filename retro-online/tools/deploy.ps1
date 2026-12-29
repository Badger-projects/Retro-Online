# Copia el NRO compilado a una tarjeta SD (o a una carpeta que represente su raiz).
# No toca las carpetas de ROMs, partidas ni ajustes del usuario.
#
#   powershell -ExecutionPolicy Bypass -File tools\deploy.ps1 -Target D:\
#
param([Parameter(Mandatory = $true)][string]$Target)

$ErrorActionPreference = 'Stop'

$share = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$src = Join-Path $share 'sd\switch\retro-online\retro-online.nro'
if (-not (Test-Path $src)) {
    throw "No existe $src. Ejecuta antes tools\build.ps1"
}
if (-not (Test-Path $Target)) {
    throw "No existe el destino $Target"
}

$dir = Join-Path $Target 'switch\retro-online'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Copy-Item $src (Join-Path $dir 'retro-online.nro') -Force
Write-Output "Copiado a $dir\retro-online.nro"
Write-Output "Recuerda tener tus ROMs en $Target\roms\<sistema> (ver FAQ.md)"
