# SPDX-License-Identifier: GPL-2.0-or-later
# Windows with a calculators tree that has no stock (bitmap) skins: every model listed by its adaptive face, which opens
# by default.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_known_adaptive_only.ps1 -Stage DIR -Output DIR
#
# DIR (Stage) holds nonpareil.exe, a faceplates\ tree whose calculator folders
# are all adaptive (<id>-adaptive, <id>-portrait-adaptive; with the tree's
# modules\, models.json and licence files) and 41c-mem-size10.lod (a V41
# configuration: NUT-C, MEM, 82143A). The stage is copied to a fresh folder under %TEMP% (the
# approved local-copy route); the children's APPDATA/LOCALAPPDATA are
# redirected there; HKCU\Software\NonpareilPlus is snapshotted and restored
# exactly (registry_guard.ps1). Only processes and windows this script starts
# are touched; the clipboard is never accessed; no key is clicked.
#
# Four fresh processes:
#   1. no argument: File > Choose Calculator lists every model, each entry an
#      adaptive face ("... Adaptive (experimental)"), and no stock skin;
#   2. "15c" (no faceplates\15c folder): the 15C's adaptive face opens;
#   3. "/console": the HP-41CV's adaptive face opens (V41's default);
#   4. "41c-mem-size10.lod": the V41 import opens on the HP-41C's adaptive face.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output)
$npGuardScript=@((Join-Path $PSScriptRoot 'registry_guard.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\registry_guard.ps1'),
 (Join-Path $PSScriptRoot '..\tools\windows-runtime\registry_guard.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$npGuardScript){throw 'registry_guard.ps1 not found beside this script or in tools\windows-runtime'}
. $npGuardScript
$npGuardDir=Join-Path ([IO.Path]::GetTempPath()) ('np-registry-guard-'+[guid]::NewGuid().ToString('N'))
$npGuard=Enter-NpRegistryGuard -Directory $npGuardDir
try {
$ErrorActionPreference='Stop'
Add-Type @'
using System;using System.Runtime.InteropServices;
public class UI {
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,System.Text.StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,System.Text.StringBuilder s,int n);
}
'@
$script:checks=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
$work=Join-Path $env:TEMP ("np-adaptive-only-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
function MenuText($m,$i){$b=New-Object Text.StringBuilder 512;[UI]::GetMenuStringW($m,[uint32]$i,$b,512,0x400)|Out-Null;return $b.ToString()}
function Title($h){$b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($h,$b,512)|Out-Null;return $b.ToString()}
# calculator folders: those holding a KML
$stockDirs=@(Get-ChildItem -Directory (Join-Path $work 'faceplates')|?{$_.Name -notmatch '-adaptive$' -and (Get-ChildItem -LiteralPath $_.FullName -Filter *.kml)})
Check 'tree-adaptive-only' ($stockDirs.Count -eq 0) ("non-adaptive folders: "+(($stockDirs|%{$_.Name}) -join ','))
$adaptiveDirs=@(Get-ChildItem -Directory (Join-Path $work 'faceplates')|?{$_.Name -match '-adaptive$'})
function Run($name,$arguments,$want){
 $p=$null
 try {
  $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
  $psi.WorkingDirectory=$work;$psi.UseShellExecute=$false;$psi.Arguments=$arguments
  $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
  $p=[Diagnostics.Process]::Start($psi)
  $h=[IntPtr]::Zero
  for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$p.Refresh();$h=$p.MainWindowHandle}
  Check "$name-window" ($h -ne [IntPtr]::Zero) 'main window appeared'
  $t='';for($i=0;$i -lt 40 -and ($want -and $t -notmatch [regex]::Escape($want));$i++){Start-Sleep -Milliseconds 250;$t=Title $h}
  if(!$want){Start-Sleep -Milliseconds 1500;$t=Title $h}
  if($want){Check "$name-opens" ($t -match [regex]::Escape($want)) "window title '$t', want '$want'"}
  $items=@()
  $file=[UI]::GetSubMenu([UI]::GetMenu($h),0);$known=[IntPtr]::Zero
  for($i=0;$i -lt [UI]::GetMenuItemCount($file);$i++){if((MenuText $file $i) -eq '&Choose Calculator'){$known=[UI]::GetSubMenu($file,$i)}}
  [UI]::SendMessage($h,0x117,$known,[IntPtr]0)|Out-Null
  for($i=0;$i -lt [UI]::GetMenuItemCount($known);$i++){$items+=(MenuText $known $i)}
  Check "$name-still-running" (!$p.HasExited) 'process alive'
  return $items
 } finally {
  if($p -and !$p.HasExited){$p.CloseMainWindow()|Out-Null;if(!$p.WaitForExit(5000)){$p.Kill()}}
 }
}
try {
 $items=Run 'none' '' $null
 $notAdaptive=@($items|?{$_ -notmatch 'Adaptive \(experimental\)'})
 Check 'known-count' ($items.Count -eq $adaptiveDirs.Count) ("{0} entries for {1} adaptive folders" -f $items.Count,$adaptiveDirs.Count)
 Check 'known-all-adaptive' ($notAdaptive.Count -eq 0) ("not adaptive: "+($notAdaptive -join ' | '))
 $items|Set-Content -Encoding UTF8 (Join-Path $Output 'known-calculators.txt')
 Run 'model-15c' '15c' '15C Adaptive (experimental)'|Out-Null
 Run 'console' '/console' '41CV Adaptive (experimental)'|Out-Null
 Run 'lod' ('"'+(Join-Path $work '41c-mem-size10.lod')+'"') '41C Adaptive (experimental)'|Out-Null
} finally {
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{exe_sha256=$exe.Hash;checks=$script:checks;passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|
   ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)
} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
