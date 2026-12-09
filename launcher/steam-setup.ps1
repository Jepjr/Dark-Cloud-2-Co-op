# Dark Cloud 2 Co-op: Steam setup, run by "Set up Steam.bat" beside it, only when the player runs it. Taken from Dark Cloud
# Co-op's launcher\steam-setup.ps1 (debug\notes\reuse.md; its rule, Jep 2026-11-03: nothing about Steam is set up for the
# player, they run this themselves). Jep, 2026-12-09. It asks before it changes anything, No by default (Enter changes
# nothing), and changes one thing at most: Valve's steam_api64.dll, which the mod cannot ship, put beside the game
# (darkchronicle.exe at the top of mods\Dark Cloud 2 Co-op, this script's folder's parent) and nowhere else. On a yes it
# downloads the Steamworks.NET Standalone 2025.164.1 release from GitHub and keeps only a steam_api64.dll whose SHA-256 is that
# release's; anything else is refused and nothing is put beside the game. Spacewar (AppID 480) need not be installed
# (debug\notes\build.md, "Steam's DLL"), so it asks nothing about it; it says whether Steam is running.
# The game says the same in its Steam check (src\transport\steam_check.cpp).
# Test switches (a player never sets them; debug\test\selftest\test_steam_setup.py): DC2_STEAM_SETUP_ANSWERS (the answers in
# order, one letter each, '-' for Enter), DC2_STEAM_SETUP_RUNNING=0|1 (in place of the registry), DC2_STEAM_DLL_URL (a
# file:// URL too), DC2_STEAM_DLL_SHA256, and DC2_CONSENT_MUTATE=default_yes (the twin: Enter means yes).
$ErrorActionPreference = 'Stop'
$game = Split-Path -Parent $PSScriptRoot
$dll = Join-Path $game 'steam_api64.dll'
$url = if ($env:DC2_STEAM_DLL_URL) { $env:DC2_STEAM_DLL_URL } else { 'https://github.com/rlabrecque/Steamworks.NET/releases/download/2025.164.1/Steamworks.NET-Standalone_2025.164.1.zip' }
$want = if ($env:DC2_STEAM_DLL_SHA256) { $env:DC2_STEAM_DLL_SHA256 } else { 'EB17909A76668CF9AE0B92A618A34A50F6C73D3A6787CB4DD8CE36A8B10BFB75' }
$answers = "$env:DC2_STEAM_SETUP_ANSWERS"
$script:answerAt = 0

function Ask([string]$Question) {
    $reply = if ($answers) {
        $c = if ($script:answerAt -lt $answers.Length) { $answers[$script:answerAt] } else { '-' }
        $script:answerAt++
        $r = if ($c -eq '-') { '' } else { "$c" }
        Write-Host "$Question [y/N] $r"
        $r
    } else {
        Read-Host "$Question [y/N]"
    }
    $yes = if ($env:DC2_CONSENT_MUTATE -eq 'default_yes') { $reply -notmatch '^\s*[nN]' } else { $reply -match '^\s*[yY]' }
    Write-Host "  steam-setup: answered $(if ($yes) { 'yes' } else { 'no' })"
    $yes
}

function Test-SteamRunning {
    if ($env:DC2_STEAM_SETUP_RUNNING) { return $env:DC2_STEAM_SETUP_RUNNING -eq '1' }
    try {
        $steamPid = (Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam\ActiveProcess' -Name pid -ErrorAction Stop).pid
        return $steamPid -ne 0 -and [bool](Get-Process -Id $steamPid -ErrorAction SilentlyContinue)
    } catch { return $false }
}

# (.NET's SHA-256, not Get-FileHash: its module may not load when the .bat is started from PowerShell 7)
function Get-Sha256([string]$Path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $file = [IO.File]::OpenRead($Path)
    try { -join ($sha.ComputeHash($file) | ForEach-Object { $_.ToString('X2') }) } finally { $file.Dispose(); $sha.Dispose() }
}

function Get-SteamDll {
    $work = Join-Path $game 'steam-dll-download'
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
    New-Item -ItemType Directory -Force $work | Out-Null
    try {
        $zip = Join-Path $work 'steamworks.zip'
        Write-Host "  steam-setup: fetching $url"
        $proto = if ($env:DC2_STEAM_DLL_URL) { '=https,file' } else { '=https' }
        & "$env:SystemRoot\System32\curl.exe" -L --fail --silent --show-error --max-time 120 --proto $proto --proto-redir '=https' -o $zip $url
        if ($LASTEXITCODE) { throw "the download failed (curl $LASTEXITCODE)" }
        & "$env:SystemRoot\System32\tar.exe" -xf $zip -C $work
        if ($LASTEXITCODE) { throw 'the download was not a zip' }
        # Only Valve's steam_api64.dll of that release: every one in the zip is hashed, one must match.
        $found = $null
        foreach ($f in Get-ChildItem -LiteralPath $work -Recurse -File -Filter 'steam_api64.dll') {
            $hash = Get-Sha256 $f.FullName
            $same = $hash -eq $want
            Write-Host "  steam-setup: $($f.FullName.Substring($work.Length + 1)) SHA-256 $hash$(if ($same) { " (the release's)" })"
            if ($same -and -not $found) { $found = $f.FullName }
        }
        if (-not $found) { throw 'the download was not the expected file' }
        Copy-Item -LiteralPath $found -Destination $dll -Force
        Write-Host "  steam-setup: fetched: $dll"
    } finally {
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    }
}

Write-Host 'Dark Cloud 2 Co-op: Steam setup'
Write-Host 'Steam joins need Steam running and Valve''s steam_api64.dll beside the game. Other ways to play need neither.'
Write-Host ''
# Beside the game in the player's install only: the folder holding darkchronicle.exe and the mod's mod.json (never a build
# folder or a checkout of the repository, where the DLL must not go).
if (-not (Test-Path -LiteralPath (Join-Path $game 'darkchronicle.exe')) -or -not (Test-Path -LiteralPath (Join-Path $game 'mod.json'))) {
    Write-Host "  steam-setup: refused: $game is not the mod's install (no darkchronicle.exe and mod.json there)"
    Write-Host 'This is not where the game is installed: run "Set up Steam.bat" from the mod''s launcher folder. Nothing was changed.'
    exit 1
}
$running = Test-SteamRunning
Write-Host "  steam-setup: Steam running $(if ($running) { 'yes' } else { 'no' }), steam_api64.dll $(if (Test-Path -LiteralPath $dll) { 'yes' } else { 'no' })"

if (Test-Path -LiteralPath $dll) {
    Write-Host 'steam_api64.dll: already beside the game.'
} elseif (Ask 'steam_api64.dll: download it from GitHub (Steamworks.NET 2025.164.1, about 0.5 MB)?') {
    try { Get-SteamDll; Write-Host 'steam_api64.dll: done.' } catch { Write-Host "  steam-setup: fetch failed: $_"; Write-Host "steam_api64.dll: $_. Nothing was changed." }
} else {
    Write-Host 'steam_api64.dll: not downloaded. You can also put it beside darkchronicle.exe yourself.'
}

if (-not $running) { Write-Host 'Steam is not running: start Steam and sign in before playing over Steam.' }
Write-Host '  steam-setup: done'
