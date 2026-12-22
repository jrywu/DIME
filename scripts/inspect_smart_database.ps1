# Purpose: show the state of the DIME smart selection database in one folder.
# The installer tests use it to compare Phrase.db and lime.db before and after an upgrade.
# Use: powershell -NoProfile -ExecutionPolicy Bypass -File inspect_smart_database.ps1 -Folder <folder>
#      Add -AddLearned <word> to add 7 uses of one word. This simulates learned data.
#      Add -Hold <seconds> to keep the database open the way SQLite does (read and write sharing).
# The script reads through winsqlite3.dll. It prints one line for each file.
param(
    [Parameter(Mandatory = $true)][string] $Folder,
    [string] $AddLearned = '',
    [int] $Hold = 0
)
$ErrorActionPreference = 'Stop'
Add-Type -Namespace DimeTest -Name Sqlite -MemberDefinition @'
[DllImport("winsqlite3.dll")] public static extern int sqlite3_open_v2(byte[] file, out IntPtr db, int flags, IntPtr vfs);
[DllImport("winsqlite3.dll")] public static extern int sqlite3_close(IntPtr db);
[DllImport("winsqlite3.dll")] public static extern int sqlite3_prepare_v2(IntPtr db, byte[] sql, int bytes, out IntPtr stmt, IntPtr tail);
[DllImport("winsqlite3.dll")] public static extern int sqlite3_bind_text(IntPtr stmt, int index, byte[] text, int bytes, IntPtr destructor);
[DllImport("winsqlite3.dll")] public static extern int sqlite3_step(IntPtr stmt);
[DllImport("winsqlite3.dll")] public static extern long sqlite3_column_int64(IntPtr stmt, int column);
[DllImport("winsqlite3.dll")] public static extern int sqlite3_finalize(IntPtr stmt);
'@

function Get-Utf8([string] $Text) { ,[Text.Encoding]::UTF8.GetBytes($Text + [char]0) }

# Run one statement. Return the first column of the first row, or $null.
function Invoke-Statement([IntPtr] $Db, [string] $Sql, [string] $Text = '') {
    $stmt = [IntPtr]::Zero
    $code = [DimeTest.Sqlite]::sqlite3_prepare_v2($Db, (Get-Utf8 $Sql), -1, [ref] $stmt, [IntPtr]::Zero)
    if ($code) { throw "sqlite3_prepare_v2 returned $code for: $Sql" }
    try {
        if ($Text) {
            $bytes = [Text.Encoding]::UTF8.GetBytes($Text)
            $code = [DimeTest.Sqlite]::sqlite3_bind_text($stmt, 1, $bytes, $bytes.Length, [IntPtr](-1))
            if ($code) { throw "sqlite3_bind_text returned $code" }
        }
        $code = [DimeTest.Sqlite]::sqlite3_step($stmt)
        if ($code -eq 100) { return [DimeTest.Sqlite]::sqlite3_column_int64($stmt, 0) }
        if ($code -ne 101) { throw "sqlite3_step returned $code for: $Sql" }
        return $null
    } finally {
        [void][DimeTest.Sqlite]::sqlite3_finalize($stmt)
    }
}

function Open-Database([string] $Path, [bool] $Write) {
    $db = [IntPtr]::Zero
    $flags = if ($Write) { 2 } else { 1 }   # SQLITE_OPEN_READWRITE or SQLITE_OPEN_READONLY
    $code = [DimeTest.Sqlite]::sqlite3_open_v2((Get-Utf8 $Path), [ref] $db, $flags, [IntPtr]::Zero)
    if ($code) { [void][DimeTest.Sqlite]::sqlite3_close($db); throw "sqlite3_open_v2 returned $code for $Path" }
    return $db
}

# Hash the file with full sharing, so an application that holds the file does not stop the read.
function Get-SharedHash([string] $Path) {
    $stream = [IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite, Delete')
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        return ([BitConverter]::ToString($sha.ComputeHash($stream)) -replace '-', '')
    } finally {
        $stream.Dispose()
    }
}

if (!(Test-Path -LiteralPath $Folder)) { Write-Output "folder absent: $Folder"; exit 0 }
$Folder = (Resolve-Path -LiteralPath $Folder).Path

foreach ($name in 'Phrase.db', 'lime.db') {
    $path = Join-Path $Folder $name
    if (!(Test-Path -LiteralPath $path)) { Write-Output "${name}: absent"; continue }
    if ($AddLearned) {
        $db = Open-Database $path $true
        try {
            [void](Invoke-Statement $db ("INSERT INTO ngram(context,word,userscore) VALUES('',?,7) " +
                "ON CONFLICT(context,word) DO UPDATE SET userscore=userscore+7") $AddLearned)
        } finally { [void][DimeTest.Sqlite]::sqlite3_close($db) }
    }
    $item = Get-Item -LiteralPath $path
    $db = Open-Database $path $false
    try {
        $version = Invoke-Statement $db 'PRAGMA user_version'
        $rows = Invoke-Statement $db 'SELECT count(*) FROM ngram'
        $learnedRows = Invoke-Statement $db 'SELECT count(*) FROM ngram WHERE userscore<>0'
        $learnedSum = Invoke-Statement $db 'SELECT coalesce(sum(userscore),0) FROM ngram'
    } finally { [void][DimeTest.Sqlite]::sqlite3_close($db) }
    Write-Output ("${name}: size=$($item.Length) modified=$($item.LastWriteTimeUtc.ToString('o')) user_version=$version " +
        "rows=$rows learnedRows=$learnedRows learnedSum=$learnedSum sha256=$(Get-SharedHash $path)")
}
foreach ($name in 'Phrase.db', 'lime.db') {
    foreach ($suffix in '-journal', '-wal', '-shm') {
        $path = Join-Path $Folder "$name$suffix"
        if (Test-Path -LiteralPath $path) { Write-Output "$name${suffix}: size=$((Get-Item -LiteralPath $path).Length)" }
    }
}

if ($Hold -gt 0) {
    $path = Join-Path $Folder 'Phrase.db'
    if (!(Test-Path -LiteralPath $path)) { $path = Join-Path $Folder 'lime.db' }
    # SQLite opens its database with read and write sharing and without delete sharing.
    $stream = [IO.File]::Open($path, 'Open', 'ReadWrite', 'ReadWrite')
    try {
        Write-Output "holding $path for $Hold seconds"
        Start-Sleep -Seconds $Hold
    } finally {
        $stream.Dispose()
    }
}
