# SPDX-License-Identifier: GPL-2.0-or-later
# Registry hygiene for Windows runtime harnesses that launch nonpareil.exe.
#
# nonpareil.exe writes HKCU\Software\NonpareilPlus (ModelScale, LastState,
# ...). Redirecting the child's APPDATA/LOCALAPPDATA does not cover it, and
# backing up only the values a harness expects to change missed LastState in
# two older scripts. This guard exports the whole key before a run and
# restores it exactly afterwards: values and subkeys the run created are
# deleted, changed ones get their old data back. A fresh export is then
# compared with the first one, byte for byte.
#
# In a harness (dot-source it; it sits next to the harness when staged):
#   . (Join-Path $PSScriptRoot 'registry_guard.ps1')
#   $guard = Enter-NpRegistryGuard -Directory $Output
#   try { ... } finally {
#     <close or stop every nonpareil.exe this harness started>
#     Exit-NpRegistryGuard $guard -Wait $process        # waits for them to exit,
#   }                                                   # throws if not identical
#
# From a driver (gate) around a whole run:
#   powershell.exe -NoProfile -NonInteractive -File registry_guard.ps1 -GuardSave DIR
#   ...
#   powershell.exe -NoProfile -NonInteractive -File registry_guard.ps1 -GuardRestore DIR
# -GuardRestore exits 1 if the key could not be restored exactly.
#
# Enter takes a machine-wide mutex (Global\NonpareilRegistryGuard), held until
# Exit, so harnesses from different sessions do not interleave their
# snapshots and restores; it waits up to -WaitMinutes (default 30). The
# snapshot (hkcu-guard.reg, or hkcu-guard.absent when the key did not exist)
# stays in DIR. -GuardKey / -Key exist for the offline self-test, which uses a
# scratch key. Dot-sourcing defines only functions named *NpRegistryGuard and
# NpGuardPsPath (and the three -Guard* parameters, empty).
param([string]$GuardSave,[string]$GuardRestore,[string]$GuardKey='HKCU\Software\NonpareilPlus')

function NpGuardPsPath($key){'Registry::'+$key}

function Enter-NpRegistryGuard {
 param([Parameter(Mandatory=$true)][string]$Directory,[string]$Key='HKCU\Software\NonpareilPlus',[int]$WaitMinutes=30,[switch]$NoLock)
 # reg.exe reports success on stderr; a caller's 'Stop' would make that fatal.
 $ErrorActionPreference='Continue'
 $mutex=$null
 if(!$NoLock){
  $mutex=New-Object Threading.Mutex($false,'Global\NonpareilRegistryGuard')
  try{$got=$mutex.WaitOne([TimeSpan]::FromMinutes($WaitMinutes))}catch [Threading.AbandonedMutexException]{$got=$true}
  if(!$got){$mutex.Dispose();throw "registry guard: another harness held Global\NonpareilRegistryGuard for $WaitMinutes minutes"}
 }
 try{
  New-Item -ItemType Directory -Force -Path $Directory|Out-Null
  $snapshot=Join-Path $Directory 'hkcu-guard.reg';$absent=Join-Path $Directory 'hkcu-guard.absent'
  Remove-Item -LiteralPath $snapshot,$absent -ErrorAction SilentlyContinue
  $existed=Test-Path -LiteralPath (NpGuardPsPath $Key)
  if($existed){
   & reg.exe export $Key $snapshot /y *> $null
   if($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $snapshot)){throw "registry guard: reg export $Key failed ($LASTEXITCODE)"}
  } else {Set-Content -LiteralPath $absent -Value $Key}
 } catch {if($mutex){$mutex.ReleaseMutex();$mutex.Dispose()};throw}
 return [pscustomobject]@{Key=$Key;Directory=$Directory;Snapshot=$snapshot;Existed=$existed;Mutex=$mutex}
}

# Restores the key to the snapshot and verifies it. Returns $true, or throws
# with the snapshot's path (kept) when the restore is not exact.
function Exit-NpRegistryGuard {
 param([Parameter(Mandatory=$true)]$Guard,[object[]]$Wait=@(),[switch]$WaitChildren)
 $ErrorActionPreference='Continue'
 try{
  # nonpareil.exe writes ModelScale as it exits: let the harness's own
  # processes (already closed or stopped) finish first.
  # -WaitChildren: every nonpareil.exe or np-*.exe (test exes built from
  # win32.c) this PowerShell started, for harnesses that keep no handles.
  if($WaitChildren){$Wait=@($Wait)+@(Get-CimInstance Win32_Process -Filter "ParentProcessId=$PID" -ErrorAction SilentlyContinue|?{$_.Name -eq 'nonpareil.exe' -or $_.Name -like 'np-*.exe'}|%{Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue})}
  foreach($p in $Wait){if($p -is [Diagnostics.Process] -and !$p.HasExited){if(!$p.WaitForExit(10000)){throw "registry guard: process $($p.Id) is still running; not restoring under it"}}}
  $path=NpGuardPsPath $Guard.Key
  if(Test-Path -LiteralPath $path){
   & reg.exe delete $Guard.Key /f *> $null
   if($LASTEXITCODE -ne 0){throw "registry guard: reg delete $($Guard.Key) failed ($LASTEXITCODE); snapshot kept at $($Guard.Snapshot)"}
  }
  if($Guard.Existed){
   & reg.exe import $Guard.Snapshot *> $null
   if($LASTEXITCODE -ne 0){throw "registry guard: reg import failed ($LASTEXITCODE); restore by hand from $($Guard.Snapshot)"}
   $after=Join-Path $Guard.Directory 'hkcu-guard-after.reg'
   & reg.exe export $Guard.Key $after /y *> $null
   $a=[IO.File]::ReadAllBytes($Guard.Snapshot);$b=[IO.File]::ReadAllBytes($after)
   $same=$a.Length -eq $b.Length;for($i=0;$same -and $i -lt $a.Length;$i++){if($a[$i] -ne $b[$i]){$same=$false}}
   if(!$same){throw "registry guard: $($Guard.Key) differs from the snapshot after restore; compare $($Guard.Snapshot) with $after"}
   Remove-Item -LiteralPath $after
  } elseif(Test-Path -LiteralPath $path){throw "registry guard: $($Guard.Key) did not exist before the run and still exists"}
  return $true
 } finally {if($Guard.Mutex){$Guard.Mutex.ReleaseMutex();$Guard.Mutex.Dispose()}}
}

# Driver mode: a snapshot taken in one process and restored in another (no lock).
if($GuardSave){$g=Enter-NpRegistryGuard -Directory $GuardSave -Key $GuardKey -NoLock;'saved '+$GuardKey+$(if($g.Existed){' to '+$g.Snapshot}else{' (absent)'});exit 0}
if($GuardRestore){
 $snapshot=Join-Path $GuardRestore 'hkcu-guard.reg';$absent=Join-Path $GuardRestore 'hkcu-guard.absent'
 if(!(Test-Path -LiteralPath $snapshot) -and !(Test-Path -LiteralPath $absent)){Write-Host "registry guard: no snapshot in $GuardRestore";exit 1}
 $g=[pscustomobject]@{Key=$GuardKey;Directory=$GuardRestore;Snapshot=$snapshot;Existed=(Test-Path -LiteralPath $snapshot);Mutex=$null}
 try{Exit-NpRegistryGuard $g|Out-Null;'restored '+$GuardKey+' exactly';exit 0}catch{Write-Host $_;exit 1}
}
