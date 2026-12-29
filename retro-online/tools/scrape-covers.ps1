# Descarga caratulas para las ROMs de <sd>\roms\<sistema> y las guarda en
# <sd>\switch\retro-online\covers\<sistema>\<rom>.png, donde las busca Retro Online.
#
#   powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1
#   powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1 -Force
#   powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1 -Prefer snap
#
# Requiere Python 3 con Pillow (python -m pip install --user pillow).
param(
    [switch]$Force,
    [ValidateSet('boxart', 'snap', 'title')][string]$Prefer = 'boxart',
    [int]$MaxSize = 360
)

$ErrorActionPreference = 'Stop'
$py = Get-Command python -ErrorAction SilentlyContinue
if (-not $py) { $py = Get-Command py -ErrorAction SilentlyContinue }
if (-not $py) { throw "No se encontro Python 3 en el PATH. Instalalo y ejecuta: python -m pip install --user pillow" }

$script = Join-Path $PSScriptRoot 'scrape_covers.py'
$pyArgs = @($script, '--prefer', $Prefer, '--max-size', "$MaxSize")
if ($Force) { $pyArgs += '--force' }

$oldEap = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
& $py.Source @pyArgs 2>&1 | ForEach-Object { Write-Output ($_.ToString()) }
$rc = $LASTEXITCODE
$ErrorActionPreference = $oldEap
if ($rc -ne 0) { throw "El scraper termino con codigo $rc" }
