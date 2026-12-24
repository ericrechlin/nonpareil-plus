# SPDX-License-Identifier: GPL-2.0-or-later
# Adaptive face rotation: Windows runtime check.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_adaptive_rotate.ps1 -Stage DIR -Output DIR [-Model 15c]
#
# DIR (Stage) holds nonpareil.exe and faceplates\ with <model>\ and
# <model>-adaptive\, whose KML names a landscape and a portrait face (one
# skin; 0.16 retired the portrait twins). Checked:
#   - View > Rotate Orientation on the adaptive skin gives the window the other
#     face's shape at the same scale, in place: same skin (window title), no
#     dialog, the calculator keeps running and its keys answer where the newly
#     drawn face puts them (5, 8, 11, 14 entered across rotations);
#   - a stretched window rotates at the scale its face is drawn at;
#   - a free resize to a portrait shape switches faces by itself;
#   - File > Choose Calculator lists no "<name> Portrait Adaptive" twin.
# Display contents are recorded as client-area PNGs (PrintWindow, client only)
# for review. The stage is copied to a fresh folder under %TEMP% (the approved
# local-copy route); the child's APPDATA/LOCALAPPDATA are redirected there, and
# HKCU\Software\NonpareilPlus is snapshotted and restored exactly
# (registry_guard.ps1). Only the process and windows this script starts are
# touched; the clipboard is never accessed. Writes result.json.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output,[string]$Model='15c')
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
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
using System;using System.Collections.Generic;using System.Runtime.InteropServices;using System.Text;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int hh,uint flags);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 public delegate bool EnumProc(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f,IntPtr l);
 public struct RECT{public int L,T,R,B;}
 // Visible dialog boxes (#32770) of one process.
 public static int Dialogs(uint pid){int n=0;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);
   if(p==pid&&IsWindowVisible(h)){var c=new StringBuilder(64);GetClassNameW(h,c,64);if(c.ToString()=="#32770")n++;}return true;},IntPtr.Zero);return n;}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}

$work=Join-Path $env:TEMP ("np-adaptive-rotate-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null

function KmlTitle($path){(Get-Content -Encoding UTF8 $path|?{$_ -match '^\s*title\s+"([^"]*)"'}|Select-Object -First 1) -replace '^\s*title\s+"([^"]*)".*','$1'}
function KmlFaces($path){@(Get-Content -Encoding UTF8 $path|?{$_ -match '^\s*face\s+"([^"]*)"'}|%{$_ -replace '^\s*face\s+"([^"]*)".*','$1'})}
# Design size and key rectangles of a face file.
function Face($path){$f=[ordered]@{size=$null;keys=@{}}
 foreach($line in Get-Content $path){$t=$line -split '\s+'
  if($t[0] -eq 'size'){$f.size=@([double]$t[1],[double]$t[2])}
  if($t[0] -eq 'key'){$f.keys[[int]$t[1]]=@([double]$t[2],[double]$t[3],[double]$t[4],[double]$t[5])}}
 return $f}
$adaptiveDir=Join-Path $work ('faceplates\'+$Model+'-adaptive');$adaptiveKml=Join-Path $adaptiveDir ($Model+'.kml')
$label=KmlTitle $adaptiveKml
$names=KmlFaces $adaptiveKml
Check 'two-faces' ($names.Count -eq 2) ("adaptive {0}" -f ($names -join ','))
$land=Face (Join-Path $adaptiveDir $names[0]);$port=Face (Join-Path $adaptiveDir $names[1])
Check 'face-shapes' ($land.size[0] -gt $land.size[1] -and $port.size[0] -lt $port.size[1] -and $land.keys.Count -eq $port.keys.Count) ("landscape {0}, portrait {1}" -f ($land.size -join 'x'),($port.size -join 'x'))

$proc=$null;$script:known=$null
try {
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.Arguments='"'+$adaptiveKml+'"'
 $psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $proc=[Diagnostics.Process]::Start($psi)
 $h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$proc.Refresh();$h=$proc.MainWindowHandle}
 Check 'window' ($h -ne [IntPtr]::Zero) 'main window appeared'
 function Title(){$b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($h,$b,512)|Out-Null;return $b.ToString()}
 $t='';for($i=0;$i -lt 50 -and $t -notmatch [regex]::Escape($label);$i++){Start-Sleep -Milliseconds 200;$t=Title}
 Check 'opened-adaptive' ($t -match [regex]::Escape($label)) "window title '$t'"
 Wait-Painted $h -What 'opened'|Out-Null

 function ClientSize(){$c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
 function SetClient($cw,$ch){
  for($k=0;$k -lt 3;$k++){
   $o=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$o)|Out-Null;$c=ClientSize
   [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($o.R-$o.L)+$cw-$c[0],($o.B-$o.T)+$ch-$c[1],0x0016)|Out-Null # NOMOVE|NOZORDER|NOACTIVATE
   if(Wait-Until {$c=ClientSize;$c[0] -eq $cw -and $c[1] -eq $ch} -TimeoutMs 1500 -What 'client size'){break}}
  return ClientSize}
 # Centre of a key of face $f stretched to the current client.
 function Click($f,$code){
  $c=ClientSize;$r=$f.keys[$code];$sx=$c[0]/$f.size[0];$sy=$c[1]/$f.size[1]
  $x=[int][math]::Round(($r[0]+$r[2]/2)*$sx);$y=[int][math]::Round(($r[1]+$r[3]/2)*$sy)
  $lp=[IntPtr](($y -shl 16) -bor ($x -band 0xffff))
  [UI]::PostMessage($h,0x201,[IntPtr]1,$lp)|Out-Null;Start-Sleep -Milliseconds 120
  [UI]::PostMessage($h,0x202,[IntPtr]0,$lp)|Out-Null;Start-Sleep -Milliseconds 150}   # shots wait for the frame (was 0.45 s)
 function Shot($name){
  Wait-Painted $h -What 'shot'|Out-Null   # was a fixed 0.7 s
  $c=ClientSize;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
  $ok=[UI]::PrintWindow($h,$dc,3);$g.ReleaseHdc($dc);$g.Dispose()  # PW_CLIENTONLY|PW_RENDERFULLCONTENT
  $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
  $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1]);printwindow=$ok}}
 # The client has face $f's shape at scale $s, to rounding.
 function Shape($f,$s){$c=ClientSize;return ([math]::Abs($c[0]-$f.size[0]*$s) -le 1.5 -and [math]::Abs($c[1]-$f.size[1]*$s) -le 1.5)}
 function Rotate($name,$f,$s){
  [UI]::PostMessage($h,0x111,[IntPtr]174,[IntPtr]0)|Out-Null   # WM_COMMAND View > Rotate Orientation
  Wait-Until {Shape $f $s} -TimeoutMs 4000 -What 'rotated'|Out-Null;Wait-Painted $h -What 'rotated'|Out-Null;$c=ClientSize   # was a fixed 1.2 s
  Check "$name-shape" (Shape $f $s) ("client {0}x{1}, want {2}x{3}" -f $c[0],$c[1],($f.size[0]*$s),($f.size[1]*$s))
  Check "$name-same-skin" ((Title) -match [regex]::Escape($label) -and (Title) -notmatch 'Portrait Adaptive') ("window title '{0}'" -f (Title))
  Check "$name-no-dialog" ([UI]::Dialogs([uint32]$proc.Id) -eq 0) 'no message box'}

 # 1. Landscape at its design size: ON, <- 2 ENTER 3 + = 5.
 $c=SetClient ([int]$land.size[0]) ([int]$land.size[1]);Check 'client-design' (Shape $land 1) "$c"
 Click $land 41;Wait-Painted $h -What 'after ON'|Out-Null
 foreach($k in 35,38,36,39,40){Click $land $k}
 Shot 'rotate-1-landscape-5.png'
 # 2. Rotate: the portrait face at scale 1; 3 + = 8 at the portrait keys.
 Rotate 'rotate-to-portrait' $port 1
 Shot 'rotate-2-portrait.png'
 foreach($k in 39,40){Click $port $k}
 Shot 'rotate-3-portrait-8.png'
 # 3. Rotate back: landscape at scale 1; 3 + = 11.
 Rotate 'rotate-to-landscape' $land 1
 foreach($k in 39,40){Click $land $k}
 Shot 'rotate-4-landscape-11.png'
 # 4. A stretched landscape window rotates at the scale its face is drawn
 #    at (the smaller axis scale: 350 high is scale 1).
 $c=SetClient 900 ([int]$land.size[1])
 Rotate 'stretched-rotates' $port 1
 Rotate 'stretched-back' $land 1
 # 5. A free resize to a portrait shape switches faces by itself; 3 + = 14
 #    at the portrait keys stretched to that window.
 $c=SetClient 500 900;Check 'client-500x900' ($c[0] -eq 500 -and $c[1] -eq 900) "$c"
 foreach($k in 39,40){Click $port $k}
 Shot 'rotate-5-resized-portrait-14.png'
 Check 'still-running' (!$proc.HasExited) 'process alive'

 # 6. Choose Calculator: one entry per model, no portrait twin.
 function MenuText($m,$i){$b=New-Object Text.StringBuilder 512;[UI]::GetMenuStringW($m,[uint32]$i,$b,512,0x400)|Out-Null;return $b.ToString()}
 $file=[UI]::GetSubMenu([UI]::GetMenu($h),0);$known=[IntPtr]::Zero
 for($i=0;$i -lt [UI]::GetMenuItemCount($file);$i++){if((MenuText $file $i) -eq '&Choose Calculator'){$known=[UI]::GetSubMenu($file,$i)}}
 [UI]::SendMessage($h,0x117,$known,[IntPtr]0)|Out-Null   # WM_INITMENUPOPUP: rescan
 $titles=@();for($i=0;$i -lt [UI]::GetMenuItemCount($known);$i++){$titles+=MenuText $known $i}
 Check 'known-no-portrait-twin' (@($titles|?{$_ -match 'Portrait Adaptive'}).Count -eq 0) ($titles -join '; ')
 $script:known=[ordered]@{entries=$titles}
 Check 'still-running-end' (!$proc.HasExited) 'process alive'
} finally {
 if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{model=$Model;known_calculators=$script:known;exe_sha256=$exe.Hash;checks=$script:checks;shots=$script:shots;
   passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
