# DIME 編譯指南 / Build Guide

本指南說明如何建置 DIME 與製作安裝程式。若要設定繁體中文（臺灣）輸入環境或驗證輸入法，請參閱[建置與測試環境指南](BUILD_TEST_ENV.md)。

Use this guide to build DIME and package the installer. See the [test environment guide](BUILD_TEST_ENV.md) for Chinese input setup, automated tests and application checks.

## 系統需求 / System Requirements

### 必要軟體 / Required Software

在 Windows 上安裝 Git、PowerShell 和 Visual Studio。請選取「使用 C++ 的桌面開發」、Windows SDK、ATL、Spectre 防護程式庫及 C++ 原生測試工具。DIME 2.0 的 Rust 核心需要 Rust 工具鏈。製作安裝程式另需 .NET SDK 與 WiX。

Install Git, PowerShell and Visual Studio on Windows. Select Desktop development with C++, the Windows SDK, ATL, Spectre libraries and native C++ test tools. The Rust core in DIME 2.0 requires a Rust toolchain. Packaging also requires the .NET SDK and WiX.

| 專案 / Project | 工具組 / Toolset | 用途 / Purpose |
| --- | --- | --- |
| [DIME](../src/DIME.vcxproj) | v145 | 輸入法核心 / IME DLLs for Win32, x64 and ARM64EC |
| [DIMESettings](../src/DIMESettings/DIMESettings.vcxproj) | v145 | 設定程式 / Win32 settings application |
| [DIMETests](../src/tests/DIMETests.vcxproj) | v143, v145 | 自動化測試 / Automated tests for Win32, x64 and ARM64 |
| [DIMEInstallerCA](../installer/wix/DIMEInstallerCA/DIMEInstallerCA.vcxproj) | v143 | MSI 自訂動作 / MSI custom actions for Win32 and x64 |

### Visual Studio Community

以下是製作通用安裝程式及執行測試的元件清單。如已安裝 Visual Studio，請用「Visual Studio Installer」的「修改」功能補齊元件。若只建置單一平台，請依目標平台選取元件。

The reference system used Visual Studio Community 2026 18.13.2, Windows SDK 10.0.26100.0, MSVC 14.52 and 14.44, and .NET SDK 10.0.405. Use **Visual Studio Installer → Modify** for an existing installation. Adjust the component list for your edition and targets.

```powershell
$components = @(
    'Microsoft.VisualStudio.Workload.NativeDesktop'
    'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'
    'Microsoft.VisualStudio.Component.Windows11SDK.26100'
    'Microsoft.VisualStudio.Component.VC.Tools.ARM64EC'
    'Microsoft.VisualStudio.Component.VC.Tools.ARM64'
    'Microsoft.VisualStudio.Component.VC.ATL'
    'Microsoft.VisualStudio.Component.VC.ATL.ARM64'
    'Microsoft.VisualStudio.Component.VC.14.44.17.14.ARM64'
    'Microsoft.VisualStudio.Component.VC.Runtimes.ARM64EC.Spectre'
    'Microsoft.VisualStudio.Component.VC.Runtimes.ARM64.Spectre'
    'Microsoft.VisualStudio.Component.VC.Runtimes.x86.x64.Spectre'
    'Microsoft.VisualStudio.Component.VC.14.44.17.14.x86.x64'
    'Microsoft.VisualStudio.Component.VC.14.44.17.14.ATL.ARM64'
    'Microsoft.VisualStudio.Component.VC.14.44.17.14.ATL'
)
```

首次安裝可使用下列 WinGet 指令。請保留 `$components` 供後續檢查。

For a new installation using WinGet, run the following block. Keep the component list for verification.

```powershell
$add = ($components | ForEach-Object { "--add $_" }) -join ' '
winget install --id Microsoft.VisualStudio.Community --exact --source winget `
    --override "--wait --passive --norestart $add"
if ($LASTEXITCODE -ne 0) { throw "Check Visual Studio setup ($LASTEXITCODE)" }
```

安裝完成後，請開啟新的 PowerShell 視窗。重新執行元件清單區塊，再檢查安裝結果。

Open a new shell after installation. Reload `$components` and check the result.

```powershell
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -version '[18.0,19.0)' -products * -requires $components -property installationPath
if (!$vs) { throw 'Check the Visual Studio workloads and individual components' }
Get-ChildItem "$vs\VC\Tools\MSVC" -Name
git --version
dotnet --list-sdks
```

### Rust

請用執行建置的帳號安裝 Rust 1.100.1 與四個 Windows 目標。通用安裝程式的 ARM64X DLL 同時需要 `aarch64` 和 `arm64ec`。版本須與[安裝程式工作流程](../.github/workflows/build_installer.yml)一致。若已安裝 rustup，請略過 WinGet 指令。

Install Rust 1.100.1 and the four Windows targets in the account that runs the build. The ARM64X DLL in the universal installer needs both `aarch64` and `arm64ec`. Use the same version as the [installer workflow](../.github/workflows/build_installer.yml). If rustup is already installed, skip the WinGet command.

```powershell
winget install --id Rustlang.Rustup --exact --source winget
```

安裝後請開啟新的 PowerShell 視窗，再執行下列指令。

Open a new PowerShell window after installation. Then run these commands.

```powershell
rustup toolchain install 1.100.1 --profile minimal
rustup default 1.100.1
rustup target add i686-pc-windows-msvc x86_64-pc-windows-msvc aarch64-pc-windows-msvc arm64ec-pc-windows-msvc
rustc --version
rustup target list --installed
```

### WiX

請用製作安裝程式的帳號安裝 WiX 6.0.2 與三個擴充套件。版本須與[安裝程式工作流程](../.github/workflows/build_installer.yml)一致。若已安裝相同版本，請略過安裝指令。

Install the WiX CLI in the account that will package the installer. If `dotnet tool list --global` already lists WiX 6.0.2, skip the install line. Resolve any conflicting tool version in the test account before continuing.

```powershell
dotnet tool install --global wix --version 6.0.2
$env:Path = "$HOME\.dotnet\tools;$env:Path"
foreach ($ext in 'Util','UI','BootstrapperApplications') {
    wix extension add "WixToolset.$ext.wixext/6.0.2" --global
}
wix --version
wix extension list --global
```

Check that the CLI and all three extensions report 6.0.2. The packaging script checks those extensions before it builds. Run it from the same Windows account.

## 編譯步驟 / Build Steps

### 1. 取得原始碼 / Get Source Code

請使用含完整提交紀錄的 Git 儲存庫。若已有本機副本，請將 `$repo` 設為該目錄。GitHub Desktop、編輯器和 PowerShell 應使用同一份副本。

Use a full Git clone. If you already have a clone, set `$repo` to its location. In GitHub Desktop, use **File → Add local repository** to open the same folder. Check the branch and local changes before syncing.

```powershell
$repo = Join-Path $HOME 'Documents\GitHub\DIME'
if (!(Test-Path -LiteralPath $repo)) {
    git clone --recurse-submodules https://github.com/jrywu/DIME.git $repo
    if ($LASTEXITCODE) { throw 'Clone failed' }
}
Set-Location -LiteralPath $repo
git submodule update --init
if ($LASTEXITCODE) { throw 'Submodule update failed' }
git submodule status
git rev-parse --show-toplevel
git status --short --branch
git rev-parse HEAD
git rev-parse --is-shallow-repository
git rev-list HEAD --count
```

若 `--is-shallow-repository` 傳回 `true`，請執行 `git fetch --unshallow` 並再次檢查。[BuildInfo.cmd](../src/BuildInfo.cmd) 依提交次數產生 `src\BuildInfo.h` 中的組建編號。原始碼 ZIP 缺少 Git 紀錄。未提交的變更不會增加編號。版本格式為 `2.0.<提交次數>`，檔案版本另有第四部分，以年份和當年第幾天表示建置日期，例如 2027-01-01 是 `27001`。`scripts\test_build_version.ps1` 會以不同年份的日期測試版本編號。切換版本後請重新建置所有安裝程式所需的目標。

If the clone is shallow, run `git fetch --unshallow` and check again. `BuildInfo.cmd` uses the commit count for the build number in `src\BuildInfo.h`. A source ZIP lacks this history. The version format is `2.0.<commit count>`. The file version has a fourth part, the year and the day of the year of the build, for example `27001` for 2027-01-01. `scripts\test_build_version.ps1` tests the version with dates in different years. Uncommitted edits keep the same number. Rebuild all installer targets after a revision change.

Rust 核心位於 Git 子模組 `src\rust`，來源是 [lime-core](https://github.com/jrywu/lime-core)。上述指令會取得子模組。`git submodule status` 應列出 `src/rust` 及其提交編號。缺少子模組時，MSBuild 會回報找不到 Rust 核心。只有比較測試用的舊 C++ 引擎不需要子模組。

The Rust core is the Git submodule `src\rust`. Its source is [lime-core](https://github.com/jrywu/lime-core). The commands above get the submodule. `git submodule status` must show `src/rust` and its commit. Without the submodule, MSBuild reports that the Rust core is missing. Only the old C++ engine for comparison tests does not need it.

### 2. 開啟專案 / Open Project

使用 Visual Studio 開啟 [src/DIME.sln](../src/DIME.sln)。若系統提示變更工具組，請先檢查已安裝的元件。

Open [src/DIME.sln](../src/DIME.sln) in Visual Studio. If Visual Studio prompts you to retarget a project, check the installed components first.

### 3. 選擇建置組態 / Select Build Configuration

方案包含 DIME、DIMESettings 和 DIMETests。ARM64 組態會建置原生 ARM64 測試程式庫。通用安裝程式使用 ARM64EC 版的 DIME.dll。

The solution contains DIME, DIMESettings and DIMETests. Use ARM64 for native ARM64 tests. The universal installer uses the ARM64EC build of `DIME.dll`.

**建議：** 日常開發使用 Debug 組態，正式發布使用 Release 組態。

**Recommendation:** Use Debug configuration for daily development and Release configuration for official releases.

### 4. 編譯專案 / Build Project

#### PowerShell

請在原生 PowerShell 中執行下列區塊。若儲存庫位於其他目錄，請修改 `$repo`。每次開啟新的工作階段都要重新執行此區塊。保留同一個視窗以執行測試和封裝。`$run` 儲存本機記錄檔與測試結果。

Use the native version of PowerShell for your Windows architecture. Adjust `$repo` to your clone. Run this block in each new session. Keep this session open for tests and packaging. Save the printed `$run` path for logs and test results. The project files control binary output paths.

```powershell
$ErrorActionPreference = 'Stop'
$repo = Join-Path $HOME 'Documents\GitHub\DIME'
Set-Location -LiteralPath $repo
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$required = @(
    'Microsoft.Component.MSBuild'
    'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'
    'Microsoft.VisualStudio.Component.VC.ATL'
    'Microsoft.VisualStudio.Component.VC.Runtimes.x86.x64.Spectre'
)
$vs = & $vswhere -latest -version '[18.0,19.0)' -products * -requires $required -property installationPath
if (!$vs) { throw 'Check the Visual Studio installation and MSBuild component' }
$osArch = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
$bin = Join-Path $vs 'MSBuild\Current\Bin'
$msbuild = Join-Path $bin 'MSBuild.exe'
if ($osArch -eq 'Arm64' -and (Test-Path "$bin\arm64\MSBuild.exe")) {
    $msbuild = "$bin\arm64\MSBuild.exe"
} elseif ($osArch -eq 'X64' -and (Test-Path "$bin\amd64\MSBuild.exe")) {
    $msbuild = "$bin\amd64\MSBuild.exe"
}
if (!(Test-Path $msbuild)) { throw "Missing $msbuild" }
$testTools = "$vs\Common7\IDE\Extensions\TestPlatform"
$osArch
$msbuild
$run = Join-Path $repo ('txt\TestResults\{0}-{1}' -f (git rev-parse --short HEAD),(Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $run -Force | Out-Null
$run

# DIME uses lime-core. Set this to @('/p:DimeRustSession=false') only to build the old C++ engine for a comparison.
$engine = @()

function Build-DimeTarget($Target, $Platform, $Configuration = 'Release') {
    $log = Join-Path $run "$Target-$Platform-$Configuration.log"
    & $msbuild src\DIME.sln "/t:$Target" "/p:Platform=$Platform" `
        "/p:Configuration=$Configuration" @engine /m:3 /verbosity:minimal /nologo *> $log
    if ($LASTEXITCODE) { throw "Build failed. Inspect $log" }
    Get-Content $log -Tail 1
}
```

DIME 使用 lime-core。Visual Studio、MSBuild 和封裝指令碼不加任何選項時，都會建置相同的引擎。`DimeRustSession=false` 會改為建置舊的 C++ 學習與選字引擎，只供比較測試使用。切換引擎後，請重新建置所有目標。每種建置都包含 `.cin` 和 Windows 碼表檔案的讀取程式，`lime.db` 沒有所需碼表時會使用它。

DIME uses lime-core. Visual Studio, MSBuild, and the packaging script build the same engine when you set no option. `DimeRustSession=false` builds the old C++ learning and selection engine, only for comparison tests. Rebuild all targets after you change the engine. Each build contains the reader for `.cin` and Windows table files. DIME uses it if `lime.db` does not have the necessary table.

DIMESettings 的「備份與還原」使用 Cargo 和 `src\rust\Cargo.lock` 列出的套件，第一次建置須連上網路。以 `DimeRustSession=false` 建置的 DIMESettings 沒有這項功能。`DIME.dll` 不使用這些套件。

Backup and restore in DIMESettings uses Cargo and the crates in `src\rust\Cargo.lock`, so the first build needs a network connection. DIMESettings from a build with `DimeRustSession=false` does not have this feature. `DIME.dll` does not use these crates.

若變更 `installer\` 的隨附碼表，請執行 `python scripts\list_supplied_table_hashes.py`。備份功能用這份清單分辨隨附碼表和使用者的碼表。

倉頡碼表在 `lime.db` 中，由 lime-core 讀取。以 `DimeRustSession=false` 建置時，倉頡輸入法只能使用 `%APPDATA%\DIME\Cangjie.cin`。

The 倉頡 table is in `lime.db`, and lime-core reads it. In a build with `DimeRustSession=false`, the 倉頡 input method works only with `%APPDATA%\DIME\Cangjie.cin`.

After you change a supplied table in `installer\`, run `python scripts\list_supplied_table_hashes.py`. The backup uses this list to find the tables that belong to the user.

#### 編譯單一平台 / Build Single Platform

在 Visual Studio 選取組態和平台，再以滑鼠右鍵點選要建置的專案，選擇「建置」。也可以在上述 PowerShell 工作階段執行下列範例。

In Visual Studio, select the configuration and platform. Right-click the project and select **Build**. To build only the x64 Debug DLL from PowerShell, run this example.

```powershell
Build-DimeTarget DIME x64 Debug
```

#### 編譯所有平台 / Build All Platforms

通用安裝程式需要下列四個 Release 目標。各平台共用 `src\BuildInfo.h`，請依序建置。完成後請核對組建編號與 `git rev-list HEAD --count` 的結果。

Build these four Release targets in sequence. The DLL builds share `src\BuildInfo.h`. Check that `BUILD_COMMIT_COUNT` matches `git rev-list HEAD --count`.

```powershell
Build-DimeTarget DIME ARM64EC
Build-DimeTarget DIME x64
Build-DimeTarget DIME Win32
Build-DimeTarget DIMESettings Win32
Select-String -Path src\BuildInfo.h -Pattern 'BUILD_COMMIT_COUNT|BUILD_VERSION_STR '
```

### 5. 建置輸出 / Build Output

| 專案與平台 / Target | 輸出檔案 / Output | 用途 / Use |
| --- | --- | --- |
| DIME ARM64EC | `src\Release\ARM64EC\DIME.dll` | Windows on ARM |
| DIME x64 | `src\Release\x64\DIME.dll` | 64 位元 Windows / AMD64 Windows |
| DIME Win32 | `src\Release\Win32\DIME.dll` | 32 位元應用程式 / x86 applications |
| DIMESettings Win32 | `src\Release\DIMESettings.exe` | 所有平台共用 / Settings UI and CLI for all platforms |

若要驗證變更，請在同一個 PowerShell 工作階段執行[自動化測試](BUILD_TEST_ENV.md#4-run-automated-tests)，再製作安裝程式。

To verify a change, run the [automated tests](BUILD_TEST_ENV.md#4-run-automated-tests) in this PowerShell session before packaging.

## 編譯安裝程式 / Build Installer

DIME v1.3 及 2.0 使用 [WiX 封裝指令碼](../installer/deploy-wix-installer.ps1)。v1.2 及更早版本使用 [NSIS](../installer/deploy-installer.ps1)。

Use the [WiX packaging script](../installer/deploy-wix-installer.ps1) for DIME v1.3 and later. A source export without Git data needs `-CommitCount <commit count>`, and `-CoreRevision <lime-core commit>` or the file `installer/lime-core-revision.txt`. `-Nightly` marks a nightly build: the product name, the installer windows, and DIME Settings show `(nightly build pre-release) 2.0.<count>.<date>`, and the script does not change the README. `installer/wix/Test-DIMEInstaller.ps1 -StaticOnly -PackageDir <folder>` checks finished packages and installs nothing; add `-Nightly` for a nightly build. The [legacy NSIS script](../installer/deploy-installer.ps1) applies to v1.2 and earlier.

### 準備安裝程式檔案 / Prepare Installer Files

確保所有必要的字典檔案已放置在 `installer/` 目錄：

Ensure all required dictionary files are placed in the `installer/` directory:

```
installer/
├── lime.db                # 初始詞庫，倉頡、行列、注音的碼表
├── Array.cin              # 行列 30 主碼表
├── Array40.cin            # 行列 40 主碼表
├── Array-Ext-B.cin        # 行列 CJK Ext-B
├── Array-Ext-CD.cin       # 行列 CJK Ext-CD
├── Array-Ext-EF.cin       # 行列 CJK 擴充碼表
├── Array-Phrase.cin       # 行列詞庫
├── Array-shortcode.cin    # 行列簡碼
├── Array-special.cin      # 行列特別碼
├── bpmf-ext.cin           # 注音碼表
├── bpmf-punctuations.cin  # 注音標點碼表
├── TCFreq.cin             # 字頻表（備用）
└── TCSC.cin               # 繁簡轉換表（備用）
```

行列和注音的 `.cin` 檔案是備用碼表。`lime.db` 有相同的內容。更改這些檔案後，請執行 `python scripts/add_input_tables.py` 更新 `lime.db`。詳見 [LIME_DB_SEED.md](LIME_DB_SEED.md)。

The `.cin` files of 行列 and 注音 are the fallback tables. `lime.db` has the same content. After a change of these files, run `python scripts/add_input_tables.py` to update `lime.db`. See [LIME_DB_SEED.md](LIME_DB_SEED.md).

`TCFreq.cin` 和 `TCSC.cin` 也是備用檔案，由指令碼產生。語言模型改變後，請執行 `python scripts/build_tcfreq_table.py`。lime-core 的繁簡轉換表改變後，請執行 `python scripts/build_tcsc_table.py src/rust <commit>`。提交後再執行 `python scripts/list_supplied_table_hashes.py`。

`TCFreq.cin` and `TCSC.cin` are fallback files too. Scripts make them. After a change of the language model, run `python scripts/build_tcfreq_table.py`. After a change of the 繁簡 table in lime-core, run `python scripts/build_tcsc_table.py src/rust <commit>`. Commit the files, and then run `python scripts/list_supplied_table_hashes.py`.

請保留 `installer/` 中隨附碼表的 UTF-16LE 編碼與位元組順序記號（BOM）。

Keep the bundled `.cin` files in `installer/` in UTF-16LE with a byte order mark (BOM).

---

### WiX MSI 安裝程式 (v1.3+) / WiX MSI Installer (v1.3+)

WiX 安裝程式產生一個 Burn bundle (`DIME-Universal.exe`)，內含兩個 MSI 套件：

The WiX installer produces a Burn bundle (`DIME-Universal.exe`) containing two MSI packages:

- `DIME-64bit.msi` — 64 位元 Windows (AMD64 + ARM64)
- `DIME-32bit.msi` — 32 位元 Windows

WiX 安裝程式只負責安裝 DIME。封裝指令碼以專案的預設設定建置 DIME，並會先檢查 Git 子模組、Rust 工具鏈及四個 Windows 目標，再依序建置各平台。

The WiX installers only install DIME. The packaging script builds DIME with the default settings of the project. It checks the submodule, Rust toolchain, and four Windows Rust targets before it builds.

#### 本機測試套件 / Local test package

在建置時使用的 PowerShell 工作階段執行下列指令。指令碼會重新建置各平台的 DIME DLL，並建置 x64 與 Win32 的 MSI 自訂動作。測試套件存放在 `$run\installer`，並略過 ZIP 與 README 校驗碼更新。

Run this block in the build session. The script rebuilds all DIME DLLs and builds the x64 and Win32 custom actions. The options below put the bundle and both MSIs in `$run\installer` and skip ZIP creation and README checksum updates.

```powershell
$package = Join-Path $run 'installer'
Push-Location (Join-Path $repo 'installer')
try {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\deploy-wix-installer.ps1 `
        -NonInteractive -SkipChecksumUpdate -OutputDir $package *> "$run\package.log"
    if ($LASTEXITCODE) { throw "Inspect $run\package.log" }
} finally {
    Pop-Location
}
Get-FileHash "$package\DIME-Universal.exe","$package\DIME-64bit.msi","$package\DIME-32bit.msi"
$repo
$package
git status --short
```

記下 `$package` 和 `$repo` 路徑。請依照[安裝驗證步驟](BUILD_TEST_ENV.md#5-verify-a-local-installation)檢查已安裝的檔案。

Save the `$package` and `$repo` paths. Continue with [local installation checks](BUILD_TEST_ENV.md#5-verify-a-local-installation).

#### 發行套件 / Distribution package

[建置工作流程](../.github/workflows/build_installer.yml)會製作發行套件。若要在本機重現此步驟，請從儲存庫根目錄執行下列指令。這會覆寫 `installer` 中的發行檔案並更新 README 的 SHA-256 校驗碼。

The [build workflow](../.github/workflows/build_installer.yml) packages developer downloads. To reproduce this step locally, run the following commands from the repository root. They replace the distribution files in `installer` and update the SHA-256 checksums in the README.

```powershell
Push-Location (Join-Path $repo 'installer')
try {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\deploy-wix-installer.ps1 -NonInteractive
    if ($LASTEXITCODE) { throw 'Packaging failed' }
} finally {
    Pop-Location
}
```

**可選參數 / Optional Parameters:**

| 參數 Parameter | 說明 Description |
| --- | --- |
| `-ProductVersionOverride "2.0.500.0"` | 指定套件版本 / Override the package version |
| `-OutputDir "path"` | 指定輸出目錄 / Specify output directory |
| `-NonInteractive` | 無人值守模式（CI/CD 用）/ Unattended mode (for CI/CD) |
| `-DiagnosticLogging` | 啟用診斷記錄 / Enable diagnostic logging |
| `-SkipChecksumUpdate` | 跳過 ZIP 與校驗和步驟 / Skip ZIP and checksum steps |

**輸出檔案 / Output Files:**

```
installer/
├── DIME-Universal.exe    # Burn bundle 安裝程式 (自動偵測 OS 架構)
├── DIME-64bit.msi        # 64 位元 MSI (可獨立安裝)
├── DIME-32bit.msi        # 32 位元 MSI (可獨立安裝)
└── DIME-Universal.zip    # 安裝程式壓縮檔
```

安裝程式架構請參閱 [MSI_INSTALLER.md](MSI_INSTALLER.md)。

See [MSI_INSTALLER.md](MSI_INSTALLER.md) for the installer architecture.
