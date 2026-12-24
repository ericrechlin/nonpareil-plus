# SPDX-License-Identifier: GPL-2.0-or-later
# Where a gate harness spends its time (0.19: "timestamps first, then measure" before fixed
# sleeps become polling). Dot-source it right after a harness's param() block:
#   . (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'gate_timing.ps1')
# It does nothing unless the gate driver sets NP_GATE_TIMING to a JSON path. Then every Start-Sleep
# is still slept, and recorded by call site (file:line, count, total ms), and Start-Process launches
# are counted (not [Diagnostics.Process]::Start ones); the totals and the wall time are written to
# that path when the harness exits, and every 25 sleeps in case an exit path skips the event.
# Measuring only: it never moves the pointer, sends input or takes focus.
# Waits on a ready condition instead of a fixed sleep (after the 0.18 timing data: 81 % of the
# Windows harnesses' time was Start-Sleep). Defined whether or not timing is on; when it is, each wait
# is recorded by its label (count, ms, timeouts).
#   Wait-Until { condition } -TimeoutMs 3000 -What 'label'   $true once the condition holds, $false at the timeout
#   Wait-Painted $hwnd -What 'label'                         the window's client frame is drawn (not one colour)
#                                                            and the same in two reads 80 ms apart
# Only reads of the app's own window (PrintWindow, GetClientRect): nothing moves the pointer or takes focus.
function global:Wait-Until([scriptblock]$Ready, [int]$TimeoutMs = 3000, [int]$PollMs = 40, [string]$What = 'wait') {
  $start = [DateTime]::UtcNow; $ok = $false
  while ($true) {
    if (& $Ready) { $ok = $true; break }
    if (([DateTime]::UtcNow - $start).TotalMilliseconds -ge $TimeoutMs) { break }
    Microsoft.PowerShell.Utility\Start-Sleep -Milliseconds $PollMs
  }
  if ($global:NpTiming) {
    $ms = [int]([DateTime]::UtcNow - $start).TotalMilliseconds; $t = $global:NpTiming
    if (!$t.waits) { $t.waits = @{} }
    if (!$t.waits.ContainsKey($What)) { $t.waits[$What] = @{ count = 0; ms = 0; timeouts = 0 } }
    $t.waits[$What].count++; $t.waits[$What].ms += $ms; if (!$ok) { $t.waits[$What].timeouts++ }
  }
  return $ok
}
function global:Get-NpFrameHash([IntPtr]$Hwnd) {
  if (-not ('NpFrame' -as [type])) {
    Add-Type -ReferencedAssemblies System.Drawing @'
using System;using System.Drawing;using System.Drawing.Imaging;using System.Runtime.InteropServices;
public static class NpFrame {
 [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 struct RECT{public int L,T,R,B;}
 // A hash of the client frame (PrintWindow, client only), or "" when it is one colour or empty.
 public static string Hash(IntPtr h){RECT r;if(!GetClientRect(h,out r)||r.R<=0||r.B<=0)return "";
  using(var b=new Bitmap(r.R,r.B)){using(var g=Graphics.FromImage(b)){IntPtr dc=g.GetHdc();PrintWindow(h,dc,3);g.ReleaseHdc(dc);}
   var d=b.LockBits(new Rectangle(0,0,r.R,r.B),ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
   int n=d.Stride*r.B;var px=new byte[n];Marshal.Copy(d.Scan0,px,0,n);b.UnlockBits(d);
   ulong x=1469598103934665603UL;bool varied=false;
   for(int i=0;i<n;i++){x^=px[i];x*=1099511628211UL;if(!varied&&i>=4&&px[i]!=px[i%4])varied=true;}
   return varied?(r.R+"x"+r.B+":"+x.ToString("x16")):"";}}
}
'@
  }
  return [NpFrame]::Hash($Hwnd)
}
function global:Wait-Painted([IntPtr]$Hwnd, [int]$TimeoutMs = 5000, [string]$What = 'painted') {
  $global:npLastFrame = ''
  return Wait-Until -TimeoutMs $TimeoutMs -PollMs 80 -What $What -Ready {
    $f = Get-NpFrameHash $Hwnd; $same = ($f -ne '' -and $f -eq $global:npLastFrame); $global:npLastFrame = $f; $same }
}
if ($env:NP_GATE_TIMING) {
  $global:NpTimingStart = [DateTime]::UtcNow
  $global:NpTiming = [ordered]@{ sleep_ms = 0; sleeps = 0; launches = 0; sites = @{} }
  function global:Start-Sleep {
    param([Parameter(Position = 0)][double]$Seconds = 0, [int]$Milliseconds = 0)
    $ms = [int]($Milliseconds + 1000 * $Seconds)
    $site = '{0}:{1}' -f (Split-Path -Leaf $MyInvocation.ScriptName), $MyInvocation.ScriptLineNumber
    $t = $global:NpTiming; $t.sleep_ms += $ms; $t.sleeps++
    if (!$t.sites.ContainsKey($site)) { $t.sites[$site] = @{ count = 0; ms = 0 } }
    $t.sites[$site].count++; $t.sites[$site].ms += $ms
    Microsoft.PowerShell.Utility\Start-Sleep -Milliseconds $ms
    if ($t.sleeps % 25 -eq 0) { Save-NpTiming }
  }
  function global:Start-Process {
    $global:NpTiming.launches++
    Microsoft.PowerShell.Management\Start-Process @args
  }
  $global:NpTimingPath = $env:NP_GATE_TIMING
  function global:Save-NpTiming {
    $t = $global:NpTiming; $now = [DateTime]::UtcNow
    $out = [ordered]@{ started = $global:NpTimingStart.ToString('o'); ended = $now.ToString('o'); wall_ms = [int]($now - $global:NpTimingStart).TotalMilliseconds
      sleep_ms = $t.sleep_ms; sleeps = $t.sleeps; launches = $t.launches
      waits = @(if ($t.waits) { $t.waits.GetEnumerator() | Sort-Object { -$_.Value.ms } | ForEach-Object { [ordered]@{ what = $_.Key; count = $_.Value.count; ms = $_.Value.ms; timeouts = $_.Value.timeouts } } })
      sites = @($t.sites.GetEnumerator() | Sort-Object { -$_.Value.ms } | ForEach-Object { [ordered]@{ site = $_.Key; count = $_.Value.count; ms = $_.Value.ms } }) }
    $out | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $global:NpTimingPath -Encoding UTF8
  }
  $null = Register-EngineEvent -SourceIdentifier PowerShell.Exiting -Action { Save-NpTiming }
}
