# 在保留的測試虛擬機執行此指令碼。指定獨立的設定程式和空白記錄資料夾。
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet('away-unchanged','away-edit','fresh','legacy-edit','txt-change','cin-change',
                 'txt-appear','cin-appear','palette-light','palette-dark','ini-refuse','ini-block','nul-edit','nul-unchanged','quoted-space','quoted-tabs','mixed-quotes','nested-quotes',
                 'quoted','locked','unchanged','spaces','mode','different','empty','invalid','save','discard','validation','decode','strict')]
    [Parameter(Mandatory)][string]$Case
)
if (!(Test-Path -LiteralPath $Out -PathType Container) -or (Get-ChildItem -LiteralPath $Out -Filter 'DAYI-Custom.*')) { throw 'Use a new record folder.' }
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if ((Get-Process DIMESettings -ErrorAction SilentlyContinue) -or $Exe.StartsWith($env:ProgramFiles)) {
    throw 'Use a separate test program and close all settings windows.'
}
$root = Join-Path $env:TEMP ("DimeSettings-" + [guid]::NewGuid())
$roam = "$root\AppData\Roaming"
$folder = "$roam\DIME"
$ini = "$folder\DayiConfig.ini"
$txt = "$folder\DAYI-Custom.txt"
$cin = "$folder\DAYI-Custom.cin"
$source = "$root\rows.txt"
$children = [Collections.Generic.List[Diagnostics.Process]]::new()
function Start-Fixture($program, $arguments) {
    $info = [Diagnostics.ProcessStartInfo]::new($program)
    $info.UseShellExecute = $false
    $info.WorkingDirectory = $root
    $info.EnvironmentVariables['USERPROFILE'] = $root
    $info.EnvironmentVariables['APPDATA'] = $roam
    $info.EnvironmentVariables['LOCALAPPDATA'] = "$root\AppData\Local"
    $info.EnvironmentVariables['TEMP'] = $info.EnvironmentVariables['TMP'] = "$root\Temp"
    $info.Arguments = ($arguments | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
    "$program $arguments" | Add-Content "$Out\commands.txt"
    $process = [Diagnostics.Process]::Start($info)
    $children.Add($process)
    return $process
}
function Start-Dayi { Start-Fixture $Exe (@('--mode','dayi') + $args) }
function Assert-Exit($process, $expected = 0) {
    if (!$process.WaitForExit(8000) -or $process.ExitCode -ne $expected) {
        throw "Expected $expected. Got $($process.ExitCode) for $($process.StartInfo.Arguments)"
    }
}
function Assert-True($condition, $label) {
    if (!$condition) { throw $label }
    Write-Output "PASS $label"
}
function Get-Pair { (Get-FileHash -LiteralPath $txt,$cin).Hash -join '/' }
function Get-Rows($file) { [IO.File]::ReadAllText($file).Replace("`r",'').TrimEnd() }
try {
    New-Item -ItemType Directory $folder,"$root\Desktop","$root\Documents","$root\Downloads","$root\AppData\Local","$root\Temp" | Out-Null

    Assert-Exit (Start-Fixture "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" @('-NoProfile','-Command','if ([Environment]::GetFolderPath(26) -ne $env:APPDATA -or [Environment]::GetFolderPath(28) -ne $env:LOCALAPPDATA){exit 1}'))
    Assert-Exit (Start-Dayi --set FontSize 19)
    Assert-Exit (Start-Fixture $Exe @('--mode','array','--set','FontSize','17'))
    $nulCase=$Case -in 'nul-edit','nul-unchanged'
    $seed=if($nulCase){"a 原`r`nc 甲"}else{'a 原'}
    [IO.File]::WriteAllText($source,$seed,[Text.Encoding]::Unicode)
    $away=$Case -in 'away-edit','away-unchanged'
    $member=$Case -in 'txt-appear','cin-appear','txt-change','cin-change'
    $absent=$Case -in 'fresh','txt-appear','cin-appear'
    $palette=$Case -in 'palette-light','palette-dark'
    $reverse=$Case -eq 'palette-dark'
    if($palette){$Case='ini-refuse'}
    $paired=$member -or $Case -in 'legacy-edit','ini-refuse','ini-block','fresh'
    if($absent){
        Assert-True ((Test-Path $folder) -and !(Test-Path $txt) -and !(Test-Path $cin)) 'Valid empty profile'
    }else{ Assert-Exit (Start-Dayi --import-custom $source) }
    if($away -or ($paired -and !$absent)){
        Copy-Item $txt "$Out\before.txt"
        Copy-Item $cin "$Out\before.cin"
    }
    if($nulCase){
        # 兩列都能通過驗證。讀取第一列後遇到 NUL 不可視為讀取成功。
        [IO.File]::WriteAllText($txt,("a 原" + [char]0 + "`r`nc 甲"),[Text.Encoding]::Unicode)
        Copy-Item $txt "$Out\before.txt"
        Copy-Item $cin "$Out\before.cin"
    }
    $before=if($absent){"absent"}else{Get-Pair}
    "profile=$root initial=$before"
    function Show-Pair {
        "txt=$(Get-Rows $txt) cin=$(Get-Rows $cin) pair=$(Get-Pair)"
        Copy-Item $txt,$cin $Out
    }
    if($Case -eq 'strict'){
        [IO.File]::WriteAllText($source,'a New York',[Text.Encoding]::Unicode)
        Assert-Exit (Start-Dayi --import-custom $source) 3
        Assert-True ((Get-Pair) -eq $before) 'Strict import preserves both files'
        return
    }
    function Assert-Row($text,$value) {
        Assert-True ((Get-Rows $txt) -ceq $text) 'TXT'
        Assert-True ((Get-Rows $cin) -ceq ("%chardef begin`n" + '"a"' + [char]9 + '"' + $value + '"' + "`n%chardef end")) 'CIN'
    }
    if($Case -in 'quoted-space','quoted-tabs','mixed-quotes','nested-quotes'){
        $separator=if($Case -eq 'quoted-tabs'){ "`t`t" }else{ ' ' }
        $row='"a"' + $separator + '"甲"'
        $fields='"a"' + [char]9 + '"甲"'
        if($Case -eq 'mixed-quotes'){
            $row='a "甲"'
            $fields='"a"' + [char]9 + '"\"甲\""'
        }
        if($Case -eq 'nested-quotes'){
            $row='"a"' + [char]9 + '"甲"乙"'
            $fields='"\"a\""' + [char]9 + '"\"甲\"乙\""'
        }
        [IO.File]::WriteAllText($source,$row,[Text.Encoding]::Unicode)
        Assert-Exit (Start-Dayi --no-validate --import-custom $source)
        Show-Pair
        $expected="%chardef begin`r`n" + $fields + "`r`n%chardef end`r`n"
        [IO.File]::WriteAllText("$root\expected.cin",$expected,[Text.Encoding]::Unicode)
        Assert-True ((Get-FileHash $source).Hash -eq (Get-FileHash $txt).Hash) 'Exact original TXT bytes'
        Assert-True ((Get-FileHash "$root\expected.cin").Hash -eq (Get-FileHash $cin).Hash) 'Exact CIN bytes'
        return
    }
    if($Case -eq 'quoted'){
        [IO.File]::WriteAllText($source,('"a"'+[char]9+'"甲"'),[Text.Encoding]::Unicode)
        Assert-Exit (Start-Dayi --no-validate --import-custom $source)
        Show-Pair
        Assert-Row ('"a"'+[char]9+'"甲"') 甲
        return
    }
    Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class SettingsProbe {
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h,int x,int y,int w,int height,bool repaint);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,int msg,int w,int l);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,int msg,int w,string l);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,int msg,int w,StringBuilder l);
    [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetWindowLongW(IntPtr h,int index);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
    public delegate bool Callback(IntPtr h,IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback cb,IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
    public static IntPtr Find(IntPtr parent,uint pid,int id,string cls) {
        IntPtr found=IntPtr.Zero;
        Callback cb=delegate(IntPtr h,IntPtr l){
            uint p; GetWindowThreadProcessId(h,out p);
            if(p!=pid || (id!=0 && GetDlgCtrlID(h)!=id)) return true;
            var name=new StringBuilder(100); GetClassName(h,name,100);
            if(cls!="" && !String.Equals(name.ToString(),cls,StringComparison.OrdinalIgnoreCase))return true;
            found=h; return false;
        };
        if(parent==IntPtr.Zero) EnumWindows(cb,IntPtr.Zero); else EnumChildWindows(parent,cb,IntPtr.Zero);
        return found;
    }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out Rect r);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
    [DllImport("user32.dll")] public static extern int MapWindowPoints(IntPtr from,IntPtr to,ref Rect r,uint count);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll",EntryPoint="SendMessageW")] public static extern IntPtr GetCheck(IntPtr h,int msg,int w,int l);
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr h);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr h,IntPtr dc);
    [DllImport("gdi32.dll")] static extern uint GetPixel(IntPtr dc,int x,int y);
    public static uint Sample(IntPtr h){
        Rect r;
        if(!GetClientRect(h,out r))throw new Exception("Missing swatch");
        var dc=GetDC(h);
        try{return GetPixel(dc,r.right/2,r.bottom/2);}
        finally{ReleaseDC(h,dc);}
    }
    public struct Rect { public int left,top,right,bottom; }
    public static string Read(IntPtr h) {
        var text = new StringBuilder(512);
        SendMessage(h,13,512,text);
        return text.ToString();
    }
}
'@
    function Wait-Window($class, $caption) {
        for ($i=0; $i -lt 100; ++$i) {
            $handle = if ($caption) { [SettingsProbe]::FindWindow($class,$caption) } else { $gui.Refresh(); $gui.MainWindowHandle }
            if ($gui.HasExited) { throw "Settings exited before $class" }
            [uint32]$owner = 0
            [void][SettingsProbe]::GetWindowThreadProcessId($handle,[ref]$owner)
            if ($owner -eq $gui.Id) { return $handle }
            Start-Sleep -Milliseconds 50
        }
        throw "Missing window $class $caption"
    }
    function Invoke-Click($handle,$x,$y) {
        $point = [int]($x*$scale) + ([int]($y*$scale) -shl 16)
        [void][SettingsProbe]::PostMessage($handle,513,1,$point)
        Start-Sleep -Milliseconds 450
    }
    if($palette){
        $from=if($reverse){2}else{1}
        $to=3-$from
        $keys='ItemColor','SelectedItemColor','ItemBGColor','PhraseColor','NumberColor','SelectedBGItemColor'
        $ids=1105,1109,1104,1107,1106,1108
        $colors=@{}
        $issues=[Collections.Generic.List[string]]::new()
        $seedIni=[IO.File]::ReadAllText($ini) -replace 'ColorMode = \d',"ColorMode = $from"
        foreach($mode in 1,2){
            $prefix=if($mode -eq 1){'Light'}else{'Dark'}
            foreach($i in 0..5){
                $key=$prefix+$keys[$i]
                $value='0x{0:X6}' -f ($mode*0x431725+$i*0x030507)
                $colors[$key]=$value
                $seedIni=$seedIni -replace "$key = 0x[0-9A-Fa-f]+","$key = $value"
            }
        }
        [IO.File]::WriteAllText($ini,$seedIni,[Text.Encoding]::Unicode)
        Copy-Item $ini "$Out\seed.ini"
        $drawing=@{}
        function Check-Palette($tag,$expected){
            $combo=[SettingsProbe]::Find($sheet,$gui.Id,1163,'')
            $index=[SettingsProbe]::GetCheck($combo,327,0,0).ToInt32()
            $mode=[SettingsProbe]::GetCheck($combo,336,$index,0).ToInt32()
            "$tag mode=$mode expected=$expected"
            if($mode -ne $expected){$issues.Add("$tag mode")}
            $prefix=if($expected -eq 1){'Light'}else{'Dark'}
            foreach($i in 0..5){
                $box=[SettingsProbe]::Find($sheet,$gui.Id,$ids[$i],'')
                if(![SettingsProbe]::IsWindowVisible($box) -or ![SettingsProbe]::IsWindowEnabled($box)){throw 'Invisible swatch'}
                $key=$prefix+$keys[$i]
                $actual='0x{0:X6}' -f [SettingsProbe]::Sample($box)
                # WM_DRAWITEM 會將停用狀態的每個色彩分量與白色取平均。全部色塊都必須採用相同的繪法。
                $rgb=[Convert]::ToInt32($colors[$key],16)
                $dim=0
                foreach($shift in 0,8,16){
                    $channel=($rgb -shr $shift) -band 255
                    $dim=$dim -bor ((($channel+255) -shr 1) -shl $shift)
                }
                if(!$drawing.Count){$drawing.dim=($actual -ceq ('0x{0:X6}' -f $dim))}
                $pixel=if($drawing.dim){'0x{0:X6}' -f $dim}else{$colors[$key]}
                "$tag $key source=$($colors[$key]) expected=$pixel actual=$actual"
                if($actual -cne $pixel){$issues.Add("$tag $key")}
            }
        }
    }
    $legacy=$away -or $paired -or $nulCase -or $Case -in 'locked','unchanged','spaces'
    $gui=if($legacy){Start-Fixture $Exe @('--legacy')}else{Start-Dayi}
    [void]$gui.WaitForInputIdle(5000)
    $main=Wait-Window main $null
    $previousDpi=[SettingsProbe]::SetThreadDpiAwarenessContext(-4)
    Start-Sleep -Milliseconds 700
    "pid=$($gui.Id) exe=$($gui.MainModule.FileName) sha256=$((Get-FileHash $gui.MainModule.FileName).Hash)"
    if($gui.MainModule.FileName -ne $Exe){throw 'exe'}
    function Send-Post($h,$m,$w,$l=0){
        if(!$h.ToInt64() -or ![SettingsProbe]::PostMessage($h,$m,$w,$l)){throw "post $m $w"}
        Start-Sleep -Milliseconds 500
    }
    function Find-Dialog { [SettingsProbe]::Find(0,$gui.Id,0,'#32770') }
    if($legacy){
        if($Case -in 'locked','unchanged'){$held=[IO.File]::Open($txt,'Open','Read','None')}
        try{
            if($away){
                $backup="$root\offline"
                if((Resolve-Path -LiteralPath $folder).Path -ne "$root\AppData\Roaming\DIME" -or (Test-Path $backup)){throw 'path'}
                Move-Item -LiteralPath $folder -Destination $backup
                "Before dictionary page parent missing=$(!(Test-Path $folder))"
            }
            Send-Post $main 273 1000
            Start-Sleep -Milliseconds 700
            $sheet=Find-Dialog
            if($palette){Check-Palette opened $from}
            if($Case -in 'ini-refuse','ini-block'){
                $font=[SettingsProbe]::Find($sheet,$gui.Id,1102,'')
                Assert-True ([SettingsProbe]::Read($font) -eq '19') 'Displayed font'
                $toggle=[SettingsProbe]::Find($sheet,$gui.Id,1124,'')
                Send-Post $toggle 245 0
                Assert-True ([SettingsProbe]::IsWindowEnabled([SettingsProbe]::GetDlgItem($sheet,12321))) 'Common page changed'
            }
            Send-Post $sheet 1125 1
            $editor=[SettingsProbe]::Find($sheet,$gui.Id,1145,'')
            if(!$editor.ToInt64()){throw 'missing legacy editor'}
            "initial editor=$([SettingsProbe]::Read($editor)) enabled=$([SettingsProbe]::IsWindowEnabled($editor))"
        }finally{if($held){$held.Dispose()}}
        if($away){
            "After dictionary page parent missing=$(!(Test-Path $folder))"
            if(Test-Path $folder){
                Get-ChildItem $folder -Name
                if((Resolve-Path $folder).Path -ne "$root\AppData\Roaming\DIME"){throw 'fixture'}
                Move-Item -LiteralPath $folder -Destination "$root\created"
            }
            if((Resolve-Path -LiteralPath $backup).Path -ne "$root\offline"){throw 'path'}
            Move-Item -LiteralPath $backup -Destination $folder
            Assert-True ((Get-Pair) -eq $before) 'Reconnected original files'
        }
        if($away -or $paired){
            $iniHash=(Get-FileHash $ini).Hash
            $iniStamp=(Get-Item $ini).LastWriteTimeUtc.Ticks
        }
        if($nulCase -or $away){
            $page=[SettingsProbe]::GetParent($editor)
            $import=[SettingsProbe]::GetDlgItem($page,1136)
            $export=[SettingsProbe]::GetDlgItem($page,1135)
            $apply=[SettingsProbe]::GetDlgItem($sheet,12321)
            Assert-True ($import.ToInt64() -and $export.ToInt64() -and $apply.ToInt64()) 'Legacy controls exist'
            $warning=[SettingsProbe]::Read($editor).Contains('無法讀取')
            $readOnly=([SettingsProbe]::GetWindowLongW($editor,-16) -band 0x800) -ne 0
            $blocked=![SettingsProbe]::IsWindowEnabled($import) -and ![SettingsProbe]::IsWindowEnabled($export)
            $clean=![SettingsProbe]::IsWindowEnabled($apply)
            "warning=$warning readOnly=$readOnly blocked=$blocked clean=$clean"
        }elseif($paired){
            $expected=if($absent){''}else{'a 原'}
            Assert-True (([SettingsProbe]::Read($editor) -ceq $expected) -and
                !([SettingsProbe]::GetWindowLongW($editor,-16) -band 0x800)) 'Writable editor with expected text'
        }elseif($Case -ne 'spaces'){ Assert-True ([SettingsProbe]::Read($editor).Contains('無法讀取')) 'Read warning' }
        if($Case -notin 'unchanged','nul-unchanged','away-unchanged'){
            $row=if($Case -eq 'spaces'){'a New York'}else{'b 乙'}
            [void][SettingsProbe]::SendMessage($editor,12,0,$row)
            Send-Post ([SettingsProbe]::GetParent($editor)) 273 (1145+0x3000000) $editor.ToInt32()
        }
        "editor=$([SettingsProbe]::Read($editor)) apply=$([SettingsProbe]::IsWindowEnabled([SettingsProbe]::GetDlgItem($sheet,12321)))"
        if($member){
            $isTxt=$Case.StartsWith('txt')
            $target=if($isTxt){$txt}else{$cin}
            $other=if($isTxt){$cin}else{$txt}
            $external=if($isTxt){'c 甲'}else{"%chardef begin`r`n"+'"c"'+[char]9+'"甲"'+"`r`n%chardef end`r`n"}
            [IO.File]::WriteAllText($target,$external,[Text.Encoding]::Unicode)
            $externalHash=(Get-FileHash $target).Hash
            Copy-Item $target "$Out\external"
            if(!$absent){$otherHash=(Get-FileHash $other).Hash}
        }
        if($Case -eq 'ini-refuse'){
            # 另一個視窗已變更字型大小。只鎖定讀取無法阻止 Windows 取代檔案。
            $current=[IO.File]::ReadAllText($ini)
            Assert-True ($current.Contains('FontSize = 19')) 'Initial INI font'
            $externalIni=if($palette){$current.Replace("ColorMode = $from","ColorMode = $to")}else{$current.Replace('FontSize = 19','FontSize = 20')}
            [IO.File]::WriteAllText($ini,$externalIni,[Text.Encoding]::Unicode)
            [IO.File]::SetLastWriteTimeUtc($ini,[DateTime]::UtcNow.AddSeconds(10))
            Copy-Item $ini "$Out\external.ini"
            $iniHash=(Get-FileHash $ini).Hash
            $iniStamp=(Get-Item $ini).LastWriteTimeUtc.Ticks
        }
        if($Case -eq 'ini-block'){
            $block="$ini.$($gui.Id).tmp"
            New-Item -ItemType Directory -Path $block | Out-Null
            try { $probe=[IO.File]::Open($block,'Create','Write'); $probe.Dispose(); throw 'Unexpected write' }
            catch [UnauthorizedAccessException] { "Denied $block $($_.Exception.Message)" }
        }
        function Record-Apply($tag){
            foreach($file in $ini,$txt,$cin){Copy-Item $file "$Out\$tag-$(Split-Path $file -Leaf)"}
            "$tag font=$([SettingsProbe]::Read($font)) draft=$([SettingsProbe]::Read($editor)) ini=$((Get-FileHash $ini).Hash) pair=$(Get-Pair)"
        }
        if($Case -in 'ini-refuse','ini-block'){Record-Apply initial}
        Send-Post $sheet 1134 0
        "dialog=$([SettingsProbe]::Read((Find-Dialog)))"
        if($Case -eq 'locked'){ Assert-True ([SettingsProbe]::Read((Find-Dialog)) -eq 'DIME 自訂詞庫') 'Apply refused' }
        if($away -or $paired){
            $title=[SettingsProbe]::Read((Find-Dialog))
            if($Case -in 'ini-refuse','ini-block'){
                Record-Apply warning
                Assert-True ($title -eq '設定錯誤') 'INI write refused'
                Send-Post (Find-Dialog) 16 0
                Assert-True ((Find-Dialog) -eq $sheet -and (Get-Pair) -eq $before) 'INI error stops dictionary Apply'
                Assert-True ([SettingsProbe]::Read($editor) -ceq 'b 乙') 'Editor retained'
            }
            Assert-True ((Get-FileHash $ini).Hash -eq $iniHash -and
                (Get-Item $ini).LastWriteTimeUtc.Ticks -eq $iniStamp) 'INI unchanged'
            if($member){
                Assert-True ($title -eq 'DIME 自訂詞庫') 'Pair conflict refused'
                Send-Post (Find-Dialog) 16 0
                Assert-True ([SettingsProbe]::Read($editor) -ceq 'b 乙') 'Editor retained'
                Assert-True ((Get-FileHash $target).Hash -eq $externalHash) 'Changed member retained'
                if($absent){Assert-True (!(Test-Path $other)) 'Other member still absent'}
                else{Assert-True ((Get-FileHash $other).Hash -eq $otherHash) 'Other member retained'}
                return
            }
            if($Case -in 'ini-refuse','ini-block'){
                Record-Apply dismissed
                if($palette){
                    Send-Post $sheet 1125 0
                    Check-Palette refreshed $to
                }
                if($Case -eq 'ini-refuse'){
                    Send-Post $sheet 1134 0
                    Record-Apply repeated
                    Assert-True ((Get-FileHash $ini).Hash -eq $iniHash -and (Get-Item $ini).LastWriteTimeUtc.Ticks -eq $iniStamp) 'Repeated Apply preserves competing INI'
                    Assert-True ((Get-Pair) -eq $before -and [SettingsProbe]::Read($editor) -ceq 'b 乙') 'Repeated Apply retains pair and draft'
                    if((Find-Dialog) -ne $sheet){Send-Post (Find-Dialog) 16 0}
                    Send-Post $sheet 1125 0
                    $expectedFont=if($palette){19}else{20}
                    Assert-True ([SettingsProbe]::Read($font) -eq $expectedFont) 'Refreshed font'
                    if($palette){Check-Palette repeated $to}
                    Send-Post $toggle 245 0
                }else{
                    Remove-Item -LiteralPath $block
                }
                if($reverse){Send-Post ([SettingsProbe]::GetDlgItem($sheet,1)) 245 0}else{Send-Post $sheet 1134 0}
                Record-Apply retried
                if($palette){
                    if($reverse){Assert-True ((Find-Dialog) -ne $sheet) 'OK closed sheet'}
                    else{Assert-True ((Find-Dialog) -eq $sheet) 'Apply stayed open'}
                    $saved=[IO.File]::ReadAllText($ini)
                    foreach($key in $colors.Keys){
                        $actual=[regex]::Match($saved,"$key = (0x[0-9A-Fa-f]+)").Groups[1].Value
                        "saved $key expected=$($colors[$key]) actual=$actual"
                        if($actual -cne $colors[$key]){$issues.Add("saved $key")}
                    }
                    $diff=Compare-Object ($externalIni -split '\r?\n') ($saved -split '\r?\n')
                    foreach($d in $diff){
                        "change $($d.SideIndicator) $($d.InputObject)"
                        if($d.InputObject -notmatch '^(ShowNotifyDesktop|ReloadReverseConversion|ReverseConversionDescription|AppPermissionSet|LoadTableMode) = '){$issues.Add($d.InputObject)}
                    }
                    Assert-True ($saved.Contains("ColorMode = $to") -and $saved.Contains('ShowNotifyDesktop = 0')) 'Mode and notification'
                    Assert-True ((Get-Rows $txt) -ceq 'b 乙' -and (Get-Rows $cin) -ceq ("%chardef begin`n"+'"b"'+[char]9+'"乙"'+"`n%chardef end")) 'Retried pair'
                    $savedHash=(Get-FileHash $ini).Hash
                    $savedPair=Get-Pair
                    if(!$reverse){Send-Post $sheet 16 0}
                    Send-Post $main 273 1000
                    Start-Sleep -Milliseconds 700
                    $sheet=Find-Dialog
                    Check-Palette reopened $to
                    $toggle=[SettingsProbe]::Find($sheet,$gui.Id,1124,'')
                    Assert-True ($toggle.ToInt64() -and ![SettingsProbe]::GetCheck($toggle,240,0,0).ToInt32()) 'Reopened notification'
                    Send-Post $sheet 1125 1
                    $editor=[SettingsProbe]::Find($sheet,$gui.Id,1145,'')
                    Assert-True ([SettingsProbe]::Read($editor) -ceq 'b 乙') 'Reopened draft'
                    Assert-True ((Get-FileHash $ini).Hash -eq $savedHash -and (Get-Pair) -eq $savedPair) 'Reopen did not write'
                    Assert-True (!$issues.Count) "Palette comparison $issues"
                    return
                }
                Assert-True ((Find-Dialog) -eq $sheet) 'Retry succeeded'
                $wanted=if($Case -eq 'ini-refuse'){20}else{19}
                $saved=[IO.File]::ReadAllText($ini)
                Assert-True ($saved.Contains("FontSize = $wanted") -and $saved.Contains('ShowNotifyDesktop = 0')) 'Font and intended toggle'
                Assert-True ((Get-Rows $txt) -ceq 'b 乙' -and (Get-Rows $cin) -ceq ("%chardef begin`n"+'"b"'+[char]9+'"乙"'+"`n%chardef end")) 'Retried pair'
                return
            }
            if($Case -in 'fresh','legacy-edit'){
                Show-Pair
                Assert-True ((Find-Dialog) -eq $sheet -and (Get-Rows $txt) -ceq 'b 乙') 'Saved TXT'
                Assert-True ((Get-Rows $cin) -ceq ("%chardef begin`n"+'"b"'+[char]9+'"乙"'+"`n%chardef end")) 'Saved CIN'
                return
            }
        }
        Show-Pair
        if($nulCase -or $away){
            $dialog=Find-Dialog
            $status=if($Case -in 'nul-unchanged','away-unchanged'){
                $dialog -eq $sheet -and ![SettingsProbe]::IsWindowEnabled($apply)
            }else{
                $dialog -ne $sheet -and [SettingsProbe]::Read($dialog) -eq 'DIME 自訂詞庫'
            }
            "applyStatus=$status samePair=$((Get-Pair) -eq $before)"
            Assert-True ((Get-Pair) -eq $before) 'Unreadable source preserves both originals'
            Assert-True ($clean -and $status) 'Apply status'
            Assert-True ($warning -and $readOnly -and $blocked) 'Unreadable table is read-only'
        }elseif($Case -eq 'spaces'){ Assert-Row 'a New York' 'New York' }
        else { Assert-True ((Get-Pair) -eq $before) 'Unread pair unchanged' }
        return
    }
    $scale=[SettingsProbe]::GetDpiForWindow($main)/96
    $height=if($Case -eq 'mode'){[int](700*$scale)}else{700}
    [void][SettingsProbe]::MoveWindow($main,0,0,([int](1050*$scale)),$height,$true)
    $area=[SettingsProbe]::GetDlgItem($main,2000)
    if($Case -eq 'mode'){
        # 開關由視窗繪製。用可見的重碼選字下拉選單定位，並核對隱藏按鈕的狀態。
        function Get-ToggleState($id) {
            $button=[SettingsProbe]::GetDlgItem($area,$id)
            if(!$button.ToInt64() -or ![SettingsProbe]::IsWindowEnabled($button)){throw "Unavailable toggle $id"}
            [SettingsProbe]::GetCheck($button,240,0,0).ToInt32()
        }
        function Get-TogglePoint($id) {
            $combo=[SettingsProbe]::GetDlgItem($area,3028)
            $rect=New-Object SettingsProbe+Rect
            if((Get-ToggleState 3040) -ne 0 -or ![SettingsProbe]::IsWindowVisible($combo) -or
                ![SettingsProbe]::GetWindowRect($combo,[ref]$rect)){throw 'Missing manual selection row'}
            [void][SettingsProbe]::MapWindowPoints([IntPtr]::Zero,$area,[ref]$rect,2)
            $pitch=[int](50*$scale)+1
            $offset=if($id -eq 3040){-$pitch}else{$pitch}
            @([int]($rect.right-20*$scale),([int](($rect.top+$rect.bottom)/2)+$offset))
        }
        function Invoke-Toggle($id,$point,$beforeState) {
            $bounds=New-Object SettingsProbe+Rect
            $x,$y=$point
            Assert-True ([SettingsProbe]::GetClientRect($area,[ref]$bounds) -and
                $x -gt 0 -and $x -lt $bounds.right -and $y -gt 0 -and $y -lt $bounds.bottom) 'Visible toggle'
            Assert-True ((Get-ToggleState $id) -eq $beforeState) "Initial state $id"
            "dpi=$([SettingsProbe]::GetDpiForWindow($main)) toggle=$id point=$x,$y"
            Send-Post $area 513 1 ($x + ($y -shl 16))
            Assert-True ((Get-ToggleState $id) -eq (1-$beforeState)) "Activated toggle $id"
        }
        function Show-Ini { (Get-Content $ini|Where-Object {$_ -match 'FontSize|Dayi|Beep'}) -join ' '; (Get-FileHash $ini).Hash }
        Show-Ini
        $twoCode=Get-TogglePoint 3040
        Invoke-Toggle 3040 $twoCode 0
        Show-Ini
        $written=(Get-FileHash $ini).Hash
        $stamp=(Get-Item $ini).LastWriteTimeUtc.Ticks
        Assert-True ((Get-Rows $ini) -match 'DayiTwoCode = 1') 'Same process wrote Dayi'
        Invoke-Click $main 100 112
        $held=[IO.File]::Open($ini,'Open','Read','None')
        try{Invoke-Click $main 100 75}finally{$held.Dispose()}
        $area=[SettingsProbe]::GetDlgItem($main,2000)
        Assert-True (!(Find-Dialog).ToInt64()) 'No warning before the edit'
        Assert-True ((Get-Item $ini).LastWriteTimeUtc.Ticks -eq $stamp -and (Get-FileHash $ini).Hash -eq $written) 'No write before the edit'
        Invoke-Toggle 3011 (Get-TogglePoint 3011) 1
        Show-Ini
        Assert-True ((Get-Item $ini).LastWriteTimeUtc.Ticks -eq $stamp -and (Get-FileHash $ini).Hash -eq $written -and (Get-Rows $ini) -match 'FontSize = 19') 'Failed load protects Dayi'
        $warning=Find-Dialog
        Assert-True ([SettingsProbe]::Read($warning) -eq '設定錯誤') 'Write refused'
        Send-Post $warning 16 0
        for($i=0;$i -lt 40 -and (Find-Dialog).ToInt64();++$i){Start-Sleep -Milliseconds 50}
        Assert-True (!(Find-Dialog).ToInt64()) 'Warning closed'
        $area=[SettingsProbe]::GetDlgItem($main,2000)
        Start-Sleep -Milliseconds 500
        # 二碼模式仍是第一列。重讀後下拉選單已隱藏。
        Invoke-Toggle 3040 $twoCode 1
        Show-Ini
        "after retry dialog=$([SettingsProbe]::Read((Find-Dialog)))"
        Assert-True ((Get-FileHash $ini).Hash -ne $written -and (Get-Rows $ini) -match 'DayiTwoCode = 0' -and (Get-Rows $ini) -match 'FontSize = 19') 'Retry preserves font'
        return
    }
    Invoke-Click $area 160 235
    Invoke-Click $area 160 305
    $editor=[SettingsProbe]::GetDlgItem($area,3200)
    if(!$editor.ToInt64()){throw 'missing editor'}
    $dirty=if($Case -eq 'validation'){'a'}else{'a 甲'}
    [void][SettingsProbe]::SendMessage($editor,12,0,$dirty)
    $value=switch($Case){'empty'{''} 'invalid'{'bad'} default{'b 乙'}}
    [IO.File]::WriteAllText($source,$value,[Text.Encoding]::Unicode)
    if($Case -eq 'decode'){[IO.File]::WriteAllBytes($source,[byte[]](255,254,0,0,97,0))}
    "editor=$([SettingsProbe]::Read($editor)) import=$value"
    Send-Post $area 273 3203
    Start-Sleep -Milliseconds 1100
    $dlg=Find-Dialog
    "file dialog=$dlg title=$([SettingsProbe]::Read($dlg))"
    if([SettingsProbe]::Read($dlg) -eq "Location is not available"){Send-Post $dlg 273 1; $dlg=Find-Dialog}
    $edit=[SettingsProbe]::Find($dlg,$gui.Id,0,'Edit')
    if(!$edit.ToInt64()){throw 'open file'}
    [void][SettingsProbe]::SendMessage($edit,12,0,$source)
    Send-Post $dlg 273 1
    Start-Sleep -Milliseconds 500
    $prompt=[SettingsProbe]::Find(0,$gui.Id,0,'DIMEThemedMsgBoxClass')
    "prompt=$([SettingsProbe]::Read($prompt))"
    $expected=$dirty
    if($Case -eq 'decode'){
        Assert-True ([SettingsProbe]::Read($prompt) -eq 'DIME 自建詞庫') 'Read error'
        Send-Post $prompt 256 13
    }else{
        Assert-True ([SettingsProbe]::Read($prompt) -eq '自建詞庫未儲存') 'Ask before replacement'
        if($Case -eq 'discard'){
            $rect=New-Object SettingsProbe+Rect
            [void][SettingsProbe]::GetClientRect($prompt,[ref]$rect)
            Invoke-Click $prompt ($rect.right/$scale-160) ($rect.bottom/$scale-35)
            $expected=$value
        }elseif($Case -in 'save','validation'){
            Send-Post $prompt 256 13
            if($Case -eq 'save'){ $expected=$value }
            else { Send-Post (Wait-Window DIMEThemedMsgBoxClass 自建詞庫格式錯誤) 256 13 }
        }else{Send-Post $prompt 256 27}
    }
    "after=$([SettingsProbe]::Read($editor))"
    Show-Pair
    Assert-True ([SettingsProbe]::Read($editor) -ceq $expected) 'Editor'
    if($Case -eq 'save'){Assert-Row 'a 甲' 甲}
    else{Assert-True ((Get-Pair) -eq $before) 'Pair unchanged'}
} finally {
    if ($previousDpi) { [void][SettingsProbe]::SetThreadDpiAwarenessContext($previousDpi) }
    foreach ($child in $children) {
        if (!$child.HasExited) { $child.Kill(); if(!$child.WaitForExit(3000)){throw "Settings cleanup timed out"} }
        $child.Dispose()
    }
    if (Test-Path -LiteralPath $root) {
        $path=(Resolve-Path -LiteralPath $root).Path
        if ($path -ne $root -or (Split-Path $path) -ne $env:TEMP) { throw 'Unexpected profile path' }
        Remove-Item -LiteralPath $path -Recurse -Force
    }
}
