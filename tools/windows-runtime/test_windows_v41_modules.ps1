# Maintained copy of the 0.14 release gate's w32_wp7.ps1, as updated
# and passed in the 0.15 release gate: 0.14 replaced Configure Modules with the port-box HP-41 Modules window: ports are read from its labels (control 200+port); the Move-up check is dropped (covered by w32ux_modules.ps1); New HP-41 Session Cancel/No/Yes kept.
# V41 on Windows: Configure HP-41 Modules Move up, and File > New HP-41 Session (Cancel/No/Yes).
# Derived from the first runtime checks: menu separators, icons, fonts, listing windows,
# PNG paper export, embedded paper scaling, Step
# One Instruction, Paste Stack label.
# Own processes/windows only; bounded waits; child APPDATA/LOCALAPPDATA redirected;
# HKCU ModelScale values backed up and restored, and the whole HKCU\Software\NonpareilPlus key snapshotted
# and restored exactly (registry_guard.ps1, staged beside this script);
# the clipboard is never accessed.
param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
$npGuard=Enter-NpRegistryGuard -Directory $Output   # before anything can change the key
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,StringBuilder b);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] public static extern IntPtr SetText(IntPtr h,uint m,IntPtr w,string b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int width,int height,uint flags);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr h,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr h,uint id,StringBuilder b,int n,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetClassLongPtr(IntPtr h,int index);
 [DllImport("user32.dll")] public static extern bool DrawIconEx(IntPtr dc,int x,int y,IntPtr icon,int w,int h,uint step,IntPtr brush,uint flags);
 [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
 [DllImport("user32.dll")] public static extern bool IsWindowUnicode(IntPtr h);
 public struct RECT{public int L,T,R,B;}
 public static string GetText(IntPtr h){int n=(int)SendMessage(h,0x0E,IntPtr.Zero,IntPtr.Zero);var b=new StringBuilder(n+2);SendMessage(h,0x0D,(IntPtr)(n+1),b);return b.ToString();}
 public static string[] ListItems(IntPtr h){int n=(int)SendMessage(h,0x18B,IntPtr.Zero,IntPtr.Zero);var r=new string[n];for(int i=0;i<n;i++){int len=(int)SendMessage(h,0x18A,(IntPtr)i,IntPtr.Zero);var b=new StringBuilder(len+2);SendMessage(h,0x189,(IntPtr)i,b);r[i]=b.ToString();}return r;}
 public static string Text(IntPtr h){var b=new StringBuilder(4096);GetWindowText(h,b,b.Capacity);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static string MenuText(IntPtr m,int pos){var b=new StringBuilder(512);GetMenuString(m,(uint)pos,b,b.Capacity,0x400);return b.ToString();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
 public static IntPtr[] Children(IntPtr parent){var l=new List<IntPtr>();EnumChildWindows(parent,(h,p)=>{l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
function Assert($yes,$message){if(!$yes){throw $message}}
function Command($h,$id){[UI]::SendMessage($h,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null}   # SendMessage returns once handled (was +300 ms)
$script:records=@();$script:notes=@();$script:checks=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};Assert $ok ("FAIL "+$name+": "+$detail)}
function Shot($h,$name){
 Wait-Painted $h -What 'shot'|Out-Null   # was a fixed 0.7 s
 $r=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$r)|Out-Null
 $b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [UI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
 $c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null
 $script:records+=[ordered]@{file=$name;client=("{0}x{1}" -f $c.R,$c.B)}
}
function Chars($h,$text){foreach($ch in $text.ToCharArray()){[UI]::SendMessage($h,258,[IntPtr][int]$ch,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 250;[UI]::SendMessage($h,257,[IntPtr][int]$ch,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 600}}
function Press($h,$dir,$model,$id){
 $kml=Get-Content -Raw (Join-Path $dir ('calculators/'+$model+'/'+$model+'.kml'))
 $body=[regex]::Match($kml,('(?m)^button\s+'+[regex]::Escape($id)+'\s+(.*?)\bend')).Groups[1].Value;Assert ([bool]$body) ('KML button '+$id)
 $xy=[regex]::Match($body,'offset\s+(\d+)\s+(\d+)');$size=[regex]::Match($body,'size\s+(\d+)\s+(\d+)')
 if($size.Success){$kw=[int]$size.Groups[1].Value;$kh=[int]$size.Groups[2].Value}else{
  $file=[regex]::Match($body,'image\s+"([^"]+)"').Groups[1].Value;$ki=[Drawing.Image]::FromFile((Join-Path $dir ('calculators/'+$model+'/'+$file)));$kw=$ki.Width;$kh=$ki.Height;$ki.Dispose()}
 $bg=[regex]::Match([regex]::Match($kml,'(?s)global\s+(.*?)\bend').Groups[1].Value,'image\s+"([^"]+)"').Groups[1].Value
 $i=[Drawing.Image]::FromFile((Join-Path $dir ('calculators/'+$model+'/'+$bg)));$sw=$i.Width;$sh=$i.Height;$i.Dispose()
 $r=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$r)|Out-Null;$scale=[Math]::Min($r.R/$sw,$r.B/$sh)
 $x=[int](($r.R-[int]($sw*$scale))/2+([int]$xy.Groups[1].Value+$kw/2)*$scale);$y=[int](($r.B-[int]($sh*$scale))/2+([int]$xy.Groups[2].Value+$kh/2)*$scale)
 $pt=[IntPtr](($y -shl 16) -bor $x);[UI]::SendMessage($h,513,[IntPtr]1,$pt)|Out-Null;Start-Sleep -Milliseconds 150;[UI]::SendMessage($h,514,[IntPtr]::Zero,$pt)|Out-Null;Start-Sleep -Milliseconds 500
}
function Fractional($h,$factor){
 $c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;$w=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$w)|Out-Null
 [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($w.R-$w.L)+[int]($c.R*($factor-1)),($w.B-$w.T)+[int]($c.B*($factor-1)),6)|Out-Null;Start-Sleep -Milliseconds 500
}
function Settings($scaling){ # precomputed np_window_settings v2 records (TITLE|MENU, dialect 0)
 $dir=Join-Path $script:appdata 'NonpareilPlus';New-Item -ItemType Directory -Force $dir|Out-Null
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot ('settings-'+$scaling+'.bin')) (Join-Path $dir 'settings-v1.bin') -Force
}
function Launch($exe,$kml){
 # Start every launch at the skin's 1x size: the shell persists each model's scale on close.
 foreach($m in $models){Remove-ItemProperty 'HKCU:\Software\NonpareilPlus\ModelScale' $m -ErrorAction SilentlyContinue}
 $script:process=if($kml){Start-Process $exe -ArgumentList @('"'+$kml+'"') -PassThru}else{Start-Process $exe -PassThru}
 $until=[DateTime]::UtcNow.AddSeconds(10);$main=[IntPtr]::Zero
 do{Start-Sleep -Milliseconds 200;$main=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq 'NonpareilNative' -and [UI]::IsWindowVisible($_)}|Select-Object -First 1}until($main -or [DateTime]::UtcNow -gt $until)
 Assert ([bool]$main) 'main window';Wait-Painted $main -What 'launch'|Out-Null;return $main
}
function Close($main){ # a changed calculator asks: Don't Save
 [UI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;$end=[DateTime]::UtcNow.AddSeconds(5)
 while(!$script:process.HasExited -and [DateTime]::UtcNow -lt $end){
  foreach($h in [UI]::Windows($script:process.Id)){if([UI]::Class($h) -eq '#32770' -and [UI]::Text($h) -eq 'Save Changes'){[UI]::SendMessage($h,273,[IntPtr]7,[IntPtr]::Zero)|Out-Null}}
  Start-Sleep -Milliseconds 200}
 if(!$script:process.HasExited){Stop-Process -Id $script:process.Id};$script:process=$null}
function Owned($class,$title){
 $until=[DateTime]::UtcNow.AddSeconds(6);$h=$null
 do{$h=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq $class -and [UI]::IsWindowVisible($_) -and (!$title -or [UI]::Text($_) -like $title)}|Select-Object -First 1;if(!$h){Start-Sleep -Milliseconds 100}}until($h -or [DateTime]::UtcNow -gt $until)
 return $h
}
function MenuAudit($main,$label){
 $menu=[UI]::GetMenu($main);$out=@()
 foreach($top in 0..([UI]::GetMenuItemCount($menu)-1)){
  $sub=[UI]::GetSubMenu($menu,$top);$items=@()
  for($i=0;$i -lt [UI]::GetMenuItemCount($sub);$i++){
   $text=[UI]::MenuText($sub,$i);$id=[UI]::GetMenuItemID($sub,$i)
   $items+=$(if($text -eq '' -and $id -eq 0){'-'}else{$text})
  }
  $seq=($items|ForEach-Object {if($_ -eq '-'){'-'}else{'x'}}) -join ''
  $bad=$seq.StartsWith('-') -or $seq.EndsWith('-') -or $seq.Contains('--')
  Check ("menu separators "+$label+" "+[UI]::MenuText($menu,$top)) (!$bad) ($items -join ' | ')
  $out+=[ordered]@{model=$label;menu=[UI]::MenuText($menu,$top);items=$items}
 }
 return $out
}
function FontFace($hwnd){$f=[UI]::SendMessage($hwnd,0x31,[IntPtr]::Zero,[IntPtr]::Zero);if($f -eq [IntPtr]::Zero){return '(system)'};$font=[Drawing.Font]::FromHfont($f);$n=$font.Name;$font.Dispose();return $n}
function IconShot($icon,$size,$name){
 $b=New-Object Drawing.Bitmap $size,$size;$g=[Drawing.Graphics]::FromImage($b);$g.Clear([Drawing.Color]::FromArgb(255,200,200,200));$dc=$g.GetHdc()
 [UI]::DrawIconEx($dc,0,0,$icon,$size,$size,0,[IntPtr]::Zero,3)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose();return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
}

function Dialog($title,$seconds){
 $until=[DateTime]::UtcNow.AddSeconds($seconds);$d=$null
 do{Start-Sleep -Milliseconds 150;$d=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq '#32770' -and [UI]::IsWindowVisible($_) -and (!$title -or [UI]::Text($_) -eq $title)}|Select-Object -First 1}until($d -or [DateTime]::UtcNow -gt $until)
 return $d
}
function LoadModule($main,$path){
 [UI]::PostMessage($main,273,[IntPtr]117,[IntPtr]::Zero)|Out-Null;$d=Dialog $null 8;Check ('Load HP-41 Module dialog '+(Split-Path $path -Leaf)) ([bool]$d) ''
 Wait-Until {@([UI]::Children($d)).Count -gt 0} -What 'dialog filled'|Out-Null;$all=[UI]::Children($d)   # was 0.5 s
 $name=$all|Where-Object {[UI]::Class($_) -eq 'Edit' -and [UI]::GetDlgCtrlID($_) -eq 1001}|Select-Object -First 1
 if(!$name){$combo=$all|Where-Object {[UI]::GetDlgCtrlID($_) -eq 1148}|Select-Object -First 1;if($combo){$name=[UI]::Children($combo)|Where-Object {[UI]::Class($_) -eq 'Edit'}|Select-Object -First 1}}
 [UI]::SetText($name,0x0C,[IntPtr]::Zero,$path)|Out-Null
 $ok=$all|Where-Object {[UI]::GetDlgCtrlID($_) -eq 1 -and [UI]::Class($_) -eq 'Button'}|Select-Object -First 1;[UI]::SendMessage($ok,245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 Check ('module loaded '+(Split-Path $path -Leaf)) (!(Dialog 'Modules' 1)) ''   # 0.19 polling: Dialog already waits 1 s for an error box (was 1.5 s more first)
}
function Ports($modules){1..4|ForEach-Object {'Port '+$_+': '+[UI]::Text([UI]::GetDlgItem($modules,200+$_))}}
function Answer($title,$id){$d=Dialog $title 8;Check ('dialog '+$title) ([bool]$d) '';$script:notes+=($title+': '+((@([UI]::Children($d)|Where-Object {[UI]::Class($_) -eq 'Static'}|ForEach-Object {[UI]::Text($_)})) -join ' | '));[UI]::SendMessage($d,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 1500}
New-Item -ItemType Directory -Force $Output|Out-Null
$scaleKey='HKCU:\Software\NonpareilPlus\ModelScale';$backup=$null;try{$backup=(Get-ItemPropertyValue $scaleKey '41cv' -ErrorAction Stop)}catch{}
$oldApp=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$script:appdata=Join-Path $Output 'child-appdata';$local=Join-Path $Output 'child-localappdata'
New-Item -ItemType Directory -Force $script:appdata,$local|Out-Null;$env:APPDATA=$script:appdata;$env:LOCALAPPDATA=$local
$exe=Join-Path $Root 'nonpareil.exe';$cal=Join-Path $Root 'calculators'
$status='PASS';$script:process=$null
try {
 # Since 0.16 the package ships only the adaptive skin (calculators\41cv-adaptive\41cv.kml).
 Settings 'ask';$main=Launch $exe (Join-Path $cal '41cv-adaptive/41cv.kml')
 LoadModule $main (Join-Path $PSScriptRoot 'ALPHA.MOD');LoadModule $main (Join-Path $PSScriptRoot 'STRESS.MOD')
 Command $main 125;$modules=Owned 'NonpareilModules' $null;Check 'Configure HP-41 Modules window' ([bool]$modules) ''
 $before=@(Ports $modules);$script:notes+=('ports before: '+($before -join ' / '))
 Check 'two modules in ports 1 and 2' ($before[0] -like 'Port 1:*' -and $before[1] -like 'Port 2:*' -and $before[0] -notlike '*empty*' -and $before[1] -notlike '*empty*') ($before -join ' / ')
 Shot $modules 'wp7-modules-before.png'
 $after=$before   # Move up: superseded by the 0.14 Modules window's Move (w32ux_modules.ps1)
 [UI]::PostMessage($main,273,[IntPtr]177,[IntPtr]::Zero)|Out-Null;Answer 'New HP-41 session' 2   # Cancel
 $c=@(Ports $modules);Check 'New session Cancel keeps the modules' (($c -join '|') -eq ($after -join '|')) ($c -join ' / ')
 [UI]::PostMessage($main,273,[IntPtr]177,[IntPtr]::Zero)|Out-Null;Answer 'New HP-41 session' 7   # No: keep modules
 $n=@(Ports $modules);Check 'New session No keeps the plug-in modules' (($n -join '|') -eq ($after -join '|')) ($n -join ' / ')
 [UI]::PostMessage($main,273,[IntPtr]177,[IntPtr]::Zero)|Out-Null;Answer 'New HP-41 session' 6   # Yes: remove modules
 $y=@(Ports $modules);$script:notes+=('ports after New session Yes: '+($y -join ' / '))
 Check 'New session Yes removes the plug-in modules' (@($y|Where-Object {$_ -notlike '*empty*'}).Count -eq 0) ($y -join ' / ')
 Shot $modules 'wp7-modules-after-new-session.png';Shot $main 'wp7-41cv-after-new-session.png'
 Close $main
}catch{$status='FAIL: '+$_.Exception.Message+' @line '+$_.InvocationInfo.ScriptLineNumber}
finally{
 if($script:process -and !$script:process.HasExited){Stop-Process -Id $script:process.Id}
 if($null -eq $backup){Remove-ItemProperty $scaleKey '41cv' -ErrorAction SilentlyContinue}else{Set-ItemProperty $scaleKey '41cv' $backup}
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($script:process)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
 if($npRegistry -ne 'restored exactly'){$status='FAIL';$script:notes+=$npRegistry}
 $env:APPDATA=$oldApp;$env:LOCALAPPDATA=$oldLocal
}
[ordered]@{status=$status;registry=$npRegistry;checks=$script:checks;records=$script:records;notes=$script:notes;clipboard='not accessed'}|ConvertTo-Json -Depth 5|Set-Content -Encoding UTF8 (Join-Path $Output 'result.json')
Write-Output $status
