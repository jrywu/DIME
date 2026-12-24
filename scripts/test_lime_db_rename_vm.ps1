# Purpose: prepare and inspect a test VM for the Phrase.db to lime.db installer tests.
# Run it only in a disposable VM, in an elevated PowerShell. It creates local users.
# Copy inspect_smart_database.ps1 into the same folder as this script.
# Use:
#   test_lime_db_rename_vm.ps1 -Computer <VM computer name> -Step users -Password <test password>
#       Create DimeUser2, DimeUser3 and DimeUser4 with a profile and a personal Phrase.db
#       that has learned data. DimeUser2 also gets an empty Phrase.db-journal.
#       DimeUser3 also gets an existing lime.db.
#   test_lime_db_rename_vm.ps1 -Computer <VM computer name> -Step state [-InstallerLog <log of Windows Installer>]
#       Print the database files of each profile, the installed seed, the Active Setup key,
#       the signed-in users and the lines that the installer wrote for the rename.
#       Install with "msiexec /l*v <log>" to get the log.
#   test_lime_db_rename_vm.ps1 -Computer <VM computer name> -Step signin -User <name> -Password <test password>
#       Make Windows sign in <name> automatically at the next start. A startup task waits 150 seconds,
#       writes the state to log\signin-<name>.txt beside this script, sets the automatic sign-in back
#       to the first account and restarts the VM. Restart the VM after this step.
# The script stops when -Computer is not the name of this computer. This prevents a run on the host PC.
param(
    [Parameter(Mandatory = $true)][string] $Computer,
    [Parameter(Mandatory = $true)][ValidateSet('users', 'state', 'signin', 'signincheck')][string] $Step,
    [string] $Password = '',
    [string] $User = '',
    [string] $FirstUser = '',
    [string] $InstallerLog = ''
)
$ErrorActionPreference = 'Stop'
if ($env:COMPUTERNAME -ne $Computer) { throw "This computer is $env:COMPUTERNAME. Run the script only in the test VM." }
$inspect = Join-Path $PSScriptRoot 'inspect_smart_database.ps1'
$activeSetup = 'HKLM:\SOFTWARE\Microsoft\Active Setup\Installed Components\{27D9D0E4-F1E7-48DB-87C4-3592BFF2F08C}'
$program = Join-Path $env:ProgramW6432 'DIME'

$winlogon = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon'
$task = 'DimeLimeDbSignInCheck'
if ($Step -eq 'signin') {
    if (!$User -or !$Password) { throw 'Give -User and -Password.' }
    $first = (Get-ItemProperty -LiteralPath $winlogon).DefaultUserName
    # Skip the first sign-in animation and the privacy questions. They delay the desktop.
    New-Item -Path 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\OOBE' -Force | Out-Null
    Set-ItemProperty -Path 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\OOBE' -Name DisablePrivacyExperience -Value 1 -Type DWord
    Set-ItemProperty -Path 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System' -Name EnableFirstLogonAnimation -Value 0 -Type DWord
    $action = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument (
        "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Computer $Computer -Step signincheck -User $User -FirstUser $first")
    Register-ScheduledTask -TaskName $task -Action $action -Trigger (New-ScheduledTaskTrigger -AtStartup) `
        -User 'SYSTEM' -RunLevel Highest -Force | Out-Null
    Set-ItemProperty -LiteralPath $winlogon -Name DefaultUserName -Value $User
    Set-ItemProperty -LiteralPath $winlogon -Name DefaultPassword -Value $Password
    Write-Output "The next start signs in $User. The start after that signs in $first."
    exit 0
}
if ($Step -eq 'signincheck') {
    $report = Join-Path $PSScriptRoot "log\signin-$User.txt"
    try {
        Start-Sleep -Seconds 150
        "=== state 150 seconds after the start, $(Get-Date -Format o)" | Out-File -LiteralPath $report -Encoding utf8
        (& quser.exe 2>&1) | Out-File -LiteralPath $report -Encoding utf8 -Append
        (& $PSCommandPath -Computer $Computer -Step state 2>&1) | Out-File -LiteralPath $report -Encoding utf8 -Append
    } finally {
        Set-ItemProperty -LiteralPath $winlogon -Name DefaultUserName -Value $FirstUser
        Remove-ItemProperty -LiteralPath $winlogon -Name DefaultPassword -ErrorAction SilentlyContinue
        Unregister-ScheduledTask -TaskName $task -Confirm:$false -ErrorAction SilentlyContinue
        & shutdown.exe /r /t 5 /f
    }
    exit 0
}

if ($Step -eq 'users') {
    if (!$Password) { throw 'Give -Password for the test users.' }
    $seed = Join-Path $program 'Phrase.db'
    if (!(Test-Path -LiteralPath $seed)) { throw "Install DIME v1.3.730 first. $seed is absent." }
    $secure = ConvertTo-SecureString $Password -AsPlainText -Force
    foreach ($name in 'DimeUser2', 'DimeUser3', 'DimeUser4') {
        if (!(Get-LocalUser -Name $name -ErrorAction SilentlyContinue)) {
            New-LocalUser -Name $name -Password $secure -PasswordNeverExpires | Out-Null
            Add-LocalGroupMember -Group 'Users' -Member $name
        }
        # The command runs as the user. Windows creates the profile, and the user owns the files.
        $command = "`$d = Join-Path `$env:LOCALAPPDATA 'DIME'; New-Item -ItemType Directory -Force `$d | Out-Null; " +
            "Copy-Item -LiteralPath '$seed' (Join-Path `$d 'Phrase.db'); " +
            "& '$inspect' -Folder `$d -AddLearned 'learned-$name' | Out-Null; "
        if ($name -eq 'DimeUser2') { $command += "New-Item -ItemType File (Join-Path `$d 'Phrase.db-journal') | Out-Null; " }
        if ($name -eq 'DimeUser3') {
            $command += "Copy-Item -LiteralPath '$seed' (Join-Path `$d 'lime.db'); " +
                "Rename-Item (Join-Path `$d 'Phrase.db') 'keep.tmp'; " +
                "& '$inspect' -Folder `$d -AddLearned 'existing-lime' | Out-Null; " +
                "Rename-Item (Join-Path `$d 'keep.tmp') 'Phrase.db'; "
        }
        $credential = New-Object Management.Automation.PSCredential("$env:COMPUTERNAME\$name", $secure)
        $process = Start-Process powershell.exe -Credential $credential -LoadUserProfile -Wait -PassThru `
            -WorkingDirectory $env:SystemRoot -WindowStyle Hidden `
            -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', $command
        Write-Output "${name}: exit=$($process.ExitCode)"
    }
}

Write-Output "--- program folder $program"
foreach ($name in 'Phrase.db', 'lime.db') {
    $path = Join-Path $program $name
    if (Test-Path -LiteralPath $path) {
        Write-Output "${name}: size=$((Get-Item -LiteralPath $path).Length) sha256=$((Get-FileHash -LiteralPath $path).Hash)"
    } else { Write-Output "${name}: absent" }
}
$dll = Join-Path $program 'amd64\DIME.dll'
if (Test-Path -LiteralPath $dll) { Write-Output "DIME.dll: $((Get-Item -LiteralPath $dll).VersionInfo.FileVersion)" }

Write-Output '--- Active Setup'
if (Test-Path -LiteralPath $activeSetup) {
    $key = Get-ItemProperty -LiteralPath $activeSetup
    Write-Output "StubPath=$($key.StubPath) Version=$($key.Version) IsInstalled=$($key.IsInstalled)"
} else { Write-Output 'key absent' }

$list = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList'
foreach ($profile in Get-ChildItem -LiteralPath $list) {
    $sid = $profile.PSChildName
    if ($sid -notlike 'S-1-5-21-*') { continue }
    $path = (Get-ItemProperty -LiteralPath $profile.PSPath).ProfileImagePath
    $loaded = Test-Path -LiteralPath "Registry::HKEY_USERS\$sid"
    $done = ''
    if ($loaded) {
        $user = "Registry::HKEY_USERS\$sid\SOFTWARE\Microsoft\Active Setup\Installed Components\{27D9D0E4-F1E7-48DB-87C4-3592BFF2F08C}"
        $done = if (Test-Path -LiteralPath $user) { " userVersion=$((Get-ItemProperty -LiteralPath $user).Version)" } else { ' userVersion=none' }
    }
    Write-Output "--- $path signedIn=$loaded$done"
    & $inspect -Folder (Join-Path $path 'AppData\Local\DIME')
}

Write-Output '--- installer log lines'
if ($InstallerLog) { Select-String -LiteralPath $InstallerLog -Pattern 'RenameUserDatabases' | ForEach-Object { $_.Line } }
