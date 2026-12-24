# SPDX-License-Identifier: GPL-2.0-or-later
# Offline self-test of registry_guard.ps1 on a scratch key of its own,
# HKCU\Software\NonpareilRegistryGuardTest-<guid>, which is always deleted.
# HKCU\Software\NonpareilPlus is never read or written, and nonpareil.exe
# is not run.
#   powershell.exe -NoProfile -NonInteractive -File test_registry_guard_offline.ps1 -Output DIR
param([Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'registry_guard.ps1')
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$key='HKCU\Software\NonpareilRegistryGuardTest-'+[guid]::NewGuid().ToString('N')
$ps='Registry::'+$key
$script:checks=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
function Seed{
 New-Item -Path $ps -Force|Out-Null;New-Item -Path "$ps\ModelScale" -Force|Out-Null;New-Item -Path "$ps\LastState" -Force|Out-Null
 New-ItemProperty -Path "$ps\ModelScale" -Name '35' -PropertyType DWord -Value 150|Out-Null
 New-ItemProperty -Path "$ps\ModelScale" -Name '15c' -PropertyType DWord -Value 0xffffffff|Out-Null
 New-ItemProperty -Path "$ps\LastState" -Name '41c' -PropertyType String -Value 'C:\Users\user\Documents\ünïcode state.nst'|Out-Null
 New-ItemProperty -Path $ps -Name 'Window' -PropertyType Binary -Value ([byte[]](0,1,2,254,255))|Out-Null
 New-ItemProperty -Path $ps -Name 'Recent' -PropertyType MultiString -Value @('a.kml','b c.kml')|Out-Null
 New-ItemProperty -Path $ps -Name 'Big' -PropertyType QWord -Value 1234567890123|Out-Null
 New-ItemProperty -Path $ps -Name 'Path' -PropertyType ExpandString -Value '%TEMP%\np'|Out-Null
 New-ItemProperty -Path $ps -Name '(Default)' -PropertyType String -Value 'default'|Out-Null
}
function Dump{ # every subkey, value name, kind and data, in a stable order
 $lines=@()
 foreach($k in @(Get-Item $ps)+@(Get-ChildItem $ps -Recurse)){
  foreach($n in ($k.GetValueNames()|Sort-Object)){
   $v=$k.GetValue($n,$null,'DoNotExpandEnvironmentNames');if($v -is [array]){$v=($v|%{"$_"}) -join ','}
   $lines+="$($k.Name)|$n|$($k.GetValueKind($n))|$v"}
  if(!$k.GetValueNames()){$lines+="$($k.Name)|"}}
 return ($lines -join "`n")
}
try {
 # 1. An existing key: the run changes, deletes and adds values and subkeys.
 Seed;$before=Dump
 $g=Enter-NpRegistryGuard -Directory (Join-Path $Output 'case1') -Key $key
 Check 'snapshot-written' ($g.Existed -and (Test-Path $g.Snapshot)) $g.Snapshot
 Set-ItemProperty -Path "$ps\ModelScale" -Name '35' -Value 200
 Remove-ItemProperty -Path "$ps\ModelScale" -Name '15c'
 New-ItemProperty -Path "$ps\LastState" -Name '29c' -PropertyType String -Value 'C:\leak.nst'|Out-Null
 Remove-Item -Path "$ps\LastState" -Recurse
 New-Item -Path "$ps\Created\Deep" -Force|Out-Null;New-ItemProperty -Path "$ps\Created\Deep" -Name 'x' -Value 'y'|Out-Null
 Set-ItemProperty -Path $ps -Name 'Window' -Value ([byte[]](9))
 Check 'run-changed-it' ((Dump) -ne $before) ''
 $ok=Exit-NpRegistryGuard $g
 $after=Dump
 Check 'exit-verified' ($ok -eq $true) ''
 Check 'restored-exactly' ($after -eq $before) ("before:`n$before`nafter:`n$after")
 Check 'created-subkey-gone' (!(Test-Path "$ps\Created")) ''

 # 2. A key that did not exist: whatever the run creates is removed.
 Remove-Item -Path $ps -Recurse
 $g=Enter-NpRegistryGuard -Directory (Join-Path $Output 'case2') -Key $key
 Check 'absent-recorded' (!$g.Existed -and (Test-Path (Join-Path $Output 'case2/hkcu-guard.absent'))) ''
 New-Item -Path "$ps\ModelScale" -Force|Out-Null;New-ItemProperty -Path "$ps\ModelScale" -Name '35' -PropertyType DWord -Value 1|Out-Null
 Exit-NpRegistryGuard $g|Out-Null
 Check 'absent-restored' (!(Test-Path $ps)) ''

 # 3. Driver mode, save and restore in separate processes.
 Seed;$before=Dump
 $guardScript=Join-Path $PSScriptRoot 'registry_guard.ps1';$dir=Join-Path $Output 'case3'
 & powershell.exe -NoProfile -NonInteractive -File $guardScript -GuardSave $dir -GuardKey $key|Out-Null
 Check 'driver-save' ($LASTEXITCODE -eq 0) $LASTEXITCODE
 Set-ItemProperty -Path "$ps\ModelScale" -Name '35' -Value 7;New-ItemProperty -Path $ps -Name 'Extra' -Value 'z'|Out-Null
 & powershell.exe -NoProfile -NonInteractive -File $guardScript -GuardRestore $dir -GuardKey $key|Out-Null
 Check 'driver-restore' ($LASTEXITCODE -eq 0) $LASTEXITCODE
 Check 'driver-restored-exactly' ((Dump) -eq $before) ''
 & powershell.exe -NoProfile -NonInteractive -File $guardScript -GuardRestore (Join-Path $Output 'no-such') -GuardKey $key|Out-Null
 Check 'driver-restore-needs-snapshot' ($LASTEXITCODE -eq 1) $LASTEXITCODE

 # 4. The lock: while one guard is held, another process cannot enter.
 $g=Enter-NpRegistryGuard -Directory (Join-Path $Output 'case4') -Key $key
 $probe=". '$guardScript'; try { `$x=Enter-NpRegistryGuard -Directory '$(Join-Path $Output 'case4b')' -Key '$key' -WaitMinutes 0; Exit-NpRegistryGuard `$x|Out-Null; 'entered' } catch { 'refused' }"
 $r=& powershell.exe -NoProfile -NonInteractive -Command $probe
 Check 'lock-excludes' ("$r" -match 'refused') "$r"
 Exit-NpRegistryGuard $g|Out-Null
 $r=& powershell.exe -NoProfile -NonInteractive -Command $probe
 Check 'lock-released' ("$r" -match 'entered') "$r"
} finally {
 if(Test-Path $ps){Remove-Item -Path $ps -Recurse -Force}
 Check 'scratch-key-removed' (!(Test-Path $ps)) $key
 $script:checks|ConvertTo-Json -Depth 3|Set-Content -Encoding UTF8 (Join-Path $Output 'checks.json')
}
$failed=@($script:checks|?{!$_.pass}).Count
"{0} checks, {1} failed" -f $script:checks.Count,$failed
if($failed){exit 1}
