# Checks the files of a release before and after SignPath signs them.
#
# SignPath refuses a file if its product name or version is different from the artifact configuration
# in installer/signpath. This script finds such a file before the signing request.
#
# Use:
#   pwsh -File scripts/check_signing_files.ps1 -Folder installer -Files x86/DIME.dll,DIME-64bit.msi
#   -Folder   The folder with the files.
#   -Files    The paths of the files in this folder.
#   -Version  The version that all files must have. The default is the version in src/BuildInfo.h.
#   -Signed   Also check that each file has a signature that agrees with its content.
#   -Trusted  Also check that Windows trusts the certificate. A test certificate does not pass this check.
param(
    [Parameter(Mandatory)][string]$Folder,
    [Parameter(Mandatory)][string[]]$Files,
    [string]$Version = '',
    [switch]$Signed,
    [switch]$Trusted
)
$ErrorActionPreference = 'Stop'

# "pwsh -File" passes a list as one string.
$Files = $Files -split ','
if (-not $Version) {
    $header = Get-Content -Raw (Join-Path $PSScriptRoot '../src/BuildInfo.h')
    $Version = [regex]::Match($header, '#define BUILD_VERSION_STR\s+"([^"]+)"').Groups[1].Value
    if (-not $Version) { throw 'src/BuildInfo.h has no version.' }
}

function Get-MsiMetadata([string]$Path) {
    $installer = New-Object -ComObject WindowsInstaller.Installer
    $database = $installer.OpenDatabase($Path, 0)
    $view = $database.OpenView("SELECT ``Value`` FROM ``Property`` WHERE ``Property`` = 'ProductVersion'")
    $summary = $database.SummaryInformation(0)
    try {
        [void]$view.Execute()
        [ordered]@{
            Subject = $summary.Property(3)
            Author  = $summary.Property(4)
            Version = $view.Fetch().StringData(1)
        }
    } finally {
        # An open MSI file stops the next step.
        [void]$view.Close()
        foreach ($object in $view, $summary, $database, $installer) {
            [void][Runtime.InteropServices.Marshal]::ReleaseComObject($object)
        }
        [GC]::Collect()
        [GC]::WaitForPendingFinalizers()
    }
}

$problems = @()
foreach ($file in $Files) {
    $path = (Resolve-Path -LiteralPath (Join-Path $Folder $file)).Path
    if ($path -like '*.msi') {
        $actual = Get-MsiMetadata $path
        $expected = @{ Subject = 'DIME'; Author = 'Jeremy Wu'; Version = $Version }
    } else {
        $info = (Get-Item -LiteralPath $path).VersionInfo
        $actual = [ordered]@{
            ProductName    = $info.ProductName
            CompanyName    = $info.CompanyName
            ProductVersion = $info.ProductVersion
            FileVersion    = $info.FileVersion
        }
        $expected = @{ ProductName = 'DIME'; CompanyName = 'Jeremy Wu'; ProductVersion = $Version; FileVersion = $Version }
    }
    Write-Host "$file  $(($actual.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" }) -join '  ')"
    foreach ($name in $expected.Keys) {
        if ($actual[$name] -cne $expected[$name]) {
            $problems += "${file}: $name is '$($actual[$name])'. It must be '$($expected[$name])'."
        }
    }

    if ($Signed -or $Trusted) {
        $signature = Get-AuthenticodeSignature -LiteralPath $path
        Write-Host "  $($signature.Status)  $($signature.SignerCertificate.Subject)"
        if (-not $signature.SignerCertificate -or $signature.Status -in 'NotSigned', 'HashMismatch') {
            $problems += "${file}: the signature is missing or damaged ($($signature.Status))."
        } elseif ($Trusted -and $signature.Status -ne 'Valid') {
            $problems += "${file}: Windows does not trust the signature ($($signature.Status))."
        }
    }
}
if ($problems) { throw ($problems -join "`n") }
Write-Host 'All files are correct.'
