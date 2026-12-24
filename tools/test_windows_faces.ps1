# SPDX-License-Identifier: GPL-2.0-or-later
# 0.14 faces and adaptive skin names: Windows runtime check.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_faces.ps1 -Stage DIR -Output DIR
#
# DIR (Stage) holds nonpareil.exe and a prepared faceplates\ tree. The stage is
# copied to a fresh folder under %TEMP% (the approved local-copy route); the
# child's APPDATA/LOCALAPPDATA are redirected there and the HKCU ModelZoom
# values of the models opened are backed up and restored. Only the process and
# windows this script starts are touched; the clipboard is never accessed.
#
# 1. File > Choose Calculator: the HP-01, HP-10 and HP-65 are listed under their
#    KML titles, and every adaptive skin is listed under its own KML title
#    ("15C Adaptive", ...) as its model's first (default) entry.
# 2. The HP-65, HP-10 and HP-01 are opened from that menu. Keys are clicked at
#    their face rectangles (65: 2 ENTER 3 +; 10: 2 += 3 +=), and the client area
#    is saved (PrintWindow, client only) for comparison with the native
#    renderer on the host.
# Writes result.json and the PNGs.
#
# 0.19 gate (the packages ship only faceplates\<m>-adaptive\, one
# skin per model): the models are their adaptive skins; titles are read from
# those KMLs; "after its stock entry" becomes "the model's first entry" (there
# is no stock entry); the client is compared with the face's design size
# instead of the stock PNG; keys are pressed at the face's key rectangles laid
# out for the actual client rect (face_keys.ps1), still by PostMessage only.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
# Registry hygiene: the whole HKCU\Software\NonpareilPlus key is snapshotted
# here and restored exactly at the end, after this script's own nonpareil.exe /
# np-*.exe processes have exited (tools/windows-runtime/registry_guard.ps1:
# staged beside this script, or found from its place in the repository).
$npGuardScript=@((Join-Path $PSScriptRoot 'registry_guard.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\registry_guard.ps1'),
 (Join-Path $PSScriptRoot '..\tools\windows-runtime\registry_guard.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$npGuardScript){throw 'registry_guard.ps1 not found beside this script or in tools\windows-runtime'}
. $npGuardScript
# Face key geometry (staged beside this script, or found in tools\windows-runtime).
$faceKeys=@((Join-Path $PSScriptRoot 'face_keys.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\face_keys.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$faceKeys){throw 'face_keys.ps1 not found beside this script or in tools\windows-runtime'}
. $faceKeys
$npGuardDir=Join-Path ([IO.Path]::GetTempPath()) ('np-registry-guard-'+[guid]::NewGuid().ToString('N'))
$npGuard=Enter-NpRegistryGuard -Directory $npGuardDir
try {
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Runtime.InteropServices;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,System.Text.StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,System.Text.StringBuilder s,int n);
 public struct RECT{public int L,T,R,B;}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
function KmlTitle($path){(Get-Content -Encoding UTF8 $path|?{$_ -match '^\s*title\s+"([^"]*)"'}|Select-Object -First 1) -replace '^\s*title\s+"([^"]*)".*','$1'}

$work=Join-Path $env:TEMP ("np-faces-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
$calc=Join-Path $work 'faceplates'
# 0.19 gate: faces-classic-woodstock is merged in as one Classic (35) and one Woodstock (25); every
# face goes through the same GDI blit, and the faces themselves are checked by the host goldens.
$models=@('65','10','01','35','25')
$regPath='HKCU:\Software\NonpareilPlus\ModelZoom';$saved=@{}
foreach($m in $models){$saved[$m]=$null;if(Test-Path $regPath){$saved[$m]=(Get-ItemProperty -Path $regPath -Name $m -ErrorAction SilentlyContinue).$m}}

$proc=$null
try {
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $proc=[Diagnostics.Process]::Start($psi)
 $h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$proc.Refresh();$h=$proc.MainWindowHandle}
 Check 'window' ($h -ne [IntPtr]::Zero) 'main window appeared'
 Wait-Painted $h -What 'launch'|Out-Null
 function MenuText($m,$i){$b=New-Object Text.StringBuilder 512;[UI]::GetMenuStringW($m,[uint32]$i,$b,512,0x400)|Out-Null;return $b.ToString()}
 function KnownEntries(){
  $file=[UI]::GetSubMenu([UI]::GetMenu($h),0);$known=[IntPtr]::Zero
  for($i=0;$i -lt [UI]::GetMenuItemCount($file);$i++){if((MenuText $file $i) -eq '&Choose Calculator'){$known=[UI]::GetSubMenu($file,$i)}}
  [UI]::SendMessage($h,0x117,$known,[IntPtr]0)|Out-Null   # WM_INITMENUPOPUP: rescan
  $e=@();for($i=0;$i -lt [UI]::GetMenuItemCount($known);$i++){$e+=,@((MenuText $known $i),[UI]::GetMenuItemID($known,$i))}
  return ,$e}
 function WindowTitle(){$b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($h,$b,512)|Out-Null;return $b.ToString()}

 # 1. Choose Calculator. Menu text is the KML title, followed by " (<family>)".
 $entries=KnownEntries;$titles=@($entries|%{$_[0]})
 $script:known=$titles
 $catalog=(Get-Content -Raw -Encoding UTF8 (Join-Path $calc "models.json") | ConvertFrom-Json).models
 foreach($m in $models){
  $t=KmlTitle (Join-Path $calc "$m-adaptive\$m.kml")
  Check "known-$m" (@($titles|?{$_.StartsWith($t)}).Count -ge 1) "'$t'"}
 # 0.19: no stock entry precedes the adaptive one any more; the adaptive skin is
 # its model's default, so it must be the first entry naming "(<id>)".
 foreach($dir in @(Get-ChildItem -Directory $calc|?{$_.Name -like '*-adaptive' -and $_.Name -notlike '*-portrait-adaptive'})){
  $id=$dir.Name -replace '-adaptive$',''
  $label=KmlTitle (Join-Path $dir.FullName "$id.kml")
  $family=($catalog|Where-Object id -eq $id).platform
  $expected="$label ($family)"
  $modelLabels=@($titles|Where-Object {$_.StartsWith("$label (")})
  Check "known-adaptive-$id" ($modelLabels.Count -eq 1 -and $modelLabels[0] -ceq $expected -and $label -notmatch '^HP-') "'$expected' is the only menu entry for this title"}
 # A portrait-first twin comes right after its adaptive entry.
 foreach($dir in @(Get-ChildItem -Directory $calc|?{$_.Name -like '*-portrait-adaptive'})){
  $id=$dir.Name -replace '-portrait-adaptive$',''
  $label=KmlTitle (Join-Path $dir.FullName "$id.kml");$adaptive=KmlTitle (Join-Path $calc "$id-adaptive\$id.kml")
  $at=-1;for($i=0;$i -lt $titles.Count;$i++){if($at -lt 0 -and $titles[$i].StartsWith($label)){$at=$i}}
  Check "known-portrait-adaptive-$id" ($at -ge 1 -and $titles[$at-1].StartsWith($adaptive) -and $label -match ' Portrait Adaptive ') ("'{0}' at {1}, after '{2}'" -f $label,$at,$(if($at -ge 1){$titles[$at-1]}))}

 # 2. Open each model from the menu, press keys, capture the client area.
 function ClientSize(){$c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
 function Shot($name){
  Wait-Painted $h -What 'shot'|Out-Null   # was a fixed 0.9 s
  $c=ClientSize;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
  $ok=[UI]::PrintWindow($h,$dc,3);$g.ReleaseHdc($dc);$g.Dispose()  # PW_CLIENTONLY|PW_RENDERFULLCONTENT
  $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
  $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1]);printwindow=$ok}}
 $sequence=@{'65'=@(73,41,74,61);'10'=@(52,54,53,54);'01'=@();'35'=@(73,41,74,61);'25'=@(63,31,64,51)}   # 2 ENTER 3 +
 foreach($m in $models){
  $kml=Join-Path $calc "$m-adaptive\$m.kml";$t=KmlTitle $kml
  $entries=KnownEntries;$e=@($entries|?{$_[0].StartsWith($t)})[0]
  [UI]::PostMessage($h,0x111,[IntPtr]$e[1],[IntPtr]0)|Out-Null   # WM_COMMAND
  $title='';for($i=0;$i -lt 50 -and $title -notmatch [regex]::Escape($t);$i++){Start-Sleep -Milliseconds 200;$title=WindowTitle}
  Check "opened-$m" ($title -match [regex]::Escape($t)) "window title '$title'"
  Wait-Painted $h -What 'opened'|Out-Null   # its size and first frame settled (was 1.5 s)
  # 0.19: was "client = stock PNG size"; now the client equals the design size
  # of the face the skin opens with (scale 1, as the stock PNG was).
  $skin=Read-AdaptiveSkin (Join-Path $calc "$m-adaptive")
  $c=ClientSize;$face=Select-Face $skin $c[0] $c[1]
  # A model with no remembered scale opens at its 1x size (800 px in the largest dimension, DPI-scaled), a
  # model with a remembered 100 % at the face's design size; either way the client has the face's shape.
  $fw=$skin.faces[0].width;$fh=$skin.faces[0].height
  $same=($c[0] -eq $fw -and $c[1] -eq $fh) -or ([Math]::Abs($c[0]*$fh-$c[1]*$fw) -le [Math]::Max($fw,$fh))   # the face's shape to a pixel of rounding
  Check "client-$m" $same ("client {0}x{1}, face {2}x{3}" -f $c[0],$c[1],$fw,$fh)
  foreach($k in $sequence[$m]){
   $lp=Get-PointParam (Get-FaceKeyPoint $face $k $c[0] $c[1])
   [UI]::PostMessage($h,0x201,[IntPtr]1,$lp)|Out-Null;Start-Sleep -Milliseconds 150
   [UI]::PostMessage($h,0x202,[IntPtr]0,$lp)|Out-Null;Start-Sleep -Milliseconds 150}   # the shot after the keys waits for the frame (was 0.5 s)
  Shot "win32-$m.png"}
 Check 'still-running' (!$proc.HasExited) 'process alive'
} finally {
 if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 foreach($m in $models){
  if($saved[$m] -ne $null){Set-ItemProperty -Path $regPath -Name $m -Value $saved[$m] -Type DWord}
  elseif(Test-Path $regPath){Remove-ItemProperty -Path $regPath -Name $m -ErrorAction SilentlyContinue}}
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{known_calculators=$script:known;exe_sha256=$exe.Hash;checks=$script:checks;shots=$script:shots;
   passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
