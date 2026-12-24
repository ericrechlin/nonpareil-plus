# SPDX-License-Identifier: GPL-2.0-or-later
# Opt-in only, when the Windows test machine is free for GUI use.
param([Parameter(Mandatory=$true)][string]$Stage,
      [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-f]{64}$')][string]$StagingSha256)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npTiming=Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'gate_timing.ps1';if(Test-Path -LiteralPath $npTiming){. $npTiming}   # optional: the card-visual stage has no helpers and this uses no waits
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
$Stage = [IO.Path]::GetFullPath($Stage)
$ManifestPath = Join-Path $Stage 'staging.json'
if ((Get-FileHash -LiteralPath $ManifestPath -Algorithm SHA256).Hash.ToLowerInvariant() -ne $StagingSha256) { throw 'Unreviewed staging manifest hash' }
$Manifest = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
if ($Manifest.windows_root -ne $Stage) { throw 'Stage differs from frozen Windows root' }
if ($Manifest.status -ne 'PREPARED_NOT_EXECUTED_NO_GUI_ALLOCATION') { throw 'Unexpected staging state' }
if ((Get-Item -LiteralPath $Stage).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Linked stage directory' }
$Expected = @('staging.json') + @($Manifest.sha256.PSObject.Properties | ForEach-Object { $_.Name.Replace('/', '\') })
$Actual = @(Get-ChildItem -LiteralPath $Stage -File -Recurse -Force | ForEach-Object { $_.FullName.Substring($Stage.Length + 1) })
if (@(Compare-Object ($Expected | Sort-Object) ($Actual | Sort-Object)).Count) { throw 'Unexpected or missing staged files' }
Get-ChildItem -LiteralPath $Stage -Recurse -Force | ForEach-Object {
    if ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Linked staged member' }
}
foreach ($entry in $Manifest.sha256.PSObject.Properties) {
    $path = [IO.Path]::GetFullPath((Join-Path $Stage $entry.Name))
    if (-not $path.StartsWith($Stage + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Staging path escapes root' }
    if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.Value) { throw "Staging hash mismatch: $($entry.Name)" }
}
$Output = Join-Path $Stage 'results'
$Temp = Join-Path $Stage 'isolated-temp'
if (@(Get-ChildItem -LiteralPath $Temp -Force).Count) { throw 'Private TEMP is not empty' }
if (Test-Path -LiteralPath $Output) { throw 'Results already exist; use a fresh staging directory' }
$Launch = Join-Path $Stage 'launch.json'
$Reserve = [IO.File]::Open($Launch, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
$Reserve.Close()
$psi = New-Object Diagnostics.ProcessStartInfo
$psi.FileName = Join-Path $Stage 'np-win32-card-visual-test.exe'
$psi.Arguments = '"' + (Join-Path $Stage 'cases.tsv') + '" "' + $Output + '"'
$psi.WorkingDirectory = $Stage
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError = $true
$psi.EnvironmentVariables['TEMP'] = $Temp
$psi.EnvironmentVariables['TMP'] = $Temp
$process = New-Object Diagnostics.Process
$process.StartInfo = $psi
$started = [DateTime]::UtcNow
$timedOut = $false
try {
    if (-not $process.Start()) { throw 'Own harness process failed to start' }
    $ownPid = $process.Id
    $stdout = $process.StandardOutput.ReadToEndAsync()
    $stderr = $process.StandardError.ReadToEndAsync()
    if (-not $process.WaitForExit(190000)) {
        $timedOut = $true
        $process.Kill() # exact process handle created above; never name-wide kill
        if (-not $process.WaitForExit(5000)) { throw 'Own process did not exit after targeted timeout kill' }
    }
    $code = $process.ExitCode
    $stdout.Result | Set-Content -LiteralPath (Join-Path $Stage 'stdout.txt')
    $stderr.Result | Set-Content -LiteralPath (Join-Path $Stage 'stderr.txt')
    $artifacts = @{}
    $artifactBytes = 0L
    if (Test-Path -LiteralPath $Output) {
        Get-ChildItem -LiteralPath $Output -File -Recurse -Force | ForEach-Object {
            $artifactBytes += $_.Length
            $artifacts[$_.FullName.Substring($Stage.Length + 1)] = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        }
    }
    # Preserve evidence and the isolated TEMP directory; record its contents.
    # Own HWNDs/GDI/sim objects are destroyed by the process or OS on timeout.
    $record = @{
        status = 'AUTOMATED_RUN_ONLY_HUMAN_VISUAL_REVIEW_PENDING'
        staging_sha256 = $StagingSha256; build_id = $Manifest.build_id
        shell_commit = $Manifest.shell_commit; artifact_bytes = $artifactBytes
        pid = $ownPid; exit_code = $code; timeout = $timedOut
        started_utc = $started.ToString('o'); finished_utc = [DateTime]::UtcNow.ToString('o')
        process_exited = $process.HasExited
        executable_sha256 = (Get-FileHash -LiteralPath $psi.FileName -Algorithm SHA256).Hash.ToLowerInvariant()
        temp = $Temp; temp_files = @(Get-ChildItem -LiteralPath $Temp -File -Recurse -Force | ForEach-Object { $_.FullName })
        artifacts_sha256 = $artifacts
        clipboard_used = $false; user_registry_used = $false; user_saved_state_used = $false
    }
    $record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $Launch
    if ($artifactBytes -gt 512MB) { throw 'Artifact cap exceeded; retain evidence' }
    if ($code -ne 0 -or $timedOut) { throw "Harness failed: exit=$code timeout=$timedOut; preserve this staging directory" }
    Write-Output "Own PID $ownPid exited; artifacts retained. Human visual review is still required."
} finally {
    if ($ownPid -and -not $process.HasExited) { $process.Kill(); if (-not $process.WaitForExit(5000)) { Write-Error 'Owned process cleanup did not finish within5s' } }
    $process.Dispose()
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
