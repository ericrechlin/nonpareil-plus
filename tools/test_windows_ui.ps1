# SPDX-License-Identifier: GPL-2.0-or-later
# Focused Windows GUI usability test for the Nonpareil native frontend.
# Covers the Win32 additions made with the mnemonic dialects only:
#   - aspect-ratio-preserving rendering (letterbox geometry + bars)
#   - pointer coordinates through the same letterbox mapping (click math)
#   - Copy Display as Text (chargen-decoded visible digits)
#   - Copy Display as Image (clipboard DIB at skin resolution)
#   - Recent Calculators bounded MRU persisted under an isolated APPDATA
#
# Run on a Windows host (or from WSL via powershell.exe with a Windows-
# accessible path), e.g.:
#   powershell.exe -NoProfile -ExecutionPolicy Bypass \
#     -File tools/test_windows_ui.ps1 -Exe <path-to>\nonpareil.exe
# The script starts and closes only the nonpareil.exe process it launched.
param(
  [string]$Exe = "",            # path to nonpareil.exe to test
  [string]$SourceDir = ""       # repo root containing build\calculators
)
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
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot '..\build\win64\nonpareil.exe' }
$Exe = [IO.Path]::GetFullPath($Exe)
if (-not $SourceDir) { $SourceDir = Split-Path $PSScriptRoot -Parent }
$SourceDir = [IO.Path]::GetFullPath($SourceDir)
if (!(Test-Path $Exe)) { throw "nonpareil.exe not found: $Exe" }

# Materialize clipboard formats before the test replaces the clipboard.
# Keeping the original IDataObject alone can defer reads until it is too late.
Add-Type -AssemblyName System.Windows.Forms
$clipSaved = New-Object Windows.Forms.DataObject
$originalClipboard = [Windows.Forms.Clipboard]::GetDataObject()
if ($null -ne $originalClipboard) {
  foreach ($format in $originalClipboard.GetFormats($false)) {
    $value = $originalClipboard.GetData($format, $false)
    if ($null -ne $value) { $clipSaved.SetData($format, $false, $value) }
  }
}

$work = Join-Path $env:TEMP ('NonpareilNative-ui-' + [Guid]::NewGuid().ToString('N'))
$appdata = Join-Path $work 'appdata'
New-Item -ItemType Directory -Force (Join-Path $appdata 'NonpareilPlus') | Out-Null
Copy-Item $Exe $work -Force
Copy-Item (Join-Path $SourceDir 'build\calculators') $work -Recurse -Force
$kml = Join-Path $work 'calculators\15c\15c.kml'

Add-Type @'
using System;
using System.Runtime.InteropServices;
public class NPUi {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32.dll", CharSet=CharSet.Ansi, EntryPoint="SendMessageA")] static extern IntPtr WriteText(IntPtr h, uint message, IntPtr zero, string text);
 public static bool SetText(IntPtr h, string text){return WriteText(h,12,IntPtr.Zero,text)!=IntPtr.Zero;}
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
 [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
 [DllImport("user32.dll")] public static extern bool EnableWindow(IntPtr h, bool enable);
 [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, IntPtr l, uint flags, uint timeout, out IntPtr result);
 [DllImport("user32.dll")] public static extern bool InvalidateRect(IntPtr h, IntPtr r, bool erase);
 [DllImport("user32.dll")] public static extern bool UpdateWindow(IntPtr h);
 public struct RECT {public int Left,Top,Right,Bottom;}
 public struct POINT {public int X,Y;}
}
'@
[NPUi]::SetProcessDPIAware() | Out-Null
Add-Type -AssemblyName System.Drawing

# KML facts: skin size and button placement for pointer-mapping clicks.
$skinPng = Join-Path $work 'calculators\15c\voyager-background.png'
$skin = [Drawing.Image]::FromFile($skinPng)
$skinW, $skinH = $skin.Width, $skin.Height
$skin.Dispose()
# display rectangle from the KML (offset/size of the LCD area)
$kmlRaw = Get-Content $kml -Raw
$dm = [regex]::Match($kmlRaw, 'display\s+offset\s+(\d+)\s+(\d+)\s+size\s+(\d+)\s+(\d+)')
if (-not $dm.Success) { throw 'display offset/size not found in KML' }
$dispW = [int]$dm.Groups[3].Value
$dispH = [int]$dm.Groups[4].Value
if ($dispW -le 0 -or $dispH -le 0) { throw "bad display size ${dispW}x${dispH}" }
function Button-Rect([int]$code) {
  $m = Select-String -Path $kml -Pattern ('button\s+' + $code + '\s+image\s+"([^"]+)"\s+offset\s+(\d+)\s+(\d+)')
  if (-not $m) { throw "button $code not found in KML" }
  $imgPath = Join-Path (Join-Path $work 'calculators\15c') $m.Matches[0].Groups[1].Value
  $img = [Drawing.Image]::FromFile($imgPath)
  $r = @{ x = [int]$m.Matches[0].Groups[2].Value; y = [int]$m.Matches[0].Groups[3].Value;
          w = $img.Width; h = $img.Height }
  $img.Dispose()
  return $r
}
# user keycodes from the KML scancode maps: 2=38 ENTER=36 3=39 +=40
$b2 = Button-Rect 38
$bEnter = Button-Rect 36
$b3 = Button-Rect 39
$bPlus = Button-Rect 40

# letterbox transform mirroring win32.c content_rect()
function To-Client([double]$sx, [double]$sy, [int]$cw, [int]$ch) {
  $scale = [Math]::Min($cw / $skinW, $ch / $skinH)
  $offX = [int](($cw - $skinW * $scale) / 2)
  $offY = [int](($ch - $skinH * $scale) / 2)
  return @{ x = $offX + [int]($sx * $scale); y = $offY + [int]($sy * $scale) }
}
function Click-At([IntPtr]$h, [int]$x, [int]$y) {
  $lp = [IntPtr]($x -bor ($y -shl 16))
  [NPUi]::SendMessage($h, 0x201, [IntPtr]1, $lp) | Out-Null
  Start-Sleep -Milliseconds 200
  [NPUi]::SendMessage($h, 0x202, [IntPtr]0, $lp) | Out-Null
  Start-Sleep -Milliseconds 400
}
function Copy-DisplayText([IntPtr]$h) {
  [NPUi]::SendMessage($h, 0x111, [IntPtr]140, [IntPtr]0) | Out-Null
  Start-Sleep -Milliseconds 200
  return (Get-Clipboard -Raw)
}

# Seed nine entries: the bounded MRU must come back with at most eight,
# the freshly opened calculator moved to the front.
$recentCfg = Join-Path $appdata 'NonpareilPlus\recent.cfg'
$kml11 = Join-Path $work 'calculators\11c\11c.kml'
$seed = @($kml11) + @(8..1 | ForEach-Object { 'C:\nonpareil-ui-filler-' + $_ + '.kml' })
$seed | Set-Content -Path $recentCfg

$prevAppdata = $env:APPDATA
$env:APPDATA = $appdata
$p = Start-Process (Join-Path $work 'nonpareil.exe') -ArgumentList ('"' + $kml + '"') -PassThru
try {
  if (!$p.WaitForInputIdle(10000)) { throw 'Window did not become idle' }
  Start-Sleep -Seconds 3
  $p.Refresh(); $h = $p.MainWindowHandle
  if ($h -eq [IntPtr]::Zero) { throw 'No main window' }
  if ($p.MainWindowTitle -notlike '*15C*') { throw "Calculator did not open: $($p.MainWindowTitle)" }
  # synthetic input only: disabling the window keeps physical keyboard
  # focus from interleaving with the injected key/click stream
  [NPUi]::EnableWindow($h, $false) | Out-Null

  # ---- MRU: persisted, bounded, most-recent-first --------------------
  Start-Sleep -Milliseconds 300
  $lines = @(Get-Content $recentCfg | Where-Object { $_ })
  if ($lines.Count -ne 8) { throw "MRU not bounded at 8: $($lines.Count) lines" }
  if ($lines[0] -ine $kml) { throw "MRU head is not the opened calculator: $($lines[0])" }
  Write-Output 'UI_MRU_BOUNDED_PERSISTED_MOST_RECENT_FIRST'

  # ---- Copy Display as Text (keyboard-driven computation) -------------
  # wake the calculator: ON sits at skin (30,310) and the window opened
  # at original size (scale 1, no letterbox offset)
  Click-At $h 30 310
  Start-Sleep -Milliseconds 600
  foreach ($key in @(8,50,13,51,43)) {   # backspace 2 ENTER 3 +
    [NPUi]::SendMessage($h,0x102,[IntPtr]$key,[IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 150
    [NPUi]::SendMessage($h,0x101,[IntPtr]$key,[IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 150
  }
  Start-Sleep -Milliseconds 400
  $text = Copy-DisplayText $h
  if ($text -notmatch '5\.0000') { throw "Copy Display as Text wrong: '$text'" }
  Write-Output "UI_CLIPBOARD_TEXT=$($text.Trim())"

  # ---- Copy Display as Image ------------------------------------------
  [NPUi]::SendMessage($h,0x111,[IntPtr]141,[IntPtr]0) | Out-Null
  Start-Sleep -Milliseconds 300
  $img = Get-Clipboard -Format Image
  if ($null -eq $img) { throw 'Copy Display as Image: clipboard has no image' }
  if ($img.Width -ne $dispW -or $img.Height -ne $dispH) {
    throw ("Copy Display as Image size $($img.Width)x$($img.Height), " +
           "expected display crop ${dispW}x${dispH}")
  }
  # the cropped display background must differ from the skin background
  $px = $img.GetPixel([int]($dispW / 2), 2)
  $img.Dispose()
  if ($px.R -eq 137 -and $px.G -eq 0 -and $px.B -eq 6) {
    throw 'Copy Display as Image looks like the whole skin, not the display crop'
  }
  Write-Output "UI_CLIPBOARD_IMAGE_DISPLAY_CROP=${dispW}x${dispH}"

  # ---- Aspect-ratio-preserving rendering ------------------------------
  [NPUi]::SetWindowPos($h, [IntPtr]0, 40, 40, 1000, 420, 0x0004) | Out-Null
  [NPUi]::InvalidateRect($h, [IntPtr]::Zero, $true) | Out-Null
  [NPUi]::UpdateWindow($h) | Out-Null
  Start-Sleep -Milliseconds 500
  $wr = New-Object NPUi+RECT; [NPUi]::GetWindowRect($h, [ref]$wr) | Out-Null
  $cr = New-Object NPUi+RECT; [NPUi]::GetClientRect($h, [ref]$cr) | Out-Null
  $org = New-Object NPUi+POINT; [NPUi]::ClientToScreen($h, [ref]$org) | Out-Null
  $bmp = New-Object Drawing.Bitmap ($wr.Right-$wr.Left), ($wr.Bottom-$wr.Top)
  $g = [Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
  try { if (![NPUi]::PrintWindow($h, $dc, 2)) { throw 'PrintWindow failed' } }
  finally { $g.ReleaseHdc($dc); $g.Dispose() }
  $cw = $cr.Right - $cr.Left; $ch = $cr.Bottom - $cr.Top
  $midY = $org.Y - $wr.Top + [int]($ch / 2)   # bitmap-relative
  $orgX = $org.X - $wr.Left
  # find the rendered content horizontally: skin colors at the vertical
  # center differ from the letterbox bar (window background)
  $bar = $bmp.GetPixel($orgX + 3, $midY)
  $center = $bmp.GetPixel($orgX + [int]($cw / 2), $midY)
  if ($bar.ToArgb() -eq $center.ToArgb()) {
    throw 'No letterbox bars: rendering still stretches to the client area'
  }
  # measure content width and verify it preserves the skin aspect ratio
  $left = -1; $right = -1
  for ($x = 0; $x -lt $cw; $x++) {
    if ($bmp.GetPixel($orgX + $x, $midY).ToArgb() -ne $bar.ToArgb()) {
      $left = $x; break
    }
  }
  for ($x = $cw - 1; $x -ge 0; $x--) {
    if ($bmp.GetPixel($orgX + $x, $midY).ToArgb() -ne $bar.ToArgb()) {
      $right = $x; break
    }
  }
  if ($left -lt 0 -or $right -le $left) { throw 'Could not measure rendered content width' }
  $contentW = $right - $left + 1
  $contentH = [int]($contentW * $skinH / $skinW)   # expected by aspect
  $ratioErr = [Math]::Abs($contentW / $ch - $skinW / $skinH)
  if ($ratioErr -gt 0.02) {
    throw ("Aspect ratio not preserved: content ${contentW}px in client ${cw}x${ch} " +
           "(ratio {0:N3} vs {1:N3}" -f ($contentW / $ch), ($skinW / $skinH) + ')')
  }
  if ([Math]::Abs($left - ($cw - $contentW) / 2) -gt 2) {
    throw "Content not centered: left bar $left, expected ~$([int](($cw-$contentW)/2))"
  }
  Write-Output "UI_ASPECT_LETTERBOXED=${contentW}x$contentH centered in ${cw}x${ch}"

  # ---- Pointer coordinates through the same mapping -------------------
  # compute 2 ENTER 3 + entirely with clicks at letterbox-mapped coords;
  # the stretched mapping of the old code would land on neighboring keys.
  foreach ($key in @(8)) {
    [NPUi]::SendMessage($h,0x102,[IntPtr]$key,[IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 120
    [NPUi]::SendMessage($h,0x101,[IntPtr]$key,[IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 120
  }
  foreach ($b in @($b2, $bEnter, $b3, $bPlus)) {
    $pt = To-Client ($b.x + $b.w / 2) ($b.y + $b.h / 2) $cw $ch
    Click-At $h $pt.x $pt.y
  }
  Start-Sleep -Milliseconds 500
  $text = Copy-DisplayText $h
  if ($text -notmatch '5\.0000') { throw "Letterbox pointer mapping wrong result: '$text'" }
  Write-Output 'UI_POINTER_MAPPING_LETTERBOX_CLICKS_COMPUTE'

  # ---- Recent menu entry loads the calculator -------------------------
  [NPUi]::SendMessage($h,0x111,[IntPtr]160,[IntPtr]0) | Out-Null
  Start-Sleep -Milliseconds 800
  $p.Refresh()
  if ($p.HasExited) { throw 'Process exited while loading recent entry' }
  if ($p.MainWindowTitle -notlike '*15C*') { throw "Recent entry load broke model: $($p.MainWindowTitle)" }
  Write-Output 'UI_RECENT_MENU_ENTRY_RELOADS_CALCULATOR'
  [NPUi]::SendMessage($h,0x111,[IntPtr]161,[IntPtr]0) | Out-Null
  Start-Sleep -Milliseconds 500
  $p.Refresh()
  if ($p.MainWindowTitle -notlike '*11C*') { throw 'Second recent calculator did not load' }
  $lines = @(Get-Content $recentCfg | Where-Object { $_ })
  if ($lines[0] -ine $kml11 -or $lines[1] -ine $kml) {
    throw 'Recent selection lost or duplicated the previous head'
  }
  Write-Output 'UI_RECENT_SECOND_ENTRY_PRESERVES_HISTORY'

}
finally {
  if (!$p.HasExited) {
    # WM_CLOSE can block on a modal dialog; time it out and fall back to
    # killing only the process this script started
    $res = [IntPtr]::Zero
    [NPUi]::SendMessageTimeout($p.MainWindowHandle, 0x10, [IntPtr]0, [IntPtr]0, 0, 3000, [ref]$res) | Out-Null
    if (!$p.WaitForExit(4000)) { Stop-Process -Id $p.Id -Force }
  }
  $env:APPDATA = $prevAppdata
  [Windows.Forms.Clipboard]::SetDataObject($clipSaved, $true)

}
Write-Output 'WINDOWS_UI_USABILITY_TEST_PASSED'

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
