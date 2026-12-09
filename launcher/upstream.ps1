# upstream.ps1: the parts of the game the download does not carry, made from the ChronicleTwo project's own files at the
# commit this version was built from: assets\data.zip (its gameplay tables) and scripts\ (its Luau scripts).
# Windows PowerShell 5.1; no git, no compiler. Every file is checked against one digest before anything is written.
#   -From <ChronicleTwo archive .zip | ChronicleTwo folder> -Digest                 prints the digest of those files
#   -From <...> -Make <the mod's folder> -Expect <digest>                             writes assets\data.zip and scripts\
param([Parameter(Mandatory)][string]$From, [string]$Make = '', [string]$Expect = '', [switch]$Digest)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (-not ('Dc2Coop.Seed' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
namespace Dc2Coop {
    public static class Seed {
        // A table as the game's build packs it: the white space outside strings removed.
        public static byte[] Compact(byte[] data) {
            var made = new MemoryStream(data.Length);
            bool text = false;
            for (int i = 0; i < data.Length; i++) {
                byte b = data[i];
                if (text) {
                    made.WriteByte(b);
                    if (b == '\\' && i + 1 < data.Length) made.WriteByte(data[++i]);
                    else if (b == '"') text = false;
                } else if (b != ' ' && b != '\t' && b != '\r' && b != '\n') {
                    made.WriteByte(b);
                    if (b == '"') text = true;
                }
            }
            return made.ToArray();
        }
        // A script with the line ends the build has, whatever a checkout made of them.
        public static byte[] Lines(byte[] data) {
            var made = new MemoryStream(data.Length);
            for (int i = 0; i < data.Length; i++)
                if (data[i] != '\r' || i + 1 >= data.Length || data[i + 1] != '\n') made.WriteByte(data[i]);
            return made.ToArray();
        }
        public static string Sha(byte[] data) {
            using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "").ToLowerInvariant();
        }
        public static string Sum(SortedDictionary<string, byte[]> files) {
            var lines = new StringBuilder();
            foreach (var file in files) lines.Append(file.Key).Append('\t').Append(Sha(file.Value)).Append('\n');
            return Sha(Encoding.UTF8.GetBytes(lines.ToString()));
        }
        public static SortedDictionary<string, byte[]> NewFiles() { return new SortedDictionary<string, byte[]>(StringComparer.Ordinal); }
        static readonly uint[] Table = MakeTable();
        static uint[] MakeTable() {
            var table = new uint[256];
            for (uint n = 0; n < 256; n++) {
                uint c = n;
                for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                table[n] = c;
            }
            return table;
        }
        static uint Crc(byte[] data) {
            uint c = 0xFFFFFFFFu;
            foreach (byte b in data) c = Table[(c ^ b) & 0xFF] ^ (c >> 8);
            return ~c;
        }
        // The tables as an uncompressed zip, which the game's data reader takes.
        public static void Write(string path, SortedDictionary<string, byte[]> files) {
            var names = new List<string>();
            foreach (var name in files.Keys) if (name.StartsWith("gameplay/", StringComparison.Ordinal)) names.Add(name);
            using (var output = new BinaryWriter(File.Create(path))) {
                var index = new BinaryWriter(new MemoryStream());
                foreach (var name in names) {
                    byte[] bytes = files[name], label = Encoding.UTF8.GetBytes(name);
                    uint crc = Crc(bytes), at = (uint)output.BaseStream.Position, size = (uint)bytes.Length;
                    output.Write(0x04034b50u);
                    foreach (ushort field in new ushort[] { 20, 0x800, 0, 0, 33 }) output.Write(field);
                    output.Write(crc); output.Write(size); output.Write(size);
                    output.Write((ushort)label.Length); output.Write((ushort)0); output.Write(label); output.Write(bytes);
                    index.Write(0x02014b50u);
                    foreach (ushort field in new ushort[] { 20, 20, 0x800, 0, 0, 33 }) index.Write(field);
                    index.Write(crc); index.Write(size); index.Write(size);
                    index.Write((ushort)label.Length);
                    foreach (ushort field in new ushort[] { 0, 0, 0, 0 }) index.Write(field);
                    index.Write(0u); index.Write(at); index.Write(label);
                }
                uint start = (uint)output.BaseStream.Position;
                byte[] directory = ((MemoryStream)index.BaseStream).ToArray();
                output.Write(directory);
                output.Write(0x06054b50u); output.Write(0u); output.Write((ushort)names.Count); output.Write((ushort)names.Count);
                output.Write((uint)directory.Length); output.Write(start); output.Write((ushort)0);
            }
        }
    }
}
'@
}

$files = [Dc2Coop.Seed]::NewFiles()
function Add-Upstream([string]$rel, [byte[]]$bytes) {
    if ($rel -match '(^|/)\.\.(/|$)|[:\\]') { throw "a file name that leaves its folder: $rel" }
    if ($rel -cmatch '^port/gameplay/(.+\.json)$') { $files["gameplay/$($Matches[1].ToLowerInvariant())"] = [Dc2Coop.Seed]::Compact($bytes) }
    elseif ($rel -cmatch '^port/src/luau/(.+\.luau)$' -and $rel -cnotmatch '\.d\.luau$') { $files["scripts/$($Matches[1])"] = [Dc2Coop.Seed]::Lines($bytes) }
}
$From = (Resolve-Path -LiteralPath $From).ProviderPath
if (Test-Path -LiteralPath $From -PathType Container) {
    foreach ($part in 'port\gameplay', 'port\src\luau') {
        $dir = Join-Path $From $part
        if (-not (Test-Path -LiteralPath $dir)) { throw "no $part folder in $From (not a ChronicleTwo folder)" }
        foreach ($file in [IO.Directory]::GetFiles($dir, '*', 'AllDirectories')) {
            Add-Upstream ($file.Substring($From.TrimEnd('\').Length + 1) -replace '\\', '/') ([IO.File]::ReadAllBytes($file))
        }
    }
} else {
    $zip = [IO.Compression.ZipFile]::OpenRead($From)
    try {
        foreach ($entry in $zip.Entries) {
            # GitHub's archive holds everything under one folder named for the commit.
            $rel = $entry.FullName -replace '^[^/]+/', ''
            if ($rel -cnotmatch '^port/(gameplay|src/luau)/.*[^/]$') { continue }
            if ($entry.Length -gt 16MB) { throw "an unexpectedly large file in the archive: $rel" }
            $made = New-Object IO.MemoryStream
            $stream = $entry.Open()
            try { $stream.CopyTo($made) } finally { $stream.Dispose() }
            Add-Upstream $rel $made.ToArray()
        }
    } finally { $zip.Dispose() }
}
$sum = [Dc2Coop.Seed]::Sum($files)
if ($Digest) { Write-Output $sum; return }
if (-not $Make -or -not $Expect) { throw 'give -Make and -Expect, or -Digest' }
if ($sum -ne $Expect) { throw "those files are not the ones this version was built from ($($files.Count) read): nothing was written" }
$Make = (Resolve-Path -LiteralPath $Make).ProviderPath
foreach ($name in $files.Keys) {
    if (-not $name.StartsWith('scripts/')) { continue }
    $to = Join-Path $Make ($name -replace '/', '\')
    [void][IO.Directory]::CreateDirectory((Split-Path $to))
    [IO.File]::WriteAllBytes($to, $files[$name])
}
# The scripts compiled beside their source, as our own builds ship them (luau-precompile.exe, the game's own compile level):
# without it, or where it cannot read a path, the game compiles a place's script the first time it is asked for.
$compiler = Join-Path $Make 'luau-precompile.exe'
if (Test-Path -LiteralPath $compiler) {
    foreach ($name in $files.Keys) {
        if (-not $name.StartsWith('scripts/')) { continue }
        $script = Join-Path $Make ($name -replace '/', '\')
        & $compiler -O1 $script "${script}c"
        if ($LASTEXITCODE) { Write-Host 'The scripts could not all be compiled ahead; the game will do it as it goes.'; break }
    }
}
# The tables last and whole: their file is what says the parts are made.
$assets = Join-Path $Make 'assets'
[void][IO.Directory]::CreateDirectory($assets)
$part = Join-Path $assets 'data.zip.part'
[Dc2Coop.Seed]::Write($part, $files)
Move-Item -LiteralPath $part -Destination (Join-Path $assets 'data.zip') -Force
