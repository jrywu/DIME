# github-push.ps1
#
# 用途：把目前的修改推到 fork，並（選擇性）用 GitHub API 建立 Pull Request。
#       token 一律從 .env 讀取，不會出現在命令列或 URL 裡。
#
# .env 需要的兩行（範例见 e:\Code\web_advertise\.env）：
#   GITHUB_USERNAME=fenky
#   GITHUB_TOKEN=ghp_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx   # 需要 repo 權限
#
# 範例：
#   # 只推分支（預設推目前的分支到 fork）
#   & E:\Code\DIME\scripts\github-push.ps1
#
#   # 推分支並建立 PR（標題與內文檔）
#   & E:\Code\DIME\scripts\github-push.ps1 -CreatePr `
#       -PrTitle 'feat(ime): 遊戲（空 text store）降级輸入模式 + 修正多處 null 解參考当機' `
#       -PrBodyFile 'E:\Code\DIME\MD\2026-11-29-Issue與PR說明.md'
#
#   # 建立 Issue（同一份說明的第一節可直接當成內容，或另給檔案）
#   & E:\Code\DIME\scripts\github-push.ps1 -CreateIssue `
#       -IssueTitle 'TSF 在空 text store host（例如《魔獸世界》）完全不吃鍵；另有多處 null 解參考会当機' `
#       -IssueBodyFile 'E:\Code\DIME\MD\2026-11-29-Issue與PR說明.md'

param(
    [string] $Branch = '',                       # 預設 = 目前分支
    [string] $EnvPath = 'e:\Code\web_advertise\.env',
    [string] $RepoDir = '',                       # 預設 = 這個腳本所在的 repo
    [string] $ForkOwner = '',                     # 預設 = .env 的 GITHUB_USERNAME
    [switch] $CreatePr,
    [string] $PrTitle = '',
    [string] $PrBodyFile = '',
    [string] $PrBase = 'master',
    [switch] $CreateIssue,
    [string] $IssueTitle = '',
    [string] $IssueBodyFile = '',
    [string] $IssueRepoOverride = ''              # 例：'jrywu/DIME'（預設 upstream）
)

$ErrorActionPreference = 'Stop'

function Read-EnvValue([string] $path, [string] $key) {
    if (-not (Test-Path $path)) { throw "找不到 .env：$path" }
    $line = Get-Content $path | Where-Object { $_ -match "^\s*$key\s*=" } | Select-Object -First 1
    if (-not $line) { throw "$path 裡沒有 $key" }
    return ($line -replace "^\s*$key\s*=\s*", '').Trim().Trim('"')
}

function Invoke-GitHub([string] $method, [string] $uri, $body) {
    $params = @{
        Method      = $method
        Uri         = $uri
        Headers     = @{ Authorization = "Bearer $script:token"; 'User-Agent' = 'dime-github-push' }
        TimeoutSec  = 30
    }
    if ($null -ne $body) {
        $params['ContentType'] = 'application/json; charset=utf-8'
        $params['Body'] = ($body | ConvertTo-Json -Depth 8)
    }
    return Invoke-RestMethod @params
}

# ---------------------------------------------------------------- 準備
$repoDir = if ($RepoDir) { $RepoDir } else { (Resolve-Path (Join-Path $PSScriptRoot '..')).Path }
$token = Read-EnvValue $EnvPath 'GITHUB_TOKEN'
$username = if ($ForkOwner) { $ForkOwner } else { Read-EnvValue $EnvPath 'GITHUB_USERNAME' }

$remoteLines = & git -C $repoDir remote -v
$originLine = $remoteLines | Where-Object { $_ -match '^origin\s+\S+' } | Select-Object -First 1
if (-not $originLine) { throw '沒有 origin remote，無法判斷 upstream。' }
$originUrl = ($originLine -split '\s+')[1]
$upstreamMatch = [regex]::Match($originUrl, 'github\.com[:/](?<o>[^/]+)/(?<r>[^/.]+)')
if (-not $upstreamMatch.Success) { throw "無法由 origin 解析 upstream：$originUrl" }
$upstreamOwner = $upstreamMatch.Groups['o'].Value
$upstreamRepo = $upstreamMatch.Groups['r'].Value

$branch = if ($Branch) { $Branch } else { (& git -C $repoDir branch --show-current) }
if (-not $branch) { throw '無法決定分支（請給 -Branch）' }

"repo      : $repoDir"
"upstream  : $upstreamOwner/$upstreamRepo"
"fork      : $username/$upstreamRepo"
"branch    : $branch"

# fork 必須已存在（不存在就用 API 建立，避免手動按 Fork）
try {
    Invoke-GitHub Get "https://api.github.com/repos/$username/$upstreamRepo" $null | Out-Null
    "fork 已存在：$username/$upstreamRepo"
} catch {
    "$username/$upstreamRepo 不存在，改用 API 建立 fork …"
    Invoke-GitHub Post "https://api.github.com/repos/$upstreamOwner/$upstreamRepo/forks" $null | Out-Null
    Start-Sleep -Seconds 6
}

# ---------------------------------------------------------------- 推送（token 放標頭，不進 URL）
$b64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes("$username`:$token"))
& git -C $repoDir -c "http.extraheader=AUTHORIZATION: basic $b64" push -u "https://github.com/$username/$upstreamRepo.git" $branch 2>&1 |
    ForEach-Object { $_.ToString() }
if ($LASTEXITCODE -ne 0) { throw "git push 失敗（exit $LASTEXITCODE）" }

$compareUrl = "https://github.com/$upstreamOwner/$upstreamRepo/compare/$PrBase...$username`:$upstreamRepo`:$branch"
"`n瀏覽器開 PR：$compareUrl"

# ---------------------------------------------------------------- 選性：建立 PR / Issue
if ($CreatePr) {
    if (-not $PrTitle) { throw '-CreatePr 需要 -PrTitle' }
    $bodyText = if ($PrBodyFile) { Get-Content $PrBodyFile -Raw -Encoding utf8 } else { '' }
    $pr = Invoke-GitHub Post "https://api.github.com/repos/$upstreamOwner/$upstreamRepo/pulls" @{
        title = $PrTitle; head = "$username`:$branch"; base = $PrBase; body = $bodyText
    }
    "`n已建立 Pull Request：$($pr.html_url)"
}

if ($CreateIssue) {
    if (-not $IssueTitle) { throw '-CreateIssue 需要 -IssueTitle' }
    $target = if ($IssueRepoOverride) { $IssueRepoOverride } else { "$upstreamOwner/$upstreamRepo" }
    $issueBody = if ($IssueBodyFile) { Get-Content $IssueBodyFile -Raw -Encoding utf8 } else { '' }
    $issue = Invoke-GitHub Post "https://api.github.com/repos/$target/issues" @{
        title = $IssueTitle; body = $issueBody
    }
    "已建立 Issue（$target）：$($issue.html_url)"
}
