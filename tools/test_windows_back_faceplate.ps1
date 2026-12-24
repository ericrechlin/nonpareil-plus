# SPDX-License-Identifier: GPL-2.0-or-later
# View > Back Label on Windows: the label in a window of its own
#(native/win32.c backproc), painted at the window's size : sharp at every size, a live drag stretching the last paint and
# settling to the exact size.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_back_faceplate.ps1 -Stage DIR -Output DIR -Models "15c+12c+41cx" -Sizes "WxH+WxH+WxH"
#
# DIR (Stage) holds nonpareil.exe and a prepared faceplates\ tree; it is
# copied to a fresh folder under %TEMP% (the approved local-copy route); the
# child's APPDATA/LOCALAPPDATA are redirected there; HKCU\Software\
# NonpareilPlus is snapshotted and restored exactly (registry_guard.ps1).
# Only the process and windows this script starts are touched; the clipboard
# is never accessed; no key is clicked.
#
# One process opens each model's stock skin from File > Choose Calculator in
# turn (so switching models while the back is cached is covered) and chooses
# View > Back Label: the Back Label window (class NonpareilBackLabel, owned by
# the calculator window) opens, its menu item checked while it is open, as
# wide as the calculator window for a wide label or as tall for a tall one
# (the size is recorded; it is never more than half the monitor's work area).
# Then, for each client size (SetWindowPos on the Back Label window, outside a
# size/move loop: painted exact at once) the client area is saved 120 ms
# later, before BACK_TIMER (150 ms) could fire, as <model>-<W>x<H>.png. A live
# drag is then emulated on that window: WM_ENTERSIZEMOVE, two sizes, a capture
# at once (<model>-drag-mid.png: the last paint stretched), a 400 ms pause
# (BACK_TIMER sharpens it: <model>-drag-pause.png), a last size, WM_EXITSIZEMOVE
# and a capture 60 ms later (<model>-drag-release.png: exact at once). The
# window is then moved and closed (WM_CLOSE: the menu item is unchecked) and
# opened again, where it was left (<model>-remembered.png). Finally it is
# closed and the calculator window is saved (<model>-front.png). The host
# compares every settled capture with np_back_diagram_render_view at its size
# (tools/compare_win32_back.py).
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output,
      [Parameter(Mandatory=$true)][string]$Models,[Parameter(Mandatory=$true)][string]$Sizes)
$npGuardScript=@((Join-Path $PSScriptRoot 'registry_guard.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\registry_guard.ps1'),
 (Join-Path $PSScriptRoot '..\tools\windows-runtime\registry_guard.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$npGuardScript){throw 'registry_guard.ps1 not found beside this script or in tools\windows-runtime'}
. $npGuardScript
$npGuardDir=Join-Path ([IO.Path]::GetTempPath()) ('np-registry-guard-'+[guid]::NewGuid().ToString('N'))
$npGuard=Enter-NpRegistryGuard -Directory $npGuardDir
try {
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Runtime.InteropServices;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int hh,uint flags);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr m,uint id,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,System.Text.StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,System.Text.StringBuilder s,int n);
 public struct RECT{public int L,T,R,B;}
 [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc callback,IntPtr extra);
 public delegate bool EnumWindowsProc(IntPtr window,IntPtr extra);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window,out int processId);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr window,System.Text.StringBuilder name,int max);
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
$work=Join-Path $env:TEMP ("np-back-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage 'nonpareil.exe'),(Join-Path $Stage 'calculators'),(Join-Path $Stage 'faceplates') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
function MenuText($m,$i){$b=New-Object Text.StringBuilder 512;[UI]::GetMenuStringW($m,[uint32]$i,$b,512,0x400)|Out-Null;return $b.ToString()}
$modelList=@($Models -split "\+");$sizeList=@($Sizes -split "\+"|%{,@([int]($_ -split 'x')[0],[int]($_ -split 'x')[1])})
$proc=$null
try {
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $proc=[Diagnostics.Process]::Start($psi)
 $h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$proc.Refresh();$h=$proc.MainWindowHandle}
 Check 'window' ($h -ne [IntPtr]::Zero) 'main window appeared'
 Start-Sleep -Milliseconds 1200
 function ClientSizeOf($hw){$c=New-Object UI+RECT;[UI]::GetClientRect($hw,[ref]$c)|Out-Null;return @($c.R,$c.B)}
 function ResizeTo($hw,$w,$hh){$o=New-Object UI+RECT;[UI]::GetWindowRect($hw,[ref]$o)|Out-Null;$c=ClientSizeOf $hw
  [UI]::SetWindowPos($hw,[IntPtr]::Zero,0,0,($o.R-$o.L)+$w-$c[0],($o.B-$o.T)+$hh-$c[1],0x0016)|Out-Null}
 function ShotOf($hw,$name){$c=ClientSizeOf $hw;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
  $ok=[UI]::PrintWindow($hw,$dc,3);$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
  $script:shots+=[ordered]@{file=$name;width=$c[0];height=$c[1];printwindow=$ok};return $c}
 function RectOf($hw){$r=New-Object UI+RECT;[UI]::GetWindowRect($hw,[ref]$r)|Out-Null;return $r}
 function BackWindow(){ # this process's Back Label window, or Zero when none is open
  $script:backFound=[IntPtr]::Zero
  $callback=[UI+EnumWindowsProc]{param($window,$unused) $ownerId=0;[UI]::GetWindowThreadProcessId($window,[ref]$ownerId)|Out-Null
   if($ownerId -eq $proc.Id){$class=New-Object Text.StringBuilder 64;[UI]::GetClassNameW($window,$class,64)|Out-Null
    if($class.ToString() -eq 'NonpareilBackLabel'){$script:backFound=$window;return $false}}
   return $true}
  [UI]::EnumWindows($callback,[IntPtr]::Zero)|Out-Null
  return $script:backFound}
 function MenuItem($top,$text){$m=[UI]::GetSubMenu([UI]::GetMenu($h),$top)
  for($i=0;$i -lt [UI]::GetMenuItemCount($m);$i++){if((MenuText $m $i) -replace '&','' -like "$text*"){return @($m,[UI]::GetMenuItemID($m,$i))}};return $null}
 function TopIndex($text){$bar=[UI]::GetMenu($h);for($i=0;$i -lt [UI]::GetMenuItemCount($bar);$i++){if((MenuText $bar $i) -replace '&','' -eq $text){return $i}};return -1}
 foreach($Model in $modelList){
  $label=(Get-Content -Encoding UTF8 (Join-Path $work ("faceplates\$Model\$Model.kml"))|?{$_ -match '^\s*title\s+"([^"]*)"'}|Select-Object -First 1) -replace '^\s*title\s+"([^"]*)".*','$1'
  $file=[UI]::GetSubMenu([UI]::GetMenu($h),0);$known=[IntPtr]::Zero
  for($i=0;$i -lt [UI]::GetMenuItemCount($file);$i++){if((MenuText $file $i) -eq '&Choose Calculator'){$known=[UI]::GetSubMenu($file,$i)}}
  [UI]::SendMessage($h,0x117,$known,[IntPtr]0)|Out-Null
  $id=$null;for($i=0;$i -lt [UI]::GetMenuItemCount($known);$i++){if($id -eq $null -and (MenuText $known $i).StartsWith($label)){$id=[UI]::GetMenuItemID($known,$i)}}
  Check "$Model-known" ($id -ne $null) "'$label' in File > Choose Calculator"
  if($id -ne $null){[UI]::PostMessage($h,0x111,[IntPtr]$id,[IntPtr]0)|Out-Null}
  $title='';for($i=0;$i -lt 50 -and $title -notmatch [regex]::Escape($label);$i++){Start-Sleep -Milliseconds 200
   $b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($h,$b,512)|Out-Null;$title=$b.ToString()}
  Check "$Model-opened" ($title -match [regex]::Escape($label)) "window title '$title'"
  Start-Sleep -Milliseconds 800
  $view=TopIndex 'View';$item=if($view -ge 0){MenuItem $view 'Back Label'}else{$null}
  Check "$Model-menu" ($item -ne $null) 'View > Back Label'
  if($item -eq $null){continue}
  [UI]::PostMessage($h,0x111,[IntPtr]$item[1],[IntPtr]0)|Out-Null;Start-Sleep -Milliseconds 500
  [UI]::SendMessage($h,0x117,$item[0],[IntPtr]0)|Out-Null
  Check "$Model-back-on" (([UI]::GetMenuState($item[0],$item[1],0) -band 8) -ne 0) 'menu item checked while the window is open'
  $back=BackWindow
  Check "$Model-back-window" ($back -ne [IntPtr]::Zero) 'Back Label window opened'
  if($back -eq [IntPtr]::Zero){continue}
  $bo=RectOf $back;$mo=RectOf $h
  Check "$Model-opens-with-the-calculator-window" (($bo.R-$bo.L) -eq ($mo.R-$mo.L) -or ($bo.B-$bo.T) -eq ($mo.B-$mo.T)) ("Back Label window {0}x{1}, calculator window {2}x{3}" -f ($bo.R-$bo.L),($bo.B-$bo.T),($mo.R-$mo.L),($mo.B-$mo.T))
  foreach($s in $sizeList){
   for($k=0;$k -lt 3;$k++){ResizeTo $back $s[0] $s[1];Start-Sleep -Milliseconds 120;$c=ClientSizeOf $back;if($c[0] -eq $s[0] -and $c[1] -eq $s[1]){break}}
   $c=ShotOf $back ("{0}-{1}x{2}.png" -f $Model,$s[0],$s[1])
   Check ("{0}-client-{1}x{2}" -f $Model,$s[0],$s[1]) ($c[0] -eq $s[0] -and $c[1] -eq $s[1]) "$c"}
  # The live drag (a size/move loop emulated by its messages), on the Back Label window.
  $d=$sizeList[0]
  [UI]::SendMessage($back,0x231,[IntPtr]0,[IntPtr]0)|Out-Null
  ResizeTo $back ($d[0]+90) ($d[1]+60);Start-Sleep -Milliseconds 30
  ResizeTo $back ($d[0]+170) ($d[1]+110);Start-Sleep -Milliseconds 40
  ShotOf $back "$Model-drag-mid.png"|Out-Null
  Start-Sleep -Milliseconds 400
  ShotOf $back "$Model-drag-pause.png"|Out-Null
  ResizeTo $back ($d[0]+230) ($d[1]+150);Start-Sleep -Milliseconds 30
  [UI]::SendMessage($back,0x232,[IntPtr]0,[IntPtr]0)|Out-Null;Start-Sleep -Milliseconds 60
  ShotOf $back "$Model-drag-release.png"|Out-Null
  # Moved, closed and opened again: the size and position are remembered.
  [UI]::SetWindowPos($back,[IntPtr]::Zero,160,140,0,0,0x0001)|Out-Null
  [UI]::SendMessage($back,0x231,[IntPtr]0,[IntPtr]0)|Out-Null;[UI]::SendMessage($back,0x232,[IntPtr]0,[IntPtr]0)|Out-Null
  $moved=RectOf $back
  [UI]::PostMessage($back,0x10,[IntPtr]0,[IntPtr]0)|Out-Null;Start-Sleep -Milliseconds 600
  Check "$Model-back-closes" ((BackWindow) -eq [IntPtr]::Zero) 'the window closed'
  [UI]::SendMessage($h,0x117,$item[0],[IntPtr]0)|Out-Null
  Check "$Model-back-off" (([UI]::GetMenuState($item[0],$item[1],0) -band 8) -eq 0) 'menu item unchecked once closed'
  [UI]::PostMessage($h,0x111,[IntPtr]$item[1],[IntPtr]0)|Out-Null;Start-Sleep -Milliseconds 500
  $again=BackWindow
  Check "$Model-opens-again" ($again -ne [IntPtr]::Zero) 'Back Label window opened again'
  if($again -ne [IntPtr]::Zero){$reopened=RectOf $again
   Check "$Model-remembered" ($reopened.L -eq $moved.L -and $reopened.T -eq $moved.T -and $reopened.R -eq $moved.R -and $reopened.B -eq $moved.B) ("reopened at {0},{1} {2}x{3}; left at {4},{5} {6}x{7}" -f $reopened.L,$reopened.T,($reopened.R-$reopened.L),($reopened.B-$reopened.T),$moved.L,$moved.T,($moved.R-$moved.L),($moved.B-$moved.T))
   ShotOf $again "$Model-remembered.png"|Out-Null
   [UI]::PostMessage($again,0x10,[IntPtr]0,[IntPtr]0)|Out-Null;Start-Sleep -Milliseconds 600}
  ShotOf $h "$Model-front.png"|Out-Null
 }
 Check 'still-running' (!$proc.HasExited) 'process alive'
} finally {
 if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{exe_sha256=$exe.Hash;checks=$script:checks;shots=$script:shots;
   passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)
} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
