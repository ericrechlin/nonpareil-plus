# SPDX-License-Identifier: GPL-2.0-or-later
# Adaptive Classic, Woodstock, 19C and 10/65/67 faces on Windows
# (0.16): the Win32 client area against the native renderer.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_adaptive_frames.ps1 -Stage DIR -Output DIR -Models "25+45+..." -Sizes "WxH+WxH/WxH+..."
#
# DIR (Stage) holds nonpareil.exe and a prepared faceplates\ tree. The stage
# is copied to a fresh folder under %TEMP% (the approved local-copy route);
# the child's APPDATA/LOCALAPPDATA are redirected there; HKCU\Software\
# NonpareilPlus is snapshotted and restored exactly (registry_guard.ps1).
# Only processes and windows this script starts are touched; the clipboard is
# never accessed. No key is clicked: each model's adaptive skin is opened
# from File > Choose Calculator in a fresh process, sized to each client
# size given for it, left to run, and its client area saved (PrintWindow,
# client only) as <model>-<W>x<H>.png. The host compares them with
# np-face-test state at the same sizes (tools/compare_win32_frames.py).
# -Models: "25+45+..."; -Sizes: one "W1xH1+W2xH2+..." list per model, separated by "/" (PowerShell -File turns commas into arrays).
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output,
      [Parameter(Mandatory=$true)][string]$Models,[Parameter(Mandatory=$true)][string]$Sizes)
# Registry hygiene: the whole HKCU\Software\NonpareilPlus key is snapshotted
# here and restored exactly at the end, after this script's own nonpareil.exe /
# np-*.exe processes have exited (tools/windows-runtime/registry_guard.ps1:
# staged beside this script, or found from its place in the repository).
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
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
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
$work=Join-Path $env:TEMP ("np-frames-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage 'nonpareil.exe'),(Join-Path $Stage 'calculators'),(Join-Path $Stage 'faceplates') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
function MenuText($m,$i){$b=New-Object Text.StringBuilder 512;[UI]::GetMenuStringW($m,[uint32]$i,$b,512,0x400)|Out-Null;return $b.ToString()}
$modelList=@($Models -split "\+");$sizeLists=@($Sizes -split "/")   # new names: PowerShell names ignore case, and $Models is typed [string]
try {
for($mi=0;$mi -lt $modelList.Count;$mi++){
 $Model=$modelList[$mi];$list=@($sizeLists[$mi] -split "\+"|%{,@([int]($_ -split 'x')[0],[int]($_ -split 'x')[1])})
 $label=(Get-Content -Encoding UTF8 (Join-Path $work ('faceplates\'+$Model+'-adaptive\'+$Model+'.kml'))|?{$_ -match '^\s*title\s+"([^"]*)"'}|Select-Object -First 1) -replace '^\s*title\s+"([^"]*)".*','$1'
 $proc=$null
 try {
  $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
  $psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
  $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
  $proc=[Diagnostics.Process]::Start($psi)
  $h=[IntPtr]::Zero
  for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$proc.Refresh();$h=$proc.MainWindowHandle}
  Check "$Model-window" ($h -ne [IntPtr]::Zero) 'main window appeared'
  Start-Sleep -Milliseconds 1200
  $file=[UI]::GetSubMenu([UI]::GetMenu($h),0);$known=[IntPtr]::Zero
  for($i=0;$i -lt [UI]::GetMenuItemCount($file);$i++){if((MenuText $file $i) -eq '&Choose Calculator'){$known=[UI]::GetSubMenu($file,$i)}}
  [UI]::SendMessage($h,0x117,$known,[IntPtr]0)|Out-Null
  $id=$null;for($i=0;$i -lt [UI]::GetMenuItemCount($known);$i++){if($id -eq $null -and (MenuText $known $i).StartsWith($label)){$id=[UI]::GetMenuItemID($known,$i)}}
  Check "$Model-known" ($id -ne $null) "'$label' in File > Choose Calculator"
  if($id -ne $null){[UI]::PostMessage($h,0x111,[IntPtr]$id,[IntPtr]0)|Out-Null}
  $title='';for($i=0;$i -lt 50 -and $title -notmatch [regex]::Escape($label);$i++){Start-Sleep -Milliseconds 200
   $b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($h,$b,512)|Out-Null;$title=$b.ToString()}
  Check "$Model-opened" ($title -match [regex]::Escape($label)) "window title '$title'"
  function ClientSize(){$c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
  foreach($size in $list){
   for($k=0;$k -lt 3;$k++){
    $o=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$o)|Out-Null;$c=ClientSize
    [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($o.R-$o.L)+$size[0]-$c[0],($o.B-$o.T)+$size[1]-$c[1],0x0016)|Out-Null
    Start-Sleep -Milliseconds 400;$c=ClientSize;if($c[0] -eq $size[0] -and $c[1] -eq $size[1]){break}}
   Check ("{0}-client-{1}x{2}" -f $Model,$size[0],$size[1]) ($c[0] -eq $size[0] -and $c[1] -eq $size[1]) "$c"
   Start-Sleep -Milliseconds 1200
   $b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
   $ok=[UI]::PrintWindow($h,$dc,3);$g.ReleaseHdc($dc);$g.Dispose()
   $name=("{0}-{1}x{2}.png" -f $Model,$c[0],$c[1]);$b.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
   $script:shots+=[ordered]@{model=$Model;file=$name;printwindow=$ok}}
  Check "$Model-still-running" (!$proc.HasExited) 'process alive'
 } finally {
  if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 }
}
} finally {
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
