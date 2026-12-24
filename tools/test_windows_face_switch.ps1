# SPDX-License-Identifier: GPL-2.0-or-later
# The OFF/ON switch of an adaptive face
# (native/face.c "switch"/"when"), on Windows.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_face_switch.ps1 -Stage DIR -Output DIR [-Models 35,21]
#
# DIR (Stage) holds nonpareil.exe and faceplates\ with <model>-adaptive\ for
# each of -Models (default 35, 35-early). For each, at the face's design size and stretched 1.5
# times wide: the display starts lit; a click on either side of the switch, or
# its middle, changes nothing; a drag across it to OFF darkens the LED display
# (and the knob moves: the switch's pixels change); a click while OFF keeps it
# dark; a drag back lights it; a second cycle shows the same knob as the
# first, OFF and ON. Geometry comes from the face file (size,
# display, switch), mapped per axis to the client area as the face resolves.
# "Lit" counts LED-red pixels inside the display (PrintWindow, client only).
# The stage is copied to a fresh folder under %TEMP% (the approved
# local-copy route); the child's APPDATA/LOCALAPPDATA are redirected there,
# and HKCU\Software\NonpareilPlus is snapshotted and restored exactly
# (registry_guard.ps1). Only the processes and windows this script starts are
# touched; the clipboard is never accessed. Mouse input is posted to the
# window; the real cursor is not moved. Writes result.json and screenshots.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output,[string[]]$Models=@('35','35-early'))
$Models=@($Models|%{$_ -split ','}|?{$_})   # -File passes '45,21' as one string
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
public class FS {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int hh,uint flags);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,StringBuilder s,int n);
 public struct RECT{public int L,T,R,B;}
}
'@
[FS]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}

$work=Join-Path $env:TEMP ("np-face-switch-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null

# Face geometry in design pixels.
function Face($folder,$model){
 $dir=Join-Path $work "faceplates\$folder";$text=Get-Content -Raw -Encoding UTF8 (Join-Path $dir "$model.face")
 $num='(-?[\d.]+)'
 $s=[regex]::Match($text,"(?m)^size $num $num");$d=[regex]::Match($text,"(?m)^display $num $num $num $num")
 $w=[regex]::Match($text,"(?m)^switch 0 $num $num $num $num (\d) (\d)(?: area $num $num $num $num)?")
 $a=[regex]::Match($text,"(?m)^aspect $num $num")
 $g={param($m,$i)[double]$m.Groups[$i].Value}
 return [ordered]@{kml=(Join-Path $dir "$model.kml");size=@((& $g $s 1),(& $g $s 2));
   aspect=@((& $g $a 1),(& $g $a 2));display=@((& $g $d 1),(& $g $d 2),(& $g $d 3),(& $g $d 4));
   switch=@((& $g $w 1),(& $g $w 2),(& $g $w 3),(& $g $w 4));positions=[int]$w.Groups[5].Value;default=[int]$w.Groups[6].Value;
   area=$(if($w.Groups[7].Success){@((& $g $w 7),(& $g $w 8),(& $g $w 9),(& $g $w 10))}else{$null})}
}

$proc=$null;$h=[IntPtr]::Zero
function Launch($k,$title){
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.Arguments='"'+$k.kml+'"';$psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $script:proc=[Diagnostics.Process]::Start($psi);$script:h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $script:h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$script:proc.Refresh();$script:h=$script:proc.MainWindowHandle}
 $t='';for($i=0;$i -lt 50 -and $t -notmatch [regex]::Escape($title);$i++){Start-Sleep -Milliseconds 200;$b=New-Object Text.StringBuilder 512;[FS]::GetWindowTextW($script:h,$b,512)|Out-Null;$t=$b.ToString()}
 Check "$title-opened" ($t -match [regex]::Escape($title)) "window title '$t'"
 Start-Sleep -Milliseconds 1500
}
function Quit(){if($script:proc -and !$script:proc.HasExited){$script:proc.CloseMainWindow()|Out-Null;if(!$script:proc.WaitForExit(5000)){$script:proc.Kill()}};$script:proc=$null}
function ClientSize(){$c=New-Object FS+RECT;[FS]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
function SetClient($cw,$ch){
 for($k=0;$k -lt 3;$k++){
  $o=New-Object FS+RECT;[FS]::GetWindowRect($h,[ref]$o)|Out-Null;$c=ClientSize
  [FS]::SetWindowPos($h,[IntPtr]::Zero,0,0,($o.R-$o.L)+$cw-$c[0],($o.B-$o.T)+$ch-$c[1],0x0016)|Out-Null
  Start-Sleep -Milliseconds 500;$c=ClientSize;if($c[0] -eq $cw -and $c[1] -eq $ch){break}}
 Start-Sleep -Milliseconds 500
 return ClientSize}
function Capture(){
 $c=ClientSize;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [FS]::PrintWindow($h,$dc,3)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();return $b}
function Shot($name){$b=Capture;$b.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png);$c=ClientSize
 $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1])};$b.Dispose()}
# Design -> client mapping, as np_face_resolve does it (aspect limits, centred).
function Map($k){
 $c=ClientSize;$sx=$c[0]/$k.size[0];$sy=$c[1]/$k.size[1]
 if($sx/$sy -gt $k.aspect[1]){$sx=$sy*$k.aspect[1]}elseif($sx/$sy -lt $k.aspect[0]){$sy=$sx/$k.aspect[0]}
 return @($sx,$sy,(($c[0]-$k.size[0]*$sx)/2),(($c[1]-$k.size[1]*$sy)/2))}
function Lit($k){
 Start-Sleep -Milliseconds 700;$b=Capture;$m=Map $k;$d=$k.display;$n=0
 for($y=[int]($m[3]+$d[1]*$m[1]);$y -lt [int]($m[3]+($d[1]+$d[3])*$m[1]);$y++){for($x=[int]($m[2]+$d[0]*$m[0]);$x -lt [int]($m[2]+($d[0]+$d[2])*$m[0]);$x++){
  $p=$b.GetPixel($x,$y);if($p.R -gt 150 -and $p.G -lt 110 -and $p.B -lt 110){$n++}}}
 $b.Dispose();return $n}
# Red pixels in the switch's area beyond its box (the version 1 HP-35's red
# dot, lit only while ON: 0.16).
function RedDot($k){
 if(!$k.area){return -1};$b=Capture;$m=Map $k;$a=$k.area;$s=$k.switch;$n=0
 for($y=[int]($m[3]+$a[1]*$m[1]);$y -lt [int]($m[3]+($a[1]+$a[3])*$m[1]);$y++){for($x=[int]($m[2]+($s[0]+$s[2])*$m[0]);$x -lt [int]($m[2]+($a[0]+$a[2])*$m[0]);$x++){
  $p=$b.GetPixel($x,$y);if($p.R -gt 170 -and $p.G -lt 90 -and $p.B -lt 90){$n++}}}
 $b.Dispose();return $n}
# The switch's pixels as one string, to see the knob move.
function SwitchHash($k){
 $b=Capture;$m=Map $k;$s=$k.switch;$sb=New-Object Text.StringBuilder
 for($y=[int]($m[3]+$s[1]*$m[1])+1;$y -lt [int]($m[3]+($s[1]+$s[3])*$m[1])-1;$y++){for($x=[int]($m[2]+$s[0]*$m[0])+1;$x -lt [int]($m[2]+($s[0]+$s[2])*$m[0])-1;$x++){
  $p=$b.GetPixel($x,$y);[void]$sb.Append([char](65+[int]($p.G/16)))}}
 $b.Dispose();return $sb.ToString()}
function At($k,$f){$m=Map $k;$s=$k.switch
 return @([int]($m[2]+($s[0]+$s[2]*$f)*$m[0]),[int]($m[3]+($s[1]+$s[3]/2)*$m[1]))}
function ToLParam($p){return [IntPtr](($p[1] -shl 16) -bor ($p[0] -band 0xffff))}
function Click($k,$f){$p=At $k $f
 [FS]::PostMessage($h,0x201,[IntPtr]1,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 150
 [FS]::PostMessage($h,0x202,[IntPtr]0,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 400}
function Drag($k,$fs){
 $p=At $k $fs[0];[FS]::PostMessage($h,0x201,[IntPtr]1,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 100
 foreach($f in $fs[1..($fs.Count-1)]){$p=At $k $f;[FS]::PostMessage($h,0x200,[IntPtr]1,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 60}
 [FS]::PostMessage($h,0x202,[IntPtr]0,(ToLParam $p))|Out-Null;Start-Sleep -Milliseconds 400}

try {
 foreach($model in $Models){
  $k=Face "$model-adaptive" $model;$name=$model;Launch $k ($model.ToUpper()+' Adaptive')
  Check "$name-face-switch" ($k.positions -eq 2 -and $k.default -eq 1) ("positions {0}, default {1}" -f $k.positions,$k.default)
  $sizes=@(@([int]$k.size[0],[int]$k.size[1]),@([int]($k.size[0]*1.5),[int]$k.size[1]))
  foreach($sz in $sizes){
   $c=SetClient $sz[0] $sz[1];$tag="$name-$($c[0])x$($c[1])"
   Check "$tag-size" ($c[0] -eq $sz[0] -and $c[1] -eq $sz[1]) ("client {0}x{1}" -f $c[0],$c[1])
   $on=Lit $k;Check "$tag-starts-lit" ($on -gt 20) "$on lit pixels"
   Click $k 0.15;Click $k 0.85;Click $k 0.5
   $n=Lit $k;Check "$tag-clicks-change-nothing" ($n -gt 20) "$n lit pixels"
   Shot "$tag-on.png"
   Drag $k @(0.8,0.65,0.5,0.35,0.2)
   $n=Lit $k;Check "$tag-drag-switches-off" ($n -eq 0) "$n lit pixels"
   $knobOff=SwitchHash $k
   if($k.area){$r=RedDot $k;Check "$tag-red-dot-unlit-when-off" ($r -eq 0) "$r red pixels"}
   Shot "$tag-off.png"
   Click $k 0.85;Click $k 0.15
   $n=Lit $k;Check "$tag-click-keeps-off" ($n -eq 0) "$n lit pixels"
   Drag $k @(0.2,0.35,0.5,0.65,0.8)
   Start-Sleep -Milliseconds 800
   $n=Lit $k;Check "$tag-drag-switches-on" ($n -gt 20) "$n lit pixels"
   # The knob, compared between cycles (the first capture may hold the
   # Continuous Memory models' first-run hint over the face).
   $knobOn=SwitchHash $k
   if($k.area){$r=RedDot $k;Check "$tag-red-dot-lit-when-on" ($r -gt 3) "$r red pixels"}
   Check "$tag-knob-moves" ($knobOn -ne $knobOff) 'switch pixels differ between OFF and ON'
   Shot "$tag-on-again.png"
   Drag $k @(0.8,0.65,0.5,0.35,0.2)
   Check "$tag-knob-off-again" ((SwitchHash $k) -eq $knobOff) 'switch pixels as at the first OFF'
   Drag $k @(0.2,0.35,0.5,0.65,0.8)
   Start-Sleep -Milliseconds 800
   Check "$tag-knob-back" ((SwitchHash $k) -eq $knobOn) 'switch pixels as at the first ON'
   $n=Lit $k;Check "$tag-on-again-lit" ($n -gt 20) "$n lit pixels"}
  Check "$name-still-running" (!$proc.HasExited) 'process alive'
  Quit}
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
