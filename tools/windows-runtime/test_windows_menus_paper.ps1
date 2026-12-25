# SPDX-License-Identifier: GPL-2.0-or-later
# 0.14 moved the shortcut to the right-hand column: the item is now 'Paste &Stack<TAB>Ctrl+V' (still no ellipsis).
# First Win32 runtime checks: menu separators, icons, fonts, listing windows,
# PNG paper export, embedded paper scaling, Step
# One Instruction, Paste Stack label.
# Own processes/windows only; bounded waits; child APPDATA/LOCALAPPDATA redirected;
# HKCU ModelScale values backed up and restored, and the whole HKCU\Software\NonpareilPlus key snapshotted
# and restored exactly (registry_guard.ps1, staged beside this script);
# the clipboard is never accessed.
# 0.19 gate: -Root ships only calculators\<m>-adaptive\<m>.kml (one skin per model, no button
# lines, no background PNG): launches use it and Press takes the key from the face (face_keys.ps1, staged
# beside this script) at the window's actual client rect. Cut down for the 0.19 gate (below).
# -Old (the older baseline ZIP) still has stock skins: Press keeps the KML-button geometry for it.
param([Parameter(Mandatory=$true)][string]$Root,[string]$Old='',[Parameter(Mandatory=$true)][string]$Output)   # -Old: unused since the 0.19 cut
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
. (Join-Path $PSScriptRoot 'face_keys.ps1')        # adaptive face key geometry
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
 public struct RECT{public int L,T,R,B;}
 public static string Text(IntPtr h){var b=new StringBuilder(4096);GetWindowText(h,b,b.Capacity);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static string MenuText(IntPtr m,int pos){var b=new StringBuilder(512);GetMenuString(m,(uint)pos,b,b.Capacity,0x400);return b.ToString();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
 public static IntPtr[] Children(IntPtr parent){var l=new List<IntPtr>();EnumChildWindows(parent,(h,p)=>{l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
function Assert($yes,$message){if(!$yes){throw $message}}
function Command($h,$id){[UI]::SendMessage($h,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null}   # SendMessage returns once the command is handled (was +300 ms)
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
function Press($h,$dir,$folder,$model,$id){
 # $dir\calculators\$folder\$model.kml is the skin the window shows. An adaptive skin (a
 # "face" line, no button lines) takes key $id from its face at the actual client rect, posted
 # to the app's own window; a stock skin (the -Old baseline) keeps the KML button geometry.
 $kml=Get-Content -Raw (Join-Path $dir ('calculators/'+$folder+'/'+$model+'.kml'))
 if($kml -match '(?m)^\s*face\s+"'){
  $skin=Read-AdaptiveSkin (Join-Path $dir ('calculators/'+$folder))
  $r=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$r)|Out-Null
  $pt=Get-PointParam (Get-FaceKeyPoint (Select-Face $skin $r.R $r.B) ([int]$id) $r.R $r.B)
  [UI]::PostMessage($h,0x201,[IntPtr]1,$pt)|Out-Null;Start-Sleep -Milliseconds 150;[UI]::PostMessage($h,0x202,[IntPtr]::Zero,$pt)|Out-Null;Start-Sleep -Milliseconds 500
  return}
 $body=[regex]::Match($kml,('(?m)^button\s+'+[regex]::Escape($id)+'\s+(.*?)\bend')).Groups[1].Value;Assert ([bool]$body) ('KML button '+$id)
 $xy=[regex]::Match($body,'offset\s+(\d+)\s+(\d+)');$size=[regex]::Match($body,'size\s+(\d+)\s+(\d+)')
 if($size.Success){$kw=[int]$size.Groups[1].Value;$kh=[int]$size.Groups[2].Value}else{
  $file=[regex]::Match($body,'image\s+"([^"]+)"').Groups[1].Value;$ki=[Drawing.Image]::FromFile((Join-Path $dir ('calculators/'+$folder+'/'+$file)));$kw=$ki.Width;$kh=$ki.Height;$ki.Dispose()}
 $bg=[regex]::Match([regex]::Match($kml,'(?s)global\s+(.*?)\bend').Groups[1].Value,'image\s+"([^"]+)"').Groups[1].Value
 $i=[Drawing.Image]::FromFile((Join-Path $dir ('calculators/'+$folder+'/'+$bg)));$sw=$i.Width;$sh=$i.Height;$i.Dispose()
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
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot ('settings-scaling-'+$scaling+'.bin')) (Join-Path $dir 'settings-v1.bin') -Force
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

New-Item -ItemType Directory -Force $Output|Out-Null
$key='HKCU:\Software\NonpareilPlus\ModelScale';$models=@('35','97','41cv','15c','65')
$backup=@{};foreach($m in $models){try{$backup[$m]=(Get-ItemPropertyValue $key $m -ErrorAction Stop)}catch{$backup[$m]=$null}}
$oldApp=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$script:appdata=Join-Path $Output 'child-appdata';$local=Join-Path $Output 'child-localappdata'
New-Item -ItemType Directory -Force $script:appdata,$local|Out-Null;$env:APPDATA=$script:appdata;$env:LOCALAPPDATA=$local
$exe=Join-Path $Root 'nonpareil.exe';$cal=Join-Path $Root 'calculators'
$status='PASS';$script:process=$null
try {
 # 0.19 gate, reduced: only the Export Printer Paper PNG of the adaptive 97's
 # embedded paper, is checked here. The rest (menus, icons, listing windows and fonts, Step,
 # Paste Stack label) are covered by the 0.14 menu checks (the same menus and listing windows) and by the host
 # debugger tests (np-debugger-test: Step); the scaling shots and the 0.17 paper shots were never
 # asserted.
 Settings 0;$main=Launch $exe (Join-Path $cal '97-adaptive/97.kml');Chars $main "2`r3+";Press $main $Root '97-adaptive' '97' '-14';Start-Sleep -Milliseconds 800
 $target=Join-Path $Output 'paper-export';[UI]::PostMessage($main,273,[IntPtr]115,[IntPtr]::Zero)|Out-Null  # modal: post, do not send
 $until=[DateTime]::UtcNow.AddSeconds(8);$dlg=$null
 do{Start-Sleep -Milliseconds 200;$dlg=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq '#32770' -and [UI]::IsWindowVisible($_)}|Select-Object -First 1}until($dlg -or [DateTime]::UtcNow -gt $until)
 Check 'Export Printer Paper dialog' ([bool]$dlg) ''
 $all=[UI]::Children($dlg);$name=$all|Where-Object {[UI]::Class($_) -eq 'Edit' -and [UI]::GetDlgCtrlID($_) -eq 1001}|Select-Object -First 1;Check 'file name box' ([bool]$name) ''
 $filter=$all|Where-Object {[UI]::Class($_) -eq 'ComboBox' -and [UI]::GetDlgCtrlID($_) -eq 1136}|Select-Object -First 1
 if($filter){$script:notes+=('save filter selection index '+[int][UI]::SendMessage($filter,0x147,[IntPtr]::Zero,[IntPtr]::Zero))}
 [UI]::SetText($name,0x0C,[IntPtr]::Zero,$target)|Out-Null
 $ok=$all|Where-Object {[UI]::GetDlgCtrlID($_) -eq 1 -and [UI]::Class($_) -eq 'Button'}|Select-Object -First 1;[UI]::SendMessage($ok,245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 $until=[DateTime]::UtcNow.AddSeconds(8);do{Start-Sleep -Milliseconds 200}until((Test-Path ($target+'.png')) -or [DateTime]::UtcNow -gt $until)
 Check 'typed name without extension saved as .png (default filter)' (Test-Path ($target+'.png')) ''
 $bytes=[IO.File]::ReadAllBytes($target+'.png');Check 'PNG signature' ($bytes[0] -eq 0x89 -and $bytes[1] -eq 0x50) ''
 $img=[Drawing.Image]::FromFile($target+'.png');$dims="$($img.Width)x$($img.Height)";$img.Dispose()
 Check 'PNG is the 168-dot tape' ($dims -like '168x*') $dims
 Close $main
}catch{$status='FAIL: '+$_.Exception.Message}
finally{
 if($script:process -and !$script:process.HasExited){Stop-Process -Id $script:process.Id}
 foreach($m in $backup.Keys){if($null -eq $backup[$m]){Remove-ItemProperty $key $m -ErrorAction SilentlyContinue}else{Set-ItemProperty $key $m $backup[$m]}}
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($script:process)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
 if($npRegistry -ne 'restored exactly'){$status='FAIL';$script:notes+=$npRegistry}
 $env:APPDATA=$oldApp;$env:LOCALAPPDATA=$oldLocal
}
[ordered]@{status=$status;registry=$npRegistry;checks=$script:checks;records=$script:records;notes=$script:notes;menus=$menus;clipboard='not accessed'}|ConvertTo-Json -Depth 6|Set-Content -Encoding UTF8 (Join-Path $Output 'result.json')
Write-Output $status
