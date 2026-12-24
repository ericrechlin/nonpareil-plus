# SPDX-License-Identifier: GPL-2.0-or-later
param([string]$BuildDirectory = 'build\win64-small')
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
$ErrorActionPreference = 'Stop'
$source = Split-Path $PSScriptRoot -Parent
$work = Join-Path $env:TEMP ('Nonpareil CLI tests ' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $work | Out-Null
Copy-Item "$source\$BuildDirectory\nonpareil.exe" $work
Copy-Item "$source\build\all-calculators" "$work\calculators" -Recurse
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public class NPCli {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr menu,uint id,uint flags);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 public static IntPtr Find(int pid,string cls) {IntPtr found=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);var b=new StringBuilder(256);GetClassName(h,b,256);if(p==pid&&b.ToString()==cls&&IsWindowVisible(h)){found=h;return false;}return true;},IntPtr.Zero);return found;}
 public static string Text(IntPtr h){var b=new StringBuilder(1024);GetWindowText(h,b,1024);return b.ToString();}
}
'@
# /console pauses the calculator and opens the debugger, which since 2b4d880c is
# the Registers window (NonpareilLiveRegisters), no longer a bare EDIT window.
function Check-Launch([string]$arguments,[string]$title,[bool]$console=$false,[bool]$errorExpected=$false) {
 $p=Start-Process "$work\nonpareil.exe" -ArgumentList $arguments -WorkingDirectory $work -PassThru
 try {
  $deadline=[DateTime]::UtcNow.AddSeconds(15)
  do {
   Start-Sleep -Milliseconds 100
   $h=[NPCli]::Find($p.Id,'NonpareilNative');$dialog=[NPCli]::Find($p.Id,'#32770');$debug=[NPCli]::Find($p.Id,'NonpareilLiveRegisters')
   $ready=if($errorExpected){$dialog-ne[IntPtr]::Zero}else{$h-ne[IntPtr]::Zero -and [NPCli]::Text($h)-like "*$title*" -and (!$console -or $debug-ne[IntPtr]::Zero)}
  } until($ready -or [DateTime]::UtcNow-ge$deadline -or $p.HasExited)
  if(!$ready){throw "Startup failed: $arguments; title=$([NPCli]::Text($h))"}
  if(!$errorExpected -and $dialog-ne[IntPtr]::Zero){throw "Unexpected error: $arguments"}
  if($console -and (([NPCli]::GetMenuState([NPCli]::GetMenu($h),105,0) -band 8)-eq0)){throw 'Console startup was not marked paused'}
  if($errorExpected){
   # A usage error (/unknown, two documents) is reported before the main window
   # exists (since 0.14, 4d02a917); a rejected document after it. Either
   # way, once the message is dismissed no calculator may be installed.
   [NPCli]::SendMessage($dialog,0x10,[IntPtr]0,[IntPtr]0)|Out-Null   # WM_CLOSE: WM_COMMAND IDOK leaves the box open
   $until=[DateTime]::UtcNow.AddSeconds(5)
   do{Start-Sleep -Milliseconds 100;$h=[NPCli]::Find($p.Id,'NonpareilNative')}until($h-ne[IntPtr]::Zero -or [DateTime]::UtcNow-ge$until)
   if($h-eq[IntPtr]::Zero -or [NPCli]::Text($h)-ne'Nonpareil+'){throw 'Rejected document installed a calculator'}
  }
  if(!$console -and !$errorExpected -and $title -match '^41(C|CV|CX)$') {
   $file="$work\session $($title.Substring(2)).lod"
   $original=[IO.File]::ReadAllText($file)
   try {
    # Reopen the same document after changing its model. This fails if MRU
    # recorded its prepared KML instead of the LOD or uses the KML loader.
    [IO.File]::WriteAllText($file,'$MODULE NUT-CV',[Text.Encoding]::ASCII)
    [NPCli]::SendMessage($h,0x111,[IntPtr]160,[IntPtr]0)|Out-Null
    if([NPCli]::Text($h) -notlike '*41CV*'){throw 'Recent LOD did not select its model'}
    $before=[NPCli]::Text($h)
    [IO.File]::WriteAllText($file,'$MODULE NUT-UNKNOWN',[Text.Encoding]::ASCII)
    [NPCli]::PostMessage($h,0x111,[IntPtr]160,[IntPtr]0)|Out-Null
    $until=[DateTime]::UtcNow.AddSeconds(10)
    do {Start-Sleep -Milliseconds 50;$dialog=[NPCli]::Find($p.Id,'#32770')} until($dialog-ne[IntPtr]::Zero -or [DateTime]::UtcNow-ge$until)
    if($dialog-eq[IntPtr]::Zero){throw 'Invalid recent LOD did not report failure'}
    if([NPCli]::Text($h)-ne$before){throw 'Failed recent LOD replaced current calculator'}
    [NPCli]::SendMessage($dialog,0x111,[IntPtr]1,[IntPtr]0)|Out-Null
    [IO.File]::WriteAllText($file,'$MODULE NUT-CX',[Text.Encoding]::ASCII)
    [NPCli]::SendMessage($h,0x111,[IntPtr]160,[IntPtr]0)|Out-Null
    if([NPCli]::Text($h) -notlike '*41CX*'){throw 'Recent LOD failed to recover after invalid import'}
    Write-Host 'PASS recent LOD model selection, failure preservation, and recovery'
   } finally {[IO.File]::WriteAllText($file,$original,[Text.Encoding]::ASCII)}
  }
  [NPCli]::SendMessage($h,0x10,[IntPtr]0,[IntPtr]0)|Out-Null
  if(!$p.WaitForExit(5000)){throw 'Startup process did not close'}
  Write-Host "PASS $arguments"
 } finally {if(!$p.HasExited){Stop-Process -Id $p.Id -Force};$p.Dispose()}
}
try {
 foreach($model in @('C','CV','CX')) {
  [IO.File]::WriteAllText("$work\session $model.lod",('$MODULE NUT-'+$model+"`n"),[Text.Encoding]::ASCII)
  Check-Launch ('"'+"$work\session $model.lod"+'"') ('41'+$model)
 }
 Check-Launch '/CoNsOlE "session CV"' '41CV' $true
 Check-Launch '"session CX.lod" /console' '41CX' $true
 Check-Launch '/console' '41CV' $true
 Check-Launch ('"'+"$work\calculators\15c\15c.kml"+'" /console') '15C' $true
 [IO.File]::WriteAllText("$work\invalid.lod",'$MODULE NUT-UNKNOWN',[Text.Encoding]::ASCII)
 Check-Launch 'invalid.lod /console' '' $false $true
 Check-Launch 'missing.lod' '' $false $true
 Check-Launch '/unknown' '' $false $true
 Check-Launch '"session C.lod" "session CX.lod"' '' $false $true
 Write-Host 'Windows CLI tests passed (11 cases).'
} finally {Remove-Item $work -Recurse -Force}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
