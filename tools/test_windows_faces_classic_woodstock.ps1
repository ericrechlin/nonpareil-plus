# SPDX-License-Identifier: GPL-2.0-or-later
# Classic and Woodstock faces:
# Windows runtime check, after tools/test_windows_faces.ps1.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_faces_classic_woodstock.ps1 -Stage DIR -Output DIR
#
# DIR (Stage) holds nonpareil.exe and a prepared faceplates\ tree. The stage is
# copied to a fresh folder under %TEMP% (the approved local-copy route); the
# child's APPDATA/LOCALAPPDATA are redirected there and the HKCU ModelScale
# values of the models opened are backed up and restored. Only the process and
# windows this script starts are touched; the clipboard is never accessed.
#
# 1. File > Choose Calculator lists every Classic and Woodstock model under its
#    KML title.
# 2. Each is opened from that menu, 2 ENTER 3 + is clicked at the face's key
#    rectangles, and the client area is saved (PrintWindow, client only) for
#    comparison with the native renderer on the host.
# Writes result.json and the PNGs.
#
# 0.19 gate (the packages ship only faceplates\<m>-adaptive\, one
# skin per model): each model is its adaptive skin; 35-later (not shipped) is
# dropped; the client is compared with the face's design size instead of the
# stock PNG; keys are pressed at the face's key rectangles laid out for the
# actual client rect (face_keys.ps1), still by PostMessage only.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output)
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
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h,System.Text.StringBuilder b,int n);
 public static IntPtr Dialog(int pid,string title){IntPtr found=IntPtr.Zero;EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);
  if(id==pid&&IsWindowVisible(h)){var c=new System.Text.StringBuilder(64);GetClassNameW(h,c,64);var t=new System.Text.StringBuilder(256);GetWindowTextW(h,t,256);
   if(c.ToString()=="#32770"&&t.ToString()==title){found=h;return false;}}return true;},IntPtr.Zero);return found;}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@();$script:notes=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
function KmlTitle($path){(Get-Content -Encoding UTF8 $path|?{$_ -match '^\s*title\s+"([^"]*)"'}|Select-Object -First 1) -replace '^\s*title\s+"([^"]*)".*','$1'}

$work=Join-Path $env:TEMP ("np-faces-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
$calc=Join-Path $work 'faceplates'
# 0.19: 35-later is not shipped (and its stock skin is gone); every model is <m>-adaptive\<m>.kml.
$models=@('35','35-early','45','45-early','55','80','21','22','25','25c','27','29c')
function KmlPath($m){return Join-Path $calc "$m-adaptive\$m.kml"}
# Choose Calculator menu text: the KML title, then " (<family>)"; matched exactly
# (one entry per model).
$catalog=(Get-Content -Raw -Encoding UTF8 (Join-Path $calc 'models.json') | ConvertFrom-Json).models
function KnownText($m){
 $family=($catalog|Where-Object id -eq $m).platform
 return (KmlTitle (KmlPath $m))+" ($family)"
}
$regPath='HKCU:\Software\NonpareilPlus\ModelScale';$saved=@{}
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
 Start-Sleep -Milliseconds 1500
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
 foreach($m in $models){
  $t=KnownText $m
  Check "known-$m" (@($titles|?{$_ -eq $t}).Count -eq 1) "'$t'"}
 # 2. Open each model from the menu, press keys, capture the client area.
 function ClientSize(){$c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
 function Shot($name){
  Start-Sleep -Milliseconds 900
  $c=ClientSize;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
  $ok=[UI]::PrintWindow($h,$dc,3);$g.ReleaseHdc($dc);$g.Dispose()  # PW_CLIENTONLY|PW_RENDERFULLCONTENT
  $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
  $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1]);printwindow=$ok}}
 $classic=@(73,41,74,61);$woodstock=@(63,31,64,51)   # 2 ENTER 3 +
 $sequence=@{'35'=$classic;'35-early'=$classic;'45'=$classic;'45-early'=$classic;'55'=$classic;'80'=$classic;
  '21'=$woodstock;'22'=$woodstock;'25'=$woodstock;'25c'=$woodstock;'27'=$woodstock;'29c'=$woodstock}
 foreach($m in $models){
  $kml=KmlPath $m;$t=KmlTitle $kml
  $entries=KnownEntries;$e=@($entries|?{$_[0] -eq (KnownText $m)})[0]
  [UI]::PostMessage($h,0x111,[IntPtr]$e[1],[IntPtr]0)|Out-Null   # WM_COMMAND
  # Choose Calculator asks to resume a model whose state is remembered in
  # HKCU\Software\NonpareilPlus\LastState (not redirected with APPDATA):
  # answer No, a new calculator, and note it.
  $title='';for($i=0;$i -lt 50 -and $title -notmatch [regex]::Escape($t);$i++){Start-Sleep -Milliseconds 200
   $ask=[UI]::Dialog($proc.Id,'Choose Calculator')
   if($ask -ne [IntPtr]::Zero){[UI]::PostMessage($ask,0x111,[IntPtr]7,[IntPtr]0)|Out-Null;$script:notes+="${m}: resume prompt answered No (new calculator)"}
   $title=WindowTitle}
  Check "opened-$m" ($title -match [regex]::Escape($t)) "window title '$title'"
  Start-Sleep -Milliseconds 1500
  # 0.19: was "client = stock PNG size"; now the client equals the design size
  # of the face the skin opens with (scale 1, as the stock PNG was).
  $skin=Read-AdaptiveSkin (Split-Path -Parent $kml)
  $c=ClientSize;$face=Select-Face $skin $c[0] $c[1]
  Check "client-$m" ($c[0] -eq $skin.faces[0].width -and $c[1] -eq $skin.faces[0].height) ("client {0}x{1}, face {2}x{3}" -f $c[0],$c[1],$skin.faces[0].width,$skin.faces[0].height)
  foreach($k in $sequence[$m]){
   $lp=Get-PointParam (Get-FaceKeyPoint $face $k $c[0] $c[1])
   [UI]::PostMessage($h,0x201,[IntPtr]1,$lp)|Out-Null;Start-Sleep -Milliseconds 150
   [UI]::PostMessage($h,0x202,[IntPtr]0,$lp)|Out-Null;Start-Sleep -Milliseconds 500}
  Shot "win32-$m.png"}
 Check 'still-running' (!$proc.HasExited) 'process alive'
} finally {
 if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 foreach($m in $models){
  if($saved[$m] -ne $null){Set-ItemProperty -Path $regPath -Name $m -Value $saved[$m] -Type DWord}
  elseif(Test-Path $regPath){Remove-ItemProperty -Path $regPath -Name $m -ErrorAction SilentlyContinue}}
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{known_calculators=$script:known;exe_sha256=$exe.Hash;checks=$script:checks;shots=$script:shots;notes=$script:notes;
   passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
