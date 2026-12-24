# SPDX-License-Identifier: GPL-2.0-or-later
# Windows runtime check.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_power_switch.ps1 -Stage DIR -Output DIR [-BitmapSkins DIR]
#
# DIR (Stage) holds nonpareil.exe and faceplates\ with 35-adaptive\, 25-adaptive\
# and 41cx-adaptive\ (an extracted release ZIP).
# 0.19 (the packages ship only adaptive skins): the switch test is about the
# bitmap skins' switch images, so the HP-35 and HP-25 are the prepared bitmap
# skins 35\ and 25\ staged beside this script under bitmap-skins\ (-BitmapSkins;
# the gate stages build/all-calculators/35 and /25 there without their ROM) and
# opened by KML path as File > Load skin... opens an outside skin, the ROM coming
# from the shipped 35-adaptive / 25-adaptive. The back label test uses the adaptive 41CX.
# Window titles are read from the KMLs opened.
#  13: on the HP-35 (wired in 0.16) and the HP-25, a click on either side of
#      the OFF/ON switch changes nothing; a drag across it switches OFF (the
#      LED display goes dark) and back ON (lit again); a click while OFF
#      leaves it OFF. The HP-25's PRGM/RUN switch still steps on a click.
#  14/102: on the 41CX no Help > HP-41 Back Faceplate exists;
#      View > Back Faceplate shows the back faceplate (ticked) and opens no
#      ALPHA reference window. On the HP-35 no back item is available either.
# "Lit" is counted from the client area (PrintWindow, client only): LED-red
# pixels inside the KML display rectangle. The stage is copied to a fresh
# folder under %TEMP% (the approved local-copy route); the child's
# APPDATA/LOCALAPPDATA are redirected there, and HKCU\Software\NonpareilPlus
# is snapshotted and restored exactly (registry_guard.ps1). Only the processes
# and windows this script starts are touched; the clipboard is never accessed.
# Mouse input is posted to the window (WM_LBUTTONDOWN, WM_MOUSEMOVE with the
# button flag, WM_LBUTTONUP); the real cursor is not moved. Writes result.json.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output,[string]$BitmapSkins='')
# Not a param() default: Windows PowerShell 5.1 leaves $PSScriptRoot empty there under -File (0.19 gate, first run).
if(!$BitmapSkins){$BitmapSkins=Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'bitmap-skins'}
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
using System;using System.Runtime.InteropServices;using System.Text;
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
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 public delegate bool EnumProc(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f,IntPtr l);
 public struct RECT{public int L,T,R,B;}
 // Visible top-level windows of one process with this class.
 public static int Count(uint pid,string cls){int n=0;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);
   if(p==pid&&IsWindowVisible(h)){var c=new StringBuilder(128);GetClassNameW(h,c,128);if(c.ToString()==cls)n++;}return true;},IntPtr.Zero);return n;}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}

$work=Join-Path $env:TEMP ("np-power-switch-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null

function KmlTitle($path){[regex]::Match((Get-Content -Raw -Encoding UTF8 $path),'(?m)^\s*title\s+"([^"]+)"').Groups[1].Value}
# KML geometry in skin pixels (0.19: the staged bitmap skin, not faceplates\).
function Kml($model){
 $dir=Join-Path $BitmapSkins $model
 if(!(Test-Path -LiteralPath (Join-Path $dir "$model.kml"))){throw "no bitmap skin $dir\$model.kml (the gate stages build/all-calculators/$model there)"}
 $text=Get-Content -Raw (Join-Path $dir "$model.kml")
 $bg=[regex]::Match($text,'image\s+"([^"]+)"').Groups[1].Value
 $img=[Drawing.Image]::FromFile((Join-Path $dir $bg));$size=@($img.Width,$img.Height);$img.Dispose()
 $d=[regex]::Match($text,'(?s)\ndisplay\s.*?offset\s+(\d+)\s+(\d+).*?size\s+(\d+)\s+(\d+)')
 $sw=@{}
 foreach($m in [regex]::Matches($text,'(?s)\nswitch\s+(\d+)(.*?)\nend')){
  $o=[regex]::Match($m.Groups[2].Value,'offset\s+(\d+)\s+(\d+)');$f=[regex]::Match($m.Groups[2].Value,'image\s+"([^"]+)"').Groups[1].Value
  $i=[Drawing.Image]::FromFile((Join-Path $dir $f))
  $sw[[int]$m.Groups[1].Value]=@([int]$o.Groups[1].Value,[int]$o.Groups[2].Value,$i.Width,$i.Height);$i.Dispose()}
 return [ordered]@{kml=(Join-Path $dir "$model.kml");size=$size;display=@([int]$d.Groups[1].Value,[int]$d.Groups[2].Value,[int]$d.Groups[3].Value,[int]$d.Groups[4].Value);switches=$sw}
}

$proc=$null;$h=[IntPtr]::Zero
function Launch($k,$title){
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.Arguments='"'+$k.kml+'"';$psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $script:proc=[Diagnostics.Process]::Start($psi);$script:h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $script:h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$script:proc.Refresh();$script:h=$script:proc.MainWindowHandle}
 $t='';for($i=0;$i -lt 50 -and $t -notmatch [regex]::Escape($title);$i++){Start-Sleep -Milliseconds 200;$b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($script:h,$b,512)|Out-Null;$t=$b.ToString()}
 Check "$title-opened" ($t -match [regex]::Escape($title)) "window title '$t'"
 Start-Sleep -Milliseconds 1500
}
function Quit(){if($script:proc -and !$script:proc.HasExited){$script:proc.CloseMainWindow()|Out-Null;if(!$script:proc.WaitForExit(5000)){$script:proc.Kill()}};$script:proc=$null}
function ClientSize(){$c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
function SetClient($cw,$ch){
 for($k=0;$k -lt 3;$k++){
  $o=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$o)|Out-Null;$c=ClientSize
  [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($o.R-$o.L)+$cw-$c[0],($o.B-$o.T)+$ch-$c[1],0x0016)|Out-Null
  Start-Sleep -Milliseconds 400;$c=ClientSize;if($c[0] -eq $cw -and $c[1] -eq $ch){break}}
 return ClientSize}
function Capture(){
 $c=ClientSize;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [UI]::PrintWindow($h,$dc,3)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();return $b}
function Shot($name){$b=Capture;$b.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png);$c=ClientSize
 $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1])};$b.Dispose()}
# LED-red pixels in the display rectangle (client = skin x scale).
function Lit($k){
 Start-Sleep -Milliseconds 600;$b=Capture;$c=ClientSize;$sx=$c[0]/$k.size[0];$sy=$c[1]/$k.size[1];$d=$k.display;$n=0
 for($y=[int]($d[1]*$sy);$y -lt [int](($d[1]+$d[3])*$sy);$y++){for($x=[int]($d[0]*$sx);$x -lt [int](($d[0]+$d[2])*$sx);$x++){
  $p=$b.GetPixel($x,$y);if($p.R -gt 150 -and $p.G -lt 110 -and $p.B -lt 110){$n++}}}
 $b.Dispose();return $n}
# Display pixels as one string, to see that the display changed.
function DisplayHash($k){
 Start-Sleep -Milliseconds 600;$b=Capture;$c=ClientSize;$sx=$c[0]/$k.size[0];$sy=$c[1]/$k.size[1];$d=$k.display;$sb=New-Object Text.StringBuilder
 for($y=[int]($d[1]*$sy);$y -lt [int](($d[1]+$d[3])*$sy);$y+=2){for($x=[int]($d[0]*$sx);$x -lt [int](($d[0]+$d[2])*$sx);$x+=2){
  $p=$b.GetPixel($x,$y);[void]$sb.Append([char](65+[int]($p.R/16)))}}
 $b.Dispose();return $sb.ToString()}
# A point at fraction f along switch n, in client coordinates.
function At($k,$n,$f){$s=$k.switches[$n];$c=ClientSize;$sx=$c[0]/$k.size[0];$sy=$c[1]/$k.size[1]
 return @([int](($s[0]+$s[2]*$f)*$sx),[int](($s[1]+$s[3]/2)*$sy))}
function ToLParam($p){return [IntPtr](($p[1] -shl 16) -bor ($p[0] -band 0xffff))}
function Click($k,$n,$f){$p=At $k $n $f
 [UI]::PostMessage($h,0x201,[IntPtr]1,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 150
 [UI]::PostMessage($h,0x202,[IntPtr]0,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 400}
function Drag($k,$n,$fs){
 $p=At $k $n $fs[0];[UI]::PostMessage($h,0x201,[IntPtr]1,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 100
 foreach($f in $fs[1..($fs.Count-1)]){$p=At $k $n $f;[UI]::PostMessage($h,0x200,[IntPtr]1,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 60}
 [UI]::PostMessage($h,0x202,[IntPtr]0,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 400}

try {
 # ---- The HP-35 and the HP-25 ----
 foreach($model in @('35','25')){
  $k=Kml $model;Launch $k (KmlTitle $k.kml)
  $c=SetClient $k.size[0] $k.size[1]
  $on=Lit $k;Check "$model-starts-lit" ($on -gt 20) "$on lit pixels"
  Click $k 0 0.15;Click $k 0 0.85;Click $k 0 0.5
  $n=Lit $k;Check "$model-clicks-change-nothing" ($n -gt 20) "$n lit pixels"
  Shot "item13-$model-on.png"
  Drag $k 0 @(0.8,0.65,0.5,0.35,0.2)
  $n=Lit $k;Check "$model-drag-switches-off" ($n -eq 0) "$n lit pixels"
  Shot "item13-$model-off.png"
  Click $k 0 0.85;Click $k 0 0.15
  $n=Lit $k;Check "$model-click-keeps-off" ($n -eq 0) "$n lit pixels"
  Drag $k 0 @(0.2,0.35,0.5,0.65,0.8)
  Start-Sleep -Milliseconds 800
  $n=Lit $k;Check "$model-drag-switches-on" ($n -gt 20) "$n lit pixels"
  Shot "item13-$model-on-again.png"
  if($k.switches.ContainsKey(1)){
   $before=DisplayHash $k;Click $k 1 0.5;$after=DisplayHash $k
   Check "$model-prgm-run-still-clicks" ($before -ne $after) 'display changed'
   Shot "item13-$model-prgm.png"
   Click $k 1 0.5;$back=DisplayHash $k
   Check "$model-prgm-run-clicks-back" ($back -eq $before) 'display as before'}
  Check "$model-still-running" (!$proc.HasExited) 'process alive'
  # ---- On a non-41: the back Help item exists for no model ----
  if($model -eq '35'){
   $state=[UI]::GetMenuState([UI]::GetMenu($h),170,0)
   Check '35-no-hp41-back-item' ($state -eq [uint32]::MaxValue -or ($state -band 3) -ne 0) ('state 0x{0:X}' -f $state)}
  Quit}

# ---- the 41CX ----
# 0.19: the shipped adaptive 41CX. No Help > HP-41 Back Faceplate
# anywhere (View > Back Faceplate shows the back); GetMenuStringW must fail.
$k=[ordered]@{kml=(Join-Path $work 'faceplates\41cx-adaptive\41cx.kml')};Launch $k (KmlTitle $k.kml)
$b=New-Object Text.StringBuilder 256
Check '41cx-no-help-back-item' (-not [UI]::GetMenuStringW([UI]::GetMenu($h),170,$b,256,0)) $b.ToString()
[UI]::SendMessage($h,0x111,[IntPtr]180,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 800
Check '41cx-view-shows-back' (([UI]::GetMenuState([UI]::GetMenu($h),180,0) -band 8) -ne 0) 'View > Back Faceplate ticked'
Shot 'item14-41cx-back.png'
[UI]::SendMessage($h,0x111,[IntPtr]180,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 400
Check '41cx-view-returns-front' (([UI]::GetMenuState([UI]::GetMenu($h),180,0) -band 8) -eq 0) ''
Shot 'item14-41cx-front.png'
Check '41cx-still-running' (!$proc.HasExited) 'process alive'
Quit
} finally {
 Quit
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
