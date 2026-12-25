# Set up a DIME build and test environment

You can build and test DIME directly on a compatible Windows PC or in a Windows virtual machine (VM). We recommend a VM because it isolates changes to input settings and makes recovery easier after installer tests.

Run the PowerShell examples in Windows. Select the test configurations your system supports.

Read the [README instructions for agents](../README.md#for-ai-agents) before changing settings. Use the [build guide](HOW_TO_BUILD.md) for Visual Studio components, source setup, compilation and packaging.

If the tools and Chinese input are ready, start with [the build session](#3-start-a-build-session). Then [run the tests](#4-run-automated-tests), [verify the installation](#5-verify-a-local-installation) and [check input in the test apps](#6-test-interactive-input).

## 1. Prepare Windows and Chinese input

1. Use a Windows PC or VM. If you use a VM, install its integration tools as needed. Verify that the agent can run commands, send keystrokes and observe the signed-in desktop.
2. Use a dedicated test account. Let the user handle sign-in, activation and license terms.
3. In Windows language settings, add **Chinese (Traditional, Taiwan)**. Under its keyboard options, add **Microsoft Bopomofo** (新注音) for comparison. Keep the user's existing languages and Windows display language.
4. Set the system locale for non-Unicode programs to **Chinese (Traditional, Taiwan)**. Run this command in an elevated PowerShell session.

```powershell
Set-WinSystemLocale -SystemLocale zh-TW
```

After a system locale change, save work and restart Windows. Reconnect to the signed-in desktop. Verify the Windows language settings.

```powershell
Get-WinSystemLocale
Get-WinUserLanguageList | Select-Object LanguageTag, InputMethodTips
```

Verify that the system locale is `zh-TW` and the user language list includes Traditional Chinese for Taiwan. The reference VM listed `zh-Hant-TW`. Press **Win+Space** and confirm that Microsoft Bopomofo is available. Check the DIME profiles after installing DIME.

Run related blocks in the same PowerShell session. If the agent starts a separate process for each command, repeat the setup for that session. Wait for each process to finish and check its exit code.

## 2. Install tools and test applications

Install the software with a Windows package manager or the vendors' installers. The following [WinGet](https://learn.microsoft.com/en-us/windows/package-manager/winget/install) example is optional. If you use it, check `winget --version` and inspect each package with `winget show --id <ID> --exact --source winget`. Skip packages already installed. GitHub Desktop and VS Code are optional.

```powershell
$packages = @(
    'Git.Git'
    'GitHub.GitHubDesktop'
    'Microsoft.VisualStudioCode'
    'Microsoft.DotNet.SDK.10'
    'Google.Chrome'
    'Mozilla.Firefox'
)
foreach ($id in $packages) {
    winget install --id $id --exact --source winget
    if ($LASTEXITCODE -ne 0) { throw "Check installation of $id ($LASTEXITCODE)" }
}
```

| Application | Setup and verification |
| --- | --- |
| Git, GitHub Desktop, VS Code | Install Git for Windows so build commands can find `git.exe`. Add GitHub Desktop to inspect the clone and VS Code to test an Electron editor. |
| Microsoft 365 | Install Word, Excel and PowerPoint using the licensed installer for your version of Windows. For the enterprise edition, WinGet offers `Microsoft.Office`. Let the user activate Office. Verify that each app can edit a blank document. |
| Edge, Chrome, Firefox | Use the Windows version of each browser. Verify that all three browsers can open a local HTML file. Use `Microsoft.Edge` if Edge is missing and WinGet is available. |
| Native controls and editors | Check Notepad, File Explorer, Windows Terminal, Command Prompt and PowerShell ISE if available. The Visual Studio editor and VS Code exercise different UI frameworks. |
| Optional compatibility tests | Install Outlook, OneNote, LINE, Teams or a game only for the relevant scenario. Use a test account and a private input field. Record unavailable cases. |

Avoid importing personal browser data. A temporary Edge profile can still sign in automatically through Windows. Check the profile before testing.

Install the [build tools](HOW_TO_BUILD.md#系統需求--system-requirements) for the targets you need. Install [Rust and its Windows targets](HOW_TO_BUILD.md#rust) for lime-core, the engine of DIME. Include WiX for installer tests. Select test runners that work on your Windows system.

## 3. Start a build session

1. Use the [source and version checks](HOW_TO_BUILD.md#1-取得原始碼--get-source-code) to confirm the clone, branch and commit count.
2. Run the [PowerShell setup](HOW_TO_BUILD.md#powershell) in the test account. It defines `Build-DimeTarget` and sets `$repo`, `$run`, `$engine`, `$osArch` and `$testTools`. Keep `$engine` empty to test DIME with lime-core. Save the paths to the clone and run directory.
3. For local installer tests, [build all four Release targets](HOW_TO_BUILD.md#編譯所有平台--build-all-platforms). Keep this PowerShell session open for the test commands and packaging.

## 4. Run automated tests

Use a dedicated Windows test profile. Some tests write settings or import custom tables. A different working directory alone does not isolate the profile. See [PR #156](%23156_ISSUE.md). On a PC without a dedicated profile, use [test_isolated_profile.ps1](../scripts/test_isolated_profile.ps1). It builds `DIME` and `DIMETests`, copies `installer\Array.cin` into the temporary profile, and runs the suite with `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `TEMP` and `TMP` set to a temporary folder. Run one configuration at a time. Keep logs and TRX reports in `$run`. The project files determine binary output paths.

The ARM64 test DLL runs natively on ARM64 Windows. The universal installer uses a separate ARM64EC input method DLL. The [GitHub test workflow](../.github/workflows/DIME_tests.yml) uses a different runner and matrix. It tests the default build with lime-core and the old C++ engine separately.

### Choose the test matrix for your system

| Windows execution capability | Test configurations | Runner |
| --- | --- | --- |
| Win32 applications | Win32 Debug and Release | `vstest.console.exe /Platform:x86` |
| x64 applications, native or emulated | x64 Debug and Release | `vstest.console.exe /Platform:x64` |
| Native ARM64 applications | ARM64 Release | `vstest.console.arm64.exe /Platform:ARM64` |

Use the configurations that Windows and the installed runner can execute. For example, the reference ARM64 VM ran both emulated architectures and the native suite. An x64 PC or VM can run the Win32 and x64 suites. Use another compatible system for the remaining targets. Record any gaps.

If you move the test binaries to another PC, keep the same folder structure under `src`. Copy `lime.db`, `bpmf-ext.cin` and `bpmf-punctuations.cin` from the same build into one folder. Set `$env:DIME_TEST_INSTALLER_DIR` to the full path of that folder. For `SmartSelectionDatabase`, `DIME_TEST_PHRASE_DB` takes priority.

The function below captures the console log and TRX report. Some negative CLI tests intentionally write to standard error. Check the process exit code, the TRX counters and the test messages together.

```powershell
function Test-DimeConfiguration($Platform, $Configuration, $Filter = '') {
    $arch = if ($Platform -eq 'Win32') { 'x86' } else { $Platform }
    $runner = if ($Platform -eq 'ARM64') { 'vstest.console.arm64.exe' } else { 'vstest.console.exe' }
    if (!(Test-Path "$testTools\$runner")) { throw "Missing runner for $Platform" }
    $dll = "src\bin\$Platform\$Configuration\DIMETests.dll"
    if (!(Test-Path $dll)) { throw "Missing $dll" }
    $label = "$Platform-$Configuration"
    if ($Filter) { $label += '-focused' }
    $log = Join-Path $run "$label.log"
    $trx = Join-Path $run "$label.trx"
    if (Test-Path $trx) { throw "Choose a new run directory before repeating $label" }
    if (!$Filter) {
        & "$testTools\$runner" $dll "/Platform:$arch" /ListTests > (Join-Path $run "$label-list.log")
        if ($LASTEXITCODE) { throw "Test discovery failed for $label" }
    }
    $testArgs = @($dll,"/Platform:$arch","/ResultsDirectory:$run","/Logger:trx;LogFileName=$label.trx")
    if ($Filter) { $testArgs += "/TestCaseFilter:$Filter" }
    $previous = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & "$testTools\$runner" @testArgs *> $log
        $exitCode = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previous
    }
    Get-Content $log -Tail 8
    if ($exitCode -ne 0 -or !(Test-Path $trx)) { throw "Inspect $log" }
    [xml]$report = [IO.File]::ReadAllText($trx)
    $counts = $report.TestRun.ResultSummary.Counters
    if ([int]$counts.total -lt 1 -or [int]$counts.passed -ne [int]$counts.total) {
        throw "Check failures and skipped tests in $trx"
    }
    Select-String -Path $log -Pattern 'Skip:|skipping dialog|CreateDialogParam failed|Unable to load'
}

# Select the test platforms that your system can run.
$matrix = @('Win32','x64')
if ($osArch -eq 'X86') { $matrix = @('Win32') }
if ($osArch -eq 'Arm64') { $matrix = @('ARM64','Win32','x64') }
foreach ($platform in $matrix) {
    $configs = if ($platform -eq 'ARM64') { 'Release' } else { 'Release','Debug' }
    foreach ($config in $configs) {
        Build-DimeTarget DIMETests $platform $config
        Test-DimeConfiguration $platform $config
    }
}
```

For a focused run after building, use `Test-DimeConfiguration $matrix[0] Release 'FullyQualifiedName~Issue140'`. Change the filter for other issues. The #140 reference run reported seven focused passes and 645 passes in each full configuration. Test counts depend on the revision.

### Test the Rust core

Run these scripts from the build session. They need the [Rust core submodule](HOW_TO_BUILD.md#1-取得原始碼--get-source-code), `cargo`, the x64 and x86 Rust targets, and the MSVC tools. They use a temporary copy of `installer\lime.db` and do not change the test profile.

```powershell
foreach ($arch in 'x64','x86') {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo\scripts\test_rust_model.ps1" -Architecture $arch
    if ($LASTEXITCODE) { throw "Check test_rust_model.ps1 for $arch" }
}
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo\src\rust\scripts\test_binding.ps1"
if ($LASTEXITCODE) { throw 'Check test_binding.ps1' }
```

`test_rust_model.ps1` runs the Rust unit tests. It then compares database lookups, candidate selection, and composition edits with the old C++ engine. `test_binding.ps1` is in the Rust core submodule. It checks the C interface and repeated library loading.

[compare_dayi_table.ps1](../scripts/compare_dayi_table.ps1) compares every Dayi candidate list with a baseline commit. It uses temporary profiles. With `-Package`, it builds three versions for [measure_dayi_table.ps1](../scripts/measure_dayi_table.ps1). See the [Dayi results](LIME_CORE.md#dayi-table-results).

To compare the complete suite with the old C++ engine, open a second build session for a new `$run` directory. Set `$engine = @('/p:DimeRustSession=false')`, then rebuild and run the same matrix. The test DLL always writes to the same output path, so do not run both sessions at the same time. See the [Rust core test contract](LIME_CORE.md#2-test-contract) for the required evidence.

### Diagnose test failures

- If the build reports that the Rust core is missing, run `git submodule update --init` in the repository root.
- If the build cannot find `rustc`, open a new PowerShell window after the Rust installation. If `rustc` reports that it cannot find crate `std`, add the missing [Rust target](HOW_TO_BUILD.md#rust).
- If ARM64 tests skip with a C++ unit test framework load error, check the runner name. The x64 runner gave a successful exit code with skipped ARM64 tests on the reference VM.
- Some settings tests return early when dialog creation fails. Look for error 1406, missing resources and skip messages in the console log and TRX. Record the coverage gap even if VSTest reports a pass. See the [settings test observations](TSF_CARET_TRACKING_RESEARCH.md#automated-checks).
- If MSBuild reports missing tools or libraries, check the [build requirements](HOW_TO_BUILD.md#系統需求--system-requirements). Keep the project output paths unchanged.

## 5. Verify a local installation

Create the [local test package](HOW_TO_BUILD.md#本機測試套件--local-test-package) in the build session. The packaging script rebuilds each DIME DLL. Save the paths to the clone and package. Close test applications and protect unsaved work.

Open an elevated PowerShell session. Replace both example paths with the absolute paths from the build session. Keep this session open for installation and hash checks.

```powershell
$ErrorActionPreference = 'Stop'
$repo = 'C:\path\to\DIME'
$package = 'C:\path\to\DIME\txt\TestResults\example-run\installer'
$bundle = Join-Path $package 'DIME-Universal.exe'
if (!(Test-Path -LiteralPath $bundle)) { throw "Check the package path: $bundle" }
$installLog = Join-Path $package 'install.log'
$process = Start-Process -FilePath $bundle -Wait -PassThru `
    -ArgumentList "/install /quiet /norestart /log `"$installLog`""
$process.ExitCode
Get-Content $installLog -Tail 8
```

Expect exit code 0. Record 3010 as a requested restart and inspect the log. Save work and arrange a restart before claiming a clean installation. The [installer test plan](MSI_INSTALLER_TEST.md) has stricter reboot criteria. For destructive upgrade and uninstall tests, use a test system you can restore, such as a disposable VM or a spare PC.

Compare both installed DLLs with the matching build outputs. Use the actual installation directory if it differs from the default. On 64-bit Windows, the [MSI](../installer/wix/DIME-64bit.wxs) selects the native DLL and also installs the x86 DLL. A matching product version alone is insufficient. The C++ and Rust builds of one revision have the same version. Keep the build log to identify the core.

```powershell
$osArch = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$installed = Join-Path $env:ProgramFiles 'DIME'
$pairs = @()
if ($osArch -eq 'Arm64') { $pairs += ,@('ARM64EC','arm64') }
if ($osArch -eq 'X64') { $pairs += ,@('x64','amd64') }
$pairs += ,@('Win32','x86')
foreach ($pair in $pairs) {
    $built = Get-FileHash "$repo\src\Release\$($pair[0])\DIME.dll"
    $live = Get-FileHash "$installed\$($pair[1])\DIME.dll"
    if ($built.Hash -ne $live.Hash) { throw "DLL mismatch at $($live.Path)" }
    $live
}
$dime = Join-Path $installed 'DIMESettings.exe'
& $dime --list-modes | Out-String
& $dime --mode array --get-all --json | Out-String | ConvertFrom-Json | Select-Object mode, AutoCompose
```

If a same-version rebuild returns 0 with a stale hash, inspect `install.log` for `execute: None`. If the bundle skipped the installed package, use the matching MSI from the same build on the test system. Both x64 and ARM64 Windows use the 64-bit MSI.

```powershell
$msiName = if ([Environment]::Is64BitOperatingSystem) { 'DIME-64bit.msi' } else { 'DIME-32bit.msi' }
$msi = Join-Path $package $msiName
$repairLog = Join-Path $package 'repair.log'
$repair = Start-Process -FilePath "$env:windir\System32\msiexec.exe" -Wait -PassThru `
    -ArgumentList "/fvamus `"$msi`" /quiet /norestart /L*v `"$repairLog`""
$repair.ExitCode
```

Repeat the hash check. A repair requested a restart on the reference VM. Record this even if a new process loads the expected DLL. For a baseline release, follow the [README download and SHA-256 checks](../README.md#for-ai-agents). Use the [DIME CLI](DIME_CLI.md) for all settings and table changes. Never edit the files under `%APPDATA%\DIME` directly.

## 6. Test interactive input

Return to the original test account and the build session. Check that `$run` still points to this run. Set `$dime` to the installed settings program, normally `"$env:ProgramFiles\DIME\DIMESettings.exe"`.

Open each application **after** installation. An older process can still have the previous DLL in memory. A new tab or window can reuse that process. Check the start time and PID. Inspect the loaded module after you start composition. For Excel, run this block in the test user's session.

```powershell
Get-Process EXCEL | ForEach-Object {
    $app = $_
    $app.Modules | Where-Object ModuleName -eq 'DIME.dll' |
        Select-Object @{Name='PID';Expression={$app.Id}},
                      @{Name='Started';Expression={$app.StartTime}}, FileName
}
```

If the process predates installation, close only the test instance and launch a fresh one. If that would interrupt another user, record the case as unverified. A hash of a file on disk does not identify a DLL already in memory.

### Common input sequence

1. Use **Win+Space** to select **Array (DIME)**. Confirm Chinese mode in the taskbar. Check that `AutoCompose` is 1. If necessary, save its current value and use `& $dime --mode array --set AutoCompose 1 | Out-String`. Restore the value after testing.
2. Click an empty input field. Press **S** once. Observe the first candidate position before pressing **U**. Verify that the list follows the text. Press **Escape** to cancel. In Excel, press Escape again to exit cell editing.
3. Type **D**, **J**, **Space** in a blank test field. The reference Array tables produced **希**. With associated phrases enabled, click **望** and verify **希望**. Check that the application keeps keyboard focus.
4. Move to a different input field. Repeat near the bottom of the screen. Check the floating 中／英 indicator separately if enabled. Switch applications during composition and check for a stale list or text in the wrong application.

Send keystrokes through the desktop session. Pasting text or setting a field value can bypass the input method. Check the active window after each focus change. Capture a screenshot or window-position trace for transient problems.

### Test applications and expected results

| Application | Exercise | Expected result |
| --- | --- | --- |
| Notepad | Use a new blank document. Type, cancel and move to another line. | The list follows the caret and disappears on cancellation. |
| Excel | Click a cell once and press S. Repeat at A1, K7 and the right edge. Compare F2, double-click and direct formula-bar input. Test rapid cell changes, scrolling, zoom and a merged cell. | The first key places the list beside the cell. The list stays visible while the editor opens. Direct formula-bar input stays at the formula bar. See [Excel cell tracking](EXCEL_CELL_TRACKING.md). |
| Word | Use a blank document. Type on two lines and change font size. | The list follows the insertion point. Committed text appears once. |
| PowerPoint | Use title, subtitle and notes fields in a blank presentation. | The list follows each field and fits above the notes caret when space is limited. |
| Firefox | Test the local page below. Type in the address bar and leave suggestions open. Check associated phrases with reverse lookup and special-code hints enabled. | The list remains visible and clickable above suggestions. Press Escape without submitting a search. See [issue #135](%23135_ISSUE.md). |
| Edge and Chrome | Test the same page, the address bar and the field below the fold. | Candidates track the current field and stay on screen after scrolling. |
| VS Code and Visual Studio | Use an untitled file. Compare line 1 and a later indented line. | The list follows line and indentation changes. |
| Windows controls | Compare a plain edit control and a rich text control. Check a WPF editor such as PowerShell ISE. | Check placement, cancellation and focus transfer separately for each control. |
| Game Mode, when relevant | Follow [PR #156](%23156_ISSUE.md). Test a controlled empty TSF context and a real game chat field separately. Switch to an editor during composition. | Confirm delivery to the intended control only. A launch screen or a simulated host cannot establish in-game compatibility. |

For additional surfaces, use [section 10 of the caret test matrix](CARET_TRACKING.md#10-verification-test-matrix). If the list disappears, check window order. If it moves between two positions, check the reported text rectangles. See [candidate window flicker](KEEP_FG_FLICKERING.md).

### Local browser test page

Create the same four input surfaces in the run directory. Open the printed file in each browser. Use a separate test profile. Check the first three controls, scroll down to the last input and repeat.

```powershell
$page = Join-Path $run 'candidate-placement.html'
$html = @'
<!doctype html>
<html lang="zh-Hant">
<meta charset="utf-8">
<title>DIME input test</title>
<style>
body {height:185vh;margin:0;font:18px system-ui}
label,section {position:absolute;width:34vw}
input,textarea,div {display:block;font:24px/1.3 system-ui;box-sizing:border-box;
  border:2px solid #567;padding:8px;width:100%;min-height:54px}
</style>
<label style="top:9vh;left:9vw">Single line<input autocomplete="off"></label>
<label style="top:38vh;left:49vw">Multiple lines<textarea rows="3"></textarea></label>
<section style="top:81vh;left:16vw">Rich text<div contenteditable="true"></div></section>
<label style="top:149vh;left:56vw">Scrolled field<input autocomplete="off"></label>
</html>
'@
[IO.File]::WriteAllText($page, $html, [Text.UTF8Encoding]::new($true))
$page
```

## 7. Finish the run

- Record the revision, Windows version, app versions, input method, build targets, engine (lime-core, or C++ for a comparison), `rustc` version and test results. Include the installer and DLL hashes, logs and any restart request.
- Report automated tests and interactive checks separately. Distinguish verified cases, failures, early returns and cases that require a license or real hardware. For a flicker report, distinguish the first observed position from the final position.
- Close test applications one at a time to free memory. Discard only documents created for the run. Remove temporary test profiles after their processes exit. Restore any test settings with `DIMESettings.exe`.
- Run `git status --short` and `git diff --check`. Check generated `src\BuildInfo.h`, installer artifacts and README checksums. Keep local outputs out of source commits. Review generated changes separately from user edits.
- Leave the environment ready for the next local build. Setup requires no commit, push or publication.
