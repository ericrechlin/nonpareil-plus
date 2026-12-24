# SPDX-License-Identifier: GPL-2.0-or-later
param([Parameter(Mandatory=$true)][string]$Executable,
      [Parameter(Mandatory=$true)][string]$ModelDirectory,
      [Parameter(Mandatory=$true)][string]$EvidenceDirectory)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path $EvidenceDirectory | Out-Null
$stage=Join-Path $env:TEMP ('np-clipboard-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class NpClipboardOwnedWindows {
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
$record=[ordered]@{stage=$stage;status='INCOMPLETE';internal_bound_seconds=45;outer_bound_seconds=90;registry_writes='compile-time disabled in harness';clipboard='private verified noninteractive station only; no user clipboard access';single_instance_endpoint='not used';appdata='child-only redirected';localappdata='child-only redirected'}
try {
 $exe=Join-Path $stage 'np-win32-clipboard-test.exe'
 Copy-Item -LiteralPath $Executable -Destination $exe
 Copy-Item -LiteralPath $ModelDirectory -Destination (Join-Path $stage '35') -Recurse
 $record.executable=$exe
 $record.sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
 $info=New-Object System.Diagnostics.ProcessStartInfo
 $info.FileName=$exe
 $info.Arguments='"'+(Join-Path $stage '35\35.kml')+'"'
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
 $record.own_windows_remaining=if($p){@([NpClipboardOwnedWindows]::ForProcess($p.Id)).Count}else{0}
 $record.own_windows_closed=($record.own_windows_remaining -eq 0)
 if(-not $record.own_process_closed -or -not $record.own_windows_closed){$record.status='FAIL_CLEANUP'}
 Remove-Item -LiteralPath $stage -Recurse -Force
 $record.stage_removed=!(Test-Path -LiteralPath $stage)
 $record | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $EvidenceDirectory 'result.json')
 $record | ConvertTo-Json -Depth 5
 if($p){$p.Dispose()}
}
