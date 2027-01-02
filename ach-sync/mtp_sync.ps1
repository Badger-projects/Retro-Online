# MTP helper for ACH Sync <-> Retro Online on the Switch.
# Modes:
#   pull / push       ra_cache transfer (with SHA-256 manifest for pushes)
#   pull-roms         mirror the supported ROM folders from the SD over MTP so
#                     ACH Sync can hash them locally (incremental by size)
#   probe             detect the console and its folders/settings (JSON)
#   setup-account     copy ra_account.txt to the console and update config.ini
#                     when Retro Online is closed (ounce-mtp)
param(
    [Parameter(Mandatory = $true)][ValidateSet('pull', 'push', 'pull-roms', 'probe', 'setup-account')][string]$Mode,
    [string]$StageRoot = (Join-Path $env:TEMP 'ach-sync'),
    [string]$Systems = '',
    [switch]$Details
)
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

# Only the systems supported by ACH Sync / Retro Online are mirrored. This
# avoids copying huge GameCube/Saturn images that cannot be hashed here.
$script:RomFolderMap = @{
    'gb' = 'gb'; 'gameboy' = 'gb'
    'gbc' = 'gbc'; 'gameboycolor' = 'gbc'
    'gba' = 'gba'
    'nes' = 'nes'; 'famicom' = 'nes'
    'snes' = 'snes'; 'superfamicom' = 'snes'
    'md' = 'md'; 'genesis' = 'md'; 'megadrive' = 'md'
    'sms' = 'sms'; 'mastersystem' = 'sms'
    'gg' = 'gg'; 'gamegear' = 'gg'
    'vb' = 'vb'; 'virtualboy' = 'vb'
    'n64' = 'n64'
    'pmini' = 'pmini'; 'pokemini' = 'pmini'; 'min' = 'pmini'
}
$script:RomAllowedExt = @(
    '.gb', '.dmg', '.gbc', '.gba', '.nes', '.unf', '.sfc', '.smc', '.fig', '.swc',
    '.md', '.gen', '.smd', '.bin', '.sms', '.gg', '.vb', '.vboy', '.n64', '.z64', '.v64', '.min'
)

function Get-ChildItemSafe($folder) {
    if ($null -eq $folder) { return @() }
    try { return @($folder.Items()) } catch { return @() }
}

function Find-One($folder, [string]$name) {
    return (Get-ChildItemSafe $folder | Where-Object { $_.Name -eq $name } | Select-Object -First 1)
}

function Find-MtpSwitch($sh) {
    $found = @()
    foreach ($dev in $sh.NameSpace(17).Items()) {
        $devPath = [string]$dev.Path
        try {
            $sd = Find-One $dev.GetFolder 'SD Card'
            if (-not $sd) { continue }
            $sdFolder = $sd.GetFolder
            $sw = Find-One $sdFolder 'switch'
            if (-not $sw) { continue }
            $swFolder = $sw.GetFolder
            $ro = Find-One $swFolder 'retro-online'
            if (-not $ro) { continue }
            $roFolder = $ro.GetFolder
            $cache = Find-One $roFolder 'ra_cache'
            $found += [pscustomobject]@{
                Dev = $dev
                DevPath = $devPath
                Sd = $sdFolder
                Ro = $roFolder
                Cache = if ($cache) { $cache.GetFolder } else { $null }
            }
        } catch { }
    }
    if (-not $found) { throw 'No encuentro la SD de la Switch por MTP (abre Retro Online o la app MTP).' }
    $pref = $found | Where-Object { $_.DevPath -like '*retro-online-mtp*' } | Select-Object -First 1
    if ($pref) { return $pref }
    return $found[0]
}

function Get-ResponderName([string]$p) {
    if ($p -like '*retro-online-mtp*') { return 'retro-online' }
    if ($p -like '*ounce-mtp*') { return 'hbmenu' }
    return 'other'
}

function Find-AnySwitchDevices($sh) {
    $out = @()
    foreach ($dev in $sh.NameSpace(17).Items()) {
        $p = [string]$dev.Path
        if ($p -match '^[A-Za-z]:\\') { continue }
        try {
            $sd = Find-One $dev.GetFolder 'SD Card'
            if (-not $sd) { continue }
            $sdf = $sd.GetFolder
            $sw = Find-One $sdf 'switch'
            if (-not $sw) { continue }
            $swf = $sw.GetFolder
            $ro = Find-One $swf 'retro-online'
            $rof = if ($ro) { $ro.GetFolder } else { $null }
            $cache = if ($rof) { Find-One $rof 'ra_cache' } else { $null }
            $roms = Find-One $sdf 'roms'
            $out += [pscustomobject]@{
                Dev = $dev
                DevPath = $p
                Name = [string]$dev.Name
                Sd = $sdf
                Sw = $swf
                Ro = $rof
                Cache = if ($cache) { $cache.GetFolder } else { $null }
                Roms = if ($roms) { $roms.GetFolder } else { $null }
                Responder = (Get-ResponderName $p)
            }
        } catch { }
    }
    return $out
}

function Pick-SwitchDevice($devices) {
    if (-not $devices -or $devices.Count -eq 0) { return $null }
    $pref = $devices | Where-Object { $_.Responder -eq 'retro-online' } | Select-Object -First 1
    if ($pref) { return $pref }
    $pref = $devices | Where-Object { $_.Responder -eq 'hbmenu' } | Select-Object -First 1
    if ($pref) { return $pref }
    return $devices[0]
}

function Parse-RaIni([string]$path) {
    $res = @{ enabled = $false; username = ''; token = $false; host = '' }
    if (-not (Test-Path -LiteralPath $path)) { return $res }
    $in = $false
    foreach ($ln in (Get-Content -LiteralPath $path -ErrorAction SilentlyContinue)) {
        if ($ln -match '^\s*\[(.+?)\]\s*$') {
            $in = ($Matches[1].Trim().ToLowerInvariant() -eq 'retroachievements')
            continue
        }
        if (-not $in) { continue }
        if ($ln -match '^\s*([^=]+?)\s*=\s*(.*)$') {
            $k = $Matches[1].Trim().ToLowerInvariant()
            $v = $Matches[2].Trim()
            if ($k -eq 'enabled') { $res.enabled = ($v -eq '1') }
            elseif ($k -eq 'username') { $res.username = $v }
            elseif ($k -eq 'token') { $res.token = (-not [string]::IsNullOrEmpty($v)) }
            elseif ($k -eq 'host') { $res.host = $v }
        }
    }
    return $res
}

function Parse-RaAccount([string]$path) {
    $res = @{ username = ''; token = '' }
    if (-not (Test-Path -LiteralPath $path)) { return $res }
    $plain = @()
    foreach ($raw in (Get-Content -LiteralPath $path -ErrorAction SilentlyContinue)) {
        $ln = $raw.Trim()
        if (-not $ln -or $ln.StartsWith('#') -or $ln.StartsWith(';')) { continue }
        if ($ln -match '^([^=:]+?)\s*[=:]\s*(.*)$') {
            $k = $Matches[1].Trim().ToLowerInvariant()
            $v = $Matches[2].Trim()
            if ($k -in @('usuario', 'username', 'user')) { $res.username = $v }
            elseif ($k -in @('token', 'api_key', 'apikey', 'key', 'clave')) { $res.token = $v }
        } else {
            $plain += $ln
        }
    }
    if (-not $res.username -and $plain.Count -ge 1) { $res.username = $plain[0] }
    if (-not $res.token -and $plain.Count -ge 2) { $res.token = $plain[1] }
    return $res
}

function Get-RemoteSize($item) {
    try { return [int64]$item.ExtendedProperty('System.Size') } catch { return -1 }
}

function Copy-RemoteToLocal($sh, $item, [string]$destDir, [string]$name) {
    $dest = Join-Path $destDir $name
    if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Force }
    $expected = Get-RemoteSize $item
    # Larger files (N64 ROMs, for example) need more than the 12 s cache wait.
    $loops = 80
    if ($expected -gt 1048576) {
        $loops = [Math]::Max(80, [int]($expected / 65536))
    }
    $sh.NameSpace($destDir).CopyHere($item, 0x14)
    for ($i = 0; $i -lt $loops; $i++) {
        Start-Sleep -Milliseconds 150
        if (Test-Path -LiteralPath $dest) {
            $len = (Get-Item -LiteralPath $dest).Length
            if ($expected -lt 0 -or $len -eq $expected) {
                Start-Sleep -Milliseconds 100
                if ((Get-Item -LiteralPath $dest).Length -eq $len) { return $true }
            }
        }
    }
    return (Test-Path -LiteralPath $dest)
}

function Copy-RomFolder($sh, $folder, [string]$relDir, [string]$mirror, [hashtable]$stats) {
    foreach ($it in (Get-ChildItemSafe $folder)) {
        $name = [string]$it.Name
        if (-not $name -or $name.StartsWith('.')) { continue }
        if ($it.IsFolder) {
            $subRel = if ($relDir) { Join-Path $relDir $name } else { $name }
            Copy-RomFolder $sh $it.GetFolder $subRel $mirror $stats
            continue
        }
        $ext = [IO.Path]::GetExtension($name).ToLowerInvariant()
        if ($script:RomAllowedExt -notcontains $ext) { continue }
        $destDir = if ($relDir) { Join-Path $mirror $relDir } else { $mirror }
        New-Item -ItemType Directory -Force -Path $destDir | Out-Null
        $dest = Join-Path $destDir $name
        $rsize = Get-RemoteSize $it
        if (Test-Path -LiteralPath $dest) {
            try {
                $lsize = (Get-Item -LiteralPath $dest).Length
                if ($rsize -ge 0 -and $lsize -eq $rsize) {
                    $stats.skipped++
                    continue
                }
            } catch { }
        }
        $ok = $false
        for ($attempt = 1; $attempt -le 3 -and -not $ok; $attempt++) {
            if (Copy-RemoteToLocal $sh $it $destDir $name) {
                $ok = $true
            } else {
                Start-Sleep -Milliseconds 500
            }
        }
        if ($ok) {
            $stats.copied++
            if ((($stats.copied + $stats.skipped) % 25) -eq 0) {
                Write-Output "roms: $($stats.copied) descargados, $($stats.skipped) sin cambios..."
            }
        } else {
            $stats.failed++
            $shown = if ($relDir) { Join-Path $relDir $name } else { $name }
            Write-Output "ERROR: no se pudo descargar $shown"
        }
    }
}

function Copy-LocalToRemote($sh, $roFolder, $cacheFolder, [string]$localPath, [string]$name, [bool]$intoCache) {
    $target = if ($intoCache) { $cacheFolder } else { $roFolder }
    if (-not $target) { throw "No existe la carpeta remota para $name" }
    # MTP supports overwriting with CopyHere directly. Deleting first via
    # InvokeVerb('delete') can block on some MTP responders, so avoid it.
    $existing = Find-One $target $name
    $size = (Get-Item -LiteralPath $localPath).Length
    $target.CopyHere($localPath, 0x14)
    if ($existing) { Start-Sleep -Milliseconds 1500 }
    for ($i = 0; $i -lt 80; $i++) {
        Start-Sleep -Milliseconds 150
        $it = Find-One $target $name
        if ($it) {
            $rs = Get-RemoteSize $it
            if ($rs -lt 0 -or $rs -eq $size) { return $true }
        }
    }
    return $false
}

$sh = New-Object -ComObject Shell.Application
New-Item -ItemType Directory -Force -Path $StageRoot | Out-Null

if ($Mode -eq 'pull-roms') {
    $devices = @(Find-AnySwitchDevices $sh)
    $d = Pick-SwitchDevice $devices
    if (-not $d) { throw 'No se detecta la Switch por MTP. Conecta el cable USB y abre Retro Online o la app MTP.' }
    if (-not $d.Roms) { throw 'No existe la carpeta roms en la SD de la consola.' }
    $mirror = Join-Path $StageRoot 'switch_roms'
    New-Item -ItemType Directory -Force -Path $mirror | Out-Null
    $stats = @{ copied = 0; skipped = 0; failed = 0 }
    $wanted = @()
    if ($Systems) {
        $wanted = @($Systems.ToLowerInvariant() -split '[, ]+' | Where-Object { $_ })
    }
    foreach ($it in (Get-ChildItemSafe $d.Roms)) {
        if (-not $it.IsFolder) { continue }
        $fname = [string]$it.Name
        $key = ($fname -replace '[^A-Za-z0-9]', '').ToLowerInvariant()
        if (-not $script:RomFolderMap.ContainsKey($key)) { continue }
        if ($wanted.Count -gt 0 -and $wanted -notcontains $script:RomFolderMap[$key]) { continue }
        Write-Output "roms: carpeta $fname"
        Copy-RomFolder $sh $it.GetFolder $fname $mirror $stats
    }
    Write-Output "roms: $($stats.copied) descargados, $($stats.skipped) sin cambios, $($stats.failed) errores"
    $res = [ordered]@{
        ok = ($stats.failed -eq 0)
        folder = $mirror
        copied = $stats.copied
        skipped = $stats.skipped
        failed = $stats.failed
    }
    Write-Output ('ROMS_JSON:' + ($res | ConvertTo-Json -Compress))
    if ($stats.failed -gt 0) { exit 2 }
    exit 0
}

if ($Mode -eq 'probe') {
    $devices = @(Find-AnySwitchDevices $sh)
    $d = Pick-SwitchDevice $devices
    if (-not $d) {
        Write-Output ('PROBE_JSON:' + (@{ connected = $false } | ConvertTo-Json -Compress))
        exit 0
    }
    $romFolders = @()
    if ($d.Roms) {
        foreach ($it in (Get-ChildItemSafe $d.Roms)) {
            if ($it.IsFolder) { $romFolders += [string]$it.Name }
        }
    }
    $info = [ordered]@{
        connected = $true
        responder = $d.Responder
        device = $d.Name
        app_open = ($d.Responder -eq 'retro-online')
        retro_online = ($null -ne $d.Ro)
        cache_exists = ($null -ne $d.Cache)
        rom_folders = $romFolders
        account_present = $false
        account_username = ''
        ra_enabled = $false
        ra_username = ''
        ra_has_token = $false
        ra_host = ''
    }
    if ($Details -and $d.Ro) {
        $probeDir = Join-Path $StageRoot 'probe'
        New-Item -ItemType Directory -Force -Path $probeDir | Out-Null
        $cfgItem = Find-One $d.Ro 'config.ini'
        if ($cfgItem) {
            if (Copy-RemoteToLocal $sh $cfgItem $probeDir 'config.ini') {
                $ini = Parse-RaIni (Join-Path $probeDir 'config.ini')
                $info.ra_enabled = [bool]$ini.enabled
                $info.ra_username = [string]$ini.username
                $info.ra_has_token = [bool]$ini.token
                $info.ra_host = [string]$ini.host
            }
        }
        $acctItem = Find-One $d.Ro 'ra_account.txt'
        if ($acctItem) {
            $info.account_present = $true
            if (Copy-RemoteToLocal $sh $acctItem $probeDir 'ra_account.txt') {
                $acct = Parse-RaAccount (Join-Path $probeDir 'ra_account.txt')
                $info.account_username = [string]$acct.username
            }
        }
        if (-not $info.account_username -and $info.ra_username) { $info.account_username = $info.ra_username }
    }
    Write-Output ('PROBE_JSON:' + ($info | ConvertTo-Json -Compress -Depth 5))
    exit 0
}

if ($Mode -eq 'setup-account') {
    $devices = @(Find-AnySwitchDevices $sh)
    $d = Pick-SwitchDevice $devices
    if (-not $d) { throw 'No se detecta la Switch por MTP. Conecta el cable USB y abre la app MTP o Retro Online.' }
    if (-not $d.Ro) { throw 'No existe switch/retro-online en la SD. Abre Retro Online al menos una vez.' }
    $stageAcct = Join-Path $StageRoot 'ra_account.txt'
    if (-not (Test-Path -LiteralPath $stageAcct)) { throw "Falta $stageAcct" }
    $acct = Parse-RaAccount $stageAcct
    if (-not $acct.username -or -not $acct.token) { throw 'ra_account.txt no contiene usuario y token validos.' }
    if (-not (Copy-LocalToRemote $sh $d.Ro $null $stageAcct 'ra_account.txt' $false)) {
        throw 'No se pudo copiar ra_account.txt a la consola'
    }
    $configUpdated = $false
    $configNote = ''
    if ($d.Responder -ne 'retro-online') {
        $cfgItem = Find-One $d.Ro 'config.ini'
        if ($cfgItem) {
            $work = Join-Path $StageRoot 'setup_cfg'
            if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
            New-Item -ItemType Directory -Force -Path $work | Out-Null
            if (Copy-RemoteToLocal $sh $cfgItem $work 'config.ini') {
                $cfgPath = Join-Path $work 'config.ini'
                $raw = [IO.File]::ReadAllText($cfgPath)
                $nl = if ($raw -match "`r`n") { "`r`n" } else { "`n" }
                $lines = $raw -split "`r?`n"
                $out = New-Object System.Collections.Generic.List[string]
                $inRa = $false
                $foundRa = $false
                foreach ($ln in $lines) {
                    if ($ln -match '^\s*\[(.+?)\]\s*$') {
                        $inRa = ($Matches[1].Trim().ToLowerInvariant() -eq 'retroachievements')
                        $out.Add($ln)
                        if ($inRa) {
                            $foundRa = $true
                            $out.Add('enabled=1')
                            $out.Add('username=' + $acct.username)
                            $out.Add('token=' + $acct.token)
                        }
                        continue
                    }
                    if ($inRa -and $ln -match '^\s*(enabled|username|token)\s*=') { continue }
                    $out.Add($ln)
                }
                if (-not $foundRa) {
                    if ($out.Count -gt 0 -and $out[$out.Count - 1] -ne '') { $out.Add('') }
                    $out.Add('[retroachievements]')
                    $out.Add('enabled=1')
                    $out.Add('username=' + $acct.username)
                    $out.Add('token=' + $acct.token)
                }
                [IO.File]::WriteAllText($cfgPath, ($out -join $nl), (New-Object System.Text.UTF8Encoding($false)))
                if (Copy-LocalToRemote $sh $d.Ro $null $cfgPath 'config.ini' $false) {
                    $configUpdated = $true
                } else {
                    $configNote = 'ra_account.txt copiado, pero no se pudo actualizar config.ini'
                }
            }
        } else {
            $configNote = 'No existe config.ini en la consola; solo se copio ra_account.txt'
        }
    } else {
        $configNote = 'Retro Online esta abierta: pulsa Ajustes > RetroAchievements > Importar desde ra_account.txt (o cierra la app y repite el setup para actualizar config.ini automaticamente).'
    }
    Write-Output ('SETUP_JSON:' + (@{
        ok = $true
        config_updated = $configUpdated
        app_open = ($d.Responder -eq 'retro-online')
        responder = $d.Responder
        username = $acct.username
        note = $configNote
    } | ConvertTo-Json -Compress))
    exit 0
}

$mtp = Find-MtpSwitch $sh
$stageCache = Join-Path $StageRoot 'ra_cache'
$manifestPath = Join-Path $StageRoot 'ra_cache_manifest.json'
$manifest = @{}
if ($Mode -eq 'pull') {
    New-Item -ItemType Directory -Force -Path $stageCache | Out-Null
    $cachePattern = '^(login\.json|pending\.txt|sets_[0-9a-f]{32}\.json|session_[0-9a-f]{32}\.json|unlocks_[0-9a-f]{32}\.txt)$'
    $items = @()
    $remoteNames = @{}
    if (-not $mtp.Cache) {
        Write-Output 'ra_cache no existe todavia en la consola; se creara una cache local vacia.'
    } else {
        foreach ($it in (Get-ChildItemSafe $mtp.Cache)) {
            if ($it.IsFolder) { continue }
            $name = [string]$it.Name
            $low = $name.ToLowerInvariant()
            if ($low.EndsWith('.bin') -or $low.EndsWith('.tmp')) { continue }
            if ($low -notmatch $cachePattern) { continue }
            $size = Get-RemoteSize $it
            if ($size -gt 5MB) { continue }
            $items += $it
            $remoteNames[$name] = $true
        }
    }
    # Mirror the console: drop local cache files that no longer exist remotely.
    foreach ($lf in @(Get-ChildItem -LiteralPath $stageCache -File -ErrorAction SilentlyContinue)) {
        if ($lf.Name.ToLowerInvariant() -match $cachePattern -and -not $remoteNames.ContainsKey($lf.Name)) {
            Remove-Item -LiteralPath $lf.FullName -Force
        }
    }
    if ($mtp.Cache) {
        $total = $items.Count
        Write-Output "ra_cache: $total archivos en la consola"
        $idx = 0
        $copied = 0
        $skipped = 0
        $failed = 0
        foreach ($it in $items) {
            $idx++
            $name = [string]$it.Name
            $dest = Join-Path $stageCache $name
            $size = Get-RemoteSize $it
            $done = $false
            if (Test-Path -LiteralPath $dest) {
                try {
                    $lsize = (Get-Item -LiteralPath $dest).Length
                    if ($size -ge 0 -and $lsize -eq $size) {
                        $skipped++
                        $manifest[$name] = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
                        $done = $true
                    }
                } catch { }
            }
            if (-not $done) {
                if (Copy-RemoteToLocal $sh $it $stageCache $name) {
                    $copied++
                    $manifest[$name] = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
                } else {
                    $failed++
                }
            }
            if (($idx % 20 -eq 0) -or ($idx -eq $total)) {
                Write-Output "ra_cache: $idx/$total ($copied descargados, $skipped sin cambios, $failed errores)"
            }
        }
        Write-Output "ra_cache: $total archivos revisados ($copied descargados, $skipped sin cambios, $failed errores)"
        if ($failed -gt 0) { throw "No se pudieron descargar $failed archivos de ra_cache" }
    }
    $manifest | ConvertTo-Json | Set-Content -LiteralPath $manifestPath -Encoding UTF8
    foreach ($extra in @('ra_account.txt', 'config.ini', 'retro-online.log')) {
        $it = Find-One $mtp.Ro $extra
        if ($it) {
            if (Copy-RemoteToLocal $sh $it $StageRoot $extra) { Write-Output "descargado $extra" }
        }
    }
} else {
    if (-not (Test-Path -LiteralPath $stageCache)) { throw "No existe $stageCache; ejecuta primero la descarga (pull)." }
    if ($mtp.DevPath -notlike '*retro-online-mtp*') {
        throw 'Para subir cambios, cierra la app MTP y abre Retro Online (su servidor MTP permite sobrescribir la cache).'
    }
    if (-not $mtp.Cache) { throw 'ra_cache no existe en la consola; abre Retro Online una vez con RetroAchievements activado.' }
    # Compare against the hashes recorded during the last pull so unchanged
    # cache files are not re-uploaded one by one (important with many games).
    if (Test-Path -LiteralPath $manifestPath) {
        try {
            $loaded = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
            foreach ($p in $loaded.PSObject.Properties) { $manifest[[string]$p.Name] = [string]$p.Value }
        } catch { }
    }
    $pushed = 0
    $skipped = 0
    foreach ($file in (Get-ChildItem -LiteralPath $stageCache -File)) {
        $name = $file.Name
        $low = $name.ToLowerInvariant()
        if ($low.EndsWith('.tmp') -or $low.EndsWith('.bin')) { continue }
        if ($low -notmatch '^(login\.json|pending\.txt|sets_[0-9a-f]{32}\.json|session_[0-9a-f]{32}\.json|unlocks_[0-9a-f]{32}\.txt)$') { continue }
        $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        if ($manifest.ContainsKey($name) -and $manifest[$name] -eq $hash) {
            $skipped++
            continue
        }
        $ok = $false
        for ($attempt = 1; $attempt -le 3 -and -not $ok; $attempt++) {
            if (Copy-LocalToRemote $sh $mtp.Ro $mtp.Cache $file.FullName $name $true) {
                $ok = $true
            } else {
                Start-Sleep -Milliseconds 800
            }
        }
        if ($ok) {
            $pushed++
            $manifest[$name] = $hash
            # Persist after every file so an interrupted push can resume without
            # re-uploading everything already transferred.
            $manifest | ConvertTo-Json | Set-Content -LiteralPath $manifestPath -Encoding UTF8
        } else {
            throw "No se pudo subir $name a la consola"
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $stageCache 'pending.txt'))) {
        # Clear the queue without deleting it: replace it with blank lines.
        # CopyHere takes the file name from the source path, so put the blank
        # file in its own folder named pending.txt.
        if (Find-One $mtp.Cache 'pending.txt') {
            $clearDir = Join-Path $StageRoot 'pending_clear'
            New-Item -ItemType Directory -Force -Path $clearDir | Out-Null
            $emptyPending = Join-Path $clearDir 'pending.txt'
            [IO.File]::WriteAllText($emptyPending, ("`n" * 64))
            if (-not (Copy-LocalToRemote $sh $mtp.Ro $mtp.Cache $emptyPending 'pending.txt' $true)) {
                throw 'No se pudo limpiar pending.txt en la consola'
            }
            $manifest['pending.txt'] = (Get-FileHash -LiteralPath $emptyPending -Algorithm SHA256).Hash
        }
    }
    $manifest | ConvertTo-Json | Set-Content -LiteralPath $manifestPath -Encoding UTF8
    Write-Output "ra_cache: $pushed archivos subidos ($skipped sin cambios)"
}

