# Checks that the signed Burn engine is the engine of this bundle.
#
# The workflow sends the engine to SignPath with the file name DIME-Universal.exe, because SignPath puts the file name
# into the signature, and Windows shows it in the UAC window. The complete bundle has the same file name. So this
# script compares the content of the file from SignPath with the file that the workflow sent.
#
# A signature changes only three parts of an EXE file: the checksum, the address of the signature, and the end of the
# file. The script compares the size and the SHA-256 value of all other parts.
#
# Use:
#   pwsh -File scripts/check_burn_engine.ps1 -Unsigned <file> -Signed <file> [-Bundle <file>]
#   -Unsigned  The engine before the signature.
#   -Signed    The engine from SignPath.
#   -Bundle    Also make the engine again from this bundle, as Burn does when it starts. It must be equal to the
#              signed engine. "wix burn detach" does not put the address of the signature back.
param(
    [Parameter(Mandatory)][string]$Unsigned,
    [Parameter(Mandatory)][string]$Signed,
    [string]$Bundle = ''
)
$ErrorActionPreference = 'Stop'

$sha = [Security.Cryptography.SHA256]::Create()

function Get-Hash([byte[]]$Bytes, [int]$Size) { [BitConverter]::ToString($sha.ComputeHash($Bytes, 0, $Size)).Replace('-', '') }

# The bytes of an EXE file, and the places of its checksum, of the entry for its signature, and of its section table.
function Read-Program([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Path).Path)
    $header = [BitConverter]::ToInt32($bytes, 0x3C)
    if ([BitConverter]::ToUInt32($bytes, $header) -ne 0x4550) { throw "$Path is not an EXE file." }
    $optional = $header + 24
    # The directory table starts at byte 96 in a 32-bit file and at byte 112 in a 64-bit file. The signature is entry 4.
    $table = if ([BitConverter]::ToUInt16($bytes, $optional) -eq 0x20B) { 112 } else { 96 }
    [pscustomobject]@{
        Bytes = $bytes; Checksum = $optional + 64; Entry = $optional + $table + 32
        Sections = $optional + [BitConverter]::ToUInt16($bytes, $header + 20); Count = [BitConverter]::ToUInt16($bytes, $header + 6)
    }
}

# The content without the signature: the size, the SHA-256 value, and the place and size of the signature.
function Get-EngineContent([string]$Path, [int]$Size) {
    $program = Read-Program $Path
    $bytes = $program.Bytes
    $start = [BitConverter]::ToInt32($bytes, $program.Entry)
    $length = [BitConverter]::ToInt32($bytes, $program.Entry + 4)
    [Array]::Clear($bytes, $program.Checksum, 4)
    [Array]::Clear($bytes, $program.Entry, 8)
    if (-not $Size) { $Size = $bytes.Length }
    if ($bytes.Length -lt $Size) { throw "$Path has only $($bytes.Length) bytes. The engine has $Size bytes." }
    [pscustomobject]@{ Size = $bytes.Length; Start = $start; Length = $length; Hash = Get-Hash $bytes $Size }
}

# The SHA-256 value of the engine that Burn makes from a bundle. The section .wixburn keeps the checksum of the signed
# engine at byte 28, and the address and the size of its signature at bytes 32 and 36.
function Get-BundledEngineHash([string]$Path) {
    $program = Read-Program $Path
    $bytes = $program.Bytes
    for ($i = 0; $i -lt $program.Count; $i++) {
        $section = $program.Sections + 40 * $i
        if ([Text.Encoding]::ASCII.GetString($bytes, $section, 8) -ne '.wixburn') { continue }
        $burn = [BitConverter]::ToInt32($bytes, $section + 20)
        $size = [BitConverter]::ToInt32($bytes, $burn + 32) + [BitConverter]::ToInt32($bytes, $burn + 36)
        if (-not $size) { throw "The engine in $Path has no signature." }
        [Array]::Copy($bytes, $burn + 28, $bytes, $program.Checksum, 4)
        [Array]::Copy($bytes, $burn + 32, $bytes, $program.Entry, 8)
        [Array]::Clear($bytes, $burn + 28, 12)
        return Get-Hash $bytes $size
    }
    throw "$Path is not a Burn bundle."
}

$before = Get-EngineContent $Unsigned 0
if ($before.Length) { throw "$Unsigned has a signature already." }
$after = Get-EngineContent $Signed $before.Size
Write-Host "Engine before the signature: $($before.Size) bytes, content $($before.Hash)"
Write-Host "Engine from SignPath:        $($after.Size) bytes, content $($after.Hash), signature $($after.Length) bytes"
if (-not $after.Length) { throw "$Signed has no signature." }
# The signature starts at a multiple of 8 bytes, directly after the content, and it ends the file.
$gap = $after.Start - $before.Size
if ($gap -lt 0 -or $gap -gt 7 -or $after.Start + $after.Length -ne $after.Size) { throw "$Signed has more content than the engine." }
if ($after.Hash -ne $before.Hash) { throw "$Signed is a different file." }

if ($Bundle) {
    if ((Get-BundledEngineHash $Bundle) -ne (Get-FileHash -LiteralPath $Signed).Hash) { throw "The engine in $Bundle is not the signed engine." }
    Write-Host 'The bundle contains the signed engine.'
}
Write-Host 'The engine is correct.'
