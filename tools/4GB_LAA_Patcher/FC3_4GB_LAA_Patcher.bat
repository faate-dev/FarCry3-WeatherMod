<# :
@echo off
setlocal
title Far Cry 3 - 4GB LAA Patcher (Weather Mod v1.0)
set "FC3_BAT_SELF=%~f0"
set "FC3_BAT_DIR=%~dp0"
set "FC3_BAT_ARG=%~1"
powershell -NoProfile -ExecutionPolicy Bypass -Command "& ([ScriptBlock]::Create([IO.File]::ReadAllText($env:FC3_BAT_SELF)))"
exit /b %errorlevel%
#>

$ErrorActionPreference = 'Stop'

# ============================================================================
# Far Cry 3 - 4GB Large Address Aware (LAA) Patcher + Auto-Backup
# Pure Windows Batch + PowerShell (zero third-party binaries).
# Safely sets IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020) in PE32 Characteristics,
# recalculates OptionalHeader.CheckSum, and preserves an untouched .bak copy.
# ============================================================================

$TargetExeNames = @('farcry3_d3d11.exe', 'farcry3.exe')

function Test-IsAdmin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p  = New-Object Security.Principal.WindowsPrincipal($id)
    return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Test-DirWritable([string]$dirPath) {
    $probe = Join-Path $dirPath ('.fc3_laa_write_test_' + [Guid]::NewGuid().ToString('N') + '.tmp')
    try {
        [IO.File]::WriteAllText($probe, 'ok')
        Remove-Item -LiteralPath $probe -Force -ErrorAction SilentlyContinue
        return $true
    } catch {
        return $false
    }
}

function Resolve-Fc3BinDir([string]$rawInput) {
    if ([string]::IsNullOrWhiteSpace($rawInput)) { return $null }
    $p = $rawInput.Trim().Trim('"').Trim("'")
    if ([string]::IsNullOrWhiteSpace($p)) { return $null }
    if (Test-Path -LiteralPath $p -PathType Leaf) {
        $p = Split-Path -Parent $p
    }
    if (-not (Test-Path -LiteralPath $p -PathType Container)) { return $null }
    if (Test-Path -LiteralPath (Join-Path $p 'farcry3_d3d11.exe') -PathType Leaf) { return $p }
    if (Test-Path -LiteralPath (Join-Path $p 'farcry3.exe') -PathType Leaf) { return $p }
    $subBin = Join-Path $p 'bin'
    if ((Test-Path -LiteralPath (Join-Path $subBin 'farcry3_d3d11.exe') -PathType Leaf) -or
        (Test-Path -LiteralPath (Join-Path $subBin 'farcry3.exe') -PathType Leaf)) {
        return $subBin
    }
    return $null
}

function Find-Fc3BinAuto {
    $candidates = New-Object System.Collections.Generic.List[string]

    # 1. Explicit CLI argument or script folder
    if (-not [string]::IsNullOrWhiteSpace($env:FC3_BAT_ARG)) {
        $candidates.Add($env:FC3_BAT_ARG)
    }
    if (-not [string]::IsNullOrWhiteSpace($env:FC3_BAT_DIR)) {
        $candidates.Add($env:FC3_BAT_DIR)
        $candidates.Add((Join-Path $env:FC3_BAT_DIR 'bin'))
    }

    # 2. Steam Registry + libraryfolders.vdf (supports C:, D:, E:, etc.)
    $steamRoots = New-Object System.Collections.Generic.List[string]
    foreach ($rk in @(
        'HKCU:\Software\Valve\Steam',
        'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam',
        'HKLM:\SOFTWARE\Valve\Steam'
    )) {
        try {
            $props = Get-ItemProperty -Path $rk -ErrorAction SilentlyContinue
            foreach ($propName in @('SteamPath', 'InstallPath')) {
                if ($props.$propName) {
                    $sp = ($props.$propName -replace '/', '\').TrimEnd('\')
                    if ($sp -and -not $steamRoots.Contains($sp)) { $steamRoots.Add($sp) }
                }
            }
        } catch {}
    }

    foreach ($sr in $steamRoots) {
        $candidates.Add((Join-Path $sr 'steamapps\common\Far Cry 3\bin'))
        $vdf = Join-Path $sr 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf -PathType Leaf) {
            try {
                $txt = [IO.File]::ReadAllText($vdf)
                $matches = [regex]::Matches($txt, '"path"\s+"([^"]+)"')
                foreach ($m in $matches) {
                    $lib = ($m.Groups[1].Value -replace '\\\\', '\').TrimEnd('\')
                    if ($lib) {
                        $candidates.Add((Join-Path $lib 'steamapps\common\Far Cry 3\bin'))
                    }
                }
            } catch {}
        }
    }

    # 3. Ubisoft Connect Registry (AppID 46 = Far Cry 3)
    foreach ($rk in @(
        'HKLM:\SOFTWARE\WOW6432Node\Ubisoft\Launcher\Installs\46',
        'HKLM:\SOFTWARE\Ubisoft\Launcher\Installs\46'
    )) {
        try {
            $props = Get-ItemProperty -Path $rk -ErrorAction SilentlyContinue
            if ($props.InstallDir) {
                $ud = ($props.InstallDir -replace '/', '\').TrimEnd('\')
                $candidates.Add((Join-Path $ud 'bin'))
                $candidates.Add($ud)
            }
        } catch {}
    }

    # 4. Common fallback paths
    foreach ($fb in @(
        'C:\Program Files (x86)\Steam\steamapps\common\Far Cry 3\bin',
        'C:\Program Files\Steam\steamapps\common\Far Cry 3\bin',
        'C:\Program Files (x86)\Ubisoft\Ubisoft Game Launcher\games\Far Cry 3\bin',
        'D:\SteamLibrary\steamapps\common\Far Cry 3\bin',
        'E:\SteamLibrary\steamapps\common\Far Cry 3\bin'
    )) {
        $candidates.Add($fb)
    }

    foreach ($c in $candidates) {
        $resolved = Resolve-Fc3BinDir $c
        if ($resolved) { return $resolved }
    }
    return $null
}

function Get-PeCheckSum([byte[]]$bytes, [int]$csumOff) {
    [uint64]$sum = 0
    $len = $bytes.Length
    for ($i = 0; $i -lt $len; $i += 2) {
        if ($i -eq $csumOff -or $i -eq ($csumOff + 2)) { continue }
        [uint32]$w = $bytes[$i]
        if (($i + 1) -lt $len) { $w = $w -bor ([uint32]$bytes[$i + 1] -shl 8) }
        $sum += $w
        $sum = ($sum -band 0xFFFF) + ($sum -shr 16)
    }
    $sum = ($sum -band 0xFFFF) + ($sum -shr 16)
    return [uint32]($sum + [uint64]$len)
}

function Get-PeInfo([string]$exePath) {
    if (-not (Test-Path -LiteralPath $exePath -PathType Leaf)) {
        return @{ Exists = $false }
    }
    $b = [IO.File]::ReadAllBytes($exePath)
    if ($b.Length -lt 0x100 -or $b[0] -ne 0x4D -or $b[1] -ne 0x5A) {
        return @{ Exists = $true; Valid = $false; Error = 'Not a valid MZ executable' }
    }
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    if ($pe -lt 0 -or ($pe + 96) -gt $b.Length) {
        return @{ Exists = $true; Valid = $false; Error = 'Invalid PE header offset' }
    }
    if ($b[$pe] -ne 0x50 -or $b[$pe + 1] -ne 0x45 -or $b[$pe + 2] -ne 0 -or $b[$pe + 3] -ne 0) {
        return @{ Exists = $true; Valid = $false; Error = 'Missing PE signature' }
    }
    $machine = [BitConverter]::ToUInt16($b, $pe + 4)
    $chars   = [BitConverter]::ToUInt16($b, $pe + 22)
    $magic   = [BitConverter]::ToUInt16($b, $pe + 24)
    $csum    = [BitConverter]::ToUInt32($b, $pe + 88)

    if ($machine -ne 0x014C -or $magic -ne 0x010B) {
        return @{ Exists = $true; Valid = $false; Error = ('Not a 32-bit PE32 binary (Machine=0x{0:X4}, Magic=0x{1:X4})' -f $machine, $magic) }
    }

    $bakPath = $exePath + '.bak'
    return @{
        Exists    = $true
        Valid     = $true
        Path      = $exePath
        BakPath   = $bakPath
        HasBackup = (Test-Path -LiteralPath $bakPath -PathType Leaf)
        PeOffset  = $pe
        Chars     = $chars
        IsLAA     = (($chars -band 0x0020) -ne 0)
        CheckSum  = $csum
        Size      = $b.Length
    }
}

function Test-Fc3Running {
    $procs = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'farcry3*' }
    return ($null -ne $procs -and @($procs).Count -gt 0)
}

function Apply-LaaPatch([string]$exePath) {
    $name = Split-Path -Leaf $exePath
    $info = Get-PeInfo $exePath
    if (-not $info.Exists) {
        Write-Host ("  [SKIP] {0} not found in this folder." -f $name) -ForegroundColor DarkGray
        return
    }
    if (-not $info.Valid) {
        Write-Host ("  [FAIL] {0}: {1}" -f $name, $info.Error) -ForegroundColor Red
        return
    }
    if ($info.IsLAA) {
        Write-Host ("  [OK]   {0}: 4GB LAA is ALREADY enabled (Characteristics=0x{1:X4}). No changes made." -f $name, $info.Chars) -ForegroundColor Green
        return
    }

    # Step 1: Create verified backup (never overwrites an existing .bak)
    $bakPath = $info.BakPath
    $origHash = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
    if (-not (Test-Path -LiteralPath $bakPath -PathType Leaf)) {
        Copy-Item -LiteralPath $exePath -Destination $bakPath -Force
        $bakHash = (Get-FileHash -LiteralPath $bakPath -Algorithm SHA256).Hash
        if ($bakHash -ne $origHash) {
            throw ("Backup verification failed for {0}. Aborting patch." -f $name)
        }
        Write-Host ("  [BAK]  Created verified backup: {0}" -f (Split-Path -Leaf $bakPath)) -ForegroundColor Cyan
    } else {
        Write-Host ("  [BAK]  Keeping existing backup untouched: {0}" -f (Split-Path -Leaf $bakPath)) -ForegroundColor Cyan
    }

    # Step 2: Set IMAGE_FILE_LARGE_ADDRESS_AWARE (0x0020) and recalculate PE CheckSum
    $bytes = [IO.File]::ReadAllBytes($exePath)
    $pe = $info.PeOffset
    $newChars = [uint16]($info.Chars -bor 0x0020)
    $charsBytes = [BitConverter]::GetBytes($newChars)
    $bytes[$pe + 22] = $charsBytes[0]
    $bytes[$pe + 23] = $charsBytes[1]

    if ($info.CheckSum -ne 0) {
        $newCsum = Get-PeCheckSum $bytes ($pe + 88)
        $csumBytes = [BitConverter]::GetBytes($newCsum)
        for ($k = 0; $k -lt 4; $k++) {
            $bytes[$pe + 88 + $k] = $csumBytes[$k]
        }
    }

    [IO.File]::WriteAllBytes($exePath, $bytes)

    # Step 3: Re-read from disk to confirm
    $verify = Get-PeInfo $exePath
    if (-not $verify.Valid -or -not $verify.IsLAA) {
        throw ("Post-patch verification failed for {0}." -f $name)
    }
    Write-Host ("  [DONE] {0}: 4GB LAA ENABLED (0x{1:X4} -> 0x{2:X4}, CheckSum=0x{3:X8})." -f $name, $info.Chars, $verify.Chars, $verify.CheckSum) -ForegroundColor Green
}

function Restore-LaaBackup([string]$exePath) {
    $name = Split-Path -Leaf $exePath
    $bakPath = $exePath + '.bak'
    if (-not (Test-Path -LiteralPath $bakPath -PathType Leaf)) {
        Write-Host ("  [SKIP] No backup file ({0}.bak) found." -f $name) -ForegroundColor DarkGray
        return
    }
    $bakHash = (Get-FileHash -LiteralPath $bakPath -Algorithm SHA256).Hash
    Copy-Item -LiteralPath $bakPath -Destination $exePath -Force
    $restoredHash = (Get-FileHash -LiteralPath $exePath -Algorithm SHA256).Hash
    if ($restoredHash -ne $bakHash) {
        throw ("Restore verification failed for {0}." -f $name)
    }
    $v = Get-PeInfo $exePath
    $laaTxt = if ($v.Valid -and $v.IsLAA) { 'ENABLED' } else { 'DISABLED (Vanilla)' }
    Write-Host ("  [DONE] Restored {0} from backup (LAA: {1}). Backup .bak kept safely." -f $name, $laaTxt) -ForegroundColor Green
}

function Request-Elevation([string]$currentBinDir) {
    Write-Host ''
    Write-Host '  Administrator permission is required to modify files in this folder.' -ForegroundColor Yellow
    $ans = Read-Host '  Relaunch as Administrator now? [Y/N]'
    if ($ans -match '^[Yy]') {
        $argStr = '/c ""' + $env:FC3_BAT_SELF + '" "' + $currentBinDir + '""'
        try {
            Start-Process -FilePath 'cmd.exe' -ArgumentList $argStr -Verb RunAs
            exit 0
        } catch {
            Write-Host '  Elevation was cancelled by user.' -ForegroundColor Red
        }
    }
}

function Show-Header([string]$binDir) {
    Clear-Host
    Write-Host '====================================================================' -ForegroundColor Cyan
    Write-Host '   FAR CRY 3 - 4GB LARGE ADDRESS AWARE (LAA) PATCHER + BACKUP' -ForegroundColor Cyan
    Write-Host '   FC3 Weather Mod v1.0 (Pure Windows Tool - Zero External EXEs)' -ForegroundColor DarkCyan
    Write-Host '====================================================================' -ForegroundColor Cyan
    Write-Host ''
    $adminTxt = if (Test-IsAdmin) { 'Administrator' } else { 'Standard User' }
    Write-Host ("  Mode   : {0}" -f $adminTxt) -ForegroundColor Gray
    if ($binDir) {
        Write-Host ("  Folder : {0}" -f $binDir) -ForegroundColor White
    } else {
        Write-Host '  Folder : Not found automatically (press [3] to select manually)' -ForegroundColor Yellow
    }
    Write-Host ''

    if ($binDir) {
        foreach ($exe in $TargetExeNames) {
            $p = Join-Path $binDir $exe
            $info = Get-PeInfo $p
            if (-not $info.Exists) { continue }
            if (-not $info.Valid) {
                Write-Host ("  {0,-18} : INVALID ({1})" -f $exe, $info.Error) -ForegroundColor Red
                continue
            }
            Write-Host ("  {0,-18} : " -f $exe) -NoNewline
            if ($info.IsLAA) {
                Write-Host '4GB LAA ENABLED ' -ForegroundColor Green -NoNewline
            } else {
                Write-Host '4GB LAA DISABLED (2GB Limit) ' -ForegroundColor Yellow -NoNewline
            }
            if ($info.HasBackup) {
                Write-Host '| Backup: YES (.bak)' -ForegroundColor Cyan
            } else {
                Write-Host '| Backup: None' -ForegroundColor DarkGray
            }
        }
    }
    Write-Host ''
    Write-Host '--------------------------------------------------------------------' -ForegroundColor DarkGray
    Write-Host '  [1] Apply 4GB LAA Patch + Auto-Backup'
    Write-Host '  [2] Restore Original Backup (.bak)'
    Write-Host '  [3] Select Another Game Folder'
    Write-Host '  [4] Exit'
    Write-Host '--------------------------------------------------------------------' -ForegroundColor DarkGray
}

# ============================================================================
# Non-Interactive CLI Support (for automated verification / scripting)
# ============================================================================
if ($env:FC3_LAA_AUTO -eq 'PATCH' -or $env:FC3_LAA_AUTO -eq 'RESTORE') {
    $autoDir = Resolve-Fc3BinDir $env:FC3_BAT_ARG
    if (-not $autoDir) { Write-Error 'Invalid target folder.'; exit 1 }
    foreach ($exe in $TargetExeNames) {
        $p = Join-Path $autoDir $exe
        if (Test-Path -LiteralPath $p -PathType Leaf) {
            if ($env:FC3_LAA_AUTO -eq 'PATCH') { Apply-LaaPatch $p }
            else { Restore-LaaBackup $p }
        }
    }
    exit 0
}

# ============================================================================
# Main Interactive Loop
# ============================================================================
$binDir = Find-Fc3BinAuto

while ($true) {
    Show-Header $binDir
    $choice = Read-Host '  Choose an option [1-4]'

    if ($choice -eq '4' -or $choice -match '^[Qq]') {
        break
    }

    if ($choice -eq '3') {
        Write-Host ''
        Write-Host '  Paste or drag-and-drop your Far Cry 3 folder, bin folder, or farcry3_d3d11.exe:' -ForegroundColor Cyan
        $raw = Read-Host '  Path'
        $resolved = Resolve-Fc3BinDir $raw
        if ($resolved) {
            $binDir = $resolved
            Write-Host ("  Found: {0}" -f $binDir) -ForegroundColor Green
        } else {
            Write-Host '  Could not find farcry3_d3d11.exe or farcry3.exe in that path.' -ForegroundColor Red
            Start-Sleep -Seconds 2
        }
        continue
    }

    if ($choice -eq '1' -or $choice -eq '2') {
        if (-not $binDir) {
            Write-Host ''
            Write-Host '  No Far Cry 3 folder selected yet. Use option [3] first.' -ForegroundColor Yellow
            Read-Host '  Press Enter to continue'
            continue
        }
        if (Test-Fc3Running) {
            Write-Host ''
            Write-Host '  Far Cry 3 is currently running. Close the game first and try again.' -ForegroundColor Red
            Read-Host '  Press Enter to continue'
            continue
        }
        if (-not (Test-DirWritable $binDir)) {
            Request-Elevation $binDir
            Read-Host '  Press Enter to continue'
            continue
        }

        Write-Host ''
        try {
            foreach ($exe in $TargetExeNames) {
                $p = Join-Path $binDir $exe
                if ($choice -eq '1') {
                    Apply-LaaPatch $p
                } else {
                    Restore-LaaBackup $p
                }
            }
        } catch {
            Write-Host ("  [ERROR] {0}" -f $_.Exception.Message) -ForegroundColor Red
        }
        Write-Host ''
        Read-Host '  Press Enter to return to menu'
    }
}
