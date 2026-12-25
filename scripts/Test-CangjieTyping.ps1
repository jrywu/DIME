# Type with real keys through the installed DIME, in each candidate mode. The default input method is 倉頡.
#
# Purpose: check the installed input method in a real editor. The test uses the DIME profile of the signed-in user and
# changes its files. So use it only in a test VM.
# Use, in the VM: powershell -ExecutionPolicy Bypass -File Test-CangjieTyping.ps1 -Cases <folder> -OutDir <folder> [-Generic <table.cin>] [-Method <name>] [-Pause 40]
#   -Generic types the same keys through DIME 自建 with this table. The results show how another input method behaves.
#   -Method is cangjie, array, dayi, or phonetic. -Pause is the time between two keys in milliseconds.
#   Each mode starts without learned data.
#   The folder of the cases has the files <mode>.tsv. CangjieTyping.cs explains the lines. A mode is a name of $modes.
#   CangjieTyping.cs must be in the folder of this script.
# The exit code is the number of wrong texts.
param([Parameter(Mandatory)][string]$Cases, [Parameter(Mandatory)][string]$OutDir, [string]$Generic = '',
    [ValidateSet('cangjie', 'generic', 'array', 'dayi', 'phonetic')][string]$Method = 'cangjie', [int]$Pause = 40)
if ($Generic) { $Method = 'generic' }
$ErrorActionPreference = 'Stop'
$modes = [ordered]@{
    list = "PreselectCandidate = 0"
    live = "PreselectCandidate = 0`r`nAutoCompose = 1"
    preselect = "PreselectCandidate = 1"
    big5 = "PreselectCandidate = 0`r`nBig5Filter = 1"
    smart = "PreselectCandidate = 2"
    twokey = "PreselectCandidate = 2`r`nDayiTwoCode = 1"
    simplified = "PreselectCandidate = 0`r`nDoHanConvert = 1"
    simplifiedsmart = "PreselectCandidate = 2`r`nDoHanConvert = 1"
    emoji = "PreselectCandidate = 0`r`nEmojiCandidate = 1"
    emojismart = "PreselectCandidate = 2`r`nEmojiCandidate = 1"
    emojitwokey = "PreselectCandidate = 2`r`nDayiTwoCode = 1`r`nEmojiCandidate = 1"
}
New-Item -ItemType Directory -Force $OutDir, "$env:APPDATA\DIME" | Out-Null
$framework = "$env:windir\Microsoft.NET\Framework64\v4.0.30319"
& "$framework\csc.exe" /nologo /platform:x64 "/out:$OutDir\CangjieTyping.exe" "/lib:$framework\WPF" /r:PresentationCore.dll,PresentationFramework.dll,WindowsBase.dll,System.Xaml.dll "$PSScriptRoot\CangjieTyping.cs"
if ($LASTEXITCODE) { throw 'The editor did not compile.' }
$failed = 0
foreach ($mode in $modes.Keys) {
    if (!(Test-Path "$Cases\$mode.tsv")) { continue }
    if ($Generic) { Start-Process "$env:ProgramFiles\DIME\DIMESettings.exe" "--mode generic --load-main `"$Generic`"" -Wait }
    [IO.File]::WriteAllText("$env:APPDATA\DIME\$(if ($Method -eq 'phonetic') { 'Phone' } else { $Method })Config.ini", "[Config]`r`n$(if ($Method -in 'cangjie', 'generic') { "MaxCodes = 5`r`n" })DoBeep = 0`r`n$($modes[$mode])`r`n", [Text.Encoding]::Unicode)
    Remove-Item "$OutDir\$mode.txt" -ErrorAction SilentlyContinue
    $arguments = @("`"$Cases\$mode.tsv`"", "`"$OutDir\$mode.txt`"", '0', $Method, $Pause)
    $run = Start-Process "$OutDir\CangjieTyping.exe" $arguments -Wait -PassThru
    $failed += $run.ExitCode
    "== $mode, wrong texts: $($run.ExitCode)"
}
exit $failed
