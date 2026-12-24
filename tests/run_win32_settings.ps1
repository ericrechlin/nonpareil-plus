# SPDX-License-Identifier: GPL-2.0-or-later
param([Parameter(Mandatory=$true)][string]$Executable,
      [Parameter(Mandatory=$true)][string]$ModelDirectory,
      [Parameter(Mandatory=$true)][string]$EvidenceDirectory,
      # All three together, or none: a calculator whose printer prints in the
      # HP printer font (the HP-97), and a thermal one, the HP-41CV with its 82143A module. The harness then
      # also checks the Settings dialog's Printer paper row and the paper on both.
      [string]$FontModelDirectory='',
      [string]$PrinterModelDirectory='',
      [string]$PrinterModule='',
      [string]$HPILModule='')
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
$npGuardDir=Join-Path ([IO.Path]::GetTempPath()) ('np-registry-guard-'+[guid]::NewGuid().ToString('N'))
$npGuard=Enter-NpRegistryGuard -Directory $npGuardDir
try {
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path $EvidenceDirectory | Out-Null
$stage=Join-Path $env:TEMP ('np-settings-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class NpSettingsOwnedWindows {
 public delegate bool Callback(IntPtr w,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback callback,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
 public static long[] ForProcess(uint ownPid) {
  var result=new List<long>();
  EnumWindows((w,p)=>{uint pid;GetWindowThreadProcessId(w,out pid);if(pid==ownPid)result.Add(w.ToInt64());return true;},IntPtr.Zero);
  return result.ToArray();
 }
}
'@
$p=$null
$record=[ordered]@{stage=$stage;status='INCOMPLETE';internal_bound_seconds=45;outer_bound_seconds=90;registry_writes='compile-time disabled in harness';clipboard='not accessed';single_instance_endpoint='not used';appdata='child-only redirected';localappdata='child-only redirected'}
try {
 $exe=Join-Path $stage 'np-win32-settings-test.exe'
 Copy-Item -LiteralPath $Executable -Destination $exe
 # 0.19: -ModelDirectory may be the stock calculators\35 or (packages since 0.16)
 # calculators\35-adaptive; both hold 35.kml and 35.ncd, so the folder keeps its
 # own name and the KML is found by model id.
 $modelFolder=Join-Path $stage (Split-Path -Leaf ((Resolve-Path -LiteralPath $ModelDirectory).Path.TrimEnd('\','/')))
 Copy-Item -LiteralPath $ModelDirectory -Destination $modelFolder -Recurse
 $kml=Join-Path $modelFolder '35.kml'
 if(-not (Test-Path -LiteralPath $kml)){throw ('No 35.kml in '+$ModelDirectory)}
 $record.kml=$kml
 $record.executable=$exe
 $record.sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
 $info=New-Object System.Diagnostics.ProcessStartInfo
 $info.FileName=$exe
 $printerArgs=@()
 foreach($printerModel in @(@($FontModelDirectory,'97.kml'),@($PrinterModelDirectory,'41cv.kml'))){
  if(-not $printerModel[0]){continue}
  $printerFolder=Join-Path $stage (Split-Path -Leaf ((Resolve-Path -LiteralPath $printerModel[0]).Path.TrimEnd('\','/')))
  Copy-Item -LiteralPath $printerModel[0] -Destination $printerFolder -Recurse
  $printerKml=Join-Path $printerFolder $printerModel[1]
  if(-not (Test-Path -LiteralPath $printerKml)){throw ('No '+$printerModel[1]+' in '+$printerModel[0])}
  $printerArgs+=$printerKml
 }
 if($PrinterModule){
  $stagedModule=Join-Path $stage (Split-Path -Leaf $PrinterModule)
  Copy-Item -LiteralPath $PrinterModule -Destination $stagedModule
  $printerArgs+=$stagedModule
 }
 if(($printerArgs.Count -eq 3) -ne ($PrinterModule -ne '')){throw 'FontModelDirectory, PrinterModelDirectory and PrinterModule are given together'}
 if($HPILModule){
  if($printerArgs.Count -ne 3){throw 'HPILModule requires the printer model fixtures'}
  $stagedHPIL=Join-Path $stage 'HPIL.MOD'
  Copy-Item -LiteralPath $HPILModule -Destination $stagedHPIL
  $printerArgs+=$stagedHPIL
 }
 $record.printer_models=$printerArgs
 $info.Arguments=('"'+$kml+'"'+(($printerArgs|ForEach-Object{' "'+$_+'"'}) -join ''))
 $info.WorkingDirectory=$stage
 $info.UseShellExecute=$false
 $info.RedirectStandardOutput=$true
 $info.RedirectStandardError=$true
 foreach($name in @('APPDATA','LOCALAPPDATA','TEMP','TMP')){$info.EnvironmentVariables[$name]=$stage}
 $p=New-Object System.Diagnostics.Process
 $p.StartInfo=$info
 if(-not $p.Start()){throw 'Could not start owned harness'}
 $record.pid=$p.Id
 $stdout=$p.StandardOutput.ReadToEndAsync()
 $stderr=$p.StandardError.ReadToEndAsync()
 if(-not $p.WaitForExit(60000)){$p.Kill();$p.WaitForExit(5000)|Out-Null;throw 'Owned child exceeded outer process wait'}
 $record.exit_code=$p.ExitCode
 $record.stdout=$stdout.Result
 $record.stderr=$stderr.Result
 [IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'stdout.log'),$record.stdout)
 [IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'stderr.log'),$record.stderr)
 if($p.ExitCode -ne 0){throw ('Harness exit '+$p.ExitCode)}
 $record.status='PASS'
} catch {
 $record.error=$_.Exception.Message
 throw
} finally {
 if($p -and -not $p.HasExited){$p.Kill();$p.WaitForExit(5000)|Out-Null}
 $record.own_process_closed=(!$p -or $p.HasExited)
 $record.own_windows_remaining=if($p){@([NpSettingsOwnedWindows]::ForProcess($p.Id)).Count}else{0}
 $record.own_windows_closed=($record.own_windows_remaining -eq 0)
 if(-not $record.own_process_closed -or -not $record.own_windows_closed){$record.status='FAIL_CLEANUP'}
 Remove-Item -LiteralPath $stage -Recurse -Force
 $record.stage_removed=!(Test-Path -LiteralPath $stage)
 $record | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $EvidenceDirectory 'result.json')
 $record | ConvertTo-Json -Depth 5
 if($p){$p.Dispose()}
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
