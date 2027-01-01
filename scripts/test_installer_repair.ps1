# Tests the repair rules of the MSI packages (issue #257) without an installation.
# It evaluates the conditions of the built packages for each kind of run, in a session that ignores the
# state of the computer. It runs no action and changes nothing.
#
# Use: pwsh -NoProfile -File scripts\test_installer_repair.ps1 -Msi <DIME-64bit.msi>,<DIME-32bit.msi>
param([Parameter(Mandatory)][string[]]$Msi)
$ErrorActionPreference = 'Stop'
$installer = New-Object -ComObject WindowsInstaller.Installer
$installer.UILevel = 2

function Get-Rows($database, $query, $count) {
    $view = $database.OpenView($query)
    $null = $view.Execute()
    while ($record = $view.Fetch()) { , @(1..$count | ForEach-Object { $record.StringData($_) }) }
    $null = $view.Close()
}

# Which of the actions run. RB is the rollback action of Move.
$runs = [ordered]@{
    'fresh install'          = @{ set = @{}; expected = 'RB Move' }
    'repair'                 = @{ set = @{ Installed = '1'; REINSTALL = 'ALL' }; expected = 'Early RB Move Reboot' }
    'repair with REBOOT'     = @{ set = @{ Installed = '1'; REINSTALL = 'ALL'; REBOOT = 'Force' }; expected = 'Early RB Move' }
    'upgrade'                = @{ set = @{ WIX_UPGRADE_DETECTED = '{1}' }; expected = 'Early RB Move' }
    'removal inside upgrade' = @{ set = @{ Installed = '1'; REMOVE = 'ALL'; UPGRADINGPRODUCTCODE = '{1}' }; expected = 'Early RB Move' }
    'removal'                = @{ set = @{ Installed = '1'; REMOVE = 'ALL' }; expected = 'Early' }
}
$names = [ordered]@{ Early = 'EarlyRenameForValidate'; RB = 'RollbackMoveLockedDimeDllInstall'; Move = 'MoveLockedDimeDllInstall'; Reboot = 'SetRepairReboot' }

$failures = 0
function Check($name, $passed, $detail) {
    "$(if ($passed) { 'PASS' } else { 'FAIL' }) $name $(if (!$passed) { $detail })"
    if (!$passed) { $script:failures++ }
}

foreach ($file in $Msi) {
    $file = (Resolve-Path $file).Path
    $kind = Split-Path $file -Leaf
    $database = $installer.OpenDatabase($file, 0)
    $sequence = @{}
    foreach ($row in Get-Rows $database 'SELECT `Action`, `Condition`, `Sequence` FROM `InstallExecuteSequence`' 3) {
        $sequence[$row[0]] = @{ condition = $row[1]; number = [int]$row[2] }
    }
    $values = @(Get-Rows $database 'SELECT `Target` FROM `CustomAction` WHERE `Source` = ''MoveLockedDimeDllInstall''' 1)
    Check "${kind}: the move action receives REINSTALL" ($values[0][0] -like '*|`[REINSTALL`]') $values[0][0]
    $number = $sequence['SetRepairReboot'].number
    Check "${kind}: REBOOT is set before InstallValidate" ($number -and $number -lt $sequence['InstallValidate'].number) $number

    $session = $installer.OpenPackage($file, 1)
    foreach ($run in $runs.Keys) {
        foreach ($property in 'Installed', 'REINSTALL', 'REMOVE', 'REBOOT', 'UPGRADINGPRODUCTCODE', 'WIX_UPGRADE_DETECTED') {
            $session.Property($property) = [string]$runs[$run].set[$property]
        }
        $found = @($names.Keys | Where-Object { $sequence[$names[$_]] -and $session.EvaluateCondition($sequence[$names[$_]].condition) -eq 1 }) -join ' '
        Check "${kind}: $run" ($found -eq $runs[$run].expected) "found '$found'"
    }
    # A process can have only one open package.
    $null = [Runtime.InteropServices.Marshal]::FinalReleaseComObject($session)
}
"Failures $failures"
exit $failures
