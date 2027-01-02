# ==============================================================================
# DIME Input Method Framework - WiX Installer Deployment Script
# ==============================================================================
# This script:
# 1. Copies build artifacts to Installer directory
# 2. Builds WiX MSIs (DIME-64bit.msi, DIME-32bit.msi) and Burn Bundle (DIME-Universal.exe)
# 3. Creates ZIP archive from the installer
# 4. Calculates SHA-256 checksums for both .exe and .zip
# 5. Updates README.md with the checksums
#
# Builds the Release targets of DIME before packaging.
#
# A release signs its files between the steps. For this, -Stage runs one part of the work:
#   Binaries  Build the DLL and EXE files and copy them to this folder.
#   Msi       Build both MSI files from the files in this folder.
#   Bundle    Build DIME-Universal.exe, and detach its Burn engine as burn-engine\DIME-Universal.exe.
#   Attach    Put the engine back into DIME-Universal.exe.
#   Package   Make the ZIP file and the checksums.
# Without -Stage, the script does all the work and signs nothing.
#
# -Nightly marks a test build: the product name, the windows of the installer, and the caption of DIME Settings
# show "(nightly build) 2.0.<count>.<date>". The numeric version fields do not change. A nightly build
# does not write into README.md. Give -Nightly to each stage.
# A source export without Git data needs -CommitCount and -CoreRevision.
# See docs/CODE_SIGNING_SIGNPATH.md.
# ==============================================================================
[CmdletBinding()]
param(
    # If non-empty, skip BuildInfo.h parsing and use this exact version string (e.g. "1.3.001.0")
    [string] $ProductVersionOverride = "",

    # The lime-core commit (40 hex digits) for the license file. A source export without Git data needs it,
    # or the file installer\lime-core-revision.txt.
    [string] $CoreRevision = "",

    # The commit count of the source, the third part of the version. A source export without Git data needs it.
    [string] $CommitCount = "",

    # Mark the packages as a nightly build.
    [switch] $Nightly,

    # Write MSI/EXE outputs to this directory instead of $PSScriptRoot (must exist or be creatable)
    [string] $OutputDir = "",

    # Suppress all Read-Host pause prompts (required for scripted/CI builds)
    [switch] $NonInteractive,

    # Skip ZIP creation and README.md checksum update steps
    [switch] $SkipChecksumUpdate,

    # Enable the diagnostic log in DIME.dll.
    [switch] $DiagnosticLogging,

    # Run only one part of the work. The parts must run in this order.
    [ValidateSet('All', 'Binaries', 'Msi', 'Bundle', 'Attach', 'Package')]
    [string] $Stage = 'All'
)

$ErrorActionPreference = "Stop"

Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host "DIME WiX Installer Deployment" -ForegroundColor Cyan
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host ""

# ==============================================================================
# Step 0: Check the tools and build the Release targets
# ==============================================================================
$repoRoot = Split-Path -Parent $PSScriptRoot
$sourceDir = Join-Path $repoRoot 'src'
if (-not (Test-Path -LiteralPath (Join-Path $sourceDir 'rust\src\lib.rs') -PathType Leaf)) {
    throw 'The lime-core submodule is missing. Run git submodule update --init from the DIME repository root.'
}

$rustc = Get-Command rustc -CommandType Application -ErrorAction SilentlyContinue
if (-not $rustc) {
    throw 'rustc is missing. Set up the Rust toolchain. See docs/HOW_TO_BUILD.md.'
}
& $rustc.Source --version
if ($LASTEXITCODE -ne 0) {
    throw 'The Rust toolchain is unavailable. See docs/HOW_TO_BUILD.md.'
}

# DIMESettings uses crates for backup and restore, so its build needs Cargo.
if (-not (Get-Command cargo -CommandType Application -ErrorAction SilentlyContinue)) {
    throw 'cargo is missing. Set up the Rust toolchain. See docs/HOW_TO_BUILD.md.'
}

# The ARM64X DLL needs the ARM64 and ARM64EC targets.
foreach ($arch in 'i686', 'x86_64', 'aarch64', 'arm64ec') {
    $target = "$arch-pc-windows-msvc"
    $libDir = & $rustc.Source --print target-libdir --target $target
    $standardLibrary = if ($LASTEXITCODE -eq 0 -and $libDir) {
        Get-ChildItem -LiteralPath $libDir -Filter 'libstd-*.rlib' -File -ErrorAction SilentlyContinue |
            Select-Object -First 1
    }
    if (-not $standardLibrary) {
        throw "Rust target $target is missing. Run rustup target add $target."
    }
}

$vswhere = "$([Environment]::GetEnvironmentVariable('ProgramFiles(x86)'))\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
    throw 'Visual Studio Installer is missing. See docs/HOW_TO_BUILD.md.'
}
$required = @(
    'Microsoft.Component.MSBuild'
    'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'
    'Microsoft.VisualStudio.Component.VC.ATL'
    'Microsoft.VisualStudio.Component.VC.ATL.ARM64'
    'Microsoft.VisualStudio.Component.VC.Tools.ARM64'
    'Microsoft.VisualStudio.Component.VC.Tools.ARM64EC'
    'Microsoft.VisualStudio.Component.VC.Runtimes.x86.x64.Spectre'
    'Microsoft.VisualStudio.Component.VC.Runtimes.ARM64.Spectre'
    'Microsoft.VisualStudio.Component.VC.Runtimes.ARM64EC.Spectre'
    'Microsoft.VisualStudio.Component.VC.14.44.17.14.x86.x64'
    'Microsoft.VisualStudio.Component.VC.14.44.17.14.ATL'
)
$vs = & $vswhere -latest -version '[18.0,19.0)' -products '*' -requires $required -property installationPath
if (-not $vs) {
    throw 'The Visual Studio components for the installer build are missing. See docs/HOW_TO_BUILD.md.'
}
$msbuildExe = Join-Path $vs 'MSBuild\Current\Bin\amd64\MSBuild.exe'
if (-not (Test-Path -LiteralPath $msbuildExe -PathType Leaf)) {
    throw 'MSBuild is missing. See docs/HOW_TO_BUILD.md.'
}

$wix = Get-Command wix -CommandType Application -ErrorAction SilentlyContinue
if (-not $wix) {
    throw 'WiX is missing. See docs/HOW_TO_BUILD.md.'
}
$extensions = & $wix.Source extension list --global
if ($LASTEXITCODE -ne 0) { throw 'Could not list the WiX extensions.' }
foreach ($name in 'Util', 'UI', 'BootstrapperApplications') {
    if ($extensions -notcontains "WixToolset.$name.wixext 6.0.2") {
        throw "WiX extension WixToolset.$name.wixext 6.0.2 is missing. See docs/HOW_TO_BUILD.md."
    }
}

# Stop before the long build if the source cannot give a version or the name of the lime-core commit.
if ($CommitCount -and $CommitCount -notmatch '^[1-9][0-9]*$') { throw "-CommitCount is not a number: $CommitCount" }
if ($Stage -in 'All', 'Binaries' -and -not $CommitCount -and -not (Test-Path -LiteralPath (Join-Path $repoRoot '.git'))) {
    throw 'There is no Git data. Give -CommitCount <number>: the output of git rev-list --count HEAD for this source.'
}
if ($Stage -in 'All', 'Msi', 'Package') {
    $null = & "$repoRoot\scripts\New-DimeNotice.ps1" -HashOnly -CoreRevision $CoreRevision
}

# Get-FileHash is not available in each environment, so .NET calculates the hash.
function Get-Sha256([string]$path) {
    $stream = [IO.File]::OpenRead($path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
    finally { $sha.Dispose(); $stream.Dispose() }
}

# Resolve the package output directory.
$srcDir = if ($OutputDir -ne '') {
    New-Item -ItemType Directory -Force $OutputDir | Out-Null
    (Resolve-Path -LiteralPath $OutputDir).Path
} else {
    $PSScriptRoot
}

if ($Stage -in 'All', 'Binaries') {
$solution = Join-Path $sourceDir 'DIME.sln'
# MSBuild reads environment variables as properties. The installer must have the default engine.
if ($env:DimeRustStore -or $env:DimeRustSelection -or ($env:DimeRustSession -and $env:DimeRustSession -ne 'true')) {
    throw 'An environment variable selects a different engine. Remove DimeRustStore, DimeRustSelection, and DimeRustSession.'
}
$properties = @()
if ($DiagnosticLogging) {
    $properties += '/p:DiagnosticLogging=true', '/p:RunCodeAnalysis=false'
}

# Only -CommitCount gives the count to src\buildInfo.cmd. Without it, the count comes from Git.
$previousCount = $env:DIME_COMMIT_COUNT
$env:DIME_COMMIT_COUNT = $CommitCount
try {
# The builds share BuildInfo.h. Run them in sequence.
foreach ($platform in 'ARM64EC', 'x64', 'Win32') {
    Write-Host "Building DIME Release|$platform ..." -ForegroundColor Yellow
    & $msbuildExe $solution /m /t:DIME:Rebuild /p:Configuration=Release "/p:Platform=$platform" @properties /nologo /v:minimal
    if ($LASTEXITCODE -ne 0) { throw "DIME Release|$platform build failed." }
}
} finally {
    $env:DIME_COMMIT_COUNT = $previousCount
}

Write-Host 'Building DIME Settings Release|Win32...' -ForegroundColor Yellow
& $msbuildExe $solution /m /t:DIMESettings /p:Configuration=Release /p:Platform=Win32 "/p:DimeNightly=$($Nightly.IsPresent)" /nologo /v:minimal
if ($LASTEXITCODE -ne 0) { throw 'DIME Settings Release|Win32 build failed.' }

# ==============================================================================
# Step 1: Create directory structure
# ==============================================================================
Write-Host "Creating directory structure..." -ForegroundColor Yellow

$directories = @(
    "$PSScriptRoot\x86"
    "$PSScriptRoot\amd64"
    "$PSScriptRoot\arm64"
)

foreach ($dir in $directories) {
    if (-not (Test-Path $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
        Write-Host "  Created: $dir" -ForegroundColor Green
    } else {
        Write-Host "  Exists: $dir" -ForegroundColor Gray
    }
}

# ==============================================================================
# Step 2: Copy build artifacts
# ==============================================================================
Write-Host ""
Write-Host "Copying build artifacts..." -ForegroundColor Yellow

$filesToCopy = @(
    @{Source = "$sourceDir\Release\DIMESettings.exe"; Dest = "$PSScriptRoot\"; Desc = "Settings application"},
    @{Source = "$sourceDir\Release\x64\DIME.dll"; Dest = "$PSScriptRoot\amd64\"; Desc = "AMD64 DLL"},
    @{Source = "$sourceDir\Release\arm64ec\DIME.dll"; Dest = "$PSScriptRoot\arm64\"; Desc = "ARM64 DLL"},
    @{Source = "$sourceDir\Release\Win32\DIME.dll"; Dest = "$PSScriptRoot\x86\"; Desc = "x86 DLL"}
)

$missingArtifacts = @()
foreach ($file in $filesToCopy) {
    if (Test-Path $file.Source) {
        Copy-Item -Path $file.Source -Destination $file.Dest -Force
        Write-Host "  Copied: $($file.Desc)" -ForegroundColor Green
    } else {
        Write-Host "  ERROR: $($file.Source) not found!" -ForegroundColor Red
        $missingArtifacts += $file.Source
    }
}

if ($missingArtifacts.Count -gt 0) {
    Write-Host ""
    Write-Host "ERROR: Required build artifacts are missing; aborting before WiX build." -ForegroundColor Red
    foreach ($missing in $missingArtifacts) {
        Write-Host "  Missing: $missing" -ForegroundColor Red
    }
    if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
    exit 1
}
} # end of the build and the copies

# ==============================================================================
# Step 3: Build WiX installer (MSIs + Burn Bundle)
# ==============================================================================
Write-Host ""
Write-Host "Building WiX installer..." -ForegroundColor Yellow

# Extract version info from BuildInfo.h
$buildInfoPath = Join-Path $sourceDir "BuildInfo.h"
$commitCount = 0
$buildSubVersionStr = ""
$buildVersionStrShort = ""
if (Test-Path $buildInfoPath) {
    $buildInfoContent = Get-Content $buildInfoPath -Raw
    $commitMatch = [regex]::Match($buildInfoContent, "#define BUILD_COMMIT_COUNT\s+(\d+)")
    if ($commitMatch.Success) {
        $commitCount = [int]$commitMatch.Groups[1].Value
    }
    $subVersionStrMatch = [regex]::Match($buildInfoContent, '#define BUILD_SUBVERSION_STR\s+"([^"]+)"')
    if ($subVersionStrMatch.Success) {
        $buildSubVersionStr = $subVersionStrMatch.Groups[1].Value
    }
    $versionStrShortMatch = [regex]::Match($buildInfoContent, '#define BUILD_VERSION_STR_SHORT\s+"([^"]+)"')
    if ($versionStrShortMatch.Success) {
        $buildVersionStrShort = $versionStrShortMatch.Groups[1].Value
    }
}

Write-Host "  Commit count: $commitCount (BUILD_SUBVERSION_STR: $buildSubVersionStr, BUILD_VERSION_STR_SHORT: $buildVersionStrShort)" -ForegroundColor Gray
if ($CommitCount -and $ProductVersionOverride -eq "" -and $commitCount -ne [int]$CommitCount) {
    throw "src\BuildInfo.h has the commit count $commitCount, and -CommitCount is $CommitCount. Run the stage Binaries first."
}

if ($ProductVersionOverride -ne "") {
    $fullVersion = $ProductVersionOverride
    # Derive short version (first 3 components) and sub-version (4th component)
    $parts = $fullVersion -split '\.'
    $buildVersionStrShort = $parts[0..2] -join '.'
    $buildSubVersionStr   = if ($parts.Count -ge 4) { $parts[3] } else { '0' }
    Write-Host "  ProductVersionOverride active: $fullVersion" -ForegroundColor Yellow
} else {
    $fullVersion = "$buildVersionStrShort.$buildSubVersionStr"  # e.g. "1.2.476.60303"
}
$displayVersion = "v$buildVersionStrShort"                    # e.g. "v1.2.476" (no build counter)
# Active Setup compares versions that use commas, e.g. "2,0,730".
# The MSI registers "DIMESettings.exe --rename-phrase-db" with this version, so each build runs it once for each user.
$activeSetupVersion = $buildVersionStrShort -replace '\.', ','
$nightlyLabel = "(nightly build) $fullVersion"
$labelArguments = if ($Nightly) { '-d', "NightlyLabel=$nightlyLabel" } else { @() }

# Generate deterministic ProductCode GUIDs from major.minor.commitcount.
# Same version always gets the same ProductCode so rebuilds of the same version
# reinstall cleanly over each other. Different commit count = different GUID =
# MajorUpgrade fires. Date field excluded intentionally.
# A nightly build has the date and its own mark in the seed. So it and a normal build of the same commit are
# different products, and each one upgrades the other. The UpgradeCode is the same.
# Patch PackageCode (Summary Info property 9) in a built MSI via COM.
# WiX v6 has no attribute for this, so we set it post-build.
function Set-MsiPackageCode([string]$msiPath, [string]$packageCode) {
    $wi = New-Object -ComObject WindowsInstaller.Installer
    $si = $wi.SummaryInformation($msiPath, 1)  # 1 = open for update
    $si.Property(9) = $packageCode             # property 9 = RevisionNumber = PackageCode
    $si.Persist()
    # Explicitly release COM objects so the MSI file is unlocked before Burn build reads it
    [System.Runtime.InteropServices.Marshal]::ReleaseComObject($si)  | Out-Null
    [System.Runtime.InteropServices.Marshal]::ReleaseComObject($wi)  | Out-Null
    [GC]::Collect()
    [GC]::WaitForPendingFinalizers()
}

# The WiX progress dialog gives the status row a height of 10 units. This cuts off the bottom of Chinese text
# in the installer font. WiX has no setting for it, so we change the built MSI.
function Set-MsiStatusRowHeight([string]$msiPath) {
    $wi = New-Object -ComObject WindowsInstaller.Installer
    $db = $wi.GetType().InvokeMember('OpenDatabase', 'InvokeMethod', $null, $wi, @($msiPath, 1))  # 1 = transacted
    $view = $db.GetType().InvokeMember('OpenView', 'InvokeMethod', $null, $db,
        @("UPDATE ``Control`` SET ``Height``=14 WHERE ``Dialog_``='ProgressDlg' AND (``Control``='StatusLabel' OR ``Control``='ActionText')"))
    $view.GetType().InvokeMember('Execute', 'InvokeMethod', $null, $view, $null) | Out-Null
    $view.GetType().InvokeMember('Close', 'InvokeMethod', $null, $view, $null) | Out-Null
    $db.GetType().InvokeMember('Commit', 'InvokeMethod', $null, $db, $null) | Out-Null
    [System.Runtime.InteropServices.Marshal]::ReleaseComObject($view) | Out-Null
    [System.Runtime.InteropServices.Marshal]::ReleaseComObject($db)   | Out-Null
    [System.Runtime.InteropServices.Marshal]::ReleaseComObject($wi)   | Out-Null
    [GC]::Collect()
    [GC]::WaitForPendingFinalizers()
}

function Get-DeterministicGuid([string]$seed) {
    $md5   = [System.Security.Cryptography.MD5]::Create()
    $bytes = $md5.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($seed))
    return [System.Guid]::new($bytes).ToString('B').ToUpper()
}
$guidVersion = if ($Nightly) { "nightly-$fullVersion" } else { $buildVersionStrShort }
$productCodeGuid    = Get-DeterministicGuid "DIME-x64-$guidVersion"
$productCodeGuidX86 = Get-DeterministicGuid "DIME-x86-$guidVersion"
$packageCodeGuid    = Get-DeterministicGuid "DIME-x64-pkg-$guidVersion"
$packageCodeGuidX86 = Get-DeterministicGuid "DIME-x86-pkg-$guidVersion"
Write-Host "  ProductCode (x64): $productCodeGuid" -ForegroundColor Gray
Write-Host "  ProductCode (x86): $productCodeGuidX86" -ForegroundColor Gray
Write-Host "  PackageCode (x64): $packageCodeGuid" -ForegroundColor Gray
Write-Host "  PackageCode (x86): $packageCodeGuidX86" -ForegroundColor Gray

# ==============================================================================
# Step 2b: Build NSIS-confirm custom action DLL (DIMEInstallerCA)
# ==============================================================================
if ($Stage -in 'All', 'Binaries') {
Write-Host ""
Write-Host "Building DIMEInstallerCA custom action DLL..." -ForegroundColor Yellow

Write-Host "  Using MSBuild: $msbuildExe" -ForegroundColor Gray

$caProj = "$PSScriptRoot\wix\DIMEInstallerCA\DIMEInstallerCA.vcxproj"

# Build CA DLL (x64 + x86) for standalone MSI installs
foreach ($plat in @("x64", "Win32")) {
    Write-Host "  Building DIMEInstallerCA Release|$plat..." -ForegroundColor Yellow
    & $msbuildExe $caProj /m /p:Configuration=Release /p:Platform=$plat /nologo /v:minimal
    if ($LASTEXITCODE -ne 0) {
        Write-Host "  ERROR: DIMEInstallerCA build failed for $plat!" -ForegroundColor Red
        if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
        exit 1
    }
}
Write-Host "  DIMEInstallerCA DLLs built successfully!" -ForegroundColor Green

# Copy CA DLLs to staging dir so WiX can find them via $(var.InstallerSourceDir)
$caDir = "$PSScriptRoot\wix\DIMEInstallerCA\bin"
Copy-Item "$caDir\x64\DIMEInstallerCA_x64.dll" "$PSScriptRoot\" -Force
Copy-Item "$caDir\x86\DIMEInstallerCA_x86.dll" "$PSScriptRoot\" -Force
Write-Host "  Copied CA DLLs to staging dir" -ForegroundColor Gray

# The released files must not contain a folder of the user who builds them.
foreach ($file in 'amd64\DIME.dll', 'arm64\DIME.dll', 'x86\DIME.dll', 'DIMESettings.exe', 'DIMEInstallerCA_x64.dll', 'DIMEInstallerCA_x86.dll') {
    $bytes = [IO.File]::ReadAllBytes("$PSScriptRoot\$file")
    foreach ($encoding in [Text.Encoding]::GetEncoding('iso-8859-1'), [Text.Encoding]::Unicode) {
        $text = $encoding.GetString($bytes)
        foreach ($folder in $env:USERPROFILE, $repoRoot) {
            foreach ($path in $folder, $folder.Replace('\', '/')) {
                if ($text.IndexOf($path, [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "$file contains the local path $path." }
            }
        }
    }
}
} # end of Step 2b

$wixDir = "$PSScriptRoot\wix"

# WiX uses the Windows Installer COM API to create MSI databases.
# msiserver is demand-start and can stop between calls; ensure it is running.
Start-Service msiserver -ErrorAction SilentlyContinue

if ($Stage -in 'All', 'Msi') {
$noticeDir = Join-Path $env:TEMP ("DimeNotice-" + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $noticeDir
try {
$noticePath = Join-Path $noticeDir 'Phrase-LICENSE.txt'
& "$repoRoot\scripts\New-DimeNotice.ps1" -OutputPath $noticePath -CoreRevision $CoreRevision
# Build x64 MSI (covers AMD64 + ARM64 Windows)
Write-Host "  Building DIME-64bit.msi (AMD64 + ARM64)..." -ForegroundColor Yellow
& $wix.Source build "$wixDir\DIME-64bit.wxs" "$wixDir\TerminalDialogs.wxs" `
    -arch x64 `
    -d "ProductVersion=$fullVersion" `
    -d "DimeNotice=$noticePath" `
    -d "DisplayVersion=$displayVersion" `
    -d "ActiveSetupVersion=$activeSetupVersion" `
    -d "ProductCodeGuid=$productCodeGuid" `
    -d "PackageCodeGuid=$packageCodeGuid" `
    -d "InstallerSourceDir=$PSScriptRoot" `
    -ext WixToolset.Util.wixext `
    -ext WixToolset.UI.wixext `
    @labelArguments `
    -loc "$wixDir\zh-TW.wxl" `
    -out "$srcDir\DIME-64bit.msi"
if ($LASTEXITCODE -ne 0) {
    Write-Host "  ERROR: Failed to build DIME-64bit.msi!" -ForegroundColor Red
    if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
    exit 1
}
Set-MsiStatusRowHeight "$srcDir\DIME-64bit.msi"
Set-MsiPackageCode "$srcDir\DIME-64bit.msi" $packageCodeGuid
Write-Host "  DIME-64bit.msi PackageCode patched: $packageCodeGuid" -ForegroundColor Gray
Write-Host "  DIME-64bit.msi built successfully!" -ForegroundColor Green

# Build x86 MSI (32-bit Windows only)
Write-Host "  Building DIME-32bit.msi (32-bit Windows only)..." -ForegroundColor Yellow
& $wix.Source build "$wixDir\DIME-32bit.wxs" "$wixDir\TerminalDialogs.wxs" `
    -arch x86 `
    -d "DimeNotice=$noticePath" `
    -d "ProductVersion=$fullVersion" `
    -d "DisplayVersion=$displayVersion" `
    -d "ActiveSetupVersion=$activeSetupVersion" `
    -d "ProductCodeGuidX86=$productCodeGuidX86" `
    -d "PackageCodeGuidX86=$packageCodeGuidX86" `
    -d "InstallerSourceDir=$PSScriptRoot" `
    -ext WixToolset.Util.wixext `
    -ext WixToolset.UI.wixext `
    @labelArguments `
    -loc "$wixDir\zh-TW.wxl" `
    -out "$srcDir\DIME-32bit.msi"
if ($LASTEXITCODE -ne 0) {
    Write-Host "  ERROR: Failed to build DIME-32bit.msi!" -ForegroundColor Red
    if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
    exit 1
}
Set-MsiStatusRowHeight "$srcDir\DIME-32bit.msi"
Set-MsiPackageCode "$srcDir\DIME-32bit.msi" $packageCodeGuidX86
Write-Host "  DIME-32bit.msi PackageCode patched: $packageCodeGuidX86" -ForegroundColor Gray
Write-Host "  DIME-32bit.msi built successfully!" -ForegroundColor Green
} finally {
    Remove-Item -LiteralPath $noticeDir -Recurse -Force
}
} # end of the MSI files

# SignPath cannot open a Burn bundle, so the engine needs its own signature.
# SignPath puts the file name into the signature, and Windows shows it in the UAC window. So the engine has the name of
# the bundle, and it has its own folder. The unsigned copy is for the check after the signature.
$engineFile = "$srcDir\burn-engine\DIME-Universal.exe"
$unsignedEngine = "$srcDir\burn-engine\unsigned\DIME-Universal.exe"

if ($Stage -in 'All', 'Bundle') {
# Build Burn Bundle (DIME-Universal.exe)
Write-Host "  Building DIME-Universal.exe (Burn Bundle)..." -ForegroundColor Yellow
& $wix.Source build "$wixDir\Bundle.wxs" `
    -d "ProductVersion=$fullVersion" `
    -d "DisplayVersion=$displayVersion" `
    -d "InstallerSourceDir=$srcDir" `
    -ext WixToolset.BootstrapperApplications.wixext `
    -loc "$wixDir\zh-TW.wxl" `
    -out "$srcDir\DIME-Universal.exe"
if ($LASTEXITCODE -ne 0) {
    Write-Host "  ERROR: Failed to build DIME-Universal.exe!" -ForegroundColor Red
    if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
    exit 1
}
Write-Host "  DIME-Universal.exe built successfully!" -ForegroundColor Green
} # end of the bundle

if ($Stage -eq 'Bundle') {
    New-Item -ItemType Directory -Force -Path (Split-Path $unsignedEngine) | Out-Null
    & $wix.Source burn detach "$srcDir\DIME-Universal.exe" -engine $engineFile
    if ($LASTEXITCODE -ne 0) { throw 'Could not detach the Burn engine.' }
    Copy-Item -LiteralPath $engineFile -Destination $unsignedEngine -Force
}
if ($Stage -eq 'Attach') {
    & "$PSScriptRoot\..\scripts\check_burn_engine.ps1" -Unsigned $unsignedEngine -Signed $engineFile
    $attached = "$srcDir\DIME-Universal-attached.exe"
    & $wix.Source burn reattach "$srcDir\DIME-Universal.exe" -engine $engineFile -o $attached
    if ($LASTEXITCODE -ne 0) { throw 'Could not attach the Burn engine.' }
    & "$PSScriptRoot\..\scripts\check_burn_engine.ps1" -Unsigned $unsignedEngine -Signed $engineFile -Bundle $attached
    Move-Item -LiteralPath $attached -Destination "$srcDir\DIME-Universal.exe" -Force
}
if ($Stage -notin 'All', 'Package') {
    Write-Host "Stage $Stage is complete." -ForegroundColor Green
    exit 0
}

Write-Host ""
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host "Deployment and Installer packaging done!!" -ForegroundColor Cyan
Write-Host "===============================================================================" -ForegroundColor Cyan

# ==============================================================================
# Step 4: Create ZIP archive
# ==============================================================================
if ($SkipChecksumUpdate) {
    Write-Host ""
    Write-Host "Skipping ZIP creation and checksum update (-SkipChecksumUpdate)." -ForegroundColor Yellow
} else {

Write-Host ""
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host "Creating ZIP archive..." -ForegroundColor Cyan
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host ""

$installerFile = "$srcDir\DIME-Universal.exe"
$zipFile       = "$srcDir\DIME-Universal.zip"

if (-not (Test-Path $installerFile)) {
    Write-Host "ERROR: $installerFile not found!" -ForegroundColor Red
    if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
    exit 1
}

# Remove existing zip if present
if (Test-Path $zipFile) {
    Remove-Item $zipFile -Force
    Write-Host "  Removed existing $zipFile" -ForegroundColor Gray
}

# Create ZIP archive: the installer and the same two license files that the MSI installs
$zipDir = Join-Path $env:TEMP ("DimeZip-" + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $zipDir
try {
    Copy-Item -LiteralPath $installerFile -Destination $zipDir
    Copy-Item -LiteralPath "$PSScriptRoot\OpenCC-LICENSE.txt" -Destination $zipDir
    & "$repoRoot\scripts\New-DimeNotice.ps1" -OutputPath (Join-Path $zipDir 'Phrase-LICENSE.txt') -CoreRevision $CoreRevision
    Compress-Archive -Path "$zipDir\*" -DestinationPath $zipFile -Force
} finally {
    Remove-Item -LiteralPath $zipDir -Recurse -Force
}
Write-Host "  Created: $zipFile" -ForegroundColor Green
Write-Host ""

# ==============================================================================
# Step 5: Generate SHA-256 checksums and update README.md
# ==============================================================================
Write-Host ""
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host "Calculating SHA-256 checksums..." -ForegroundColor Cyan
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host ""

# Calculate checksums for all files
$exeHash    = Get-Sha256 "$srcDir\DIME-Universal.exe"
$zipHash    = Get-Sha256 "$srcDir\DIME-Universal.zip"
$msi64Hash  = Get-Sha256 "$srcDir\DIME-64bit.msi"
$msi32Hash  = Get-Sha256 "$srcDir\DIME-32bit.msi"
$exeSize = (Get-Item $installerFile).Length
$zipSize = (Get-Item $zipFile).Length
$date = Get-Date -Format "yyyy-MM-dd"

Write-Host "EXE File: $installerFile" -ForegroundColor White
Write-Host "  Size: $exeSize bytes" -ForegroundColor White
Write-Host "  SHA-256: $exeHash" -ForegroundColor Green
Write-Host ""
Write-Host "ZIP File: $zipFile" -ForegroundColor White
Write-Host "  Size: $zipSize bytes" -ForegroundColor White
Write-Host "  SHA-256: $zipHash" -ForegroundColor Green
Write-Host ""
Write-Host "MSI File: DIME-64bit.msi" -ForegroundColor White
Write-Host "  SHA-256: $msi64Hash" -ForegroundColor Green
Write-Host ""
Write-Host "MSI File: DIME-32bit.msi" -ForegroundColor White
Write-Host "  SHA-256: $msi32Hash" -ForegroundColor Green
Write-Host ""

# Update README.md
$readmePath = Join-Path $repoRoot "README.md"

if ($Nightly) {
    Write-Host "A nightly build does not write into README.md." -ForegroundColor Yellow
} elseif (-not (Test-Path $readmePath)) {
    Write-Host "WARNING: README.md not found at $readmePath" -ForegroundColor Red
} else {
    # Use .NET methods for better encoding control
    $utf8NoBom = New-Object System.Text.UTF8Encoding $false
    $readmeFullPath = (Resolve-Path $readmePath).Path
    $content = [System.IO.File]::ReadAllText($readmeFullPath, $utf8NoBom)

    # Build the new checksum section with direct Chinese text
    # Note: This script file should be saved as UTF-8 with BOM for proper encoding
    $checksumSection = @"

     <details>     
     <summary><b>最新開發版本 DIME v$buildVersionStrShort SHA-256 CHECKSUM (更新日期: $date)</b></summary>
   
    | 檔案 | SHA-256 CHECKSUM |
    |------|----------------|
    | DIME-Universal.exe | ``$exeHash`` |
    | DIME-Universal.zip | ``$zipHash`` |
    | DIME-64bit.msi | ``$msi64Hash`` |
    | DIME-32bit.msi | ``$msi32Hash`` |

"@

    # Replace content between DOWNLOAD_START and DOWNLOAD_END markers
    $downloadSection = @"
     
     <details>
     <summary><b>最新開發版本 DIME v$buildVersionStrShort (更新日期: $date)</b></summary>

"@
    $downloadPattern = '(?s)(   <!-- DOWNLOAD_START -->).*?(   <!-- DOWNLOAD_END -->)'
    $downloadReplacement = "`${1}$downloadSection`${2}"
    $content = $content -replace $downloadPattern, $downloadReplacement

    # Replace content between CHECKSUM_START and CHECKSUM_END markers
    $pattern = '(?s)(   <!-- CHECKSUM_START -->).*?(   <!-- CHECKSUM_END -->)'
    $replacement = "`${1}$checksumSection`${2}"
    $content = $content -replace $pattern, $replacement

    # Write back to file with UTF8 encoding (no BOM)
    [System.IO.File]::WriteAllText($readmeFullPath, $content, $utf8NoBom)

    Write-Host "README.md updated with checksums!" -ForegroundColor Green
    Write-Host "  Updated EXE hash: $exeHash" -ForegroundColor Gray
    Write-Host "  Updated ZIP hash: $zipHash" -ForegroundColor Gray
    Write-Host "  Updated date: $date" -ForegroundColor Gray
}

} # end if (-not $SkipChecksumUpdate)

# ==============================================================================
# Summary
# ==============================================================================
Write-Host ""
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host "Deployment Complete!" -ForegroundColor Cyan
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "CREATED FILES:" -ForegroundColor Yellow
Write-Host "  - DIME-Universal.exe (Burn Bundle Installer)" -ForegroundColor White
Write-Host "  - DIME-Universal.zip (ZIP Archive)" -ForegroundColor White
Write-Host "  - DIME-64bit.msi (AMD64/ARM64 MSI, embedded in bundle)" -ForegroundColor White
  Write-Host "  - DIME-32bit.msi (32-bit MSI, embedded in bundle)" -ForegroundColor White
Write-Host ""
Write-Host "NEXT STEPS:" -ForegroundColor Yellow
if ($Nightly) {
    Write-Host "  Test build $nightlyLabel. Do not publish it as a GitHub release." -ForegroundColor White
} else {
    Write-Host "  1. Review the updated README.md with checksums" -ForegroundColor White
    Write-Host "  2. Commit both installer files and README.md" -ForegroundColor White
    Write-Host "  3. Create GitHub release with both .exe and .zip" -ForegroundColor White
    Write-Host "  4. The checksums are now embedded in README.md" -ForegroundColor White
}
Write-Host ""
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host ""

if (-not $NonInteractive) { Read-Host "Press Enter to exit" }
