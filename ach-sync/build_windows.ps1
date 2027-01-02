# Builds the standalone Windows executable for ACH Sync with PyInstaller.
# Output: dist\ACH Sync.exe
param(
    [string]$Name = 'ACH Sync',
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$dist = Join-Path $here 'dist'
$build = Join-Path $here 'build'
& $Python -m PyInstaller --noconfirm --clean --onefile --windowed `
    --name $Name `
    --icon (Join-Path $here 'assets\icon.ico') `
    --add-data (Join-Path $here 'assets;assets') `
    --add-data (Join-Path $here 'mtp_sync.ps1;.') `
    --paths $here `
    --distpath $dist --workpath $build --specpath $build `
    (Join-Path $here 'ach_sync.py')
Write-Output "Built: $(Join-Path $dist ($Name + '.exe'))"
