# Build and test the standalone Rust interface from Windows PowerShell.
# Run scripts\test_rust_binding.ps1 after installing the MSVC and Rust targets.
param(
    [ValidateSet('x64','x86','arm64','arm64ec')]
    [string[]]$Architecture = @('x64','x86'),
    [ValidateSet('debug','release')]
    [string[]]$Configuration = @('debug','release')
)
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC tools are missing.' }
$targets = @{x64='x86_64'; x86='i686'; arm64='aarch64'; arm64ec='arm64ec'}
Push-Location "$PSScriptRoot\..\src\rust"
try {
    foreach ($arch in $Architecture) {
        $target = "$($targets[$arch])-pc-windows-msvc"
        foreach ($config in $Configuration) {
            Write-Output "$target $config"
            $options = @('--offline','--target',$target)
            if ($config -eq 'release') { $options += '--release' }
            & cargo build @options
            if ($LASTEXITCODE) { throw "Rust build failed for $target." }
            $native = $arch -in 'x64','x86'
            if ($native) {
                & cargo test @options
                if ($LASTEXITCODE) { throw "Rust tests failed for $target." }
            }
            $output = "target\$target\$config"
            $tools = if ($arch -eq 'arm64ec') { 'arm64' } else { $arch }
            $flags = if ($arch -eq 'arm64ec') { '/arm64EC' } else { '' }
            $command = 'call "{0}\Common7\Tools\VsDevCmd.bat" -no_logo -arch={1} -host_arch=x64 && cl /nologo /std:c++17 /utf-8 /EHsc /W4 /WX {3} tests\binding.cpp /Fo"{2}\binding.obj" /Fe"{2}\binding.exe"' -f $vs,$tools,$output,$flags
            & cmd.exe /d /c $command
            if ($LASTEXITCODE) { throw "C++ build failed for $target." }
            if ($native) {
                & ".\$output\binding.exe"
                if ($LASTEXITCODE) { throw "C++ tests failed for $target." }
            } else {
                Write-Output "Cross-compilation only for $target."
            }
        }
    }
} finally {
    Pop-Location
}
