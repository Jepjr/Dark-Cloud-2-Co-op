# Run by "Play Dark Cloud 2 Co-op.bat" (the mod folder's top; this file is in launcher\). DC1's launcher\launcher.cpp, for DC2:
# the disc is read once into this folder (disc\), saves and settings stay in this folder, never in the plain port's own places.
# A disc is told by the boot file its SYSTEM.CNF names; only Dark Cloud 2 (USA) and Dark Chronicle (Europe) are taken.
# Test switches (the selftest alone): DC2_PLAY_TEST (no window or pause), DC2_PLAY_ISO (the image, no file picker),
# DC2_PLAY_EXTRACTOR (stands for dc2data.exe), DC2_PLAY_NOSTART (the game is not started), DC2_PLAY_BADGES (the answer
# to the badges' question).
$ErrorActionPreference = 'Stop'
$mod = Split-Path -Parent $PSScriptRoot
# The disc's data: this folder's own (made below when there is none), else an install's that this folder is in the mods\ of: USA, then PAL.
function Test-Data([string]$at) { (Test-Path -LiteralPath "$at.json") -and (Test-Path -LiteralPath "$at.zip") }
$own = Join-Path $mod 'disc\data'
$root = Split-Path -Parent $mod
if ($root) { $root = Split-Path -Parent $root }   # ('' above a drive's own folder)
$data = @($own) + @(if ($root) { 'usa', 'pal' | ForEach-Object { Join-Path $root "$_\data" } }) | Where-Object { Test-Data $_ } | Select-Object -First 1
if (-not $data) { $data = $own }

function Stop-Here([string]$why) { Write-Host ''; Write-Host $why; exit 1 }

# The text of SYSTEM.CNF from an ISO 9660 image's root folder; '' when this is no such image.
function Get-BootText([string]$iso) {
    $fs = [IO.File]::Open($iso, 'Open', 'Read', 'Read')
    try {
        function Read-Here([long]$at, [int]$n) {
            $b = New-Object byte[] $n; $fs.Position = $at; $k = 0
            while ($k -lt $n) { $r = $fs.Read($b, $k, $n - $k); if ($r -le 0) { return $null }; $k += $r }
            return , $b
        }
        $pvd = Read-Here (16 * 2048) 2048
        if ($null -eq $pvd -or [Text.Encoding]::ASCII.GetString($pvd, 1, 5) -ne 'CD001') { return '' }
        $dir = Read-Here ([long][BitConverter]::ToUInt32($pvd, 158) * 2048) ([Math]::Min([BitConverter]::ToUInt32($pvd, 166), 1MB))
        if ($null -eq $dir) { return '' }
        $i = 0
        while ($i + 34 -lt $dir.Length) {
            if ($dir[$i] -eq 0) { $i = ([int][Math]::Floor($i / 2048) + 1) * 2048; continue }
            $name = [Text.Encoding]::ASCII.GetString($dir, $i + 33, $dir[$i + 32]) -replace ';\d+$', ''
            if ($name -ieq 'SYSTEM.CNF') {
                $text = Read-Here ([long][BitConverter]::ToUInt32($dir, $i + 2) * 2048) ([Math]::Min([BitConverter]::ToUInt32($dir, $i + 10), 4096))
                if ($null -eq $text) { return '' }
                return [Text.Encoding]::ASCII.GetString($text)
            }
            $i += $dir[$i]
        }
        return ''
    } finally { $fs.Dispose() }
}

if (-not (Test-Path -LiteralPath (Join-Path $mod 'darkchronicle.exe'))) { Stop-Here "The game is not in $mod. Unzip the whole download again." }

# The download carries no file of the game's: its tables and scripts are made here from the ChronicleTwo project's own, after a
# yes (DC1's setup, which fetches Chronicle at its pinned commit after saying so). launcher\upstream.txt: the commit, the digest.
if (-not ((Test-Path -LiteralPath (Join-Path $mod 'assets\data.zip')) -and (Test-Path -LiteralPath (Join-Path $mod 'scripts')))) {
    $pin, $sum = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'upstream.txt')
    $url = "https://github.com/TheMoonPeople/ChronicleTwo/archive/$pin.zip"
    Write-Host 'This download is missing two parts of the game: its gameplay tables and its scripts. They are not ours to hand out.'
    Write-Host "They can be downloaded now from the public ChronicleTwo project on GitHub, at commit $($pin.Substring(0, 8)):"
    Write-Host "  $url"
    Write-Host 'The download is about 27 MB and about 150 MB of it is kept unpacked in this folder.'
    Write-Host 'If you already have a ChronicleTwo folder at that commit, type its path instead and nothing is downloaded.'
    $answer = if ($env:DC2_PLAY_TEST) { "$env:DC2_PLAY_ANSWER" } else { Read-Host 'Download them? Type y for yes (Enter is no)' }
    $answer = $answer.Trim().Trim('"')
    $fetched = ''
    if ($answer -match '^(y|yes)$') {
        $fetched = Join-Path $mod 'chronicletwo.zip'
        Write-Host 'Downloading.'
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = 'SilentlyContinue'
        try { Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $fetched }
        catch { Stop-Here "The download failed: $($_.Exception.Message)`nStart this again when it works, or type a ChronicleTwo folder's path." }
        $from = $fetched
    } elseif ($answer -and (Test-Path -LiteralPath $answer)) { $from = $answer }
    else { Stop-Here 'Nothing was downloaded and nothing was changed. The game cannot start without these two parts.' }
    Write-Host 'Making them. This takes a minute.'
    try { & (Join-Path $PSScriptRoot 'upstream.ps1') -From $from -Make $mod -Expect $sum }
    catch { Stop-Here "They could not be made: $($_.Exception.Message)" }
    finally { if ($fetched -and (Test-Path -LiteralPath $fetched)) { Remove-Item -LiteralPath $fetched -Force } }
}

if (-not (Test-Data $data)) {
    $iso = $env:DC2_PLAY_ISO
    if (-not $iso -and -not $env:DC2_PLAY_TEST) {
        Write-Host 'First start: choose your own Dark Cloud 2 (USA) or Dark Chronicle (Europe) disc image (.iso).'
        Add-Type -AssemblyName System.Windows.Forms
        $pick = New-Object System.Windows.Forms.OpenFileDialog
        $pick.Title = 'Your Dark Cloud 2 disc image'; $pick.Filter = 'Disc images (*.iso)|*.iso'
        if ($pick.ShowDialog() -eq 'OK') { $iso = $pick.FileName }
    }
    if (-not $iso) { Stop-Here 'No disc image chosen. Nothing was changed.' }
    if (-not (Test-Path -LiteralPath $iso -PathType Leaf)) { Stop-Here "There is no file $iso." }
    $boot = Get-BootText $iso
    $disc = if ($boot -match 'SCUS_972\.13') { 'USA' } elseif ($boot -match 'SCES_511\.90') { 'Europe' } else { '' }
    if (-not $disc) {
        $found = if ($boot -match 'cdrom0:\\?([A-Z]{4}_\d{3}\.\d{2})') { "It is the disc $($Matches[1])." } else { 'It is not a PlayStation 2 disc image.' }
        Stop-Here "That disc cannot be used. $found`nThe game needs Dark Cloud 2 (USA, SCUS-97213) or Dark Chronicle (Europe, SCES-51190)."
    }
    Write-Host "Dark Cloud 2, the $disc disc. Both players need the same one."
    Write-Host 'Reading your disc. This takes a few minutes and happens once.'
    New-Item -ItemType Directory -Force (Split-Path $data) | Out-Null
    $extractor = if ($env:DC2_PLAY_EXTRACTOR) { $env:DC2_PLAY_EXTRACTOR } else { Join-Path $mod 'dc2data.exe' }
    & $extractor extract $iso $data
    if ($LASTEXITCODE) { Stop-Here 'The disc could not be read (see the lines above). Your disc image was not changed.' }
}

# A new player's first window is windowed (DC1's launcher): written only when there is no config.json.
$config = Join-Path $mod 'config.json'
if (-not (Test-Path -LiteralPath $config)) {
    [IO.File]::WriteAllText($config, "{`n    `"video`": {`n        `"fullscreen`": false,`n        `"width`": 960,`n        `"height`": 720`n    }`n}`n")
}
# A download with a second exe asks which to start, and keeps the answer (DC1's release\setup.ps1 Ask: [y/N], Enter keeps
# the default); without badges until the player says otherwise.
$exe = 'darkchronicle.exe'
if (Test-Path -LiteralPath (Join-Path $mod 'darkchronicle-badges.exe')) {
    $kept = Join-Path $mod 'badges.txt'
    $on = (Test-Path -LiteralPath $kept) -and "$(Get-Content -LiteralPath $kept -TotalCount 1)".Trim() -eq 'on'
    $question = "Play with Monster Badges? Both players need the same answer. $(if ($on) { '[Y/n]' } else { '[y/N]' })"
    $answer = if ($env:DC2_PLAY_TEST) { Write-Host $question; "$env:DC2_PLAY_BADGES" } else { Read-Host $question }
    $on = if ($on) { $answer -notmatch '^\s*[nN]' } else { $answer -match '^\s*[yY]' }
    [IO.File]::WriteAllText($kept, "$(if ($on) { 'on' } else { 'off' })`n")
    if ($on) { $exe = 'darkchronicle-badges.exe' }
}
$gameArgs = "--data `"$data`" --save `"$(Join-Path $mod 'saves')`""
if ($env:DC2_PLAY_TEST) { Write-Host "start: $exe $gameArgs" }
# The game's own lines go to log.txt, the last three starts kept (DC1's launcher); a desync's files go beside it.
if (-not $env:DC2_PLAY_NOSTART) {
    foreach ($n in 2, 1) {
        $from = Join-Path $mod $(if ($n -eq 1) { 'log.txt' } else { "log.$n.txt" })
        if (Test-Path -LiteralPath $from) { Move-Item -LiteralPath $from -Destination (Join-Path $mod "log.$($n + 1).txt") -Force }
    }
    $game = Join-Path $mod $exe
    $log = Join-Path $mod 'log.txt'
    if ($mod -match '[\[\]]') {   # (Start-Process reads [ ] in a path as a pattern: no start, or no log)
        $info = New-Object Diagnostics.ProcessStartInfo (Join-Path $env:SystemRoot 'System32\cmd.exe')
        $info.Arguments = "/d /v:off /s /c `"`"$game`" $gameArgs 2>`"$log`"`""
        $info.WorkingDirectory = $mod; $info.UseShellExecute = $false
        [void][Diagnostics.Process]::Start($info)
    } else {
        Start-Process -FilePath $game -WorkingDirectory $mod -RedirectStandardError $log -ArgumentList $gameArgs
    }
}
exit 0
